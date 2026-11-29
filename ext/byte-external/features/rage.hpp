#pragma once
#include "core/config.hpp"
#include "core/input.hpp"
#include "sdk/roblox.hpp"
#include "features/mouse.hpp"
#include "features/hitbox.hpp"
#include <cctype>
#include <cstring>
#include <string>
#include <vector>
#include <cmath>

// Case-insensitive substring match. Ragebot uses this for name lookup so a
// partial "Bo" matches "Bob123", "Xx_Bob_xX", "iamBoss", etc.
inline bool nameContainsCI(const std::string& hay, const char* needle) {
    if (!needle || !*needle) return false;
    size_t hl = hay.size();
    size_t nl = strlen(needle);
    if (nl == 0 || nl > hl) return false;
    for (size_t i = 0; i + nl <= hl; ++i) {
        bool ok = true;
        for (size_t j = 0; j < nl; ++j) {
            char a = static_cast<char>(std::tolower(static_cast<unsigned char>(hay[i + j])));
            char b = static_cast<char>(std::tolower(static_cast<unsigned char>(needle[j])));
            if (a != b) { ok = false; break; }
        }
        if (ok) return true;
    }
    return false;
}

// Ragebot / target kill.
//
//  Target selection:
//    - Type a full or partial username in the RAGEBOT tab. The name filter
//      resolves to whichever player matches — the target instance sticks
//      even if you clear the text so you don't lose lock while typing.
//    - OR press the Lock key (default V) while pointing at someone. In
//      Toggle mode (default) the press captures nearest-to-crosshair; press
//      again clears. In Hold mode the target updates every tick to whoever
//      is under the crosshair, and lock is released when the key is let go.
//
//  When enabled + a target is set:
//    1. Fly-orbit the target at strafeRadius studs, angular strafeSpeed
//       rad/sec. Vertical offset lifts us above them so we shoot down and
//       they have a hard time returning fire.
//    2. Continuously aim the camera at their head via the same SendInput
//       path the aimbot uses (works through custom camera scripts).
//    3. Fire LMB at fireRate. Keeps firing across respawns so as soon as
//       the target's respawn cooldown expires, damage lands.
//
//  Safety:
//    - All character writes go through validHumanoid()/validRootPrim(): the
//      cached rbx.local pointers are stale for ~1.5 s after respawn, and
//      writing into a freed humanoid is what crashes Roblox. We revalidate
//      every tick, same as movement.hpp does for fly.
//    - lastTargetName is preserved after clear so the status panel can show
//      "last: <name>" while you line up the next lock.
class Rage {
public:
    uintptr_t   targetInstance = 0;
    std::string targetName;              // resolved human-readable displayname
    std::string lastTargetName;          // preserved across clears for the HUD
    DWORD       lastSeen       = 0;
    Vec3        lastKnownPos{};

