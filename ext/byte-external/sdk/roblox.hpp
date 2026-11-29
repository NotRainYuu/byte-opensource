#pragma once
#include "core/offsets.hpp"
#include "core/memory.hpp"
#include "core/config.hpp"
#include "core/log.hpp"
#include "sdk/math.hpp"
#include <string>
#include <string_view>
#include <vector>
#include <unordered_map>

// name points at static storage, so PartInfo stays trivially copyable
struct PartInfo {
    std::string_view name;
    Vec3 position;
    Mat3 rotation;
    Vec3 size;
    Vec2 screen;
    bool visible = false;
};

struct PlayerInfo {
    uintptr_t instance = 0;
    uintptr_t character = 0;
    std::string name;
    int teamColor = 0;
    float health = 0;
    float maxHealth = 0;
    bool alive = false;
    bool knocked = false;
    Vec3 rootPos;
    Vec3 velocity;
    std::vector<PartInfo> parts;
};

struct CamData {
    Vec3 position;
    Mat3 rotation;
    float fov = 70.f;
    Vec2 viewport;
};

struct LocalInfo {
    uintptr_t character = 0;
    uintptr_t humanoid = 0;
    uintptr_t hrp = 0;
    uintptr_t rootPrim = 0;
    std::string tool;
};

// rotation and position are adjacent in a Primitive, so both come from one read
struct PrimXform {
    Mat3 rotation;
    Vec3 position;
};
static_assert(sizeof(PrimXform) == 48);
static_assert(Offsets::Primitive::Position == Offsets::Primitive::Rotation + sizeof(Mat3));

inline const char* R15[] = {
    "Head", "UpperTorso", "LowerTorso", "HumanoidRootPart",
    "LeftUpperArm", "LeftLowerArm", "LeftHand",
    "RightUpperArm", "RightLowerArm", "RightHand",
    "LeftUpperLeg", "LeftLowerLeg", "LeftFoot",
    "RightUpperLeg", "RightLowerLeg", "RightFoot"
};

inline const char* R6[] = {
    "Head", "Torso", "HumanoidRootPart",
    "Left Arm", "Right Arm", "Left Leg", "Right Leg"
};

inline const char* canonPart(const std::string& n) {
    for (auto p : R15) if (n == p) return p;
    for (auto p : R6)  if (n == p) return p;
    return nullptr;
}

// menu part index -> R15 name (R6 aliases are resolved in partMatches)
inline std::string_view partName(int idx) {
    static const char* names[] = {
        "Head", "UpperTorso", "LowerTorso", "HumanoidRootPart",
        "LeftUpperArm", "RightUpperArm",
        "LeftLowerArm", "RightLowerArm",
        "LeftHand", "RightHand",
        "LeftUpperLeg", "RightUpperLeg",
        "LeftLowerLeg", "RightLowerLeg",
        "LeftFoot", "RightFoot"
    };
    if (idx >= 0 && idx < 16) return names[idx];
    return "Head";
}

inline bool isPartClass(const std::string& cls) {
    return cls == "Part" || cls == "MeshPart" || cls == "WedgePart" || cls == "CornerWedgePart" ||
           cls == "UnionOperation" || cls == "TrussPart";
}

class Roblox {
public:
    uintptr_t dataModel = 0;
    uintptr_t workspace = 0;
    uintptr_t players = 0;
    uintptr_t localPlayer = 0;
    uintptr_t camera = 0;
    uintptr_t mouseService = 0;
    uintptr_t guiService = 0;
    LocalInfo local;

