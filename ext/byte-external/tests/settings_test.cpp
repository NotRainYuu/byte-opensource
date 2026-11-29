// Standalone tests for core/settings.hpp (config.ini persistence).
// Build + run: tests\run_tests.cmd  (needs a VS x64 developer environment)
#include "core/settings.hpp"
#include <cstdio>
#include <cstdlib>
#include <string>

static int g_failed = 0;
static int g_passed = 0;

#define CHECK(cond) do { \
    if (cond) { ++g_passed; } \
    else { ++g_failed; std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } \
} while (0)

static std::string g_root;

static void writeFile(const std::string& p, const char* text) {
    FILE* fp = nullptr;
    if (fopen_s(&fp, p.c_str(), "w") != 0 || !fp) { std::printf("cannot write %s\n", p.c_str()); std::exit(2); }
    std::fputs(text, fp);
    std::fclose(fp);
}

static std::string readFile(const std::string& p) {
    std::string out;
    FILE* fp = nullptr;
    if (fopen_s(&fp, p.c_str(), "r") != 0 || !fp) return out;
    char buf[4096];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof(buf), fp)) > 0) out.append(buf, n);
    std::fclose(fp);
    return out;
}

static bool exists(const std::string& p) {
    return GetFileAttributesA(p.c_str()) != INVALID_FILE_ATTRIBUTES;
}

static void freshRoot(const char* name) {
    g_root = std::string(getenv("TEST_ROOT")) + "\\" + name;
    CreateDirectoryA(g_root.c_str(), nullptr);
    DeleteFileA((g_root + "\\Byte\\config.ini").c_str());
    DeleteFileA((g_root + "\\Excalibur\\config.ini").c_str());
    SetEnvironmentVariableA("APPDATA", g_root.c_str());
    Settings::reset();
}

static void testRoundTrip() {
    freshRoot("roundtrip");
    cfg.aimbot.enabled = true;
    cfg.aimbot.smoothing = 12.345678f;
    cfg.aimbot.method = 0;
    cfg.aimbot.partWeights[7] = 42.f;
    cfg.silentAim.hotkey = 'F';
    cfg.esp.boxColor[0] = 0.123456789f; cfg.esp.boxColor[3] = 0.5f;
    cfg.bindings.fly = VK_F13;
    cfg.bindings.flyMode = 0;
    cfg.menuKey = VK_INSERT;
    cfg.exitKey = VK_DELETE;
    cfg.fpsCap = 144.f;
    Config saved = cfg;

    CHECK(Settings::save());
    CHECK(!exists(Settings::path() + ".tmp"));
    Settings::reset();
    CHECK(Settings::load());

    CHECK(cfg.aimbot.enabled);
    CHECK(cfg.aimbot.smoothing == saved.aimbot.smoothing);   // %.9g is lossless for float
    CHECK(cfg.aimbot.method == 0);
    CHECK(cfg.aimbot.partWeights[7] == 42.f);
    CHECK(cfg.silentAim.hotkey == 'F');
    CHECK(cfg.esp.boxColor[0] == saved.esp.boxColor[0]);
    CHECK(cfg.esp.boxColor[3] == 0.5f);
    CHECK(cfg.bindings.fly == VK_F13);
    CHECK(cfg.bindings.flyMode == 0);
    CHECK(cfg.menuKey == VK_INSERT);
    CHECK(cfg.exitKey == VK_DELETE);
    CHECK(cfg.fpsCap == 144.f);
}

// A loaded value inside the valid range must survive save/load untouched,
// including values the old hardcoded sliders couldn't represent.
static void testInRangeValuesPreserved() {
    freshRoot("preserve");
    writeFile(Settings::path(),
        "aimbot.fov=999.5\n"
        "aimbot.sensitivity=0.1\n"
        "esp.maxDistance=10000\n"
        "rage.verticalBias=-10\n");
    CHECK(Settings::load());
    CHECK(cfg.aimbot.fov == 999.5f);
    CHECK(cfg.aimbot.sensitivity == 0.1f);
    CHECK(cfg.esp.maxDistance == 10000.f);
    CHECK(cfg.rage.verticalBias == -10.f);
}

static void testSanitize() {
    freshRoot("sanitize");
    Settings::path();   // creates the Byte dir
    writeFile(Settings::path(),
        "aimbot.smoothing=99999\n"
        "aimbot.fov=-5\n"
        "aimbot.method=7\n"
        "aimbot.keyMode=3\n"
        "aimbot.hotkey=4096\n"
        "esp.maxDistance=123.7\n"          // integer range: rounded
        "esp.boxColor=2,-1,0.5,nan\n"
        "fpsCap=inf\n"                     // non-finite: rejected, keeps default
        "trigger.fireKey=-1\n"
        "menuKey=1\n"                      // M1 can't be the menu key
        "exitKey=2\n");                    // M2 can't be the exit key
    CHECK(Settings::load());
    const Config def{};
    CHECK(cfg.aimbot.smoothing == Limits::aimSmoothing.max);
    CHECK(cfg.aimbot.fov == Limits::fov.min);
    CHECK(cfg.aimbot.method == def.aimbot.method);
    CHECK(cfg.aimbot.keyMode == def.aimbot.keyMode);
    CHECK(cfg.aimbot.hotkey == def.aimbot.hotkey);
    CHECK(cfg.esp.maxDistance == 124.f);
    CHECK(cfg.esp.boxColor[0] == 1.f);
    CHECK(cfg.esp.boxColor[1] == 0.f);
    CHECK(cfg.esp.boxColor[2] == 0.5f);
    CHECK(cfg.esp.boxColor[3] == 0.f);
    CHECK(cfg.fpsCap == def.fpsCap);
    CHECK(cfg.triggerbot.fireKey == def.triggerbot.fireKey);
    CHECK(cfg.menuKey == def.menuKey);
    CHECK(cfg.exitKey == 0);
}