    void tick(const std::vector<PlayerInfo>& players, const CamData& cam) {
        // ── Lock key: Toggle (press → capture / re-press → clear) or Hold
        //    (while held → live-retarget nearest to crosshair). ────────────
        {
            static bool prev = false;
            bool down = (GetAsyncKeyState(cfg.rage.lockKey) & 0x8000) != 0;
            bool rising = down && !prev;
            prev = down;

            const bool holdMode = (cfg.rage.lockKeyMode == 0);
            const bool shouldPick = holdMode ? down : rising;

            if (shouldPick) {
                const PlayerInfo* best = pickNearestCrosshair(players, cam);
                if (best) {
                    if (!holdMode && best->instance == targetInstance) {
                        // Toggle: same target under crosshair → clear.
                        clearLock();
                    } else {
                        setLock(best);
                    }
                }
            }
            // Hold mode: releasing the key drops the lock entirely.
            if (holdMode && !down && targetInstance) clearLock();
        }

        if (!cfg.rage.enabled) return;

        // ── Name-based target resolution ────────────────────────────────
        // The text box overrides an instance lock only when it CONTAINS a
        // name substring; blank textbox = we keep whatever we locked.
        if (cfg.rage.targetName[0]) {
            for (auto& p : players) {
                if (nameContainsCI(p.name, cfg.rage.targetName)) {
                    if (p.instance != targetInstance) setLock(&p);
                    break;
                }
            }
        }

        if (!targetInstance) return;

        // ── Find current target in the live player list ─────────────────
        const PlayerInfo* target = nullptr;
        for (auto& p : players) {
            if (p.instance == targetInstance) { target = &p; break; }
        }

        DWORD now = GetTickCount();

        if (target && target->alive) {
            lastSeen       = now;
            lastKnownPos   = target->rootPos;
            targetName     = target->name;
            lastTargetName = target->name;
        } else if (!cfg.rage.autoRelock) {
            // Auto-relock off → give up when the lock's stale.
            if (now - lastSeen > 3000) clearLock();
            return;
        } else {
            // Auto-relock on: hold the lock through their respawn window.
            // We do NOT auto-fire during the dead window: the crosshair is
            // pointed at empty air, so firing just spams LMB into nothing
            // and adds an obviously-inhuman firing-rate pattern to logs.
            return;
        }

        if (!target) return;

        // ── Teleport-strafe: snap the character to a point orbiting the target ─
        //
        //  Previous rev was velocity-orbit (didn't teleport in Rivals — the
        //  custom character controller re-zeros velocity every physics tick).
        //  Rev before this one iterated *every* character primitive and wrote
        //  Position on each. That crashed Roblox after 1-2 min: on respawn,
        //  rbx.local's cached character/humanoid/HRP pointers stay stale for
        //  up to 1.5 s, and if the freed primitive slot got reused by some
        //  unrelated part (map object, NPC), we corrupted its CFrame and
        //  the physics solver eventually hit a NaN and crashed the process.
        //
        //  This rev is HRP-only + heavily validated:
        //    - Only write Primitive::Position on the local HRP. The R15 rig
        //      is welded to HRP, so moving HRP carries the whole character
        //      along in the client sim. Even if HRP is a stale pointer we
        //      only corrupt one slot instead of ~15.
        //    - Validate the HRP read returned a finite non-zero position.
        //      A zero or NaN read means the pointer is dangling; abort.
        //    - Cap teleport delta to 500 studs. Rivals maps are ~2000 studs
        //      end-to-end; a legit orbit step never exceeds a handful. A big
        //      delta means either target position is bogus or HRP is stale.
        //    - Rate-limit to 60 Hz (physics tick). Faster is caught mid-tick
        //      and reverted; slower stutters.
        if (cfg.rage.strafeFly) {
            uintptr_t hum = validHumanoid();
            uintptr_t rp  = hum ? validRootPrim(hum) : 0;
            if (hum && rp) {
                // Angular phase advances with real time so orbit rate is FPS-independent.
                static DWORD phaseT = 0;
                static float phase  = 0.f;
                if (phaseT == 0) phaseT = now;
                float dt = (now - phaseT) * 0.001f;
                if (dt > 0.05f) dt = 0.05f;
                phaseT = now;
                phase += cfg.rage.strafeSpeed * dt;

                Vec3 orbit;
                orbit.x = target->rootPos.x + cosf(phase) * cfg.rage.strafeRadius;
                orbit.z = target->rootPos.z + sinf(phase) * cfg.rage.strafeRadius;
                orbit.y = target->rootPos.y + cfg.rage.verticalBias;

                // Park the humanoid state machine — otherwise Rivals'
                // controller re-solves position from server auth state on
                // its own tick and undoes our writes.
                mem.write<bool>(hum + Offsets::Humanoid::PlatformStand, true);
                mem.write<Vec3>(hum + Offsets::Humanoid::MoveDirection, Vec3{});

                // Rate-limit position writes to physics tick rate.
                static DWORD lastTp = 0;
                if (now - lastTp >= 16) {
                    lastTp = now;

                    // Sanity-check target position — bail if it's NaN or the
                    // read that produced it clearly failed. targetable() and
                    // upstream should already gate this, but the strafe write
                    // is the one path where a bogus number crashes physics.
                    if (!std::isfinite(target->rootPos.x) ||
                        !std::isfinite(target->rootPos.y) ||
                        !std::isfinite(target->rootPos.z)) return;

                    // Read current HRP position via the raw path so we can
                    // detect a failed remote read (returns false) rather than
                    // silently getting a zero-init Vec3 and computing a huge
                    // delta.
                    Vec3 hrpPos{};
                    if (!mem.readRaw(rp + Offsets::Primitive::Position, &hrpPos, sizeof(hrpPos))) return;
                    if (hrpPos.zero()) return;
                    if (!std::isfinite(hrpPos.x) || !std::isfinite(hrpPos.y) || !std::isfinite(hrpPos.z)) return;

                    // Cap teleport magnitude. Rivals maps are up to ~2000
                    // studs across, and a legit strafe step is single-digit
                    // studs, so a delta over 3000 means the read is bogus.
                    // The old 500-stud cap was blocking every legit teleport
                    // whenever the user was more than 500 studs from the
                    // target (common on the bigger maps) — which is exactly
                    // the "tp to character doesn't work" report.
                    Vec3 delta = orbit - hrpPos;
                    float dmag2 = delta.x * delta.x + delta.y * delta.y + delta.z * delta.z;
                    if (dmag2 > (3000.f * 3000.f)) return;

                    mem.write<Vec3>(rp + Offsets::Primitive::Position,               orbit);
                    mem.write<Vec3>(rp + Offsets::Primitive::AssemblyLinearVelocity,  Vec3{});
                    mem.write<Vec3>(rp + Offsets::Primitive::AssemblyAngularVelocity, Vec3{});
                }
                flyDrivingPlatformStand = true;
            }
        }

        // ── Aim: rotate camera toward target's head via SendInput ───────
        //
        //  Previous rev had two bugs that together produced the "first
        //  person spins insanely and fires in every direction" behaviour:
        //
        //    1. factor was 0.6, no step clamp. When the target was at the
        //       edge of the viewport (behind us, on-screen at the edge),
        //       dx/dy were half the viewport width. 0.6 of that in one
        //       SendInput overshoots the target hard, camera whips past,
        //       target is now on the opposite edge, next tick whips back.
        //       Camera oscillates faster than physics can settle → spin.
        //
        //    2. keepFiring() clicked LMB regardless of whether the reticle
        //       was on target. Combined with the spin, LMB fires happen
        //       while pointing in every direction → shots go everywhere.
        //
        //  Fix: cap dx/dy magnitude to a fraction of the viewport per
        //  tick so we never whip past, and only fire while the reticle
        //  is close to the target on screen.
        bool onTarget = false;
        {
            const PartInfo* head = findPart(*target, 0);
            Vec3 aimAt = head ? head->position : target->rootPos;
            Vec2 aimScreen;
            if (worldToScreen(aimAt, cam.position, cam.rotation, cam.fov, cam.viewport, aimScreen)) {
                Vec2 center = { cam.viewport.x * 0.5f, cam.viewport.y * 0.5f };
                float dx = aimScreen.x - center.x;
                float dy = aimScreen.y - center.y;
                float dist2px = std::sqrt(dx * dx + dy * dy);

                // Snap factor. 0.35 lands on target in ~3 ticks without
                // overshooting on the edge case above.
                constexpr float FACTOR = 0.35f;
                float stepX = dx * FACTOR;
                float stepY = dy * FACTOR;

                // Hard clamp: never move more than 25% of the viewport in
                // one tick. This is the anti-spin guard — even if dx or dy
                // is huge (target across the whole screen), we take multiple
                // ticks to swing there instead of overshooting in one.
                float maxStep = cam.viewport.x * 0.25f;
                if (stepX >  maxStep) stepX =  maxStep;
                if (stepX < -maxStep) stepX = -maxStep;
                if (stepY >  maxStep) stepY =  maxStep;
                if (stepY < -maxStep) stepY = -maxStep;

                remX += stepX;
                remY += stepY;
                int mx = static_cast<int>(remX);
                int my = static_cast<int>(remY);
                if (mx || my) {
                    Mouse::move(mx, my);
                    remX -= mx;
                    remY -= my;
                }

                // "Reticle is on target" means the projected head pixel is
                // within a small radius of screen center. Threshold scales
                // with viewport so it works on 1080p and 1440p equally.
                float onTargetPx = cam.viewport.x * 0.08f;   // ~150 px @ 1080p
                onTarget = (dist2px < onTargetPx);
            }
        }

        // ── Auto-fire ONLY when reticle is actually on the target ───────
        //     Firing while the camera is still swinging into position is
        //     what produced the "shooting in random directions" pattern.
        if (onTarget) keepFiring(now);
    }

