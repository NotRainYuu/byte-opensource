#include "auth.hpp"

#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include <winhttp.h>
#include <wincrypt.h>
#include <bcrypt.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace auth
{
    namespace detail
    {
        std::atomic<bool> live{ false };
        std::atomic<bool> watchdog_started{ false };
        std::atomic<std::uint64_t> last_success{ 0 };
        std::atomic<std::uint64_t> guard_a{ 0 };
        std::atomic<std::uint64_t> guard_b{ 0 };
    }

    namespace
    {
#ifdef BYTE_AUTH_TEST
        // Test build (tools/auth-test): plain HTTP to a local worker on
        // BYTE_AUTH_TEST_PORT, compressed timings, no MessageBox.
        constexpr unsigned long long kSessionLifetimeMs = 1500;
        constexpr unsigned long kHeartbeatIntervalMs = 250;

        inline constexpr const wchar_t* kLicenseHost = L"127.0.0.1";

        INTERNET_PORT license_port()
        {
            char buffer[16]{};
            const DWORD length = GetEnvironmentVariableA(
                "BYTE_AUTH_TEST_PORT", buffer, sizeof(buffer));
            return length && length < sizeof(buffer)
                ? static_cast<INTERNET_PORT>(std::atoi(buffer))
                : static_cast<INTERNET_PORT>(0);
        }

        constexpr DWORD kRequestFlags = 0;
#else
        constexpr unsigned long long kSessionLifetimeMs = 30000;
        constexpr unsigned long kHeartbeatIntervalMs = 10000;

        inline constexpr const wchar_t* kLicenseHost =
            L"byte-license.bitofbyte.workers.dev";

        INTERNET_PORT license_port()
        {
            return INTERNET_DEFAULT_HTTPS_PORT;
        }

        constexpr DWORD kRequestFlags = WINHTTP_FLAG_SECURE;
#endif

        std::atomic<bool> g_stop{ false };

        std::mutex g_session_mutex;
        std::string g_session_token;

        constexpr std::array<unsigned char, 4> kFileMagic{
            'R', 'S', 'L', '2'
        };

        constexpr unsigned char kFileVersion = 1;

        constexpr size_t kNonceSize = 12;
        constexpr size_t kTagSize = 16;
        constexpr size_t kAesKeySize = 32;

        struct scoped_internet
        {
            HINTERNET handle = nullptr;

            scoped_internet() = default;

            explicit scoped_internet(HINTERNET value)
                : handle(value)
            {
            }

            ~scoped_internet()
            {
                if (handle)
                    WinHttpCloseHandle(handle);
            }

            scoped_internet(const scoped_internet&) = delete;
            scoped_internet& operator=(const scoped_internet&) = delete;

            operator HINTERNET() const
            {
                return handle;
            }
        };

        void wipe(void* data, size_t size)
        {
            if (data && size)
                SecureZeroMemory(data, size);
        }

        void wipe(std::string& value)
        {
            if (!value.empty())
                wipe(value.data(), value.size());

            value.clear();
        }

        std::string trim_upper(std::string value)
        {
            while (!value.empty() &&
                std::isspace(
                    static_cast<unsigned char>(value.front())))
            {
                value.erase(value.begin());
            }

            while (!value.empty() &&
                std::isspace(
                    static_cast<unsigned char>(value.back())))
            {
                value.pop_back();
            }

            std::transform(
                value.begin(),
                value.end(),
                value.begin(),
                [](unsigned char c)
                {
                    return static_cast<char>(std::toupper(c));
                });

            return value;
        }

        std::string wide_to_utf8(const std::wstring& input)
        {
            if (input.empty())
                return {};

            const int required = WideCharToMultiByte(
                CP_UTF8,
                0,
                input.data(),
                static_cast<int>(input.size()),
                nullptr,
                0,
                nullptr,
                nullptr);

            if (required <= 0)
                return {};

            std::string output(
                static_cast<size_t>(required),
                '\0');

            if (!WideCharToMultiByte(
                CP_UTF8,
                0,
                input.data(),
                static_cast<int>(input.size()),
                output.data(),
                required,
                nullptr,
                nullptr))
            {
                return {};
            }

            return output;
        }

        bool sha256(
            const void* data,
            size_t size,
            std::array<unsigned char, 32>& output)
        {
            BCRYPT_ALG_HANDLE algorithm = nullptr;
            BCRYPT_HASH_HANDLE hash = nullptr;

            if (!BCRYPT_SUCCESS(
                BCryptOpenAlgorithmProvider(
                    &algorithm,
                    BCRYPT_SHA256_ALGORITHM,
                    nullptr,
                    0)))
            {
                return false;
            }

            DWORD object_size = 0;
            DWORD result_size = 0;

            if (!BCRYPT_SUCCESS(
                BCryptGetProperty(
                    algorithm,
                    BCRYPT_OBJECT_LENGTH,
                    reinterpret_cast<PUCHAR>(&object_size),
                    sizeof(object_size),
                    &result_size,
                    0)))
            {
                BCryptCloseAlgorithmProvider(
                    algorithm,
                    0);

                return false;
            }

            std::vector<unsigned char> hash_object(
                object_size);

            if (!BCRYPT_SUCCESS(
                BCryptCreateHash(
                    algorithm,
                    &hash,
                    hash_object.data(),
                    static_cast<ULONG>(
                        hash_object.size()),
                    nullptr,
                    0,
                    0)))
            {
                wipe(
                    hash_object.data(),
                    hash_object.size());

                BCryptCloseAlgorithmProvider(
                    algorithm,
                    0);

                return false;
            }

            NTSTATUS status = BCryptHashData(
                hash,
                reinterpret_cast<PUCHAR>(
                    const_cast<void*>(data)),
                static_cast<ULONG>(size),
                0);

            if (BCRYPT_SUCCESS(status))
            {
                status = BCryptFinishHash(
                    hash,
                    output.data(),
                    static_cast<ULONG>(
                        output.size()),
                    0);
            }

            BCryptDestroyHash(hash);

            BCryptCloseAlgorithmProvider(
                algorithm,
                0);

            wipe(
                hash_object.data(),
                hash_object.size());

            return BCRYPT_SUCCESS(status);
        }

        std::string hex_lower(
            const unsigned char* data,
            size_t size)
        {
            const char* hex =
                ("0123456789abcdef");

            std::string output;
            output.resize(size * 2);

            for (size_t i = 0; i < size; ++i)
            {
                output[i * 2] =
                    hex[(data[i] >> 4) & 0x0F];

                output[i * 2 + 1] =
                    hex[data[i] & 0x0F];
            }

            return output;
        }

        std::string get_machine_guid()
        {
            HKEY key = nullptr;

            if (RegOpenKeyExW(
                HKEY_LOCAL_MACHINE,
                (L"SOFTWARE\\Microsoft\\Cryptography"),
                0,
                KEY_QUERY_VALUE | KEY_WOW64_64KEY,
                &key) != ERROR_SUCCESS)
            {
                return {};
            }

            wchar_t buffer[256]{};

            DWORD type = 0;
            DWORD bytes = sizeof(buffer);

            const LONG status =
                RegQueryValueExW(
                    key,
                    (L"MachineGuid"),
                    nullptr,
                    &type,
                    reinterpret_cast<LPBYTE>(
                        buffer),
                    &bytes);

            RegCloseKey(key);

            if (status != ERROR_SUCCESS ||
                type != REG_SZ ||
                buffer[0] == L'\0')
            {
                return {};
            }

            return wide_to_utf8(buffer);
        }

        std::string get_hwid_hash()
        {
            std::string guid =
                get_machine_guid();

            if (guid.empty())
                return {};

            const std::string material =
                ("ByteInternal.HWID.v1|") + guid;

            std::array<unsigned char, 32> digest{};

            if (!sha256(
                material.data(),
                material.size(),
                digest))
            {
                wipe(guid);
                return {};
            }

            std::string output =
                hex_lower(
                    digest.data(),
                    digest.size());

            wipe(
                digest.data(),
                digest.size());

            wipe(guid);

            return output;
        }

        bool derive_storage_key(
            std::array<
            unsigned char,
            kAesKeySize>& key)
        {
            std::string guid =
                get_machine_guid();

            if (guid.empty())
                return false;

            const std::string part1 =
                ("ByteInternal");

            const std::string part2 =
                (".LocalAuth");

            const std::string part3 =
                (".Storage.v2");

            const std::string material =
                part1 +
                part2 +
                part3 +
                ("|") +
                guid;

            const bool ok =
                sha256(
                    material.data(),
                    material.size(),
                    key);

            wipe(guid);

            return ok;
        }

        std::filesystem::path auth_file_path()
        {
            wchar_t local_app_data[32768]{};

            const DWORD length =
                GetEnvironmentVariableW(
                    (L"LOCALAPPDATA"),
                    local_app_data,
                    static_cast<DWORD>(
                        std::size(local_app_data)));

            if (!length ||
                length >=
                std::size(local_app_data))
            {
                return {};
            }

            return std::filesystem::path(
                local_app_data)
                / (L"ByteInternal")
                / (L"auth.txt");
        }

        std::string base64_encode(
            const unsigned char* data,
            DWORD size)
        {
            DWORD required = 0;

            if (!CryptBinaryToStringA(
                data,
                size,
                CRYPT_STRING_BASE64 |
                CRYPT_STRING_NOCRLF,
                nullptr,
                &required))
            {
                return {};
            }

            std::string output(
                required,
                '\0');

            if (!CryptBinaryToStringA(
                data,
                size,
                CRYPT_STRING_BASE64 |
                CRYPT_STRING_NOCRLF,
                output.data(),
                &required))
            {
                return {};
            }

            if (!output.empty() &&
                output.back() == '\0')
            {
                output.pop_back();
            }

            return output;
        }

        bool base64_decode(
            const std::string& input,
            std::vector<unsigned char>& output)
        {
            DWORD required = 0;

            if (!CryptStringToBinaryA(
                input.data(),
                static_cast<DWORD>(
                    input.size()),
                CRYPT_STRING_BASE64,
                nullptr,
                &required,
                nullptr,
                nullptr))
            {
                return false;
            }

            output.resize(required);

            if (!CryptStringToBinaryA(
                input.data(),
                static_cast<DWORD>(
                    input.size()),
                CRYPT_STRING_BASE64,
                output.data(),
                &required,
                nullptr,
                nullptr))
            {
                output.clear();
                return false;
            }

            output.resize(required);

            return true;
        }

        bool aes_gcm_encrypt(
            const std::string& plaintext,
            const std::array<
            unsigned char,
            kAesKeySize>& key,
            std::array<
            unsigned char,
            kNonceSize>& nonce,
            std::array<
            unsigned char,
            kTagSize>& tag,
            std::vector<unsigned char>& ciphertext)
        {
            if (!BCRYPT_SUCCESS(
                BCryptGenRandom(
                    nullptr,
                    nonce.data(),
                    static_cast<ULONG>(
                        nonce.size()),
                    BCRYPT_USE_SYSTEM_PREFERRED_RNG)))
            {
                return false;
            }

            BCRYPT_ALG_HANDLE algorithm = nullptr;
            BCRYPT_KEY_HANDLE key_handle = nullptr;

            if (!BCRYPT_SUCCESS(
                BCryptOpenAlgorithmProvider(
                    &algorithm,
                    BCRYPT_AES_ALGORITHM,
                    nullptr,
                    0)))
            {
                return false;
            }

            if (!BCRYPT_SUCCESS(
                BCryptSetProperty(
                    algorithm,
                    BCRYPT_CHAINING_MODE,
                    reinterpret_cast<PUCHAR>(
                        const_cast<wchar_t*>(
                            BCRYPT_CHAIN_MODE_GCM)),
                    static_cast<ULONG>(
                        sizeof(
                            BCRYPT_CHAIN_MODE_GCM)),
                    0)))
            {
                BCryptCloseAlgorithmProvider(
                    algorithm,
                    0);

                return false;
            }

            DWORD key_object_size = 0;
            DWORD result_size = 0;

            if (!BCRYPT_SUCCESS(
                BCryptGetProperty(
                    algorithm,
                    BCRYPT_OBJECT_LENGTH,
                    reinterpret_cast<PUCHAR>(
                        &key_object_size),
                    sizeof(key_object_size),
                    &result_size,
                    0)))
            {
                BCryptCloseAlgorithmProvider(
                    algorithm,
                    0);

                return false;
            }

            std::vector<unsigned char> key_object(
                key_object_size);

            if (!BCRYPT_SUCCESS(
                BCryptGenerateSymmetricKey(
                    algorithm,
                    &key_handle,
                    key_object.data(),
                    static_cast<ULONG>(
                        key_object.size()),
                    const_cast<PUCHAR>(
                        key.data()),
                    static_cast<ULONG>(
                        key.size()),
                    0)))
            {
                wipe(
                    key_object.data(),
                    key_object.size());

                BCryptCloseAlgorithmProvider(
                    algorithm,
                    0);

                return false;
            }

            BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO info;
            BCRYPT_INIT_AUTH_MODE_INFO(info);

            info.pbNonce =
                nonce.data();

            info.cbNonce =
                static_cast<ULONG>(
                    nonce.size());

            info.pbTag =
                tag.data();

            info.cbTag =
                static_cast<ULONG>(
                    tag.size());

            ciphertext.resize(
                plaintext.size());

            ULONG written = 0;

            const NTSTATUS status =
                BCryptEncrypt(
                    key_handle,
                    reinterpret_cast<PUCHAR>(
                        const_cast<char*>(
                            plaintext.data())),
                    static_cast<ULONG>(
                        plaintext.size()),
                    &info,
                    nullptr,
                    0,
                    ciphertext.data(),
                    static_cast<ULONG>(
                        ciphertext.size()),
                    &written,
                    0);

            if (BCRYPT_SUCCESS(status))
            {
                ciphertext.resize(written);
            }
            else
            {
                ciphertext.clear();
            }

            BCryptDestroyKey(key_handle);

            BCryptCloseAlgorithmProvider(
                algorithm,
                0);

            wipe(
                key_object.data(),
                key_object.size());

            return BCRYPT_SUCCESS(status);
        }

        bool aes_gcm_decrypt(
            const std::vector<unsigned char>& ciphertext,
            const std::array<
            unsigned char,
            kAesKeySize>& key,
            const std::array<
            unsigned char,
            kNonceSize>& nonce,
            const std::array<
            unsigned char,
            kTagSize>& tag,
            std::string& plaintext)
        {
            BCRYPT_ALG_HANDLE algorithm = nullptr;
            BCRYPT_KEY_HANDLE key_handle = nullptr;

            if (!BCRYPT_SUCCESS(
                BCryptOpenAlgorithmProvider(
                    &algorithm,
                    BCRYPT_AES_ALGORITHM,
                    nullptr,
                    0)))
            {
                return false;
            }

            if (!BCRYPT_SUCCESS(
                BCryptSetProperty(
                    algorithm,
                    BCRYPT_CHAINING_MODE,
                    reinterpret_cast<PUCHAR>(
                        const_cast<wchar_t*>(
                            BCRYPT_CHAIN_MODE_GCM)),
                    static_cast<ULONG>(
                        sizeof(
                            BCRYPT_CHAIN_MODE_GCM)),
                    0)))
            {
                BCryptCloseAlgorithmProvider(
                    algorithm,
                    0);

                return false;
            }

            DWORD key_object_size = 0;
            DWORD result_size = 0;

            if (!BCRYPT_SUCCESS(
                BCryptGetProperty(
                    algorithm,
                    BCRYPT_OBJECT_LENGTH,
                    reinterpret_cast<PUCHAR>(
                        &key_object_size),
                    sizeof(key_object_size),
                    &result_size,
                    0)))
            {
                BCryptCloseAlgorithmProvider(
                    algorithm,
                    0);

                return false;
            }

            std::vector<unsigned char> key_object(
                key_object_size);

            if (!BCRYPT_SUCCESS(
                BCryptGenerateSymmetricKey(
                    algorithm,
                    &key_handle,
                    key_object.data(),
                    static_cast<ULONG>(
                        key_object.size()),
                    const_cast<PUCHAR>(
                        key.data()),
                    static_cast<ULONG>(
                        key.size()),
                    0)))
            {
                wipe(
                    key_object.data(),
                    key_object.size());

                BCryptCloseAlgorithmProvider(
                    algorithm,
                    0);

                return false;
            }

            std::array<
                unsigned char,
                kNonceSize> nonce_copy = nonce;

            std::array<
                unsigned char,
                kTagSize> tag_copy = tag;

            BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO info;
            BCRYPT_INIT_AUTH_MODE_INFO(info);

            info.pbNonce =
                nonce_copy.data();

            info.cbNonce =
                static_cast<ULONG>(
                    nonce_copy.size());

            info.pbTag =
                tag_copy.data();

            info.cbTag =
                static_cast<ULONG>(
                    tag_copy.size());

            plaintext.assign(
                ciphertext.size(),
                '\0');

            ULONG written = 0;

            const NTSTATUS status =
                BCryptDecrypt(
                    key_handle,
                    const_cast<PUCHAR>(
                        ciphertext.data()),
                    static_cast<ULONG>(
                        ciphertext.size()),
                    &info,
                    nullptr,
                    0,
                    reinterpret_cast<PUCHAR>(
                        plaintext.data()),
                    static_cast<ULONG>(
                        plaintext.size()),
                    &written,
                    0);

            if (BCRYPT_SUCCESS(status))
            {
                plaintext.resize(written);
            }
            else
            {
                wipe(plaintext);
            }

            wipe(
                nonce_copy.data(),
                nonce_copy.size());

            wipe(
                tag_copy.data(),
                tag_copy.size());

            BCryptDestroyKey(key_handle);

            BCryptCloseAlgorithmProvider(
                algorithm,
                0);

            wipe(
                key_object.data(),
                key_object.size());

            return BCRYPT_SUCCESS(status);
        }

        bool dpapi_protect(
            const std::vector<unsigned char>& input,
            std::vector<unsigned char>& output)
        {
            if (input.empty())
                return false;

            static unsigned char entropy[] = {
                0x52, 0x65, 0x73, 0x6F,
                0x6C, 0x75, 0x74, 0x69,
                0x6F, 0x6E, 0x2E, 0x44,
                0x50, 0x41, 0x50, 0x49,
                0x2E, 0x76, 0x32
            };

            DATA_BLOB input_blob{};
            input_blob.pbData =
                const_cast<BYTE*>(
                    input.data());

            input_blob.cbData =
                static_cast<DWORD>(
                    input.size());

            DATA_BLOB entropy_blob{};
            entropy_blob.pbData =
                entropy;

            entropy_blob.cbData =
                sizeof(entropy);

            DATA_BLOB output_blob{};

            if (!CryptProtectData(
                &input_blob,
                (L"ByteInternal Auth"),
                &entropy_blob,
                nullptr,
                nullptr,
                CRYPTPROTECT_UI_FORBIDDEN,
                &output_blob))
            {
                return false;
            }

            output.assign(
                output_blob.pbData,
                output_blob.pbData +
                output_blob.cbData);

            LocalFree(
                output_blob.pbData);

            return true;
        }

        bool dpapi_unprotect(
            const std::vector<unsigned char>& input,
            std::vector<unsigned char>& output)
        {
            if (input.empty())
                return false;

            static unsigned char entropy[] = {
                0x52, 0x65, 0x73, 0x6F,
                0x6C, 0x75, 0x74, 0x69,
                0x6F, 0x6E, 0x2E, 0x44,
                0x50, 0x41, 0x50, 0x49,
                0x2E, 0x76, 0x32
            };

            DATA_BLOB input_blob{};
            input_blob.pbData =
                const_cast<BYTE*>(
                    input.data());

            input_blob.cbData =
                static_cast<DWORD>(
                    input.size());

            DATA_BLOB entropy_blob{};
            entropy_blob.pbData =
                entropy;

            entropy_blob.cbData =
                sizeof(entropy);

            DATA_BLOB output_blob{};

            if (!CryptUnprotectData(
                &input_blob,
                nullptr,
                &entropy_blob,
                nullptr,
                nullptr,
                CRYPTPROTECT_UI_FORBIDDEN,
                &output_blob))
            {
                return false;
            }

            output.assign(
                output_blob.pbData,
                output_blob.pbData +
                output_blob.cbData);

            LocalFree(
                output_blob.pbData);

            return true;
        }

        template <typename T>
        void append_bytes(
            std::vector<unsigned char>& output,
            const T& value)
        {
            const auto* begin =
                reinterpret_cast<
                const unsigned char*>(
                    &value);

            output.insert(
                output.end(),
                begin,
                begin + sizeof(T));
        }

        bool encrypt_auth_file(
            const std::string& license,
            std::string& encoded)
        {
            std::array<
                unsigned char,
                kAesKeySize> aes_key{};

            if (!derive_storage_key(aes_key))
                return false;

            std::array<
                unsigned char,
                kNonceSize> nonce{};

            std::array<
                unsigned char,
                kTagSize> tag{};

            std::vector<unsigned char> ciphertext;

            if (!aes_gcm_encrypt(
                license,
                aes_key,
                nonce,
                tag,
                ciphertext))
            {
                wipe(
                    aes_key.data(),
                    aes_key.size());

                return false;
            }

            std::vector<unsigned char> package;

            package.reserve(
                kFileMagic.size() +
                1 +
                nonce.size() +
                tag.size() +
                sizeof(std::uint32_t) +
                ciphertext.size());

            package.insert(
                package.end(),
                kFileMagic.begin(),
                kFileMagic.end());

            package.push_back(
                kFileVersion);

            package.insert(
                package.end(),
                nonce.begin(),
                nonce.end());

            package.insert(
                package.end(),
                tag.begin(),
                tag.end());

            const std::uint32_t cipher_size =
                static_cast<std::uint32_t>(
                    ciphertext.size());

            append_bytes(
                package,
                cipher_size);

            package.insert(
                package.end(),
                ciphertext.begin(),
                ciphertext.end());

            std::vector<unsigned char> protected_blob;

            const bool ok =
                dpapi_protect(
                    package,
                    protected_blob);

            if (ok)
            {
                encoded =
                    base64_encode(
                        protected_blob.data(),
                        static_cast<DWORD>(
                            protected_blob.size()));
            }

            wipe(
                aes_key.data(),
                aes_key.size());

            wipe(
                nonce.data(),
                nonce.size());

            wipe(
                tag.data(),
                tag.size());

            wipe(
                ciphertext.data(),
                ciphertext.size());

            wipe(
                package.data(),
                package.size());

            wipe(
                protected_blob.data(),
                protected_blob.size());

            return ok && !encoded.empty();
        }

        bool decrypt_auth_file(
            const std::string& encoded,
            std::string& license)
        {
            std::vector<unsigned char> protected_blob;

            if (!base64_decode(
                encoded,
                protected_blob))
            {
                return false;
            }

            std::vector<unsigned char> package;

            if (!dpapi_unprotect(
                protected_blob,
                package))
            {
                wipe(
                    protected_blob.data(),
                    protected_blob.size());

                return false;
            }

            constexpr size_t header_size =
                4 +
                1 +
                kNonceSize +
                kTagSize +
                sizeof(std::uint32_t);

            if (package.size() <
                header_size)
            {
                wipe(
                    protected_blob.data(),
                    protected_blob.size());

                wipe(
                    package.data(),
                    package.size());

                return false;
            }

            size_t offset = 0;

            for (size_t i = 0;
                i < kFileMagic.size();
                ++i)
            {
                if (package[offset + i] !=
                    kFileMagic[i])
                {
                    wipe(
                        protected_blob.data(),
                        protected_blob.size());

                    wipe(
                        package.data(),
                        package.size());

                    return false;
                }
            }

            offset +=
                kFileMagic.size();

            if (package[offset++] !=
                kFileVersion)
            {
                wipe(
                    protected_blob.data(),
                    protected_blob.size());

                wipe(
                    package.data(),
                    package.size());

                return false;
            }

            std::array<
                unsigned char,
                kNonceSize> nonce{};

            std::copy_n(
                package.begin() +
                static_cast<std::ptrdiff_t>(
                    offset),
                nonce.size(),
                nonce.begin());

            offset += nonce.size();

            std::array<
                unsigned char,
                kTagSize> tag{};

            std::copy_n(
                package.begin() +
                static_cast<std::ptrdiff_t>(
                    offset),
                tag.size(),
                tag.begin());

            offset += tag.size();

            std::uint32_t cipher_size = 0;

            std::memcpy(
                &cipher_size,
                package.data() + offset,
                sizeof(cipher_size));

            offset +=
                sizeof(cipher_size);

            if (!cipher_size ||
                offset + cipher_size !=
                package.size())
            {
                wipe(
                    protected_blob.data(),
                    protected_blob.size());

                wipe(
                    package.data(),
                    package.size());

                wipe(
                    nonce.data(),
                    nonce.size());

                wipe(
                    tag.data(),
                    tag.size());

                return false;
            }

            std::vector<unsigned char> ciphertext(
                package.begin() +
                static_cast<std::ptrdiff_t>(
                    offset),
                package.end());

            std::array<
                unsigned char,
                kAesKeySize> aes_key{};

            if (!derive_storage_key(aes_key))
            {
                wipe(
                    protected_blob.data(),
                    protected_blob.size());

                wipe(
                    package.data(),
                    package.size());

                wipe(
                    nonce.data(),
                    nonce.size());

                wipe(
                    tag.data(),
                    tag.size());

                wipe(
                    ciphertext.data(),
                    ciphertext.size());

                return false;
            }

            const bool ok =
                aes_gcm_decrypt(
                    ciphertext,
                    aes_key,
                    nonce,
                    tag,
                    license);

            wipe(
                aes_key.data(),
                aes_key.size());

            wipe(
                protected_blob.data(),
                protected_blob.size());

            wipe(
                package.data(),
                package.size());

            wipe(
                nonce.data(),
                nonce.size());

            wipe(
                tag.data(),
                tag.size());

            wipe(
                ciphertext.data(),
                ciphertext.size());

            return ok &&
                !license.empty();
        }

        bool read_saved_key(
            std::string& license)
        {
            const auto path =
                auth_file_path();

            if (path.empty())
                return false;

            std::ifstream file(
                path,
                std::ios::binary);

            if (!file)
                return false;

            std::string encoded(
                (std::istreambuf_iterator<char>(
                    file)),
                std::istreambuf_iterator<char>());

            if (encoded.empty())
                return false;

            const bool ok =
                decrypt_auth_file(
                    encoded,
                    license);

            wipe(encoded);

            return ok;
        }

        bool save_key(
            const std::string& license)
        {
            const auto path =
                auth_file_path();

            if (path.empty())
                return false;

            std::error_code error;

            std::filesystem::create_directories(
                path.parent_path(),
                error);

            if (error)
                return false;

            std::string encoded;

            if (!encrypt_auth_file(
                license,
                encoded))
            {
                return false;
            }

            std::ofstream file(
                path,
                std::ios::binary |
                std::ios::trunc);

            if (!file)
            {
                wipe(encoded);
                return false;
            }

            file.write(
                encoded.data(),
                static_cast<std::streamsize>(
                    encoded.size()));

            file.flush();

            const bool ok =
                file.good();

            wipe(encoded);

            return ok;
        }

        std::string json_escape(
            const std::string& value)
        {
            std::string output;
            output.reserve(
                value.size() + 8);

            for (unsigned char c : value)
            {
                switch (c)
                {
                case '\\':
                    output += ("\\\\");
                    break;

                case '"':
                    output += ("\\\"");
                    break;

                case '\b':
                    output += ("\\b");
                    break;

                case '\f':
                    output += ("\\f");
                    break;

                case '\n':
                    output += ("\\n");
                    break;

                case '\r':
                    output += ("\\r");
                    break;

                case '\t':
                    output += ("\\t");
                    break;

                default:
                    if (c >= 0x20)
                    {
                        output.push_back(
                            static_cast<char>(c));
                    }

                    break;
                }
            }

            return output;
        }

        std::string json_string(
            const std::string& json,
            const std::string& field)
        {
            const std::string name =
                std::string(("\"")) + field + ("\"");

            size_t position =
                json.find(name);

            if (position ==
                std::string::npos)
            {
                return {};
            }

            position =
                json.find(
                    ':',
                    position +
                    name.size());

            if (position ==
                std::string::npos)
            {
                return {};
            }

            position =
                json.find(
                    '"',
                    position + 1);

            if (position ==
                std::string::npos)
            {
                return {};
            }

            ++position;

            std::string output;
            bool escaped = false;

            for (;
                position < json.size();
                ++position)
            {
                const char c =
                    json[position];

                if (escaped)
                {
                    switch (c)
                    {
                    case '"':
                        output.push_back('"');
                        break;

                    case '\\':
                        output.push_back('\\');
                        break;

                    case '/':
                        output.push_back('/');
                        break;

                    case 'b':
                        output.push_back('\b');
                        break;

                    case 'f':
                        output.push_back('\f');
                        break;

                    case 'n':
                        output.push_back('\n');
                        break;

                    case 'r':
                        output.push_back('\r');
                        break;

                    case 't':
                        output.push_back('\t');
                        break;

                    default:
                        output.push_back(c);
                        break;
                    }

                    escaped = false;
                    continue;
                }

                if (c == '\\')
                {
                    escaped = true;
                    continue;
                }

                if (c == '"')
                    break;

                output.push_back(c);
            }

            return output;
        }

        bool configured()
        {

            const std::wstring host = kLicenseHost;

            return
                !host.empty() &&
                host != L"REPLACE_WITH_YOUR_HOST" &&
                host.find(L'.') != std::wstring::npos;
        }

        bool post_rpc(
            const std::wstring& path,
            const std::string& body,
            DWORD& http_status,
            std::string& response)
        {
            const std::wstring host = kLicenseHost;

            scoped_internet session(
                WinHttpOpen(
                    (L"ByteInternal/2.0"),
                    WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                    WINHTTP_NO_PROXY_NAME,
                    WINHTTP_NO_PROXY_BYPASS,
                    0));

            if (!session.handle)
                return false;

            WinHttpSetTimeouts(
                session,
                5000,
                5000,
                5000,
                8000);

            scoped_internet connection(
                WinHttpConnect(
                    session,
                    host.c_str(),
                    license_port(),
                    0));

            if (!connection.handle)
                return false;

            scoped_internet request(
                WinHttpOpenRequest(
                    connection,
                    (L"POST"),
                    path.c_str(),
                    nullptr,
                    WINHTTP_NO_REFERER,
                    WINHTTP_DEFAULT_ACCEPT_TYPES,
                    kRequestFlags));

            if (!request.handle)
                return false;

            std::wstring headers =
                (L"Content-Type: application/json\r\nAccept: application/json\r\n");

            const BOOL sent =
                WinHttpSendRequest(
                    request,
                    headers.c_str(),
                    static_cast<DWORD>(-1L),
                    const_cast<char*>(body.data()),
                    static_cast<DWORD>(body.size()),
                    static_cast<DWORD>(body.size()),
                    0);

            if (!sent)
                return false;

            if (!WinHttpReceiveResponse(request, nullptr))
                return false;

            DWORD status_size =
                sizeof(http_status);

            if (!WinHttpQueryHeaders(
                request,
                WINHTTP_QUERY_STATUS_CODE |
                WINHTTP_QUERY_FLAG_NUMBER,
                WINHTTP_HEADER_NAME_BY_INDEX,
                &http_status,
                &status_size,
                WINHTTP_NO_HEADER_INDEX))
            {
                return false;
            }

            response.clear();

            for (;;)
            {
                DWORD available = 0;

                if (!WinHttpQueryDataAvailable(
                    request,
                    &available))
                {
                    return false;
                }

                if (!available)
                    break;

                std::string chunk(
                    available,
                    '\0');

                DWORD read = 0;

                if (!WinHttpReadData(
                    request,
                    chunk.data(),
                    available,
                    &read))
                {
                    wipe(chunk);
                    return false;
                }

                chunk.resize(read);
                response += chunk;
                wipe(chunk);
            }

            return true;
        }

        result map_status(const std::string& status)
        {
            if (status == ("ok"))
                return result::ok;

            if (status == ("invalid_key"))
                return result::invalid_key;

            if (status == ("wrong_hwid"))
                return result::wrong_hwid;

            if (status == ("disabled"))
                return result::disabled;

            if (status == ("expired"))
                return result::expired;

            return result::server_error;
        }

        result create_session(
            const std::string& license,
            const std::string& hwid_hash,
            std::string& session_token)
        {
            std::string body =
                std::string(("{\"p_key\":\"")) +
                json_escape(license) +
                ("\",\"p_hwid_hash\":\"") +
                json_escape(hwid_hash) +
                ("\"}");

            DWORD http_status = 0;
            std::string response;

            const bool request_ok =
                post_rpc(
                    std::wstring((L"/v1/start_session")),
                    body,
                    http_status,
                    response);

            wipe(body);

            if (!request_ok)
                return result::network_error;

            if (http_status == 401 ||
                http_status == 403)
            {
                wipe(response);
                return result::configuration_error;
            }

            if (http_status < 200 ||
                http_status >= 300)
            {
                wipe(response);
                return result::server_error;
            }

            const std::string status =
                json_string(
                    response,
                    ("status"));

            if (status == ("ok"))
            {
                session_token =
                    json_string(
                        response,
                        ("session_token"));

                wipe(response);

                if (session_token.size() != 64)
                {
                    wipe(session_token);
                    return result::session_error;
                }

                return result::ok;
            }

            wipe(response);
            return map_status(status);
        }

        void refresh_guard_cookie(
            const std::string& session_token)
        {
            std::array<unsigned char, 32> digest{};

            std::uint64_t value =
                GetTickCount64() ^
                0xA3B195354A39B70Dull;

            if (sha256(
                session_token.data(),
                session_token.size(),
                digest))
            {
                std::memcpy(
                    &value,
                    digest.data(),
                    sizeof(value));

                value ^=
                    GetTickCount64();
            }

            if (!value)
                value = 0x713F5A9C2D8E4B61ull;

            detail::guard_a.store(
                value,
                std::memory_order_release);

            detail::guard_b.store(
                value ^ detail::guard_relation,
                std::memory_order_release);

            wipe(
                digest.data(),
                digest.size());
        }

        enum class heartbeat_result
        {
            ok,
            transient_failure,
            // The server no longer knows this token (invalid_session, or the
            // session row lapsed). Happens when a heartbeat response is lost
            // after the server rotated the token, or after sleep/resume.
            // Recoverable by opening a fresh session with the saved key.
            session_lost,
            rejected
        };

        bool license_rejected(const std::string& status)
        {
            return status == ("revoked") ||
                status == ("disabled") ||
                status == ("wrong_hwid");
        }

        heartbeat_result heartbeat_once()
        {
            std::string token;

            {
                std::lock_guard<std::mutex> lock(
                    g_session_mutex);

                token = g_session_token;
            }

            if (token.size() != 64)
            {
                wipe(token);
                return heartbeat_result::rejected;
            }

            const std::string hwid_hash =
                get_hwid_hash();

            if (hwid_hash.empty())
            {
                wipe(token);
                return heartbeat_result::rejected;
            }

            std::string body =
                std::string(("{\"p_session_token\":\"")) +
                json_escape(token) +
                ("\",\"p_hwid_hash\":\"") +
                json_escape(hwid_hash) +
                ("\"}");

            wipe(token);

            DWORD http_status = 0;
            std::string response;

            const bool request_ok =
                post_rpc(
                    std::wstring((L"/v1/heartbeat")),
                    body,
                    http_status,
                    response);

            wipe(body);

            if (!request_ok)
                return heartbeat_result::transient_failure;

            if (http_status < 200 ||
                http_status >= 300)
            {
                wipe(response);

                if (http_status == 401 ||
                    http_status == 403)
                {
                    return heartbeat_result::rejected;
                }

                return heartbeat_result::transient_failure;
            }

            const std::string status =
                json_string(
                    response,
                    ("status"));

            if (status != ("ok"))
            {
                wipe(response);

                // "expired" covers both a lapsed session and an expired
                // license. Re-auth tells them apart: start_session answers
                // "expired" again only for the license.
                return license_rejected(status)
                    ? heartbeat_result::rejected
                    : heartbeat_result::session_lost;
            }

            std::string new_token =
                json_string(
                    response,
                    ("session_token"));

            wipe(response);

            if (new_token.size() == 64)
            {
                std::lock_guard<std::mutex> lock(
                    g_session_mutex);

                wipe(g_session_token);
                g_session_token = std::move(new_token);

                refresh_guard_cookie(
                    g_session_token);
            }
            else
            {
                wipe(new_token);
                std::lock_guard<std::mutex> lock(
                    g_session_mutex);
                refresh_guard_cookie(
                    g_session_token);
            }

            detail::last_success.store(
                GetTickCount64(),
                std::memory_order_release);

            detail::live.store(
                true,
                std::memory_order_release);

            return heartbeat_result::ok;
        }

        heartbeat_result reopen_session()
        {
            std::string license;

            if (!read_saved_key(license))
                return heartbeat_result::rejected;

            const std::string hwid_hash =
                get_hwid_hash();

            if (hwid_hash.empty())
            {
                wipe(license);
                return heartbeat_result::rejected;
            }

            std::string session_token;

            const result status =
                create_session(
                    license,
                    hwid_hash,
                    session_token);

            wipe(license);

            if (status == result::network_error ||
                status == result::server_error)
            {
                wipe(session_token);
                return heartbeat_result::transient_failure;
            }

            if (status != result::ok)
            {
                wipe(session_token);
                return heartbeat_result::rejected;
            }

            {
                std::lock_guard<std::mutex> lock(
                    g_session_mutex);

                wipe(g_session_token);
                g_session_token =
                    std::move(session_token);

                refresh_guard_cookie(
                    g_session_token);
            }

            detail::last_success.store(
                GetTickCount64(),
                std::memory_order_release);

            detail::live.store(
                true,
                std::memory_order_release);

            return heartbeat_result::ok;
        }

        [[noreturn]] void fail_closed()
        {
            detail::live.store(
                false,
                std::memory_order_release);

            detail::guard_a.store(
                0,
                std::memory_order_release);

            detail::guard_b.store(
                0,
                std::memory_order_release);

            g_stop.store(
                true,
                std::memory_order_release);

            {
                std::lock_guard<std::mutex> lock(
                    g_session_mutex);

                wipe(g_session_token);
            }

#ifdef BYTE_AUTH_TEST
            std::fputs("fail_closed\n", stdout);
            std::fflush(stdout);
#else
            MessageBoxA(
                nullptr,
                ("Failed to authenticate"),
                ("ByteInternal"),
                MB_OK | MB_ICONERROR);
#endif

            ExitProcess(2);
        }

        void start_watchdog()
        {
            bool expected = false;

            if (!detail::watchdog_started.compare_exchange_strong(
                expected,
                true,
                std::memory_order_acq_rel))
            {
                return;
            }

            g_stop.store(
                false,
                std::memory_order_release);

            std::thread([]
                {
                    while (!g_stop.load(
                        std::memory_order_acquire))
                    {
                        Sleep(kHeartbeatIntervalMs);

                        if (g_stop.load(
                            std::memory_order_acquire))
                        {
                            break;
                        }

                        heartbeat_result status =
                            heartbeat_once();

                        if (status == heartbeat_result::session_lost)
                            status = reopen_session();

                        if (status == heartbeat_result::ok)
                            continue;

                        if (status == heartbeat_result::rejected)
                            fail_closed();

                        const unsigned long long last =
                            detail::last_success.load(
                                std::memory_order_acquire);

                        const unsigned long long now =
                            GetTickCount64();

                        if (!last ||
                            now - last >= kSessionLifetimeMs)
                        {
                            fail_closed();
                        }
                    }

                    detail::watchdog_started.store(
                        false,
                        std::memory_order_release);
                }).detach();
        }
    }

    bool has_saved_auth()
    {
        const auto path =
            auth_file_path();

        if (path.empty())
            return false;

        std::error_code error;

        const bool exists =
            std::filesystem::exists(
                path,
                error);

        return !error && exists;
    }

    bool is_live()
    {
        if (!detail::live.load(
            std::memory_order_acquire))
        {
            return false;
        }

        if (!detail::watchdog_started.load(
            std::memory_order_acquire))
        {
            return false;
        }

        const unsigned long long last =
            detail::last_success.load(
                std::memory_order_acquire);

        if (!last ||
            GetTickCount64() - last >=
            kSessionLifetimeMs)
        {
            return false;
        }

        std::lock_guard<std::mutex> lock(
            g_session_mutex);

        return g_session_token.size() == 64;
    }

    void require_live()
    {
        if (!is_live())
            fail_closed();
    }

    void stop_watchdog()
    {
        g_stop.store(
            true,
            std::memory_order_release);

        detail::live.store(
            false,
            std::memory_order_release);

        detail::guard_a.store(
            0,
            std::memory_order_release);

        detail::guard_b.store(
            0,
            std::memory_order_release);

        {
            std::lock_guard<std::mutex> lock(
                g_session_mutex);

            wipe(g_session_token);
        }
    }

    result init(
        const std::string& first_run_key)
    {
        if (is_live())
            return result::ok;

        if (!configured())
            return result::configuration_error;

        std::string supplied_key;

        if (!first_run_key.empty())
        {
            supplied_key =
                trim_upper(
                    first_run_key);
        }
        else
        {

            const auto launcher_path =
                auth_file_path().parent_path() / L"launcher-key.txt";
            std::error_code lec;
            if (std::filesystem::exists(launcher_path, lec))
            {
                std::ifstream lf(launcher_path, std::ios::binary);
                std::string content(
                    (std::istreambuf_iterator<char>(lf)),
                    std::istreambuf_iterator<char>());

                const auto nl = content.find('\n');
                if (nl != std::string::npos)
                    content.resize(nl);
                while (!content.empty() &&
                    (content.back() == '\r' ||
                     content.back() == ' '  ||
                     content.back() == '\t'))
                    content.pop_back();
                if (!content.empty())
                    supplied_key = trim_upper(content);
            }
        }

        // The launcher's key is the one the user picked most recently, so it
        // goes first; auth.txt is the fallback when launcher-key.txt is gone.
        // launcher-key.txt stays on disk: the launcher reads it on its next
        // start, and deleting it here signed key users out of Byte.exe.
        std::string saved_key;
        const bool saved_ok =
            has_saved_auth() &&
            read_saved_key(saved_key);

        if (supplied_key.empty() && !saved_ok)
        {
            wipe(saved_key);
            return has_saved_auth()
                ? result::storage_error
                : result::missing_key;
        }

        const std::string hwid_hash =
            get_hwid_hash();

        if (hwid_hash.empty())
        {
            wipe(saved_key);
            wipe(supplied_key);
            return result::hwid_error;
        }

        std::string license;
        std::string session_token;
        result session_status = result::missing_key;

        for (std::string* candidate : { &supplied_key, &saved_key })
        {
            if (candidate->empty())
                continue;

            if (candidate == &saved_key && saved_key == supplied_key)
                continue;

            wipe(session_token);

            session_status =
                create_session(
                    *candidate,
                    hwid_hash,
                    session_token);

            if (session_status == result::ok)
            {
                license = *candidate;
                break;
            }

            const bool key_rejected =
                session_status == result::invalid_key ||
                session_status == result::wrong_hwid ||
                session_status == result::disabled ||
                session_status == result::expired;

            // A network or server failure says nothing about the next key.
            if (!key_rejected)
                break;
        }

        const bool already_saved =
            saved_ok && license == saved_key;

        wipe(supplied_key);
        wipe(saved_key);

        if (session_status != result::ok)
        {
            wipe(license);
            wipe(session_token);
            return session_status;
        }

        if (!already_saved &&
            !save_key(license))
        {
            wipe(license);
            wipe(session_token);
            return result::storage_error;
        }

        wipe(license);

        {
            std::lock_guard<std::mutex> lock(
                g_session_mutex);

            wipe(g_session_token);
            g_session_token =
                std::move(session_token);

            refresh_guard_cookie(
                g_session_token);
        }

        detail::last_success.store(
            GetTickCount64(),
            std::memory_order_release);

        detail::live.store(
            true,
            std::memory_order_release);

        start_watchdog();

        return result::ok;
    }

    const char* to_string(
        result value)
    {
        static const std::string s_ok =
            ("ok");

        static const std::string s_missing_key =
            ("missing_key");

        static const std::string s_invalid_key =
            ("invalid_key");

        static const std::string s_wrong_hwid =
            ("wrong_hwid");

        static const std::string s_disabled =
            ("disabled");

        static const std::string s_expired =
            ("expired");

        static const std::string s_network_error =
            ("network_error");

        static const std::string s_storage_error =
            ("storage_error");

        static const std::string s_hwid_error =
            ("hwid_error");

        static const std::string s_configuration_error =
            ("configuration_error");

        static const std::string s_server_error =
            ("server_error");

        static const std::string s_session_error =
            ("session_error");

        static const std::string s_unknown =
            ("unknown");

        switch (value)
        {
        case result::ok:
            return s_ok.c_str();

        case result::missing_key:
            return s_missing_key.c_str();

        case result::invalid_key:
            return s_invalid_key.c_str();

        case result::wrong_hwid:
            return s_wrong_hwid.c_str();

        case result::disabled:
            return s_disabled.c_str();

        case result::expired:
            return s_expired.c_str();

        case result::network_error:
            return s_network_error.c_str();

        case result::storage_error:
            return s_storage_error.c_str();

        case result::hwid_error:
            return s_hwid_error.c_str();

        case result::configuration_error:
            return s_configuration_error.c_str();

        case result::server_error:
            return s_server_error.c_str();

        case result::session_error:
            return s_session_error.c_str();
        }

        return s_unknown.c_str();
    }
}
