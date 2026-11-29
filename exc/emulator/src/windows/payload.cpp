#include "byte_emu/windows.hpp"
#include "byte_emu/profiles/update.hpp"
extern "C" {
#include "7z.h"
#include "7zAlloc.h"
#include "7zCrc.h"
}
#include <algorithm>
#include <cstring>
#include <mutex>

namespace byte_emu::win {
namespace {
struct ArchiveStream {
    ILookInStream api{};
    Bytes bytes;
    std::size_t position{};
    static ArchiveStream& get(ILookInStreamPtr stream) { return *reinterpret_cast<ArchiveStream*>(const_cast<ILookInStream*>(stream)); }
    static SRes look(ILookInStreamPtr api, const void** data, size_t* count) {
        auto& stream = get(api);
        if (stream.position > stream.bytes.size()) return SZ_ERROR_INPUT_EOF;
        *count = std::min(*count,stream.bytes.size()-stream.position);
        *data = stream.bytes.data()+stream.position;
        return SZ_OK;
    }
    static SRes skip(ILookInStreamPtr api, size_t count) {
        auto& stream = get(api);
        if (count > stream.bytes.size()-stream.position) return SZ_ERROR_INPUT_EOF;
        stream.position += count; return SZ_OK;
    }
    static SRes read(ILookInStreamPtr api, void* data, size_t* count) {
        const void* input{};
        const auto status = look(api,&input,count);
        if (status != SZ_OK) return status;
        std::memcpy(data,input,*count);
        return skip(api,*count);
    }
    static SRes seek(ILookInStreamPtr api, Int64* position, ESzSeek origin) {
        auto& stream = get(api);
        const auto base = origin == SZ_SEEK_SET ? 0ULL : origin == SZ_SEEK_CUR ? stream.position : stream.bytes.size();
        if (origin != SZ_SEEK_SET && origin != SZ_SEEK_CUR && origin != SZ_SEEK_END) return SZ_ERROR_PARAM;
        std::uint64_t target{};
        if (*position < 0) {
            const auto distance = static_cast<std::uint64_t>(-(*position+1))+1;
            if (distance > base) return SZ_ERROR_PARAM;
            target = base-distance;
        } else {
            const auto distance = static_cast<std::uint64_t>(*position);
            if (base > stream.bytes.size() || distance > stream.bytes.size()-base) return SZ_ERROR_PARAM;
            target = base+distance;
        }
        if (target > stream.bytes.size()) return SZ_ERROR_PARAM;
        stream.position = static_cast<std::size_t>(target); *position = static_cast<Int64>(target); return SZ_OK;
    }
    explicit ArchiveStream(Bytes input) : bytes(input) { api = {look,skip,read,seek}; }
};
static_assert(offsetof(ArchiveStream,api)==0);
struct Archive {
    CSzArEx db{};
    Byte* unpacked{};
    ISzAlloc allocation{SzAlloc,SzFree}, temporary{SzAllocTemp,SzFreeTemp};
    Archive() { SzArEx_Init(&db); }
    ~Archive() { ISzAlloc_Free(&allocation,unpacked); SzArEx_Free(&db,&allocation); }
};
int hex_digit(char character) { return character >= '0' && character <= '9' ? character-'0' : character-'a'+10; }
}
Result<std::vector<std::byte>> unpack_payload(HMODULE module) {
    const auto resource = FindResourceW(module,MAKEINTRESOURCEW(101),MAKEINTRESOURCEW(10));
    if (!resource) return fail(Errc::payload_invalid,"payload resource",0,GetLastError());
    const auto size = SizeofResource(module,resource);
    const auto loaded = LoadResource(module,resource);
    const auto* raw = static_cast<const std::byte*>(loaded ? LockResource(loaded) : nullptr);
    if (!raw || !size) return fail(Errc::payload_invalid,"payload resource bytes");
    static std::once_flag crc_initialized;
    std::call_once(crc_initialized,[]{CrcGenerateTable();});
    ArchiveStream stream(Bytes{raw,size});
    Archive archive;
    const auto opened = SzArEx_Open(&archive.db,&stream.api,&archive.allocation,&archive.temporary);
    if (opened != SZ_OK) return fail(Errc::payload_invalid,"archive header",0,opened);
    UInt32 selected = UINT32_MAX;
    for (UInt32 index = 0; index < archive.db.NumFiles; ++index) {
        if (SzArEx_IsDir(&archive.db,index)) continue;
        if (selected != UINT32_MAX || SzArEx_GetFileSize(&archive.db,index) != profile::payload_size)
            return fail(Errc::payload_invalid,"archive must contain one exact-sized payload");
        selected = index;
    }
    if (selected == UINT32_MAX) return fail(Errc::payload_invalid,"empty archive");
    UInt32 block = UINT32_MAX;
    size_t allocation_size{}, offset{}, length{};
    const auto extracted = SzArEx_Extract(&archive.db,&stream.api,selected,&block,&archive.unpacked,&allocation_size,
                                          &offset,&length,&archive.allocation,&archive.temporary);
    if (extracted != SZ_OK || length != profile::payload_size || !contains(allocation_size,offset,length))
        return fail(Errc::payload_invalid,"archive extraction",0,extracted);
    const Bytes payload{reinterpret_cast<std::byte*>(archive.unpacked)+offset,length};
    Sha256 sha;
    if (auto opened_sha = sha.open(); !opened_sha) return std::unexpected(opened_sha.error());
    std::array<std::byte,32> digest{};
    if (!sha.digest(payload,digest)) return fail(Errc::crypto_failed,"payload hash");
    for (std::size_t i = 0; i < digest.size(); ++i)
        if (std::to_integer<int>(digest[i]) != (hex_digit(profile::payload_sha256[i*2])*16 + hex_digit(profile::payload_sha256[i*2+1])))
            return fail(Errc::payload_invalid,"payload fingerprint mismatch");
    return std::vector<std::byte>(payload.begin(),payload.end());
}
}