static void testMenuExitConflict() {
    freshRoot("conflict");
    Settings::path();
    writeFile(Settings::path(), "menuKey=35\nexitKey=35\n");   // both End
    CHECK(Settings::load());
    CHECK(cfg.menuKey == VK_END);
    CHECK(cfg.exitKey != cfg.menuKey);

    writeFile(Settings::path(), "menuKey=0\n");
    Settings::reset();
    CHECK(Settings::load());
    CHECK(cfg.menuKey == Config{}.menuKey);
}

// The rules the menu applies right after the user rebinds/clears a key.
static void testEnforceKeyRulesLive() {
    Settings::reset();
    cfg.menuKey = 0;                    // right-click clear
    Settings::enforceKeyRules();
    CHECK(cfg.menuKey == Config{}.menuKey);

    cfg.menuKey = VK_LBUTTON;
    Settings::enforceKeyRules();
    CHECK(cfg.menuKey == Config{}.menuKey);

    cfg.menuKey = VK_INSERT;
    cfg.exitKey = VK_INSERT;
    Settings::enforceKeyRules();
    CHECK(cfg.menuKey == VK_INSERT);
    CHECK(cfg.exitKey == Config{}.exitKey);

    cfg.menuKey = Config{}.exitKey;      // menu on End: exit can't fall back to End
    cfg.exitKey = Config{}.exitKey;
    Settings::enforceKeyRules();
    CHECK(cfg.exitKey == 0);

    cfg.menuKey = VK_INSERT;
    cfg.exitKey = 0;                     // no exit key is allowed
    Settings::enforceKeyRules();
    CHECK(cfg.exitKey == 0);
}

static void testMalformedLinesIgnored() {
    freshRoot("malformed");
    Settings::path();
    writeFile(Settings::path(),
        "garbage line\n"
        "unknown.key=5\n"
        "aimbot.fov=abc\n"
        "aimbot.smoothing=12x\n"
        "esp.enabled=\n"
        "esp.box=0\r\n"                    // CRLF file
        "aimbot.sticky=0\n");
    CHECK(Settings::load());
    const Config def{};
    CHECK(cfg.aimbot.fov == def.aimbot.fov);
    CHECK(cfg.aimbot.smoothing == def.aimbot.smoothing);
    CHECK(cfg.esp.enabled == def.esp.enabled);
    CHECK(cfg.esp.box == false);
    CHECK(cfg.aimbot.sticky == false);
}

static void testLegacyFallback() {
    freshRoot("legacy");
    CreateDirectoryA((g_root + "\\Excalibur").c_str(), nullptr);
    writeFile(g_root + "\\Excalibur\\config.ini", "menuKey=45\naimbot.fov=321\n");
    CHECK(Settings::load());
    CHECK(cfg.menuKey == VK_INSERT);
    CHECK(cfg.aimbot.fov == 321.f);
    // Saves go to the Byte path, after which the legacy file is no longer read.
    CHECK(Settings::save());
    CHECK(exists(g_root + "\\Byte\\config.ini"));
    writeFile(g_root + "\\Excalibur\\config.ini", "aimbot.fov=5\n");
    Settings::reset();
    CHECK(Settings::load());
    CHECK(cfg.aimbot.fov == 321.f);
}

static void testMissingFile() {
    freshRoot("missing");
    CHECK(!Settings::load());
    CHECK(cfg.menuKey == Config{}.menuKey);
}

// Every float field must have a range and every index field a label count,
// and no two fields may share a key.
static void testFieldTable() {
    auto t = Settings::fields();
    int missingRange = 0, missingCount = 0, duplicates = 0;
    for (size_t i = 0; i < t.size(); i++) {
        if (t[i].kind == Settings::Kind::Float && !t[i].range) ++missingRange;
        if (t[i].kind == Settings::Kind::Index && t[i].count <= 0) ++missingCount;
        for (size_t j = i + 1; j < t.size(); j++)
            if (std::strcmp(t[i].key, t[j].key) == 0) { ++duplicates; std::printf("duplicate key %s\n", t[i].key); }
    }
    CHECK(missingRange == 0);
    CHECK(missingCount == 0);
    CHECK(duplicates == 0);
    // Defaults themselves must already be valid: sanitize() on a fresh config is a no-op.
    freshRoot("defaults");
    CHECK(Settings::save());
    std::string before = readFile(Settings::path());
    Settings::sanitize();
    CHECK(Settings::save());
    CHECK(!before.empty() && before == readFile(Settings::path()));
}

int main() {
    if (!getenv("TEST_ROOT")) { std::printf("TEST_ROOT not set\n"); return 2; }
    testRoundTrip();
    testInRangeValuesPreserved();
    testSanitize();
    testMenuExitConflict();
    testEnforceKeyRulesLive();
    testMalformedLinesIgnored();
    testLegacyFallback();
    testMissingFile();
    testFieldTable();
    std::printf("%d passed, %d failed\n", g_passed, g_failed);
    return g_failed ? 1 : 0;
}
