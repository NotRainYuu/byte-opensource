#pragma once
#include "sdk/roblox.hpp"
#include <mutex>
#include <vector>
#include <cmath>
#include <utility>

// Oriented bounding box of a static world part, used for line-of-sight tests.
struct Obb {
    Vec3 center;
    Vec3 half;
    Vec3 axis[3];
    float radius = 0.f;

    // slab test of the segment origin + dir*t, t in [0, maxT]
    bool hit(const Vec3& origin, const Vec3& dir, float maxT) const {
        Vec3 p = center - origin;
        float tmin = 0.f, tmax = maxT;
        const float h[3] = { half.x, half.y, half.z };

        for (int i = 0; i < 3; i++) {
            float e = axis[i].dot(p);
            float f = axis[i].dot(dir);
            if (fabsf(f) > 1e-6f) {
                float t1 = (e + h[i]) / f;
                float t2 = (e - h[i]) / f;
                if (t1 > t2) std::swap(t1, t2);
                if (t1 > tmin) tmin = t1;
                if (t2 < tmax) tmax = t2;
                if (tmax < tmin) return false;
            } else if (-e - h[i] > 0.f || -e + h[i] < 0.f) {
                return false;
            }
        }
        return true;
    }
};

// Snapshot of collidable Workspace geometry, rebuilt off the game thread.
// Character models (anything with a Humanoid) are excluded so bodies never occlude themselves.
class World {
public:
    static constexpr size_t MAX_OBSTACLES = 20000;

    void refresh() {
        std::vector<Obb> built;
        built.reserve(4096);
        collect(rbx.workspace, built, 0);

        std::lock_guard<std::mutex> lk(mtx);
        obstacles.swap(built);
    }

    void clear() {
        std::lock_guard<std::mutex> lk(mtx);
        obstacles.clear();
    }

    bool visible(const Vec3& from, const Vec3& to) const {
        Vec3 d = to - from;
        float len = d.length();
        if (len < 1e-3f) return true;
        Vec3 dir = d * (1.f / len);

        std::lock_guard<std::mutex> lk(mtx);
        for (const auto& o : obstacles) {
            Vec3 c = o.center - from;
            float t = c.dot(dir);
            if (t < -o.radius || t > len + o.radius) continue;
            if (t < 0.f) t = 0.f; else if (t > len) t = len;
            if ((c - dir * t).lengthSq() > o.radius * o.radius) continue;
            if (o.hit(from, dir, len)) return false;
        }
        return true;
    }

    size_t count() const {
        std::lock_guard<std::mutex> lk(mtx);
        return obstacles.size();
    }

private:
    mutable std::mutex mtx;
    std::vector<Obb> obstacles;

    void collect(uintptr_t inst, std::vector<Obb>& out, int depth) {
        if (!inst || depth > 8 || out.size() >= MAX_OBSTACLES) return;

        for (auto child : rbx.children(inst)) {
            std::string cls = rbx.className(child);

            if (isPartClass(cls)) {
                uintptr_t prim = mem.read<uintptr_t>(child + Offsets::BasePart::Primitive);
                if (!prim) continue;

                PrimXform xf;
                if (!mem.readRaw(prim + Offsets::Primitive::Rotation, &xf, sizeof(xf))) continue;
                Vec3 size = mem.read<Vec3>(prim + Offsets::Primitive::Size);
                if (size.x < 0.5f && size.y < 0.5f && size.z < 0.5f) continue;

                Obb o;
                o.center = xf.position;
                o.half = size * 0.5f;
                for (int i = 0; i < 3; i++) o.axis[i] = xf.rotation.column(i);
                o.radius = o.half.length();
                out.push_back(o);
                if (out.size() >= MAX_OBSTACLES) return;
            } else if (cls == "Model" || cls == "Folder") {
                if (cls == "Model" && rbx.childOfClass(child, "Humanoid")) continue;
                collect(child, out, depth + 1);
            }
        }
    }
};

inline World world;
