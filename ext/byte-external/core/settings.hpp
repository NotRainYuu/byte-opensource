#pragma once
#include "core/config.hpp"
#include <Windows.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

// Persists `cfg` as key=value lines in %APPDATA%\Byte\config.ini.
// Falls back to reading %APPDATA%\Excalibur\config.ini once when Byte's own
// file doesn't exist yet, so a user upgrading from the old Excalibur build
// doesn't lose their saved config on the first run under the new name. Saves
// always go to the Byte path (the launcher's Controls card edits that file).
namespace Settings {

    enum class Kind { Bool, Index, Key, Mode, Float, Color };

    struct Field {
        const char* key;
        Kind kind;
        void* ptr;
        int count = 0;              // Index: number of valid entries
        const Range* range = nullptr; // Float: valid range
    };

    inline std::vector<Field> fields() {
        std::vector<Field> f;
        auto B = [&](const char* k, bool& v)  { f.push_back({ k, Kind::Bool, &v }); };
        auto K = [&](const char* k, int& v)   { f.push_back({ k, Kind::Key,  &v }); };
        auto M = [&](const char* k, int& v)   { f.push_back({ k, Kind::Mode, &v }); };
        auto C = [&](const char* k, float* v) { f.push_back({ k, Kind::Color, v }); };
        auto F = [&](const char* k, float& v, const Range& r) {
            f.push_back({ k, Kind::Float, &v, 0, &r });
        };
        auto X = [&](const char* k, int& v, int n) { f.push_back({ k, Kind::Index, &v, n }); };
        #define LABELS(a) static_cast<int>(sizeof(a) / sizeof(a[0]))

        auto& a = cfg.aimbot;
        B("aimbot.enabled", a.enabled);           K("aimbot.hotkey", a.hotkey);
        M("aimbot.keyMode", a.keyMode);           X("aimbot.method", a.method, LABELS(aimMethodLabels));
        X("aimbot.targetType", a.targetType, LABELS(targetTypeLabels));
        X("aimbot.targetPart", a.targetPart, LABELS(partLabels));
        F("aimbot.smoothing", a.smoothing, Limits::aimSmoothing);
        F("aimbot.sensitivity", a.sensitivity, Limits::aimSensitivity);
        F("aimbot.predictX", a.predictX, Limits::predict);
        F("aimbot.predictY", a.predictY, Limits::predict);
        X("aimbot.predictMethod", a.predictMethod, LABELS(predictMethodLabels));
        F("aimbot.easing", a.easing, Limits::easing);
        X("aimbot.easingStyle", a.easingStyle, LABELS(easingStyleLabels));
        F("aimbot.shakeX", a.shakeX, Limits::shake);
        F("aimbot.shakeY", a.shakeY, Limits::shake);
        B("aimbot.sticky", a.sticky);             F("aimbot.fov", a.fov, Limits::fov);
        B("aimbot.fovCircle", a.fovCircle);       C("aimbot.fovColor", a.fovColor);
        B("aimbot.knockCheck", a.knockCheck);     B("aimbot.wallCheck", a.wallCheck);
        B("aimbot.wallbang", a.wallbang);         F("aimbot.wallbangRate", a.wallbangRate, Limits::intervalMs);
        B("aimbot.partDistEnabled", a.partDistEnabled);
        F("aimbot.partRollRate", a.partRollRate, Limits::rollRateMs);
        static const char* aimWeightKeys[16] = {
            "aimbot.pw.head",     "aimbot.pw.upperTorso", "aimbot.pw.lowerTorso", "aimbot.pw.hrp",
            "aimbot.pw.leftArm",  "aimbot.pw.rightArm",   "aimbot.pw.leftWrist",  "aimbot.pw.rightWrist",
            "aimbot.pw.leftHand", "aimbot.pw.rightHand",  "aimbot.pw.leftUpLeg",  "aimbot.pw.rightUpLeg",
            "aimbot.pw.leftKnee", "aimbot.pw.rightKnee",  "aimbot.pw.leftFoot",   "aimbot.pw.rightFoot"
        };
        for (int i = 0; i < 16; i++) F(aimWeightKeys[i], a.partWeights[i], Limits::partWeight);

        auto& s = cfg.silentAim;
        B("silent.enabled", s.enabled);           X("silent.method", s.method, LABELS(silentMethodLabels));
        F("silent.fov", s.fov, Limits::fov);      B("silent.fovCircle", s.fovCircle);
        C("silent.fovColor", s.fovColor);         F("silent.predictX", s.predictX, Limits::predict);
        F("silent.predictY", s.predictY, Limits::predict);
        X("silent.partMode", s.partMode, LABELS(silentPartLabels));
        B("silent.wallCheck", s.wallCheck);
        K("silent.hotkey", s.hotkey);             M("silent.keyMode", s.keyMode);
        B("silent.partDistEnabled", s.partDistEnabled);
        F("silent.partRollRate", s.partRollRate, Limits::rollRateMs);
        static const char* silentWeightKeys[16] = {
            "silent.pw.head",     "silent.pw.upperTorso", "silent.pw.lowerTorso", "silent.pw.hrp",
            "silent.pw.leftArm",  "silent.pw.rightArm",   "silent.pw.leftWrist",  "silent.pw.rightWrist",
            "silent.pw.leftHand", "silent.pw.rightHand",  "silent.pw.leftUpLeg",  "silent.pw.rightUpLeg",
            "silent.pw.leftKnee", "silent.pw.rightKnee",  "silent.pw.leftFoot",   "silent.pw.rightFoot"
        };
        for (int i = 0; i < 16; i++) F(silentWeightKeys[i], s.partWeights[i], Limits::partWeight);

        auto& t = cfg.triggerbot;
        B("trigger.enabled", t.enabled);          K("trigger.hotkey", t.hotkey);
        M("trigger.type", t.type);                B("trigger.knifeCheck", t.knifeCheck);
        F("trigger.predictX", t.predictX, Limits::predict);
        F("trigger.predictY", t.predictY, Limits::predict);
        B("trigger.showHitbox", t.showHitbox);    X("trigger.fireKey", t.fireKey, LABELS(fireKeyLabels));
        K("trigger.customFireKey", t.customFireKey);
        F("trigger.fireRate", t.fireRate, Limits::triggerRateMs);
        F("trigger.hitboxX", t.hitboxX, Limits::triggerHitbox);
        F("trigger.hitboxY", t.hitboxY, Limits::triggerHitbox);

        auto& m = cfg.misc;
        B("misc.speedWalk", m.speedWalk);         F("misc.walkSpeed", m.walkSpeed, Limits::walkSpeed);
        B("misc.fovChanger", m.fovChanger);       F("misc.customFov", m.customFov, Limits::customFov);
        B("misc.noclip", m.noclip);               B("misc.infJump", m.infJump);
        B("misc.fly", m.fly);                     F("misc.flySpeed", m.flySpeed, Limits::flySpeed);
        K("misc.flyUpKey", m.flyUpKey);           K("misc.flyDownKey", m.flyDownKey);
        B("mouseLock.enabled", cfg.mouseLock.enabled);
        K("mouseLock.hotkey", cfg.mouseLock.hotkey);

        auto& e = cfg.esp;
        B("esp.enabled", e.enabled);              B("esp.box", e.box);
        X("esp.boxStyle", e.boxStyle, LABELS(boxStyleLabels));
        B("esp.boxGlow", e.boxGlow);
        B("esp.filled", e.filled);                B("esp.name", e.name);
        B("esp.health", e.health);                B("esp.healthText", e.healthText);
        B("esp.distance", e.distance);            B("esp.skeleton", e.skeleton);
        B("esp.snaplines", e.snaplines);
        X("esp.snaplineOrigin", e.snaplineOrigin, LABELS(snaplineOrigins));
        F("esp.boxThickness", e.boxThickness, Limits::boxThickness);
        F("esp.maxDistance", e.maxDistance, Limits::espDistance);
        C("esp.boxColor", e.boxColor);            C("esp.nameColor", e.nameColor);
        C("esp.skeletonColor", e.skeletonColor);  C("esp.snaplineColor", e.snaplineColor);

        auto& rg = cfg.rage;
        B("rage.enabled", rg.enabled);            K("rage.lockKey", rg.lockKey);
        M("rage.lockKeyMode", rg.lockKeyMode);
        F("rage.strafeRadius", rg.strafeRadius, Limits::strafeRadius);
        F("rage.strafeSpeed", rg.strafeSpeed, Limits::strafeSpeed);
        F("rage.verticalBias", rg.verticalBias, Limits::verticalBias);
        F("rage.fireRate", rg.fireRate, Limits::intervalMs);
        B("rage.autoRelock", rg.autoRelock);      B("rage.strafeFly", rg.strafeFly);
        // targetName not persisted — locking sticks to session; a saved name would
        // aggressively re-engage the moment you loaded config into a new game.

        B("teamCheck", cfg.teamCheck);            B("aliveCheck", cfg.aliveCheck);
        K("menuKey", cfg.menuKey);                B("vsync", cfg.vsync);
        K("exitKey", cfg.exitKey);
        F("fpsCap", cfg.fpsCap, Limits::fpsCap);  B("streamProof", cfg.streamProof);
        C("menuAccent", cfg.menuAccent);          C("menuBgGradient", cfg.menuBgGradient);
        B("snowEffect", cfg.snowEffect);

        auto& kb = cfg.bindings;
        K("kb.esp",             kb.esp);              M("kb.espMode",             kb.espMode);
        K("kb.espBox",          kb.espBox);           M("kb.espBoxMode",          kb.espBoxMode);
        K("kb.espName",         kb.espName);          M("kb.espNameMode",         kb.espNameMode);
        K("kb.espHealth",       kb.espHealth);        M("kb.espHealthMode",       kb.espHealthMode);
        K("kb.espSkeleton",     kb.espSkeleton);      M("kb.espSkeletonMode",     kb.espSkeletonMode);
        K("kb.espSnaplines",    kb.espSnaplines);     M("kb.espSnaplinesMode",    kb.espSnaplinesMode);
        K("kb.espDistance",     kb.espDistance);      M("kb.espDistanceMode",     kb.espDistanceMode);
        K("kb.aimbotEnabled",   kb.aimbotEnabled);    M("kb.aimbotEnabledMode",   kb.aimbotEnabledMode);
        K("kb.aimbotFovCircle", kb.aimbotFovCircle);  M("kb.aimbotFovCircleMode", kb.aimbotFovCircleMode);
        K("kb.aimbotWallCheck", kb.aimbotWallCheck);  M("kb.aimbotWallCheckMode", kb.aimbotWallCheckMode);
        K("kb.silentEnabled",   kb.silentEnabled);    M("kb.silentEnabledMode",   kb.silentEnabledMode);
        K("kb.silentFovCircle", kb.silentFovCircle);  M("kb.silentFovCircleMode", kb.silentFovCircleMode);
        K("kb.silentWallCheck", kb.silentWallCheck);  M("kb.silentWallCheckMode", kb.silentWallCheckMode);
        K("kb.triggerHitbox",   kb.triggerHitbox);    M("kb.triggerHitboxMode",   kb.triggerHitboxMode);
        K("kb.fly",             kb.fly);              M("kb.flyMode",             kb.flyMode);
        K("kb.infJump",         kb.infJump);          M("kb.infJumpMode",         kb.infJumpMode);
        K("kb.speedWalk",       kb.speedWalk);        M("kb.speedWalkMode",       kb.speedWalkMode);
        K("kb.noclip",          kb.noclip);           M("kb.noclipMode",          kb.noclipMode);
        K("kb.fovChanger",      kb.fovChanger);       M("kb.fovChangerMode",      kb.fovChangerMode);
        K("kb.teamCheck",       kb.teamCheck);        M("kb.teamCheckMode",       kb.teamCheckMode);
        K("kb.aliveCheck",      kb.aliveCheck);       M("kb.aliveCheckMode",      kb.aliveCheckMode);
        K("kb.streamProof",     kb.streamProof);      M("kb.streamProofMode",     kb.streamProofMode);
        K("kb.snowEffect",      kb.snowEffect);       M("kb.snowEffectMode",      kb.snowEffectMode);
        K("kb.panelKey",        kb.panelKey);         B("kb.panelVisible",        kb.panelVisible);
        #undef LABELS
        return f;
    }

