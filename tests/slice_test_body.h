#pragma once

// A made-up body in the GAME'S vertex layout, for slicing's tests: a torso, two arms and a head as closed tubes on
// 12 joints, a coat over the torso with simulated particles (joints under -1), and a loose plate. Nothing of it is
// the game's; the layout (streams, formats, interleaving) is the one 8,230 of its 12,251 skinned meshes have.

#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

#include "render/SlicePieces.h"

namespace testbody {

using namespace tsv::slicedraw;

constexpr int kJoints = 12;  // 0 hips, 1 chest, 2 neck, 3 head, 4-6 left arm, 7-9 right arm, 10-11 legs

// A mesh as the game keeps it in memory: three interleaved blocks and two streams, and its table.
struct Source {
    float offset[3] = {0.0f, 0.0f, 90.0f};
    float scale = 110.0f;
    std::vector<uint8_t> place, frame, uv, joints, weights;  // 8, 8, 4, 8 and 4 bytes a vertex
    std::vector<uint16_t> index;
    StreamEntry table[7];
    uint32_t count = 0;

    uint16_t Add(const float p[3], const float n[3], const float t[3], float u, float v, const int16_t j[4], const uint8_t w[3]) {
        int16_t q[4];
        for (int k = 0; k < 3; ++k) q[k] = static_cast<int16_t>(std::lround((p[k] - offset[k]) / scale * 32767.0f));
        q[3] = (count & 1) ? 32767 : -32767;
        uint32_t f[2] = {};
        for (int k = 0; k < 3; ++k) {
            f[0] |= static_cast<uint32_t>(std::lround((n[k] * 0.5f + 0.5f) * 1023.0f)) << (10 * k);
            f[1] |= static_cast<uint32_t>(std::lround((t[k] * 0.5f + 0.5f) * 1023.0f)) << (10 * k);
        }
        const uint16_t h[2] = {detail::ToHalf(u), detail::ToHalf(v)};
        const uint8_t w4[4] = {w[0], w[1], w[2], 0};
        const auto put = [](std::vector<uint8_t>* to, const void* from, size_t size) {
            const auto* b = static_cast<const uint8_t*>(from);
            to->insert(to->end(), b, b + size);
        };
        put(&place, q, 8);
        put(&frame, f, 8);
        put(&uv, h, 4);
        put(&joints, j, 8);
        put(&weights, w4, 4);
        return static_cast<uint16_t>(count++);
    }
    void Table() {
        const auto at = [](const std::vector<uint8_t>& v, size_t o) { return reinterpret_cast<uint64_t>(v.data()) + o; };
        table[0] = {at(place, 0), kPos16, 8, count, 0};
        table[1] = {at(place, 6), 2107138u, 8, count, 0};
        table[2] = {at(frame, 0), kUnit10, 8, count, 0};
        table[3] = {at(frame, 4), kUnit10, 8, count, 0};
        table[4] = {at(uv, 0), kUvHalf, 4, count, 0};
        table[5] = {at(joints, 0), kJoints16, 8, count, 0};
        table[6] = {at(weights, 0), kBytes4, 4, count, 0};
    }
};

// A closed tube from `a` to `b` (cm), its ends rounded, weighted along its length from joint to joint.
inline void Tube(Source* s, const float a[3], const float b[3], float radius, const std::vector<int>& along, int around, int rings) {
    float axis[3], len = 0.0f;
    for (int k = 0; k < 3; ++k) axis[k] = b[k] - a[k], len += axis[k] * axis[k];
    len = std::sqrt(len);
    for (float& x : axis) x /= len;
    const float side0[3] = {std::fabs(axis[2]) < 0.9f ? 0.0f : 1.0f, 0.0f, std::fabs(axis[2]) < 0.9f ? 1.0f : 0.0f};
    float u[3] = {side0[1] * axis[2] - side0[2] * axis[1], side0[2] * axis[0] - side0[0] * axis[2], side0[0] * axis[1] - side0[1] * axis[0]};
    float ul = std::sqrt(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]);
    for (float& x : u) x /= ul;
    const float v[3] = {axis[1] * u[2] - axis[2] * u[1], axis[2] * u[0] - axis[0] * u[2], axis[0] * u[1] - axis[1] * u[0]};
    const uint32_t first = s->count;
    const auto vertex = [&](float t, float r, float c, float n, float nAxis) {
        float p[3], normal[3];
        for (int k = 0; k < 3; ++k) {
            const float out = c * u[k] + n * v[k];
            p[k] = a[k] + axis[k] * t * len + out * r;
            normal[k] = nAxis != 0.0f ? axis[k] * nAxis : out;
        }
        const float w = t * static_cast<float>(along.size() - 1);
        const int j0 = std::min(static_cast<int>(w), static_cast<int>(along.size()) - 1);
        const int j1 = std::min(j0 + 1, static_cast<int>(along.size()) - 1);
        const float f = w - static_cast<float>(j0);
        const bool two = j1 != j0 && f > 0.0f;
        const int16_t j[4] = {static_cast<int16_t>(along[static_cast<size_t>(j0)]), static_cast<int16_t>(two ? along[static_cast<size_t>(j1)] : -1), -1, -1};
        const uint8_t wb[3] = {static_cast<uint8_t>(two ? std::lround(f * 255.0f) : 0), 0, 0};
        return s->Add(p, normal, axis, t, std::atan2(n, c) / 6.2831853f + 0.5f, j, wb);
    };
    for (int r = 0; r <= rings; ++r) {
        for (int k = 0; k < around; ++k) {
            const float an = 6.2831853f * static_cast<float>(k) / static_cast<float>(around);
            vertex(static_cast<float>(r) / static_cast<float>(rings), radius, std::cos(an), std::sin(an), 0.0f);
        }
    }
    const uint16_t c0 = vertex(0.0f, 0.0f, 1.0f, 0.0f, -1.0f), c1 = vertex(1.0f, 0.0f, 1.0f, 0.0f, 1.0f);
    const auto id = [&](int r, int k) { return static_cast<uint16_t>(first + static_cast<uint32_t>(r * around + k % around)); };
    const auto tri = [&](uint16_t x, uint16_t y, uint16_t z) { s->index.insert(s->index.end(), {x, y, z}); };
    for (int r = 0; r < rings; ++r) {
        for (int k = 0; k < around; ++k) {
            tri(id(r, k), id(r, k + 1), id(r + 1, k));
            tri(id(r + 1, k), id(r, k + 1), id(r + 1, k + 1));
        }
    }
    for (int k = 0; k < around; ++k) {
        tri(c0, id(0, k + 1), id(0, k));
        tri(c1, id(rings, k), id(rings, k + 1));
    }
}

