#pragma once
#include "core/config.hpp"
#include "sdk/roblox.hpp"
#include <Windows.h>
#include <cmath>
#include <vector>

// Local-character tweaks driven by direct Humanoid & Primitive writes.
//
// EVERY write here goes through validHumanoid() / validRootPrim() first.
// Roblox frees the old humanoid + primitives the instant a character respawns
// or the player is teleported, and rbx.local's cache lags one refresh behind
// (~1.5 s). Writing to those freed pointers is what was crashing Roblox after
// a few seconds AND was producing the "teleport up, fall down" loop — every
// respawn we'd blast the old pointer with fresh writes until the cache
// refreshed and picked up the new HRP. Re-deriving the root primitive from
// the live humanoid each tick removes both problems.
class Movement {
public:
    void tick() {
        uintptr_t hum      = validHumanoid();
        uintptr_t rootPrim = hum ? validRootPrim(hum) : 0;
        uintptr_t cam      = rbx.camera;
        uintptr_t charInst = hum ? rbx.local.character : 0;

        // Speed hack
        if (cfg.misc.speedWalk && hum) {
            writeWalkSpeed(hum, cfg.misc.walkSpeed);
            speedApplied = true;
        } else if (speedApplied) {
            if (hum) writeWalkSpeed(hum, DEFAULT_WALKSPEED);
            speedApplied = false;
        }

        // FOV changer (Roblox stores Camera FOV in radians)
        if (cfg.misc.fovChanger && cam) {
            float radFov = cfg.misc.customFov * (3.1415926535f / 180.f);
            mem.write(cam + Offsets::Camera::FieldOfView, radFov);
            fovApplied = true;
        } else if (fovApplied) {
            if (cam) mem.write(cam + Offsets::Camera::FieldOfView, DEFAULT_FOV * (3.1415926535f / 180.f));
            fovApplied = false;
        }

        // Noclip: Turn off CanCollide (bit 3) on ALL parts of local character
        if (cfg.misc.noclip && charInst) {
            for (auto part : rbx.children(charInst)) {
                uintptr_t prim = primitiveOf(part);
                if (prim) {
                    BYTE flags = mem.read<BYTE>(prim + Offsets::Primitive::Flags);
                    if (flags & 0x8) { // CanCollide bit is set
                        mem.write<BYTE>(prim + Offsets::Primitive::Flags, flags & ~0x8);
                    }
                }
            }
            noclipApplied = true;
        } else if (noclipApplied) {
            if (charInst) {
                for (auto part : rbx.children(charInst)) {
                    uintptr_t prim = primitiveOf(part);
                    if (prim) {
                        BYTE flags = mem.read<BYTE>(prim + Offsets::Primitive::Flags);
                        mem.write<BYTE>(prim + Offsets::Primitive::Flags, flags | 0x8);
                    }
                }
            }
            noclipApplied = false;
        }

        // Fly — byte2's method (PlatformStand + assembly velocity across every
        // character primitive), hardened with two things that stop it from
        // crashing after several minutes:
        //
        //   (a) validHumanoid() gate — the freed-humanoid write on respawn is
        //       the root cause of the "several minutes then crash" pattern.
        //       Rbx.local's cache TTL is 1.5 s; without the parent-check
        //       gate we blast PlatformStand into a dangling pointer every
        //       respawn and the Roblox client eventually blows up.
        //   (b) Cached per-character primitive list — enumerating character
        //       children costs ~20 remote reads per tick, and at 1000 Hz that
        //       is 20k reads/sec against Roblox memory. Byfron heuristics
        //       notice sustained read floods; caching cuts it to one
        //       enumeration per second (or when the character pointer flips
        //       on respawn). Massive stealth win.
        //
        // In games with custom character controllers (Rivals is one) the
        // controller keeps trying to reset assembly velocity on its own tick.
        // Hitting *every* primitive with the same velocity value every tick
        // out-races the controller so movement is continuous instead of the
        // "jump a bit then stop" you were seeing.
        const Vec3 zero{ 0.f, 0.f, 0.f };
        if (cfg.misc.fly && hum && rootPrim && charInst) {
            // Cache the character part list to avoid a memory-read flood
            // every tick. Rebuild on character change (respawn) or every 1s.
            static uintptr_t cachedChar = 0;
            static std::vector<uintptr_t> partPrims;
            static DWORD lastPartCache = 0;
            DWORD now = GetTickCount();
            if (charInst != cachedChar || now - lastPartCache > 1000) {
                cachedChar = charInst;
                lastPartCache = now;
                partPrims.clear();
                for (auto part : rbx.children(charInst)) {
                    uintptr_t prim = primitiveOf(part);
                    if (prim) partPrims.push_back(prim);
                }
            }

            // Sustain PlatformStand + neutralise MoveDirection. In games with
            // custom character controllers (Rivals) the controller reads
            // MoveDirection every physics tick and computes its own velocity
            // from it — if we don't null it, the controller pushes back
            // against our fly velocity every ~16 ms and the whole thing
            // feels sluggish / stuttery. Zeroing MoveDirection makes the
            // controller give up trying to walk us anywhere, so our velocity
            // writes are the only thing driving motion.
            mem.write<bool>(hum + Offsets::Humanoid::PlatformStand, true);
            mem.write<Vec3>(hum + Offsets::Humanoid::MoveDirection,  zero);

            CamData cData = rbx.readCamera();
            Vec3 forward = { -cData.rotation.m[0][2], -cData.rotation.m[1][2], -cData.rotation.m[2][2] };
            Vec3 right   = {  cData.rotation.m[0][0],  cData.rotation.m[1][0],  cData.rotation.m[2][0] };

            Vec3 moveDir{ 0.f, 0.f, 0.f };
            if (GetAsyncKeyState('W')       & 0x8000) moveDir = moveDir + forward;
            if (GetAsyncKeyState('S')       & 0x8000) moveDir = moveDir - forward;
            if (GetAsyncKeyState('D')       & 0x8000) moveDir = moveDir + right;
            if (GetAsyncKeyState('A')       & 0x8000) moveDir = moveDir - right;
            if (GetAsyncKeyState(VK_SPACE)  & 0x8000) moveDir.y += 1.f;
            if ((GetAsyncKeyState(VK_LSHIFT) & 0x8000) || (GetAsyncKeyState(VK_CONTROL) & 0x8000)) moveDir.y -= 1.f;

            float len = std::sqrt(moveDir.x * moveDir.x + moveDir.y * moveDir.y + moveDir.z * moveDir.z);
            Vec3 flyVel = zero;
            if (len > 0.01f) flyVel = moveDir * (cfg.misc.flySpeed / len);
            // Idle → flyVel is zero on every part → nothing moves, character
            // stays exactly where PlatformStand parked it. Release W and you
            // stop within one tick (5 ms), no coasting.

            // Blast velocity + angular velocity across every primitive. Doing
            // both on every part (not just root) is what stops the "flings a
            // bit then jitters" pattern in Rivals — the controller was
            // torquing individual limbs even while the root was zeroed.
            for (auto prim : partPrims) {
                mem.write<Vec3>(prim + Offsets::Primitive::AssemblyLinearVelocity,  flyVel);
                mem.write<Vec3>(prim + Offsets::Primitive::AssemblyAngularVelocity, zero);
            }

            flyApplied = true;
        } else if (flyApplied) {
            if (hum) mem.write<bool>(hum + Offsets::Humanoid::PlatformStand, false);
            flyApplied = false;
        }

        // Infinite Jump: fresh upward impulse on each Space press, XZ preserved.
        // The previous version also wrote HumanoidStateID = 3 — that put the
        // state machine into a state where the sim promptly re-zeroed our
        // velocity write, which is why jumps never actually happened. Just
        // asking Humanoid.Jump = true is enough to satisfy animations and
        // server-side jump checks.
        if (cfg.misc.infJump && !cfg.misc.fly && hum) {
            uintptr_t rp = rootPrim;
            if (!rp && rbx.local.hrp) rp = primitiveOf(rbx.local.hrp);

            static bool spacePrev = false;
            bool spaceDown = (GetAsyncKeyState(VK_SPACE) & 0x8000) != 0;
            if (spaceDown && !spacePrev) {
                constexpr float IMPULSE = 55.f;   // ≈ standard 7-stud jump height under g=196

                if (rp) {
                    Vec3 vel = mem.read<Vec3>(rp + Offsets::Primitive::AssemblyLinearVelocity);
                    vel.y = IMPULSE;
                    mem.write<Vec3>(rp + Offsets::Primitive::AssemblyLinearVelocity, vel);
                }
                if (charInst) {
                    for (auto part : rbx.children(charInst)) {
                        uintptr_t prim = primitiveOf(part);
                        if (!prim || prim == rp) continue;
                        Vec3 vel = mem.read<Vec3>(prim + Offsets::Primitive::AssemblyLinearVelocity);
                        vel.y = IMPULSE;
                        mem.write<Vec3>(prim + Offsets::Primitive::AssemblyLinearVelocity, vel);
                    }
                }
                mem.write<bool>(hum + Offsets::Humanoid::Jump, true);
            }
            spacePrev = spaceDown;
            infJumpApplied = true;
        } else if (infJumpApplied) {
            infJumpApplied = false;
        }
    }

