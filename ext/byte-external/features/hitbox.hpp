#pragma once
#include "core/config.hpp"
#include "core/input.hpp"
#include "sdk/roblox.hpp"
#include "sdk/world.hpp"
#include "sdk/math.hpp"
#include <cmath>

// Mouse method fires toward the cursor, so aim relative to it; Camlock rotates the camera,
// so aim relative to screen center.
inline Vec2 aimOrigin(const CamData& cam) {
    Vec2 c = { cam.viewport.x / 2.f, cam.viewport.y / 2.f };
    if (cfg.aimbot.method == 0) {
        Vec2 m = rbx.mousePos();
        if (m.x >= 0 && m.y >= 0 && m.x <= cam.viewport.x && m.y <= cam.viewport.y)
            return m;
    }
    return c;
}

inline Vec3 predictPos(Vec3 pos, const Vec3& vel, float px, float py, int method) {
    if (method == 0) {
        if (px > 0.01f) { pos.x += vel.x / px; pos.z += vel.z / px; }
        if (py > 0.01f)   pos.y += vel.y / py;
    } else {
        pos.x += vel.x * px; pos.z += vel.z * px;
        pos.y += vel.y * py;
    }
    return pos;
}

// Projects the part's oriented box; returns how many corners landed in front of the camera.
inline int projectCorners(const PartInfo& pt, const CamData& cam, float& l, float& t, float& r, float& b,
                          const Vec3& offset = Vec3()) {
    float hx = fabsf(pt.size.x) * 0.5f;
    float hy = fabsf(pt.size.y) * 0.5f;
    float hz = fabsf(pt.size.z) * 0.5f;
    if (hx < 0.05f && hy < 0.05f && hz < 0.05f) hx = hy = hz = 0.5f;

    Vec3 c = pt.position + offset;
    l = 1e9f; t = 1e9f; r = -1e9f; b = -1e9f;
    int n = 0;

    for (int i = 0; i < 8; i++) {
        Vec3 local = { (i & 1) ? hx : -hx, (i & 2) ? hy : -hy, (i & 4) ? hz : -hz };
        Vec2 s;
        if (!worldToScreen(c + pt.rotation.rotate(local), cam.position, cam.rotation, cam.fov, cam.viewport, s)) continue;
        if (s.x < l) l = s.x;
        if (s.x > r) r = s.x;
        if (s.y < t) t = s.y;
        if (s.y > b) b = s.y;
        n++;
    }
    return n;
}

// screen box of a body part scaled about its center
inline bool partBox(const PartInfo& pt, const CamData& cam, float sx, float sy,
                    float& l, float& t, float& r, float& b, const Vec3& offset = Vec3()) {
    if (projectCorners(pt, cam, l, t, r, b, offset) < 4) return false;

    float cx = (l + r) * 0.5f, cy = (t + b) * 0.5f;
    float hw = (r - l) * 0.5f * sx;
    float hh = (b - t) * 0.5f * sy;
    if (hw < 2.f) hw = 2.f;
    if (hh < 2.f) hh = 2.f;

    l = cx - hw; r = cx + hw;
    t = cy - hh; b = cy + hh;
    return true;
}

inline bool inBox(const Vec2& p, float l, float t, float r, float b) {
    return p.x >= l && p.x <= r && p.y >= t && p.y <= b;
}

// 0 when inside, otherwise distance to the nearest edge
inline float distToBox(const Vec2& p, float l, float t, float r, float b) {
    float dx = 0.f, dy = 0.f;
    if (p.x < l) dx = l - p.x; else if (p.x > r) dx = p.x - r;
    if (p.y < t) dy = t - p.y; else if (p.y > b) dy = p.y - b;
    return sqrtf(dx * dx + dy * dy);
}

inline bool partMatches(const PartInfo& part, int idx) {
    std::string_view want = partName(idx);
    if (part.name == want) return true;
    if (want == "UpperTorso"    && part.name == "Torso")     return true;
    if (want == "LeftUpperArm"  && part.name == "Left Arm")  return true;
    if (want == "RightUpperArm" && part.name == "Right Arm") return true;
    if (want == "LeftUpperLeg"  && part.name == "Left Leg")  return true;
    if (want == "RightUpperLeg" && part.name == "Right Leg") return true;
    return false;
}

inline const PartInfo* findPart(const PlayerInfo& p, int idx) {
    for (auto& part : p.parts)
        if (partMatches(part, idx)) return &part;
    return nullptr;
}

// Weighted part roll — picks a body-part index in [0, 16) using `weights` as
// unnormalized probabilities. A part left at 0 is skipped; if every weight is
// 0 we hand back the caller's fallback so the feature behaves like it's off.
// Distribution: P(part i) = weights[i] / Σ weights.
inline int rollWeightedPart(const float weights[16], int fallback) {
    float sum = 0.f;
    for (int i = 0; i < 16; i++) if (weights[i] > 0.f) sum += weights[i];
    if (sum <= 0.f) return fallback;

    float r = randFloat(0.f, sum);
    float acc = 0.f;
    for (int i = 0; i < 16; i++) {
        if (weights[i] <= 0.f) continue;
        acc += weights[i];
        if (r <= acc) return i;
    }
    // Numerical safety net — Σ walks might trail acc by a hair.
    for (int i = 15; i >= 0; i--) if (weights[i] > 0.f) return i;
    return fallback;
}

// Per-shot part latch. A fresh roll happens on LMB rising-edge (semi-auto:
// one roll per trigger pull) AND, if `holdIntervalMs > 0`, every `holdIntervalMs`
// while LMB is held down (full-auto: one roll per bullet, cadence configured
// to match the weapon's fire rate). The aim path calls part() every tick and
// stays glued to `current` between rolls, so aim doesn't jitter across parts.
struct PartRoll {
    int   current  = -1;
    bool  prev     = false;
    DWORD lastRoll = 0;

    int part(bool enabled, const float weights[16], int fallback, float holdIntervalMs) {
        if (!enabled) { current = -1; prev = false; lastRoll = 0; return fallback; }

        bool  edge = Input::pressed(VK_LBUTTON, prev);
        bool  held = Input::down(VK_LBUTTON);
        DWORD now  = GetTickCount();

        if (current < 0 || edge) {
            current  = rollWeightedPart(weights, fallback);
            lastRoll = now;
        } else if (held && holdIntervalMs > 0.f &&
                   now - lastRoll >= static_cast<DWORD>(holdIntervalMs)) {
            current  = rollWeightedPart(weights, fallback);
            lastRoll = now;
        }
        return current;
    }

    void reset() { current = -1; prev = false; lastRoll = 0; }
};

// shared target filter for aimbot, silent aim and triggerbot
inline bool targetable(const PlayerInfo& p, const CamData& cam) {
    if (cfg.aimbot.knockCheck && p.knocked) return false;
    // Wallbang overrides the wallcheck: even if line-of-sight is blocked,
    // the aim / triggerbot logic accepts the target.
    if (!cfg.aimbot.wallbang && cfg.aimbot.wallCheck && !world.visible(cam.position, p.rootPos)) return false;
    return true;
}