    // Keys that can't be the menu or exit key: a mouse-1/2 bind would fire on
    // every click inside the menu itself.
    inline bool isClickButton(int vk) { return vk == VK_LBUTTON || vk == VK_RBUTTON; }

    inline float clampRange(float v, const Range& r) {
        if (!std::isfinite(v)) v = r.min;
        if (v < r.min) v = r.min;
        if (v > r.max) v = r.max;
        return r.integer ? std::round(v) : v;
    }

    // Every field points into `cfg`; the same offset into a default-constructed
    // Config is that field's default value.
    inline int defaultInt(const void* fieldPtr) {
        static const Config def{};
        auto offset = static_cast<const char*>(fieldPtr) - reinterpret_cast<const char*>(&cfg);
        return *reinterpret_cast<const int*>(reinterpret_cast<const char*>(&def) + offset);
    }

    // Menu key 0 or M1/M2 would make the menu impossible to reopen (or reopen
    // on every game click), and a shared menu/exit key would quit on toggle.
    inline void enforceKeyRules() {
        const Config def{};
        if (cfg.menuKey == 0 || isClickButton(cfg.menuKey)) cfg.menuKey = def.menuKey;
        if (isClickButton(cfg.exitKey)) cfg.exitKey = 0;
        if (cfg.exitKey == cfg.menuKey)
            cfg.exitKey = (def.exitKey != cfg.menuKey) ? def.exitKey : 0;
    }