    // Called from tick() to auto-fire while target is alive. Interval is in
    // milliseconds between LMB clicks — a floor of 1 ms keeps GetTickCount's
    // resolution honest.
    void keepFiring(DWORD now) {
        DWORD interval = static_cast<DWORD>(cfg.rage.fireRate);
        if (interval < 1) interval = 1;
        if (now - lastFire >= interval) {
            Mouse::clickKey(VK_LBUTTON);
            lastFire = now;
        }
    }

    // Called when focus leaves the game or ragebot is toggled off. Restores
    // PlatformStand ONLY if we're the one driving it — otherwise fly (which
    // also toggles PlatformStand) will get its state ripped out mid-run.
    void suspend() {
        if (!flyDrivingPlatformStand) return;
        if (cfg.misc.fly) {
            // Fly is still on; movement.tick() will keep PlatformStand true.
            flyDrivingPlatformStand = false;
            return;
        }
        uintptr_t hum = validHumanoid();
        if (hum) mem.write<bool>(hum + Offsets::Humanoid::PlatformStand, false);
        flyDrivingPlatformStand = false;
    }

    // Whether the caller (aimbot) should defer to us this tick. True only when
    // we're actively locked on a live target and enabled — matches when tick()
    // actually issues Mouse::move calls.
    bool activelyAiming(const std::vector<PlayerInfo>& players) const {
        if (!cfg.rage.enabled || !targetInstance) return false;
        for (auto& p : players)
            if (p.instance == targetInstance) return p.alive;
        return false;
    }

private:
    float remX = 0.f, remY = 0.f;
    DWORD lastFire = 0;
    bool  flyDrivingPlatformStand = false;

