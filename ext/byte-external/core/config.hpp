#pragma once
#include <Windows.h>
#include <cstdint>

inline const char* partLabels[] = {
    "Head", "Upper Torso", "Lower Torso", "HRP",
    "Left Arm", "Right Arm",
    "Left Wrist", "Right Wrist",
    "Left Hand", "Right Hand",
    "Upper Left Leg", "Upper Right Leg",
    "Left Knee", "Right Knee",
    "Left Foot", "Right Foot"
};

inline const char* targetTypeLabels[]    = { "Near Crosshair", "Distance", "Highest HP" };
inline const char* aimMethodLabels[]     = { "Mouse", "Camlock" };
inline const char* predictMethodLabels[] = { "Divide", "Multiply" };
inline const char* easingStyleLabels[]   = { "Linear", "Exponential" };
inline const char* silentPartLabels[]    = { "Nearest to Cursor", "Same as Aimbot" };
inline const char* silentMethodLabels[]  = { "GuiInset", "Mouse Move" };
inline const char* keyModeLabels[]       = { "Hold", "Toggle" };
inline const char* fireKeyLabels[]       = { "Left Mouse", "Middle Mouse", "Right Mouse", "Custom" };
inline const char* snaplineOrigins[]     = { "Top", "Center", "Bottom" };
inline const char* boxStyleLabels[]      = { "Full", "Corners" };

// Valid range of every slider-backed field. The menu draws its sliders from
// these and Settings::sanitize clamps loaded values to them, so a value that
// came from config.ini never gets silently rewritten the first time its tab
// is opened.
struct Range { float min, max; bool integer; };

namespace Limits {
    inline constexpr Range aimSmoothing   { 0.1f,  100.f,   false };
    inline constexpr Range aimSensitivity { 0.1f,  5.f,     false };
    inline constexpr Range fov            { 0.1f,  1000.f,  false };
    inline constexpr Range predict        { 0.f,   100.f,   false };
    inline constexpr Range easing         { 0.f,   50.f,    false };
    inline constexpr Range shake          { 0.f,   50.f,    false };
    inline constexpr Range intervalMs     { 10.f,  500.f,   true  };
    inline constexpr Range rollRateMs     { 0.f,   500.f,   true  };
    inline constexpr Range partWeight     { 0.f,   100.f,   true  };
    inline constexpr Range triggerRateMs  { 0.f,   50.f,    true  };
    inline constexpr Range triggerHitbox  { 0.1f,  20.f,    false };
    inline constexpr Range espDistance    { 50.f,  10000.f, true  };
    inline constexpr Range boxThickness   { 0.5f,  5.f,     false };
    inline constexpr Range walkSpeed      { 1.f,   500.f,   true  };
    inline constexpr Range flySpeed       { 5.f,   500.f,   true  };
    inline constexpr Range customFov      { 30.f,  140.f,   true  };
    inline constexpr Range fpsCap         { 30.f,  1000.f,  true  };
    inline constexpr Range strafeRadius   { 3.f,   40.f,    false };
    inline constexpr Range strafeSpeed    { 0.5f,  12.f,    false };
    inline constexpr Range verticalBias   { -10.f, 20.f,    false };
}

struct AimbotCfg {
    bool enabled = false;
    int hotkey = VK_XBUTTON1;
    int keyMode = 0;
    int method = 1;
    int targetType = 0;
    int targetPart = 0;
    float smoothing = 5.f;   // reference default — factor = smoothing / 100
    float sensitivity = 1.f;
    float predictX = 0.f;
    float predictY = 0.f;
    int predictMethod = 0;
    float easing = 0.f;
    int easingStyle = 0;
    float shakeX = 0.f;
    float shakeY = 0.f;
    bool sticky = true;
    float fov = 150.f;
    bool fovCircle = true;
    float fovColor[4] = { 0.4f, 0.6f, 1.f, 1.f };
    bool knockCheck = false;
    bool wallCheck = false;
    // Wallbang: aim through walls (skip LOS on target pick + skip triggerbot's
    // wall check) + auto-fire while the reticle is on a target. The client
    // locks through the wall regardless of visibility — actual damage still
    // depends on whether Rivals' server-side hit validation accepts the shot,
    // which for thin walls / weak cover it often does.
    bool wallbang = false;
    // Auto-fire cadence while locked (ms between clicks). 0 = every tick.
    float wallbangRate = 90.f;

