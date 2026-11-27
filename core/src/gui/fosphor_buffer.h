#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstddef>
#include <vector>

// Persistence ("fosphor") histogram of spectrum traces, with no GUI dependencies.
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
class FosphorBuffer {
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

    // Color lookup table (LUT_SIZE entries, linear in intensity) from a color map: 'colors' holds 'count'
    // entries of (r, g, b), each 0 - 255, the layout of colormaps::Map::map.
    static void buildLut(std::vector<uint32_t>& lut, const float* colors, int count) {
        lut.assign(LUT_SIZE, 0xFF000000u);
        if (!colors || count < 2) { return; }

        for (int k = 0; k < LUT_SIZE; k++) {
            float p = ((float)k / (float)(LUT_SIZE - 1)) * (float)(count - 1);
            int i = std::min((int)p, count - 2);
            float f = p - (float)i;
            uint32_t c[3];
            for (int ch = 0; ch < 3; ch++) {
                float v = colors[i * 3 + ch] + (colors[(i + 1) * 3 + ch] - colors[i * 3 + ch]) * f;
                c[ch] = (uint32_t)std::clamp((int)std::lround(v), 0, 255);
            }
            // Byte order R, G, B, A in memory (what the GL RGBA upload expects)
            lut[k] = (255u << 24) | (c[2] << 16) | (c[1] << 8) | c[0];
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

    int cols = 0;
    std::vector<float> hist; // column-major: hist[x * ROWS + row]
    double accGain = 1.0;   // G, see the class comment
};
