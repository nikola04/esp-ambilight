#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "drivers/led_strip_driver.hpp"

namespace lighting {

struct Hs {
    float hue;        // 0-360
    float saturation; // 0-100
};

inline drivers::RGB hs_to_rgb(float hue, float saturation) {
    const float s = std::clamp(saturation, 0.0f, 100.0f) / 100.0f;
    const float h = std::fmod(std::fmod(hue, 360.0f) + 360.0f, 360.0f) / 60.0f;
    const int sector = static_cast<int>(h);
    const float f = h - static_cast<float>(sector);
    const float p = 1 - s;
    const float q = 1 - s * f;
    const float t = 1 - s * (1 - f);

    float r{1}, g{1}, b{1};
    switch (sector) {
    case 0:
        r = 1;
        g = t;
        b = p;
        break;
    case 1:
        r = q;
        g = 1;
        b = p;
        break;
    case 2:
        r = p;
        g = 1;
        b = t;
        break;
    case 3:
        r = p;
        g = q;
        b = 1;
        break;
    case 4:
        r = t;
        g = p;
        b = 1;
        break;
    default:
        r = 1;
        g = p;
        b = q;
        break;
    }
    const auto to8 = [](float v) { return static_cast<uint8_t>(std::lround(v * 255.0f)); };
    return {to8(r), to8(g), to8(b)};
}

inline Hs rgb_to_hs(drivers::RGB c) {
    const float r = c.r / 255.0f, g = c.g / 255.0f, b = c.b / 255.0f;
    const float max = std::max({r, g, b});
    const float min = std::min({r, g, b});
    const float d = max - min;

    float h{0};
    if (d > 0) {
        if (max == r)
            h = 60 * std::fmod((g - b) / d, 6.0f);
        else if (max == g)
            h = 60 * ((b - r) / d + 2);
        else
            h = 60 * ((r - g) / d + 4);

        if (h < 0)
            h += 360;
    }
    return {h, max > 0 ? d / max * 100.0f : 0.0f};
}

} // namespace lighting