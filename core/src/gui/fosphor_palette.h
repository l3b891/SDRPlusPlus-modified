#pragma once
#include <algorithm>
#include <cmath>

// The classic gr-fosphor "histogram" color map, with no dependencies.
//
// Reimplementation of fosphor_gl_cmap_histogram() / _hsv2rgb() from gr-fosphor (lib/fosphor/gl_cmap_gen.c,
// Copyright (C) 2013-2021 Sylvain Munaut, GPL-3.0-or-later), including its non-standard HSV sectoring.
namespace fosphorpalette {
    inline void hsv2rgb(float h, float s, float v, float* rgb) {
        float r, g, b;
        if (s <= 0.0f) {
            r = g = b = v;
        }
        else {
            h *= 5.0f;
            int i = (int)std::floor(h);
            float f = h - (float)i;
            float p = v * (1.0f - s);
            float q = v * (1.0f - s * f);
            float t = v * (1.0f - s * (1.0f - f));
            switch (i % 6) {
            case 0: r = v; g = t; b = p; break;
            case 1: r = q; g = v; b = p; break;
            case 2: r = p; g = v; b = t; break;
            case 3: r = p; g = q; b = v; break;
            case 4: r = t; g = p; b = v; break;
            default: r = v; g = p; b = q; break;
            }
        }
        rgb[0] = r;
        rgb[1] = g;
        rgb[2] = b;
    }

    // Fills 'colors' with N entries of (r, g, b), each 0 - 255 (the layout of colormaps::Map::map)
    inline void histogram(float* colors, int N) {
        auto set = [&](int i, float h, float s, float v) {
            float rgb[3];
            hsv2rgb(h, s, v, rgb);
            for (int c = 0; c < 3; c++) {
                // Same 8-bit rounding the original does
                colors[i * 3 + c] = (float)std::clamp((int)std::lround(rgb[c] * 255.0f), 0, 255);
            }
        };

        const int m = N >> 4;
        for (int i = 0; i < m; i++) {
            float p = (float)i / (float)(N - 1);
            set(i, 0.90f, 0.50f, 0.15f + 4.0f * p);
        }
        for (int i = m; i < N; i++) {
            float p = (float)i / (float)(N - 1);
            set(i,
                0.80f - p * 0.80f,
                1.00f - ((p < 0.85f) ? 0.0f : ((p - 0.85f) * 3.0f)),
                0.60f + ((p < 0.40f) ? p : 0.40f));
        }
    }
}
