#pragma once

// What a cut face looks like (docs/MESH-SLICING.md stage R3): the flesh is HIS OWN, the disc of gore the game shows on
// an arm that was cut off (NeckCaps.h has where each model keeps it). It is a part of his like any other, hidden until
// then, so the faces of all his cuts are drawn as that part: the game's own material, its light, shadows and velocity.
// This file only says which spot of that disc a place in a face shows. Pure (slice_kill_selftest).
//
//   a limb's face (an arm, a shin, a neck): the whole disc, stretched to the face's outline, bones and all
//   the trunk's: that disc four times as large would show bones like dinner plates. The plain meat between the bones and
//   the rim is taken instead, a square of it, laid out over the face at its own size, mirrored from cell to cell so
//   that no seam shows. MeshCut.h puts its inner points on those cells' corners (Options::lattice).

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "game/Ragdoll.h"
#include "render/SlicePieces.h"

namespace tsv::slicekill {

inline constexpr float kGoreCell = 0.025f;  // m: a cell of meat on a large face

class Gore {
public:
    struct Look {
        uint32_t from = 0;  // the disc's vertex nearest it: what this code does not know of a vertex comes from there
        float uv[2] = {};
        float colour[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    };

    bool ok() const { return !triangle_.empty(); }
    float cell() const { return 2.0f * half_; }   // m of the disc in one cell
    float radius() const { return radius_; }      // its mean radius, m

    // From the part as the game has it. False: it has no texture's places, or is no disc.
    bool Make(const slicedraw::Decoded& d, const std::vector<uint16_t>& index) {
        *this = Gore{};
        const uint32_t n = d.Vertices();
        if (!d.uv || n < 3 || index.size() < 3) return false;
        const auto at = [&](uint32_t v) { return ragdoll::V3(d.position[size_t{3} * v], d.position[size_t{3} * v + 1], d.position[size_t{3} * v + 2]); };
        // Its plane: the way its triangles face together, about the middle of its surface.
        ragdoll::Vec3 normal, middle;
        float area = 0.0f;
        for (size_t t = 0; t + 2 < index.size(); t += 3) {
            const ragdoll::Vec3 a = at(index[t]), b = at(index[t + 1]), c = at(index[t + 2]), k = ragdoll::Cross(b - a, c - a) * 0.5f;
            const float s = ragdoll::Length(k);
            normal = normal + k;
            middle = middle + (a + b + c) * (s / 3.0f);
            area += s;
        }
        if (!(area > 1.0e-4f) || ragdoll::Length(normal) < 0.4f * area) return false;
        middle = middle * (1.0f / area);
        normal = ragdoll::Unit(normal, ragdoll::V3(0, 0, 1));
        const ragdoll::Vec3 right = ragdoll::Perpendicular(normal), up = ragdoll::Cross(normal, right);
        std::vector<Spot> spot(n);
        for (uint32_t v = 0; v < n; ++v) {
            const ragdoll::Vec3 p = at(v) - middle;
            const float* l = &d.lane[static_cast<size_t>(slicedraw::kLaneFloats) * v];
            Spot& s = spot[v];
            s.x = ragdoll::Dot(p, right);
            s.y = ragdoll::Dot(p, up);
            s.h = ragdoll::Dot(p, normal);
            s.look.from = v;
            s.look.uv[0] = l[slicedraw::kLaneUv];
            s.look.uv[1] = l[slicedraw::kLaneUv + 1];
            for (int k = 0; k < 4 && d.colour; ++k) s.look.colour[k] = l[slicedraw::kLaneColour + k];
        }
        for (float& r : rim_) r = 0.0f;
        for (size_t t = 0; t + 2 < index.size(); t += 3) {
            Triangle q{{spot[index[t]], spot[index[t + 1]], spot[index[t + 2]]}};
            const float s = Turn(q.c[0], q.c[1], q.c[2].x, q.c[2].y);
            if (std::fabs(s) < 1.0e-9f) continue;  // on its edge (a bone's side)
            q.steep = std::fabs(s) < 1.4f * ragdoll::Length(ragdoll::Cross(at(index[t + 1]) - at(index[t]), at(index[t + 2]) - at(index[t]))) * 0.5f;
            triangle_.push_back(q);
        }
        if (triangle_.empty()) return false;
        // How far it goes each way.
        for (const Triangle& q : triangle_) {
            for (int e = 0; e < 3; ++e) {
                const Spot &a = q.c[e], &b = q.c[(e + 1) % 3];
                for (int k = 0; k < kWays; ++k) {
                    const float c = std::cos(k * 6.2831853f / kWays), s = std::sin(k * 6.2831853f / kWays);
                    const float sa = c * a.y - s * a.x, sb = c * b.y - s * b.x;
                    if ((sa > 0.0f) == (sb > 0.0f)) continue;
                    const float f = sa / (sa - sb);
                    rim_[k] = std::max(rim_[k], c * (a.x + f * (b.x - a.x)) + s * (a.y + f * (b.y - a.y)));
                }
            }
        }
        for (const float r : rim_) radius_ += r / kWays;
        // The meat: the largest square inside its rim and clear of what stands out of it (the bones).
        std::vector<float> heights;
        for (const Spot& s : spot) heights.push_back(s.h);
        std::nth_element(heights.begin(), heights.begin() + static_cast<std::ptrdiff_t>(heights.size() / 2), heights.end());
        const float level = heights[heights.size() / 2];
        for (float y = -radius_; y <= radius_; y += 0.004f) {
            for (float x = -radius_; x <= radius_; x += 0.004f) {
                const float r = std::hypot(x, y);
                float clear = 0.8f * (Rim(x, y) - r);
                for (const Triangle& q : triangle_) {
                    if (clear <= half_ * 1.4142f) break;
                    const bool bone = q.steep || std::fabs(q.c[0].h - level) > 0.004f;
                    if (bone) clear = std::min(clear, std::hypot((q.c[0].x + q.c[1].x + q.c[2].x) / 3.0f - x, (q.c[0].y + q.c[1].y + q.c[2].y) / 3.0f - y));
                }
                if (clear > half_ * 1.4142f) half_ = clear / 1.4142f, meat_[0] = x, meat_[1] = y;
            }
        }
        if (half_ < 0.004f) half_ = 0.004f;
        return true;
    }

