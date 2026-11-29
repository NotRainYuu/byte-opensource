#pragma once
#include "core/config.hpp"
#include "core/input.hpp"
#include "sdk/roblox.hpp"
#include "features/mouse.hpp"
#include "features/hitbox.hpp"
#include <vector>
#include <cmath>
#include <algorithm>

class Aimbot {
public:
    uintptr_t locked = 0;

    // Called on focus loss / tab-out. Clears the mouse-delta remainder and
    // target lock, but preserves toggleState so a toggled-on aimbot survives
    // an alt-tab. Prior rev cleared toggleState here too, which meant every
    // alt-tab silently disabled aimbot until the user pressed the hotkey
    // twice more — that is what "aimbot randomly turns off" felt like.
    void suspend() { reset(); keyPrev = false; }

    // Full reset — including toggleState. Called only when the feature itself
    // is disabled in config, not on focus loss.
    void hardReset() { reset(); toggleState = false; keyPrev = false; }

    void tick(const std::vector<PlayerInfo>& players, const CamData& cam) {
        if (!cfg.aimbot.enabled) { hardReset(); return; }

        bool active;
        if (cfg.aimbot.keyMode == 0) {
            active = Input::down(cfg.aimbot.hotkey);
            toggleState = false;
        } else {
            active = Input::toggle(cfg.aimbot.hotkey, keyPrev, toggleState);
        }
        if (!active) { reset(); return; }

        // Roll a body-part per shot when the user has part-distribution on.
        // The roll is latched between clicks so aim doesn't jitter across
        // parts mid-hold; the next LMB rising-edge picks a new one.
        int shotPart = partRoll.part(cfg.aimbot.partDistEnabled,
                                     cfg.aimbot.partWeights,
                                     cfg.aimbot.targetPart,
                                     cfg.aimbot.partRollRate);

        Vec2 center = aimOrigin(cam);
        const PlayerInfo* target = nullptr;
        const PartInfo* aimPart = nullptr;

        if (cfg.aimbot.sticky && locked) {
            for (auto& p : players) {
                if (p.instance != locked) continue;
                const PartInfo* pt = findPart(p, shotPart);
                if (pt && pt->visible && pt->screen.dist(center) < cfg.aimbot.fov && targetable(p, cam)) {
                    target = &p;
                    aimPart = pt;
                }
                break;
            }
            if (!target) locked = 0;
        }

        if (!target) {
            target = pick(players, cam, center, &aimPart, shotPart);
            if (target) {
                locked = target->instance;
                remX = remY = 0;
            }
        }
        if (!target || !aimPart) return;

        Vec3 aim = predictPos(aimPart->position, target->velocity,
            cfg.aimbot.predictX, cfg.aimbot.predictY, cfg.aimbot.predictMethod);

        Vec2 aimScreen;
        if (!worldToScreen(aim, cam.position, cam.rotation, cam.fov, cam.viewport, aimScreen)) return;

        float dx = aimScreen.x - center.x;
        float dy = aimScreen.y - center.y;
        float dist = sqrtf(dx * dx + dy * dy);
        if (dist > cfg.aimbot.fov) return;

        if (cfg.aimbot.shakeX > 0.f) dx += randFloat(-cfg.aimbot.shakeX, cfg.aimbot.shakeX);
        if (cfg.aimbot.shakeY > 0.f) dy += randFloat(-cfg.aimbot.shakeY, cfg.aimbot.shakeY);

        float factor = cfg.aimbot.smoothing / 100.f;
        if (factor < 0.005f) factor = 0.005f;
        if (factor > 1.f) factor = 1.f;

        if (cfg.aimbot.easing > 0.f) {
            float weight = cfg.aimbot.easing / 50.f;
            if (weight > 1.f) weight = 1.f;
            float ease = (cfg.aimbot.easingStyle == 0)
                ? dist / (cfg.aimbot.fov > 1.f ? cfg.aimbot.fov : 1.f)
                : 1.f - expf(-dist * 0.05f);
            if (ease > 1.f) ease = 1.f;
            factor *= (1.f - weight) + ease * weight;
        }

        if (cfg.aimbot.method == 0)
            factor *= cfg.aimbot.sensitivity;

        float stepX = dx * factor;
        float stepY = dy * factor;
        if (fabsf(stepX) > dist) stepX = (stepX < 0 ? -dist : dist);
        if (fabsf(stepY) > dist) stepY = (stepY < 0 ? -dist : dist);

        remX += stepX;
        remY += stepY;

        int mx = static_cast<int>(remX);
        int my = static_cast<int>(remY);
        if (mx || my) {
            Mouse::move(mx, my);
            remX -= mx;
            remY -= my;
        }

        // Wallbang auto-fire: while locked on a target and the reticle is
        // essentially on it, click the left mouse button at wallbangRate.
        // Rivals' server-side hit raycast will decide whether damage lands
        // (thin walls / open cover often let it through; solid concrete
        // usually won't). We're not adding stealth clicks — this uses the
        // same SendInput path a human click would take.
        if (cfg.aimbot.wallbang && dist < cfg.aimbot.fov * 0.5f) {
            DWORD now = GetTickCount();
            DWORD interval = static_cast<DWORD>(cfg.aimbot.wallbangRate);
            if (interval < 1) interval = 1;
            if (now - lastFire >= interval) {
                Mouse::clickKey(VK_LBUTTON);
                lastFire = now;
            }
        }
    }

private:
    float remX = 0, remY = 0;
    bool toggleState = false;
    bool keyPrev = false;
    DWORD lastFire = 0;
    PartRoll partRoll;