    // Part distribution: instead of always aiming at `targetPart`, roll a fresh
    // body part per shot using `partWeights` as probability weights. Weights
    // don't need to sum to 100 — they're normalized on pick. Any part left at
    // 0 is never rolled. If every weight is 0 while `partDistEnabled` is on,
    // the aimbot falls back to `targetPart` (i.e. off is off).
    bool  partDistEnabled = false;
    float partWeights[16] = {};   // index → partLabels[] / partName()
    // Rolls always trigger on LMB rising-edge (semi-auto = 1 roll / trigger
    // pull). While LMB is held down we additionally re-roll every rollRate
    // milliseconds so a distribution behaves correctly on full-auto weapons.
    // 0 disables the held-fire re-roll (edge-only, semi-auto behavior).
    float partRollRate = 80.f;
};

struct SilentAimCfg {
    bool enabled = false;
    int method = 0;
    float fov = 120.f;
    bool fovCircle = true;
    float fovColor[4] = { 1.f, 0.4f, 0.4f, 0.5f };
    float predictX = 0.f;
    float predictY = 0.f;
    int partMode = 0;
    bool wallCheck = true;    // raycast from camera to part; skip if world OBB blocks
    int hotkey  = VK_XBUTTON2;  // silent aim now has its OWN activation key
    int keyMode = 0;            // 0 = Hold, 1 = Toggle

    // Per-shot part distribution — same shape as AimbotCfg::partWeights.
    // When on, silent aim locks to the rolled part instead of picking the
    // nearest hitbox (or the aimbot's target part).
    bool  partDistEnabled = false;
    float partWeights[16] = {};
    float partRollRate = 80.f;  // ms between rolls while LMB is held (0 = edge only)
};

struct TriggerbotCfg {
    bool enabled = false;
    int hotkey = VK_XBUTTON2;
    int type = 0;
    bool knifeCheck = false;
    float predictX = 0.f;
    float predictY = 0.f;
    bool showHitbox = false;
    int fireKey = 0;
    int customFireKey = VK_LBUTTON;
    float fireRate = 0.f;
    float hitboxX = 1.f;
    float hitboxY = 1.f;
};

// Ragebot: focus-fire loop that picks a single target (by name substring OR by
// pressing the lock key while pointing at them), then orbits them at a
// configurable radius while auto-firing. Uses the same fly-velocity + wallbang
// paths the individual features already use, so the anti-cheat surface is the
// same as running them by hand.
struct RageCfg {
    bool  enabled = false;
    char  targetName[64] = {};        // partial username match (case-insensitive)
    int   lockKey = 'V';              // press → target = nearest to crosshair
    int   lockKeyMode = 1;            // 0 = hold, 1 = toggle (toggle is the sane default)
    float strafeRadius = 14.f;        // studs from target we orbit at
    float strafeSpeed = 4.f;          // radians/sec around the target (higher = faster orbit)
    float verticalBias = 4.f;         // studs above target's HRP (a bit higher = harder to hit back)
    float fireRate = 60.f;            // ms between LMB clicks (60 ≈ 16 shots/sec)
    bool  autoRelock = true;          // when target dies, keep waiting → re-engage on respawn
    bool  strafeFly = true;           // use fly to orbit (off = only aim + fire, no movement)
};

struct MiscCfg {
    bool speedWalk = false;
    float walkSpeed = 16.f;
    bool fovChanger = false;
    float customFov = 70.f;
    bool noclip = false;
    bool infJump = false;
    bool fly = false;
    // 20 studs/sec ≈ light jog. Comfortable for Rivals-scale maps.
    // Anything past ~60 tends to launch you off small maps in one keypress.
    float flySpeed = 45.f;
    float flyBoostMult = 2.5f;
    int flyUpKey = VK_PRIOR;
    int flyDownKey = VK_NEXT;
};