    // `x`, `y`: metres from its middle, in its plane.
    Look At(float x, float y) const {
        const Triangle* in = nullptr;
        const Spot* near_ = nullptr;
        float most = -1e30f, best = 1e30f, w[3] = {};
        for (const Triangle& q : triangle_) {
            const float s = Turn(q.c[0], q.c[1], q.c[2].x, q.c[2].y);
            const float a = Turn(q.c[1], q.c[2], x, y) / s, b = Turn(q.c[2], q.c[0], x, y) / s, c = 1.0f - a - b;
            if (a >= -1e-4f && b >= -1e-4f && c >= -1e-4f) {
                const float h = a * q.c[0].h + b * q.c[1].h + c * q.c[2].h;
                if (h > most) most = h, in = &q, w[0] = a, w[1] = b, w[2] = c;
            }
            for (const Spot& p : q.c) {
                const float d = (p.x - x) * (p.x - x) + (p.y - y) * (p.y - y);
                if (d < best) best = d, near_ = &p;
            }
        }
        if (!near_) return {};
        Look l = near_->look;
        if (!in) return l;  // past its rim
        for (int k = 0; k < 2; ++k) l.uv[k] = w[0] * in->c[0].look.uv[k] + w[1] * in->c[1].look.uv[k] + w[2] * in->c[2].look.uv[k];
        for (int k = 0; k < 4; ++k) l.colour[k] = w[0] * in->c[0].look.colour[k] + w[1] * in->c[1].look.colour[k] + w[2] * in->c[2].look.colour[k];
        return l;
    }
    // A limb's face: `angle` about its middle, `share` of the way from there to its outline.
    Look Disc(float angle, float share) const {
        const float c = std::cos(angle), s = std::sin(angle), r = std::clamp(share, 0.0f, 1.0f) * 0.985f * Rim(c, s);
        return At(c * r, s * r);
    }
    // The trunk's: `u`, `v` metres in the face.
    Look Meat(float u, float v) const {
        const auto fold = [](float x) {
            const float i = std::floor(x / kGoreCell), f = x / kGoreCell - i;
            return std::fmod(std::fabs(i), 2.0f) > 0.5f ? 1.0f - f : f;
        };
        return At(meat_[0] + (2.0f * fold(u) - 1.0f) * half_, meat_[1] + (2.0f * fold(v) - 1.0f) * half_);
    }

private:
    static constexpr int kWays = 48;
    struct Spot {
        float x = 0.0f, y = 0.0f, h = 0.0f;  // m, in its plane and out of it
        Look look;
    };
    struct Triangle {
        Spot c[3];
        bool steep = false;
    };
    static float Turn(const Spot& a, const Spot& b, float x, float y) { return (b.x - a.x) * (y - a.y) - (b.y - a.y) * (x - a.x); }
    float Rim(float x, float y) const {
        const float at = (std::atan2(y, x) / 6.2831853f + 1.0f) * kWays, i = std::floor(at);
        const int k = static_cast<int>(i) % kWays;
        return rim_[k] + (rim_[(k + 1) % kWays] - rim_[k]) * (at - i);
    }
    std::vector<Triangle> triangle_;
    float rim_[kWays] = {};
    float radius_ = 0.0f, meat_[2] = {}, half_ = 0.0f;
};

}  // namespace tsv::slicekill
