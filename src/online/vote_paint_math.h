#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace drpaint {
constexpr unsigned FlightMs = 230;
constexpr unsigned ImpactMs = 280;
constexpr unsigned DripMs = 420;

struct FlightSample {
    float x, y;
    float vx, vy;
    float u;
};

struct ImpactState {
    float sx, sy;       // squash-and-pop scale multipliers
    float flash;        // [0..1] white impact highlight flash
    float burst;        // [0..1] radial splash/droplet progress (1 = finished)
    float drip;         // [0..1] downward paint drip progress
};

inline float flight_u(float t) {
    t = std::clamp(t, 0.f, 1.f);
    // Accelerating whip into the button for a snappy impact.
    return 0.25f * t + 0.75f * t * t;
}

inline FlightSample sample_flight(float start_x, float start_y, float dest_x, float dest_y, float rise, float u) {
    u = std::clamp(u, 0.f, 1.f);
    FlightSample s{};
    s.u = u;
    s.x = start_x + (dest_x - start_x) * u;
    s.y = start_y + (dest_y - start_y) * u - 4.f * u * (1.f - u) * rise;
    s.vx = dest_x - start_x;
    s.vy = (dest_y - start_y) - 4.f * (1.f - 2.f * u) * rise;
    return s;
}

inline ImpactState sample_impact(uint64_t after_land_ms) {
    ImpactState st{};
    const float p = std::clamp(float(after_land_ms) / float(ImpactMs), 0.f, 1.f);
    const float damp = std::exp(-5.5f * p) * std::cos(p * 9.5f);
    st.sx = p < 1.f ? (1.f + 0.48f * damp) : 1.f;
    st.sy = p < 1.f ? (1.f - 0.28f * damp) : 1.f;
    st.flash = std::clamp(1.f - p * 4.5f, 0.f, 1.f);
    st.burst = p;
    const float dt = std::clamp(float(after_land_ms) / float(DripMs), 0.f, 1.f);
    st.drip = 1.f - (1.f - dt) * (1.f - dt);
    return st;
}
}
