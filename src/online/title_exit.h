#pragma once
#include <algorithm>
#include <cmath>

namespace drexit {
// Shared by the roadside layer, fallback button renderer and fixed hit area.
constexpr float sign_scale = 1.5f;
constexpr float board_offset = 5.f * sign_scale;
constexpr float hover_scale = 1.07f;
constexpr float hover_lift = 1.5f;
struct Geometry {
    float scene_x, scene_y, sign_scale;
    float box_x, box_y, box_w, box_h; // normalized screen fractions [0..1] for button hit-box
};

// Computes the bottom-right roadside EXIT sign position and hit-box matching
// the animated title road renderer (0xab2d00: scale = native * 1.05,
// road_line = max(0, floor(scaled_h - 150)), foreground bushes at road_line + 53).
inline Geometry layout(float screen_w, float screen_h, float native_scale, float bush_y_override = -1.f) {
    Geometry g{};
    if (!(screen_w > 0.f) || !(screen_h > 0.f) || !(native_scale > 0.f)) return g;
    const float road_scale = native_scale * 1.05f;
    const float scaled_w = screen_w / road_scale;
    const float scaled_h = screen_h / road_scale;
    const float road_line = std::max(0.f, std::floor(scaled_h - 150.f));
    const float bush_y = bush_y_override >= 0.f ? bush_y_override : (road_line + 53.f);
    // Sprite 0x86c888 + 0x18 (dr2c_particles32.png tile 24) is 32x30 px:
    // rows 0..20 are the green EXIT board; rows 21..29 are the two signpost legs.
    g.sign_scale = sign_scale;
    // Preserve the eight-pixel right gutter. Lift the board above the tallest
    // foreground bushes while leaving the posts behind the moving foliage.
    g.scene_x = scaled_w - (16.f * sign_scale + 8.f);
    g.scene_y = bush_y + 33.f;
    g.box_x = (g.scene_x * road_scale) / screen_w;
    g.box_y = ((g.scene_y - board_offset) * road_scale) / screen_h;
    g.box_w = (32.f * g.sign_scale * road_scale) / screen_w;
    g.box_h = (22.f * g.sign_scale * road_scale) / screen_h;
    return g;
}
}