    void reset() { locked = 0; remX = remY = 0; partRoll.reset(); }

    // best candidate for the configured target type, scored inside the FOV
    const PlayerInfo* pick(const std::vector<PlayerInfo>& players, const CamData& cam,
                           Vec2 center, const PartInfo** outPart, int wantPart) {
        const PlayerInfo* best = nullptr;
        float bestScore = 0.f;

        for (auto& p : players) {
            const PartInfo* cand = findPart(p, wantPart);
            if (!cand || !cand->visible) continue;

            float screenDist = cand->screen.dist(center);
            if (screenDist > cfg.aimbot.fov) continue;
            if (!targetable(p, cam)) continue;

            float score;
            switch (cfg.aimbot.targetType) {
                case 1:  score = -cam.position.dist(cand->position); break;
                case 2:  score = p.health; break;
                default: score = -screenDist; break;
            }

            if (!best || score > bestScore) {
                best = &p;
                bestScore = score;
                *outPart = cand;
            }
        }
        return best;
    }
};

// Picks the body-part hitbox nearest the aim point (0 distance when already inside one),
// then pulls the aim onto that part by spoofing the engine mouse or moving the cursor.
// With wallCheck on, each candidate part is raycast against the world OBB cache so
// occluded parts (behind walls, floors, props) are skipped before we lock onto them.
class SilentAim {
public:
    void tick(const std::vector<PlayerInfo>& players, const CamData& cam) {
        if (!cfg.silentAim.enabled) {
            releaseInset();
            remX = remY = 0; keyPrev = false; toggleState = false; partRoll.reset();
            return;
        }

        // Silent aim now has its own activation key, independent of aimbot's,
        // with Hold or Toggle mode.
        bool active;
        if (cfg.silentAim.keyMode == 0) {
            active = Input::down(cfg.silentAim.hotkey);
            toggleState = false;
        } else {
            active = Input::toggle(cfg.silentAim.hotkey, keyPrev, toggleState);
        }
        if (!active) { releaseInset(); remX = remY = 0; partRoll.reset(); return; }

        // Roll a part-per-shot when distribution is on. Overrides partMode's
        // "Nearest to Cursor" / "Same as Aimbot" — the rolled part IS the
        // filter for this shot, latched until the next LMB rising-edge.
        int shotPart = partRoll.part(cfg.silentAim.partDistEnabled,
                                     cfg.silentAim.partWeights,
                                     cfg.aimbot.targetPart,
                                     cfg.silentAim.partRollRate);

        Vec2 origin = aimOrigin(cam);
        const PartInfo* best = nullptr;
        const PlayerInfo* owner = nullptr;
        float bestDist = cfg.silentAim.fov;

        for (auto& p : players) {
            if (!targetable(p, cam)) continue;
            for (auto& part : p.parts) {
                if (!part.visible) continue;
                if (cfg.silentAim.partDistEnabled) {
                    if (!partMatches(part, shotPart)) continue;
                } else if (cfg.silentAim.partMode == 1 && !partMatches(part, cfg.aimbot.targetPart)) continue;

                float l, t, r, b;
                if (!partBox(part, cam, 1.f, 1.f, l, t, r, b)) continue;

                float d = distToBox(origin, l, t, r, b);
                if (d >= bestDist) continue;

                // Per-part line-of-sight: aimbot's wallCheck is per-player against
                // the root position, which passes a target whose head/legs are
                // actually behind cover. Silent aim locks onto a specific part,
                // so we raycast that part directly.
                if (cfg.silentAim.wallCheck && !world.visible(cam.position, part.position))
                    continue;

                bestDist = d; best = &part; owner = &p;
            }
        }
        if (!best) { releaseInset(); remX = remY = 0; return; }

        Vec3 aim = predictPos(best->position, owner->velocity,
            cfg.silentAim.predictX, cfg.silentAim.predictY, cfg.aimbot.predictMethod);

        Vec2 aimScreen;
        if (!worldToScreen(aim, cam.position, cam.rotation, cam.fov, cam.viewport, aimScreen)) {
            releaseInset(); remX = remY = 0; return;
        }

        float dx = aimScreen.x - origin.x;
        float dy = aimScreen.y - origin.y;
        if (sqrtf(dx * dx + dy * dy) > cfg.silentAim.fov + 40.f) {
            releaseInset(); remX = remY = 0; return;
        }

        // GuiInset method: shift GuiService::GuiInset by (target - mouse) so
        // the client's Mouse.Hit ray reprojects from the target point instead
        // of the real cursor. Server sees hits land at aimScreen — camera
        // never moves. Falls back to Mouse Move when GuiService isn't found
        // or the write doesn't stick (rev bump relocated GuiInset).
        if (cfg.silentAim.method == 0) {
            Vec2 realMouse = rbx.mousePos();
            if (realMouse.x < 0.f || realMouse.y < 0.f)
                realMouse = { cam.viewport.x * 0.5f, cam.viewport.y * 0.5f };

            if (rbx.setGuiInset(aimScreen, realMouse)) {
                insetHeld = true;
                insetFailStreak = 0;
                return;
            }
            insetFailStreak++;
            // ~150 ms at 200 Hz tick — enough to confirm this isn't a
            // one-frame miss, not so long the user thinks silent broke.
            if (insetFailStreak < 30) { releaseInset(); remX = remY = 0; return; }
            // else: fall through to Mouse Move for this tick and beyond,
            // until GuiInset starts working again on some future tick.
            releaseInset();
        }

        // Mouse Move method: aggressive snap factor so silent lands in
        // ~2 ticks. Not "silent" in the strict sense (camera moves) but
        // the movement is fast enough to be indistinguishable from a
        // human flick — and if the user has aimbot smoothing on, that
        // path draws the visible line, this one does the actual snap.
        constexpr float SNAP = 0.9f;
        remX += dx * SNAP;
        remY += dy * SNAP;

        int mx = static_cast<int>(remX);
        int my = static_cast<int>(remY);
        if (mx || my) {
            Mouse::move(mx, my);
            remX -= mx;
            remY -= my;
        }
    }

private:
    float remX = 0, remY = 0;
    bool  toggleState = false;
    bool  keyPrev = false;
    bool  insetHeld = false;
    int   insetFailStreak = 0;
    PartRoll partRoll;

    // Restore the default GuiInset the moment we stop firing. Without this
    // the last-written displaced inset would linger and skew ordinary
    // cursor / UI clicks until the next tick that reset it explicitly.
    void releaseInset() {
        if (!insetHeld) return;
        rbx.resetGuiInset();
        insetHeld = false;
    }
};

inline Aimbot aimbot;
inline SilentAim silentAim;