    // Brings every field into the range the menu and the features accept.
    // Invalid indices/modes/keys fall back to the field's default.
    inline void sanitize() {
        for (auto& f : fields()) {
            switch (f.kind) {
                case Kind::Bool: break;
                case Kind::Index: {
                    int& v = *static_cast<int*>(f.ptr);
                    if (v < 0 || v >= f.count) v = defaultInt(f.ptr);
                    break;
                }
                case Kind::Key: {
                    int& v = *static_cast<int*>(f.ptr);
                    if (v < 0 || v > 0xFF) v = defaultInt(f.ptr);
                    break;
                }
                case Kind::Mode: {
                    int& v = *static_cast<int*>(f.ptr);
                    if (v != 0 && v != 1) v = defaultInt(f.ptr);
                    break;
                }
                case Kind::Float: {
                    float& v = *static_cast<float*>(f.ptr);
                    v = clampRange(v, *f.range);
                    break;
                }
                case Kind::Color: {
                    auto* c = static_cast<float*>(f.ptr);
                    for (int i = 0; i < 4; i++) {
                        if (!std::isfinite(c[i]) || c[i] < 0.f) c[i] = 0.f;
                        if (c[i] > 1.f) c[i] = 1.f;
                    }
                    break;
                }
            }
        }

        enforceKeyRules();
    }