    bool init(bool verbose = false) {
        reset();

        uintptr_t fake = mem.read<uintptr_t>(mem.baseAddress + Offsets::FakeDataModel::Pointer);
        if (!fake) {
            if (verbose) Log::warn("FakeDataModel is null (not in game?)");
            return false;
        }

        dataModel = mem.read<uintptr_t>(fake + Offsets::FakeDataModel::RealDataModel);
        if (!dataModel) {
            if (verbose) Log::warn("RealDataModel is null");
            return false;
        }

        workspace = mem.read<uintptr_t>(dataModel + Offsets::DataModel::Workspace);
        if (!workspace) {
            if (verbose) Log::warn("Workspace is null");
            return false;
        }

        players = findChild(dataModel, "Players");
        if (!players) players = childOfClass(dataModel, "Players");
        if (!players) {
            if (verbose) Log::warn("Players service not found");
            return false;
        }

        localPlayer = mem.read<uintptr_t>(players + Offsets::Player::LocalPlayer);
        if (!localPlayer) {
            if (verbose) Log::warn("(join a game first)");
            return false;
        }

        camera = mem.read<uintptr_t>(workspace + Offsets::Workspace::CurrentCamera);
        if (!camera) {
            if (verbose) Log::warn("Camera is null");
            return false;
        }

        mouseService = childOfClass(dataModel, "MouseService");
        if (verbose && !mouseService) Log::warn("MouseService not found (silent memory mode unavailable)");

        guiService = childOfClass(dataModel, "GuiService");
        if (verbose && !guiService) Log::warn("GuiService not found (silent GuiInset mode unavailable)");
        return true;
    }

    void reset() {
        dataModel = workspace = players = localPlayer = camera = mouseService = guiService = 0;
        local = {};
        localStamp = 0;
        charCache.clear();
        nameCache.clear();
    }

    // false once the DataModel we bound to is gone (teleport, leave, disconnect)
    bool sessionValid() {
        if (!dataModel) return false;
        uintptr_t fake = mem.read<uintptr_t>(mem.baseAddress + Offsets::FakeDataModel::Pointer);
        uintptr_t real = fake ? mem.read<uintptr_t>(fake + Offsets::FakeDataModel::RealDataModel) : 0;
        if (real != dataModel) return false;
        return mem.read<uintptr_t>(players + Offsets::Player::LocalPlayer) == localPlayer;
    }

    CamData readCamera() {
        CamData c;
        camera = mem.read<uintptr_t>(workspace + Offsets::Workspace::CurrentCamera);
        if (!camera) return c;
        c.position = mem.read<Vec3>(camera + Offsets::Camera::Position);
        c.rotation = mem.read<Mat3>(camera + Offsets::Camera::Rotation);
        c.fov = mem.read<float>(camera + Offsets::Camera::FieldOfView);
        if (c.fov < 10.f) c.fov = c.fov * (180.f / PI);
        c.viewport = mem.read<Vec2>(camera + Offsets::Camera::ViewportSize);
        return c;
    }