    void suspend() {
        uintptr_t hum = validHumanoid();
        if (speedApplied && hum) writeWalkSpeed(hum, DEFAULT_WALKSPEED);
        speedApplied = false;

        if (fovApplied && rbx.camera) mem.write(rbx.camera + Offsets::Camera::FieldOfView, DEFAULT_FOV * (3.1415926535f / 180.f));
        fovApplied = false;

        if (noclipApplied && rbx.local.character) {
            for (auto part : rbx.children(rbx.local.character)) {
                uintptr_t prim = primitiveOf(part);
                if (prim) {
                    BYTE flags = mem.read<BYTE>(prim + Offsets::Primitive::Flags);
                    mem.write<BYTE>(prim + Offsets::Primitive::Flags, flags | 0x8);
                }
            }
        }
        noclipApplied = false;

        if (flyApplied && hum) mem.write<bool>(hum + Offsets::Humanoid::PlatformStand, false);
        flyApplied = false;
        infJumpApplied = false;
    }

private:
    static constexpr float DEFAULT_WALKSPEED = 16.f;
    static constexpr float DEFAULT_FOV = 70.f;

    bool speedApplied = false;
    bool fovApplied = false;
    bool noclipApplied = false;
    bool flyApplied = false;
    bool infJumpApplied = false;

