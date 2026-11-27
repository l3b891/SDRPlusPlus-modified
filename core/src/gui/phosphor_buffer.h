#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstddef>
#include <vector>

// Persistence ("phosphor") histogram of spectrum traces, with no GUI dependencies.
//
// The buffer is a grid of (screen column x absolute level) cells. Every frame, each column marks the cells its
// trace passes through (including the vertical span connecting it to the previous column, like a drawn line), and
// every cell is an exponential moving average of "was hit in this frame":
//
//     I = (1 - rate) * I + rate * hit
//
// so a cell converges to the fraction of recent frames that passed through it.
//
// Decaying every cell every frame would cost O(columns * rows) per FFT frame. Instead the cells store J = I / G,
// where G grows by 1 / (1 - rate) each frame. Decay then costs nothing, only the cells that are hit are touched
// (O(columns) per frame), and the real value is recovered as I = J * G^-1 when rendering. G is folded back into
// the cells when it gets large.
//
// Levels are stored in absolute dB, so changing the display min/max (e.g. auto range) does not invalidate the
// history. Anything that changes the meaning of a column (zoom, pan, retune, FFT size) must call clear().
class PhosphorBuffer {
public:
    static constexpr float DB_MIN = -200.0f;
    static constexpr float DB_MAX = 20.0f;
    static constexpr float DB_STEP = 0.25f;
    static constexpr int ROWS = (int)((DB_MAX - DB_MIN) / DB_STEP) + 1;

    static constexpr int LUT_SIZE = 4096;

    int width() const { return cols; }

    // Resizes to 'width' columns and clears
    void resize(int width) {
        cols = std::max(width, 0);
        hist.assign((size_t)cols * ROWS, 0.0f);
        accGain = 1.0;
    }

    void clear() {
        std::fill(hist.begin(), hist.end(), 0.0f);
        accGain = 1.0;
    }

    // Accumulate one display-resolution frame (one level in dB per column)
    void addFrame(const float* data, int width, float rate) {
        if (!data || width <= 0) { return; }
        if (width != cols) { resize(width); }
        rate = std::clamp(rate, 0.0001f, 0.95f);

        // Decay of everything == growth of the gain applied to new hits
        accGain /= (1.0 - (double)rate);
        if (accGain > 1e20) { renormalize(); }
        const float inc = (float)((double)rate * accGain);

        int prev = -1;
        for (int x = 0; x < cols; x++) {
            float v = data[x];
            if (!std::isfinite(v)) { continue; }
            int r = rowOf(v);
            int lo = (prev < 0) ? r : std::min(prev, r);
            int hi = (prev < 0) ? r : std::max(prev, r);
            float* col = &hist[(size_t)x * ROWS];
            for (int i = lo; i <= hi; i++) { col[i] += inc; }
            prev = r;
        }
    }

    // Render to RGBA (cols x height, row 0 = top = levelMax). 'lut' maps intensity [0, 1] to a color (LUT_SIZE entries).
    // 'gain' scales the intensity before the lookup.
    void render(uint32_t* rgba, int height, float levelMin, float levelMax, float gain, const uint32_t* lut) const {
        if (!rgba || !lut || height <= 0 || cols <= 0) { return; }
        const float range = levelMax - levelMin;

        // Storage rows covered by each pixel row (-1 = pixel is outside the stored level range)
        std::vector<int> r0(height), r1(height);
        for (int i = 0; i < height; i++) {
            float top = levelMax - (range * i) / height;
            float bot = levelMax - (range * (i + 1)) / height;
            if (top < DB_MIN || bot > DB_MAX) {
                r0[i] = -1;
                r1[i] = -1;
                continue;
            }
            r0[i] = rowOf(bot);
            r1[i] = rowOf(top);
        }

        const float scale = (float)(gain / accGain) * (float)(LUT_SIZE - 1);
        for (int x = 0; x < cols; x++) {
            const float* col = &hist[(size_t)x * ROWS];
            for (int i = 0; i < height; i++) {
                float m = 0.0f;
                if (r0[i] >= 0) {
                    m = col[r0[i]];
                    for (int r = r0[i] + 1; r <= r1[i]; r++) { m = std::max(m, col[r]); }
                }
                int idx = (int)(m * scale);
                rgba[(size_t)i * cols + x] = lut[std::min(idx, LUT_SIZE - 1)];
            }
        }
    }

    // Color lookup table with the classic gr-fosphor histogram palette. 'gamma' shapes the intensity response
    // (1 = linear, < 1 lifts weak traces).
    static void buildLut(std::vector<uint32_t>& lut, float gamma) {
        const int N = 256;
        std::vector<uint32_t> pal(N);
        fosphorHistogramPalette(pal.data(), N);

        lut.resize(LUT_SIZE);
        for (int k = 0; k < LUT_SIZE; k++) {
            float x = (float)k / (float)(LUT_SIZE - 1);
            float p = std::pow(x, gamma) * (float)(N - 1);
            int i = std::min((int)p, N - 2);
            float f = p - (float)i;
            uint32_t out = 0;
            for (int c = 0; c < 4; c++) {
                float a = (float)((pal[i] >> (8 * c)) & 0xFF);
                float b = (float)((pal[i + 1] >> (8 * c)) & 0xFF);
                out |= (uint32_t)std::clamp((int)std::lround(a + (b - a) * f), 0, 255) << (8 * c);
            }
            lut[k] = out;
        }
    }

private:
    static int rowOf(float db) {
        int r = (int)((db - DB_MIN) * (1.0f / DB_STEP) + 0.5f);
        return std::clamp(r, 0, ROWS - 1);
    }

    void renormalize() {
        const float s = (float)(1.0 / accGain);
        for (float& v : hist) { v *= s; }
        accGain = 1.0;
    }

    // ---- gr-fosphor "histogram" color map ----------------------------------------------------------------------
    // Reimplementation of fosphor_gl_cmap_histogram() / _hsv2rgb() from gr-fosphor (lib/fosphor/gl_cmap_gen.c,
    // Copyright (C) 2013-2021 Sylvain Munaut, GPL-3.0-or-later), including its non-standard HSV sectoring.
    static void hsv2rgb(float h, float s, float v, float* rgb) {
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

    static uint32_t packHsv(float h, float s, float v) {
        float rgb[3];
        hsv2rgb(h, s, v, rgb);
        auto to8 = [](float c) { return (uint32_t)std::clamp((int)std::lround(c * 255.0f), 0, 255); };
        // Byte order R, G, B, A in memory (what the GL RGBA upload expects)
        return (255u << 24) | (to8(rgb[2]) << 16) | (to8(rgb[1]) << 8) | to8(rgb[0]);
    }

    static void fosphorHistogramPalette(uint32_t* rgba, int N) {
        const int m = N >> 4;
        for (int i = 0; i < m; i++) {
            float p = (float)i / (float)(N - 1);
            rgba[i] = packHsv(0.90f, 0.50f, 0.15f + 4.0f * p);
        }
        for (int i = m; i < N; i++) {
            float p = (float)i / (float)(N - 1);
            rgba[i] = packHsv(0.80f - p * 0.80f,
                              1.00f - ((p < 0.85f) ? 0.0f : ((p - 0.85f) * 3.0f)),
                              0.60f + ((p < 0.40f) ? p : 0.40f));
        }
    }

    int cols = 0;
    std::vector<float> hist; // column-major: hist[x * ROWS + row]
    double accGain = 1.0;   // G, see the class comment
};