    // Per-tick work is one transform read per cached part. The child walk, string reads
    // and part sizes are cached per character and refreshed on a slow interval.
    void readPlayers(const CamData& cam, std::vector<PlayerInfo>& out) {
        out.clear();
        kidsBuf.clear();
        children(players, kidsBuf);
        if (kidsBuf.empty()) return;

        int localTeam = mem.read<int>(localPlayer + Offsets::Player::TeamColor);
        DWORD now = GetTickCount();

        for (auto kid : kidsBuf) {
            if (kid == localPlayer) {
                refreshLocal(now);
                continue;
            }

            PlayerInfo p;
            p.instance = kid;
            p.name = playerName(kid);
            p.teamColor = mem.read<int>(kid + Offsets::Player::TeamColor);
            if (cfg.teamCheck && p.teamColor == localTeam && localTeam != 0) continue;

            p.character = mem.read<uintptr_t>(kid + Offsets::Player::ModelInstance);
            if (!p.character) continue;

            CachedChar& cc = charCache[p.character];
            cc.lastSeen = now;

            bool fresh = cc.stamp != 0 && (now - cc.stamp) < CACHE_TTL;
            if (!fresh && !buildCache(p.character, cc)) {
                cc.stamp = 0;
                continue;
            }

            p.health = mem.read<float>(cc.humanoid + Offsets::Humanoid::Health);
            p.maxHealth = mem.read<float>(cc.humanoid + Offsets::Humanoid::MaxHealth);
            p.alive = p.health > 0.f;
            if (cfg.aliveCheck && !p.alive) continue;

            p.knocked = cc.knock && mem.read<bool>(cc.knock + Offsets::Misc::Value);

            if (cc.rootPrim) {
                p.rootPos = mem.read<Vec3>(cc.rootPrim + Offsets::Primitive::Position);
                p.velocity = mem.read<Vec3>(cc.rootPrim + Offsets::Primitive::AssemblyLinearVelocity);
            }

            Vec3 sum;
            int valid = 0;
            p.parts.reserve(cc.parts.size());
            for (auto& cp : cc.parts) {
                PrimXform xf;
                if (!mem.readRaw(cp.prim + Offsets::Primitive::Rotation, &xf, sizeof(xf))) continue;
                if (xf.position.zero()) continue;

                PartInfo pi;
                pi.name = cp.name;
                pi.position = xf.position;
                pi.rotation = xf.rotation;
                pi.size = cp.size;
                pi.visible = worldToScreen(pi.position, cam.position, cam.rotation, cam.fov, cam.viewport, pi.screen);
                sum = sum + pi.position;
                valid++;
                p.parts.push_back(pi);
            }

            // nothing readable: the cached primitives are stale (respawn), rebuild next tick
            if (valid == 0) {
                cc.stamp = 0;
                continue;
            }

            if (p.rootPos.zero())
                p.rootPos = sum * (1.f / static_cast<float>(valid));

            out.push_back(std::move(p));
        }

        pruneCache(now);
    }

    // The engine tracks its virtual mouse on the current InputObject (behind a shared_ptr
    // that MouseService::InputObject2 points at). Silent aim writes to it; FOV / aimOrigin
    // read from it because the OS cursor is often locked to the screen center.
    //
    // Two slots (InputObject at 0xe0, InputObject2 at 0xf0) — the "hot" one
    // varies by Roblox rev. inputObject() returns the one that currently has
    // a valid pointer; setMousePos() writes to BOTH when they're both valid
    // so whichever the hit-raycast reads gets our value. This is what fixed
    // silent aim not landing in Rivals on the current client.
    uintptr_t inputObject() {
        if (!mouseService) mouseService = childOfClass(dataModel, "MouseService");
        if (!mouseService) return 0;
        uintptr_t input = mem.read<uintptr_t>(mouseService + Offsets::MouseService::InputObject2);
        if (!input || input == ~0ull)
            input = mem.read<uintptr_t>(mouseService + Offsets::MouseService::InputObject);
        return (input && input != ~0ull) ? input : 0;
    }

    // Write mouse position to every valid InputObject slot. Returns true when
    // at least one write landed on a live pointer — that's the caller's cue
    // that Memory-method silent aim can be considered working this tick.
    bool setMousePos(const Vec2& screen) {
        if (!mouseService) mouseService = childOfClass(dataModel, "MouseService");
        if (!mouseService) return false;
        uintptr_t a = mem.read<uintptr_t>(mouseService + Offsets::MouseService::InputObject);
        uintptr_t b = mem.read<uintptr_t>(mouseService + Offsets::MouseService::InputObject2);
        bool any = false;
        if (a && a != ~0ull) any |= mem.write<Vec2>(a + Offsets::MouseService::MousePosition, screen);
        if (b && b != ~0ull) any |= mem.write<Vec2>(b + Offsets::MouseService::MousePosition, screen);
        return any;
    }