struct MouseLockCfg {
    bool enabled = false;
    int hotkey = VK_CAPITAL;
};

// Per-feature keybinds. Every toggleable option can be bound to a single
// virtual-key (any keyboard key or M1..M5) with a mode: 0 = Hold, 1 = Toggle.
// 0 = unbound. Mode default is Toggle since that's what a "press flips it"
// binding usually means. Keys are polled edge-triggered.
struct BindingsCfg {
    int esp             = 0; int espMode             = 1;
    int espBox          = 0; int espBoxMode          = 1;
    int espName         = 0; int espNameMode         = 1;
    int espHealth       = 0; int espHealthMode       = 1;
    int espSkeleton     = 0; int espSkeletonMode     = 1;
    int espSnaplines    = 0; int espSnaplinesMode    = 1;
    int espDistance     = 0; int espDistanceMode     = 1;
    int aimbotEnabled   = 0; int aimbotEnabledMode   = 1;   // toggle/hold the aimbot feature itself
    int aimbotFovCircle = 0; int aimbotFovCircleMode = 1;
    int aimbotWallCheck = 0; int aimbotWallCheckMode = 1;
    int silentEnabled   = 0; int silentEnabledMode   = 1;
    int silentFovCircle = 0; int silentFovCircleMode = 1;
    int silentWallCheck = 0; int silentWallCheckMode = 1;
    int triggerHitbox   = 0; int triggerHitboxMode   = 1;
    int fly             = 0; int flyMode             = 1;
    int infJump         = 0; int infJumpMode         = 1;
    int speedWalk       = 0; int speedWalkMode       = 1;
    int noclip          = 0; int noclipMode          = 1;
    int fovChanger      = 0; int fovChangerMode      = 1;
    int teamCheck       = 0; int teamCheckMode       = 1;
    int aliveCheck      = 0; int aliveCheckMode      = 1;
    int streamProof     = 0; int streamProofMode     = 1;
    int snowEffect      = 0; int snowEffectMode      = 1;

    // Panel toggle uses Ctrl + panelKey so a bare 'O' press in game doesn't
    // accidentally show/hide the HUD.
    int  panelKey     = 'O';
    bool panelVisible = true;
};

struct EspCfg {
    bool enabled = false;
    bool box = true;
    int boxStyle = 1;
    bool boxGlow = true;
    bool filled = false;
    bool name = true;
    bool health = false;
    bool healthText = false;
    bool distance = true;
    bool skeleton = true;
    bool snaplines = false;
    int snaplineOrigin = 1;
    float boxThickness = 1.5f;
    float maxDistance = 1000.f;
    float boxColor[4] = { 0.4f, 0.6f, 1.f, 1.f };
    float nameColor[4] = { 1.f, 1.f, 1.f, 1.f };
    float skeletonColor[4] = { 0.4f, 0.6f, 1.f, 0.7f };
    float snaplineColor[4] = { 0.4f, 0.6f, 1.f, 0.5f };
};

struct Config {
    AimbotCfg aimbot;
    SilentAimCfg silentAim;
    TriggerbotCfg triggerbot;
    MiscCfg misc;
    MouseLockCfg mouseLock;
    EspCfg esp;
    BindingsCfg bindings;
    RageCfg rage;
    uint64_t avatarUserId = 0;

    bool teamCheck = false;
    bool aliveCheck = true;
    int menuKey = VK_SHIFT;
    int exitKey = VK_END;   // 0 = no exit key (close from the console instead)

    bool vsync = true;
    float fpsCap = 240.f;
    bool streamProof = false;
    float menuAccent[4] = { 0.65f, 0.33f, 0.96f, 1.f };
    float menuBgGradient[4] = { 0.08f, 0.05f, 0.18f, 1.f };
    bool snowEffect = true;
};

inline Config cfg;