inline std::vector<Source> Make() {
    std::vector<Source> body(3);
    const float hips[3] = {0, 0, 80}, neck[3] = {0, 0, 150}, top[3] = {0, 0, 178}, chin[3] = {0, 0, 152};
    Tube(&body[0], hips, neck, 17.0f, {0, 1, 2}, 32, 24);
    Tube(&body[0], chin, top, 9.0f, {2, 3, 3}, 24, 10);
    for (int side = 0; side < 2; ++side) {
        const float y = side ? -1.0f : 1.0f;
        const float shoulder[3] = {0, y * 22, 142}, hand[3] = {0, y * 78, 138}, hip[3] = {0, y * 9, 79}, foot[3] = {0, y * 11, 4};
        Tube(&body[1], shoulder, hand, 5.0f, side ? std::vector<int>{7, 8, 9} : std::vector<int>{4, 5, 6}, 20, 20);
        Tube(&body[1], hip, foot, 7.0f, {side ? 11 : 10, side ? 11 : 10}, 20, 20);
    }
    // The coat: a tube round the belly, half of it hung on particles the game simulates.
    const float hem[3] = {0, 0, 84}, chest[3] = {0, 0, 120};
    Tube(&body[2], hem, chest, 20.0f, {0, 1}, 32, 8);
    for (uint32_t v = 0; v < body[2].count; v += 2) {
        int16_t j[4];
        std::memcpy(j, &body[2].joints[size_t{8} * v], 8);
        j[0] = static_cast<int16_t>(-2 - static_cast<int>(v % 40));
        std::memcpy(&body[2].joints[size_t{8} * v], j, 8);
    }
    for (Source& s : body) s.Table();
    return body;
}

inline bool Load(const Source& s, RawMesh* out, const char** why) {
    if (!PlanStreams(s.table, 7, 5, 7, out, why)) return false;
    std::memcpy(out->offset, s.offset, sizeof(out->offset));
    out->scale = s.scale;
    for (Block& b : out->blocks) {
        const auto* from = reinterpret_cast<const uint8_t*>(static_cast<uintptr_t>(b.data));
        b.bytes.assign(from, from + static_cast<size_t>(s.count) * b.stride);
    }
    out->index = s.index;
    return true;
}

// Rows (cm, absolute) for a pose: each joint turned by `bend` about X round its own place, then moved.
inline void Pose(float bend, const float move[3], std::vector<float>* rows) {
    const float place[kJoints][3] = {{0, 0, 85},   {0, 0, 115},   {0, 0, 150},   {0, 0, 160},  {0, 22, 142},  {0, 50, 140},
                                     {0, 74, 138}, {0, -22, 142}, {0, -50, 140}, {0, -74, 138}, {0, 9, 79},   {0, -9, 79}};
    rows->assign(size_t{kJoints} * kRowFloats, 0.0f);
    for (int j = 0; j < kJoints; ++j) {
        const float an = bend * (0.15f * static_cast<float>(j % 4) - 0.2f);
        const float c = std::cos(an), s = std::sin(an);
        const float m[3][3] = {{1, 0, 0}, {0, c, -s}, {0, s, c}};
        for (int i = 0; i < 3; ++i) {
            float t = place[j][i] + move[i];
            for (int k = 0; k < 3; ++k) {
                (*rows)[static_cast<size_t>(j) * kRowFloats + static_cast<size_t>(i * 4 + k)] = m[i][k];
                t -= m[i][k] * place[j][k];
            }
            (*rows)[static_cast<size_t>(j) * kRowFloats + static_cast<size_t>(i * 4 + 3)] = t;
        }
    }
}

// The six cuts of the tests: level, slanted, upright, through pieces already cut.
struct TestCut {
    float point[3], normal[3];
};
inline const TestCut kCuts[6] = {
    {{0, 0, 118}, {0, 0, 1}},           {{0, 0, 100}, {0, 0.6f, 0.8f}},      {{0, 0, 135}, {0, 0.7071068f, 0.7071068f}},
    {{0, 45, 140}, {0, 1, 0}},          {{0, 0, 60}, {0.3f, 0.1f, 0.9486833f}}, {{0, 0, 165}, {0.8f, 0, 0.6f}},
};

}  // namespace testbody