    static uintptr_t primitiveOf(uintptr_t part) {
        if (!part) return 0;
        return mem.read<uintptr_t>(part + Offsets::BasePart::Primitive);
    }

    static void writeWalkSpeed(uintptr_t humanoid, float v) {
        mem.write(humanoid + Offsets::Humanoid::Walkspeed, v);
        mem.write(humanoid + Offsets::Humanoid::WalkspeedCheck, v);
    }

    // Cross-check the cached humanoid still belongs to the local character.
    // rbx.local's cache refreshes on a ~1.5 s timer, so on respawn the pointer
    // it holds is briefly stale — writing to it crashes Roblox within seconds
    // and ragdolls the character in between. Reading Humanoid.Parent and
    // comparing to the character pointer is enough to catch that window.
    static uintptr_t validHumanoid() {
        uintptr_t hum = rbx.local.humanoid;
        uintptr_t chr = rbx.local.character;
        if (!hum || !chr) return 0;
        uintptr_t parent = mem.read<uintptr_t>(hum + Offsets::Instance::Parent);
        return parent == chr ? hum : 0;
    }

    // Always re-derive the root primitive from the live (validated) humanoid,
    // so we can't accidentally push velocity to a freed primitive. This is the
    // second half of the fix — a valid humanoid whose HRP has since been
    // re-created still has a stale rbx.local.rootPrim.
    static uintptr_t validRootPrim(uintptr_t hum) {
        uintptr_t hrp = mem.read<uintptr_t>(hum + Offsets::Humanoid::HumanoidRootPart);
        if (!hrp) return 0;
        return mem.read<uintptr_t>(hrp + Offsets::BasePart::Primitive);
    }
};

inline Movement movement;
