#include <gui/auto_range.h>
#include <gui/gui.h>
#include <gui/style.h>
#include <core.h>
#include <algorithm>
#include <cmath>

void AutoRange::init() {
    core::configManager.acquire();
    json& conf = core::configManager.conf;
    if (conf.contains("autoRange")) { enabled = (bool)conf["autoRange"]; }
    if (conf.contains("autoRangeLines")) { drawLines = (bool)conf["autoRangeLines"]; }
    if (conf.contains("autoRangeEMA")) { emaRate = std::clamp<float>((float)conf["autoRangeEMA"], 0.0001f, 1.0f); }
    if (conf.contains("autoRangeMinPadding")) { minPadding = std::max<float>((float)conf["autoRangeMinPadding"], 0.0f); }
    if (conf.contains("autoRangeMaxPadding")) { maxPadding = std::max<float>((float)conf["autoRangeMaxPadding"], 0.0f); }
    core::configManager.release();

    resetRequested = true;
    redrawHandler.ctx = this;
    redrawHandler.handler = fftRedraw;
    gui::waterfall.onFFTRedraw.bindHandler(&redrawHandler);
    pushedHandler.ctx = this;
    pushedHandler.handler = fftPushed;
    gui::waterfall.onFFTPushed.bindHandler(&pushedHandler);
}

void AutoRange::setEnabled(bool en) {
    enabled = en;
    resetRequested = true;
    haveStats = false;
    core::configManager.acquire();
    core::configManager.conf["autoRange"] = en;
    core::configManager.release(true);
}

void AutoRange::setDrawLines(bool draw) {
    drawLines = draw;
    resetRequested = true;
    if (!draw && !enabled) { haveStats = false; }
    core::configManager.acquire();
    core::configManager.conf["autoRangeLines"] = draw;
    core::configManager.release(true);
}

void AutoRange::setEmaRate(float rate) {
    emaRate = std::clamp<float>(rate, 0.0001f, 1.0f);
    core::configManager.acquire();
    core::configManager.conf["autoRangeEMA"] = (float)emaRate;
    core::configManager.release(true);
}

void AutoRange::setMinPadding(float db) {
    minPadding = std::max<float>(db, 0.0f);
    core::configManager.acquire();
    core::configManager.conf["autoRangeMinPadding"] = (float)minPadding;
    core::configManager.release(true);
}

void AutoRange::setMaxPadding(float db) {
    maxPadding = std::max<float>(db, 0.0f);
    core::configManager.acquire();
    core::configManager.conf["autoRangeMaxPadding"] = (float)maxPadding;
    core::configManager.release(true);
}

void AutoRange::resetPadding() {
    setMinPadding(DEFAULT_MIN_PADDING);
    setMaxPadding(DEFAULT_MAX_PADDING);
}

void AutoRange::resetSettings() {
    resetPadding();
    setEmaRate(DEFAULT_EMA_RATE);
}

void AutoRange::snapToCurrent() {
    snapRequested = true;
}

void AutoRange::process(const float* data, int width, int rawFFTSize) {
    const bool doSnap = snapRequested.load();
    // Stats are tracked when auto range is on, lines are shown, or a one-shot snap was requested
    if ((!enabled && !drawLines && !doSnap) || !data || width <= 0) { return; }

    // FFT size change (bin width) shifts the absolute noise floor; snap EMA instead of lagging
    if (rawFFTSize != lastSize) {
        lastSize = rawFFTSize;
        resetRequested = true;
    }

    // 'data' is what the plot draws: already limited to the visible span and reduced to one value per pixel.
    // Peak + median over all of it.
    scratch.clear();
    scratch.reserve(width);
    float peak = -INFINITY;
    for (int i = 0; i < width; i++) {
        float v = data[i];
        if (!std::isfinite(v)) { continue; }
        if (v > peak) { peak = v; }
        scratch.push_back(v);
    }
    if (scratch.empty()) { return; }

    size_t mid = scratch.size() / 2;
    std::nth_element(scratch.begin(), scratch.begin() + mid, scratch.end());
    float median = scratch[mid];

    // Update the EMAs (forced on reset, size change, or explicit snap)
    if (resetRequested.exchange(false) || doSnap || !haveStats) {
        emaFloor = median;
        emaPeak = peak;
        haveStats = true;
    }
    else {
        const float a = emaRate;
        emaFloor = emaFloor + a * (median - emaFloor);
        emaPeak = emaPeak + a * (peak - emaPeak);
    }

    // Scale: floor - padding .. peak + padding, at least 10 dB apart, inside the slider limits
    float lo = std::clamp<float>(emaFloor - minPadding, -160.0f, -10.0f);
    float hi = std::clamp<float>(emaPeak + maxPadding, lo + 10.0f, 0.0f);
    lo = std::min<float>(lo, hi - 10.0f);
    rangeMin = lo;
    rangeMax = hi;

    // Apply continuously when auto-range is on, or once when the user asked for a snap
    if (enabled || doSnap) {
        gui::waterfall.setFFTMin(lo);
        gui::waterfall.setFFTMax(hi);
        gui::waterfall.setWaterfallMin(lo);
        gui::waterfall.setWaterfallMax(hi);

        // Persist the levels so they remain after auto-range is turned off / after a snap
        if (doSnap) {
            core::configManager.acquire();
            core::configManager.conf["min"] = lo;
            core::configManager.conf["max"] = hi;
            core::configManager.release(true);
            snapRequested = false;
        }
    }
}

void AutoRange::fftPushed(ImGui::WaterFall::FFTPushedArgs args, void* ctx) {
    ((AutoRange*)ctx)->process(args.data, args.width, args.rawFFTSize);
}

void AutoRange::fftRedraw(ImGui::WaterFall::FFTRedrawArgs args, void* ctx) {
    ((AutoRange*)ctx)->drawLevelLines(args);
}

void AutoRange::drawLevelLines(const ImGui::WaterFall::FFTRedrawArgs& args) {
    if (!drawLines || !haveStats) { return; }

    float fMin = gui::waterfall.getFFTMin();
    float fMax = gui::waterfall.getFFTMax();
    float range = fMax - fMin;
    if (range <= 0.0f) { return; }
    float scale = (args.max.y - args.min.y) / range;

    auto drawLine = [&](float level, ImU32 color) {
        float y = args.max.y - ((level - fMin) * scale);
        if (y < args.min.y || y > args.max.y) { return; }
        args.window->DrawList->AddLine(ImVec2(args.min.x, roundf(y)), ImVec2(args.max.x, roundf(y)), color, 1.0f * style::uiScale);
    };

    drawLine(emaFloor, IM_COL32(255, 255, 0, 255)); // yellow: noise floor
    drawLine(emaPeak, IM_COL32(255, 140, 0, 255));  // orange: peak
}