    void setLock(const PlayerInfo* p) {
        targetInstance = p->instance;
        targetName     = p->name;
        lastTargetName = p->name;
        lastSeen       = GetTickCount();
        lastKnownPos   = p->rootPos;
    }

    void clearLock() {
        targetInstance = 0;
        targetName.clear();
        // lastTargetName is intentionally preserved for the status panel.
    }

    static const PlayerInfo* pickNearestCrosshair(const std::vector<PlayerInfo>& players, const CamData& cam) {
        Vec2 center = { cam.viewport.x * 0.5f, cam.viewport.y * 0.5f };
        const PlayerInfo* best = nullptr;
        float bestDist = 1e9f;
        for (auto& p : players) {
            if (!p.alive) continue;
            const PartInfo* head = findPart(p, 0);
            if (!head || !head->visible) continue;
            float d = head->screen.dist(center);
            if (d < bestDist) { bestDist = d; best = &p; }
        }
        return best;
    }

    // Same pattern movement.hpp uses: cross-check the cached humanoid still
    // belongs to the current character before writing to it. rbx.local's
    // pointer cache refreshes on a ~1.5 s timer, so on respawn it briefly
    // returns a freed humanoid — writing to that crashes Roblox within
    // seconds.
    static uintptr_t validHumanoid() {
        uintptr_t hum = rbx.local.humanoid;
        uintptr_t chr = rbx.local.character;
        if (!hum || !chr) return 0;
        uintptr_t parent = mem.read<uintptr_t>(hum + Offsets::Instance::Parent);
        return parent == chr ? hum : 0;
    }

    // Always re-derive the root primitive from the live (validated) humanoid.
    // A valid humanoid whose HRP has since been re-created still has a stale
    // rbx.local.rootPrim.
    static uintptr_t validRootPrim(uintptr_t hum) {
        uintptr_t hrp = mem.read<uintptr_t>(hum + Offsets::Humanoid::HumanoidRootPart);
        if (!hrp) return 0;
        return mem.read<uintptr_t>(hrp + Offsets::BasePart::Primitive);
    }
};

inline Rage rage;