    // Silent aim by GuiInset displacement.
    //
    // Roblox's client resolves Mouse.Hit / weapon rays by taking the raw
    // cursor viewport point and subtracting GuiService::GuiInset before
    // projecting through the camera. Writing an inset equal to
    //     (target.x - mouse.x, 58 + target.y - mouse.y)
    // therefore makes the ray originate from `target` instead of the real
    // cursor. The 58 pixel Y bias absorbs the default topbar offset the
    // engine applies on top of whatever GuiInset holds — matches the
    // canonical GuiInset SA formula. Camera does not move; fully silent.
    //
    // Returns false when GuiService can't be found or the write can't
    // land, which is the caller's cue to fall back to Mouse Move.
    bool setGuiInset(const Vec2& target, const Vec2& mouse) {
        if (!guiService) guiService = childOfClass(dataModel, "GuiService");
        if (!guiService) return false;
        Vec2 inset{ target.x - mouse.x, 58.f + target.y - mouse.y };
        return mem.write<Vec2>(guiService + Offsets::GuiService::GuiInset, inset);
    }

    // Restore the engine's default topbar inset. Called when silent aim
    // isn't firing this tick so the cursor / normal Mouse.Hit behaves
    // correctly. (0, 36) is Roblox's default when topbar is visible.
    void resetGuiInset() {
        if (!guiService) guiService = childOfClass(dataModel, "GuiService");
        if (!guiService) return;
        Vec2 def{ 0.f, 36.f };
        mem.write<Vec2>(guiService + Offsets::GuiService::GuiInset, def);
    }

    // Cached at ~GetTickCount granularity so all per-tick callers share one memory read.
    // Returns (-1, -1) when the engine mouse isn't available (no MouseService / null input).
    Vec2 mousePos() {
        DWORD now = GetTickCount();
        if (lastMouseStamp && now == lastMouseStamp) return lastMouse;

        Vec2 m{ -1.f, -1.f };
        uintptr_t input = inputObject();
        if (input) {
            m = mem.read<Vec2>(input + Offsets::MouseService::MousePosition);
            if (!std::isfinite(m.x) || !std::isfinite(m.y)) m = { -1.f, -1.f };
        }
        lastMouse = m;
        lastMouseStamp = now;
        return m;
    }

    void children(uintptr_t inst, std::vector<uintptr_t>& out) {
        uintptr_t container = mem.read<uintptr_t>(inst + Offsets::Instance::ChildrenStart);
        if (!container) return;

        uintptr_t start = mem.read<uintptr_t>(container);
        uintptr_t end = mem.read<uintptr_t>(container + Offsets::Instance::ChildrenEnd);
        if (!start || !end || end <= start) return;

        constexpr size_t STRIDE = 16;
        size_t count = (end - start) / STRIDE;
        if (count > 500) return;

        thread_local std::vector<uintptr_t> raw;
        raw.resize(count * 2);
        if (!mem.readRaw(start, raw.data(), count * STRIDE)) return;

        for (size_t i = 0; i < count; i++)
            if (raw[i * 2]) out.push_back(raw[i * 2]);
    }

    std::vector<uintptr_t> children(uintptr_t inst) {
        std::vector<uintptr_t> out;
        children(inst, out);
        return out;
    }

    std::string name(uintptr_t inst) {
        uintptr_t nc = mem.read<uintptr_t>(inst + Offsets::Instance::NameContainer);
        if (!nc) return "";
        return mem.readStdString(nc + Offsets::Instance::Name);
    }

    std::string className(uintptr_t inst) {
        uintptr_t cd = mem.read<uintptr_t>(inst + Offsets::Instance::ClassDescriptor);
        if (!cd) return "";
        uintptr_t np = mem.read<uintptr_t>(cd + Offsets::Instance::ClassName);
        if (!np) return "";
        return mem.readString(np, 64);
    }

    uintptr_t findChild(uintptr_t parent, const std::string& target) {
        for (auto c : children(parent))
            if (name(c) == target) return c;
        return 0;
    }

    uintptr_t childOfClass(uintptr_t parent, const std::string& cls) {
        for (auto c : children(parent))
            if (className(c) == cls) return c;
        return 0;
    }

private:
    static constexpr DWORD CACHE_TTL   = 1500;
    static constexpr DWORD CACHE_PRUNE = 5000;

    struct CachedPart {
        uintptr_t prim = 0;
        const char* name = nullptr;
        Vec3 size;
    };