    inline std::string appdataDir() {
        char appdata[MAX_PATH];
        DWORD n = GetEnvironmentVariableA("APPDATA", appdata, MAX_PATH);
        if (!n || n >= MAX_PATH) return "";
        return appdata;
    }

    inline std::string path() {
        std::string root = appdataDir();
        if (root.empty()) return "";
        std::string dir = root + "\\Byte";
        CreateDirectoryA(dir.c_str(), nullptr);
        return dir + "\\config.ini";
    }

    inline std::string legacyPath() {
        std::string root = appdataDir();
        return root.empty() ? "" : root + "\\Excalibur\\config.ini";
    }

    // Writes to a temp file and swaps it in, so a crash mid-write can't leave
    // a truncated config behind.
    inline bool save() {
        std::string p = path();
        if (p.empty()) return false;
        std::string tmp = p + ".tmp";
        FILE* fp = nullptr;
        if (fopen_s(&fp, tmp.c_str(), "w") != 0 || !fp) return false;

        for (auto& f : fields()) {
            switch (f.kind) {
                case Kind::Bool:  fprintf(fp, "%s=%d\n", f.key, *static_cast<bool*>(f.ptr) ? 1 : 0); break;
                case Kind::Index:
                case Kind::Key:
                case Kind::Mode:  fprintf(fp, "%s=%d\n", f.key, *static_cast<int*>(f.ptr)); break;
                case Kind::Float: fprintf(fp, "%s=%.9g\n", f.key, *static_cast<float*>(f.ptr)); break;
                case Kind::Color: {
                    auto* c = static_cast<float*>(f.ptr);
                    fprintf(fp, "%s=%.9g,%.9g,%.9g,%.9g\n", f.key, c[0], c[1], c[2], c[3]);
                    break;
                }
            }
        }
        bool ok = !ferror(fp);
        ok = (fclose(fp) == 0) && ok;
        if (!ok) { DeleteFileA(tmp.c_str()); return false; }
        if (!MoveFileExA(tmp.c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            DeleteFileA(tmp.c_str());
            return false;
        }
        return true;
    }

    inline bool parseInt(const char* s, int& out) {
        char* end = nullptr;
        long v = strtol(s, &end, 10);
        if (end == s || *end) return false;
        out = static_cast<int>(v);
        return true;
    }

    inline bool parseFloat(const char* s, float& out) {
        char* end = nullptr;
        float v = strtof(s, &end);
        if (end == s || *end || !std::isfinite(v)) return false;
        out = v;
        return true;
    }

    // Loads from an explicit file. Unknown keys and malformed values are
    // skipped (the field keeps its current value); the result is sanitized.
    inline bool loadFrom(const std::string& p) {
        if (p.empty()) return false;
        FILE* fp = nullptr;
        if (fopen_s(&fp, p.c_str(), "r") != 0 || !fp) return false;

        auto table = fields();
        char line[256];
        while (fgets(line, sizeof(line), fp)) {
            line[strcspn(line, "\r\n")] = '\0';
            char* eq = strchr(line, '=');
            if (!eq) continue;
            *eq = '\0';
            const char* key = line;
            const char* val = eq + 1;

            for (auto& f : table) {
                if (strcmp(f.key, key) != 0) continue;
                switch (f.kind) {
                    case Kind::Bool: {
                        int v;
                        if (parseInt(val, v)) *static_cast<bool*>(f.ptr) = v != 0;
                        break;
                    }
                    case Kind::Index:
                    case Kind::Key:
                    case Kind::Mode: {
                        int v;
                        if (parseInt(val, v)) *static_cast<int*>(f.ptr) = v;
                        break;
                    }
                    case Kind::Float: {
                        float v;
                        if (parseFloat(val, v)) *static_cast<float*>(f.ptr) = v;
                        break;
                    }
                    case Kind::Color: {
                        float tmp[4];
                        if (sscanf_s(val, "%f,%f,%f,%f", &tmp[0], &tmp[1], &tmp[2], &tmp[3]) == 4)
                            memcpy(f.ptr, tmp, sizeof(tmp));
                        break;
                    }
                }
                break;
            }
        }
        fclose(fp);
        sanitize();
        return true;
    }

    inline bool load() {
        std::string p = path();
        if (GetFileAttributesA(p.c_str()) == INVALID_FILE_ATTRIBUTES) {
            std::string legacy = legacyPath();
            if (GetFileAttributesA(legacy.c_str()) != INVALID_FILE_ATTRIBUTES) return loadFrom(legacy);
        }
        return loadFrom(p);
    }

    inline void reset() {
        cfg = Config{};
    }
}