    struct CachedChar {
        uintptr_t humanoid = 0;
        uintptr_t rootPrim = 0;
        uintptr_t knock = 0;
        std::vector<CachedPart> parts;
        DWORD stamp = 0;
        DWORD lastSeen = 0;
    };

    std::vector<uintptr_t> kidsBuf;
    std::unordered_map<uintptr_t, CachedChar> charCache;
    std::unordered_map<uintptr_t, std::string> nameCache;
    DWORD localStamp = 0;
    Vec2  lastMouse{ -1.f, -1.f };
    DWORD lastMouseStamp = 0;

    std::string playerName(uintptr_t kid) {
        auto it = nameCache.find(kid);
        if (it != nameCache.end()) return it->second;
        std::string n = name(kid);
        if (!n.empty()) nameCache[kid] = n;
        return n;
    }

    uintptr_t primitiveOf(uintptr_t part) {
        return mem.read<uintptr_t>(part + Offsets::BasePart::Primitive);
    }

    bool buildCache(uintptr_t character, CachedChar& cc) {
        cc.humanoid = childOfClass(character, "Humanoid");
        cc.rootPrim = 0;
        cc.knock = 0;
        cc.parts.clear();
        if (!cc.humanoid) return false;

        uintptr_t root = mem.read<uintptr_t>(cc.humanoid + Offsets::Humanoid::HumanoidRootPart);
        if (root) cc.rootPrim = primitiveOf(root);

        uintptr_t effects = findChild(character, "BodyEffects");
        if (effects) cc.knock = findChild(effects, "K.O");

        for (auto part : children(character)) {
            const char* n = canonPart(name(part));
            if (!n) continue;

            std::string cls = className(part);
            if (cls != "Part" && cls != "MeshPart") continue;

            uintptr_t prim = primitiveOf(part);
            if (!prim) continue;

            if (!cc.rootPrim && std::string_view(n) == "HumanoidRootPart") cc.rootPrim = prim;
            cc.parts.push_back({ prim, n, mem.read<Vec3>(prim + Offsets::Primitive::Size) });
        }

        cc.stamp = GetTickCount();
        return !cc.parts.empty();
    }

    void refreshLocal(DWORD now) {
        // Force full refresh whenever the live character pointer no longer
        // matches the cached one — regardless of TTL. This is the anti-crash
        // fix: without it, rbx.local held a stale character/humanoid/HRP for
        // up to 1.5 s after respawn, and every movement/rage/fly write during
        // that window landed on freed primitive slots. If a freed slot got
        // reused by an unrelated object (map part, NPC, script), we'd corrupt
        // its state and physics would eventually crash the process. Reading
        // Player::ModelInstance every tick is one remote read — cheap next to
        // the reads it replaces.
        uintptr_t liveChar = mem.read<uintptr_t>(localPlayer + Offsets::Player::ModelInstance);
        if (liveChar != local.character) localStamp = 0;

        if (localStamp && now - localStamp < CACHE_TTL) return;
        localStamp = now;

        local = {};
        local.character = liveChar;
        if (!local.character) return;

        local.humanoid = childOfClass(local.character, "Humanoid");
        if (local.humanoid) {
            local.hrp = mem.read<uintptr_t>(local.humanoid + Offsets::Humanoid::HumanoidRootPart);
            if (!local.hrp) local.hrp = findChild(local.character, "HumanoidRootPart");
            if (!local.hrp) local.hrp = findChild(local.character, "Torso");
            if (!local.hrp) local.hrp = findChild(local.character, "UpperTorso");
            if (local.hrp) local.rootPrim = primitiveOf(local.hrp);
        }

        uintptr_t tool = childOfClass(local.character, "Tool");
        if (tool) local.tool = name(tool);
    }

    void pruneCache(DWORD now) {
        for (auto it = charCache.begin(); it != charCache.end(); ) {
            if (now - it->second.lastSeen > CACHE_PRUNE) it = charCache.erase(it);
            else ++it;
        }
    }
};

inline Roblox rbx;
