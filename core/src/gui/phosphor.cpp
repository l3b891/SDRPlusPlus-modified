#include <gui/phosphor.h>
#include <gui/gui.h>
#include <core.h>
#include <algorithm>
#include <cmath>

void Phosphor::init() {
    core::configManager.acquire();
    json& conf = core::configManager.conf;
    if (conf.contains("phosphor")) { enabled = (bool)conf["phosphor"]; }
    if (conf.contains("phosphorTrace")) { showTrace = (bool)conf["phosphorTrace"]; }
    if (conf.contains("phosphorEMA")) { emaRate = std::clamp<float>((float)conf["phosphorEMA"], 0.0001f, 0.95f); }
    if (conf.contains("phosphorIntensity")) { intensity = std::clamp<float>((float)conf["phosphorIntensity"], 0.05f, 50.0f); }
    if (conf.contains("phosphorGamma")) { gamma = std::clamp<float>((float)conf["phosphorGamma"], 0.2f, 3.0f); }
    core::configManager.release();

    clearRequested = true;
    pushedHandler.ctx = this;
    pushedHandler.handler = fftPushed;
    gui::waterfall.onFFTPushed.bindHandler(&pushedHandler);
    preDrawHandler.ctx = this;
    preDrawHandler.handler = fftPreDraw;
    gui::waterfall.onFFTPreDraw.bindHandler(&preDrawHandler);

    applyWaterfallFlags();
}

void Phosphor::setEnabled(bool en) {
    enabled = en;
    clearRequested = true;
    applyWaterfallFlags();
    if (!en) {
        // Release the persistence memory while off
        std::lock_guard<std::mutex> lck(mtx);
        buffer.resize(0);
        sigWidth = 0;
    }
    core::configManager.acquire();
    core::configManager.conf["phosphor"] = en;
    core::configManager.release(true);
}

void Phosphor::setEmaRate(float rate) {
    emaRate = std::clamp<float>(rate, 0.0001f, 0.95f);
    core::configManager.acquire();
    core::configManager.conf["phosphorEMA"] = (float)emaRate;
    core::configManager.release(true);
}

void Phosphor::setIntensity(float value) {
    intensity = std::clamp<float>(value, 0.05f, 50.0f);
    core::configManager.acquire();
    core::configManager.conf["phosphorIntensity"] = (float)intensity;
    core::configManager.release(true);
}

void Phosphor::setGamma(float value) {
    gamma = std::clamp<float>(value, 0.2f, 3.0f);
    core::configManager.acquire();
    core::configManager.conf["phosphorGamma"] = (float)gamma;
    core::configManager.release(true);
}

void Phosphor::setShowTrace(bool show) {
    showTrace = show;
    applyWaterfallFlags();
    core::configManager.acquire();
    core::configManager.conf["phosphorTrace"] = show;
    core::configManager.release(true);
}

void Phosphor::resetSettings() {
    setEmaRate(DEFAULT_EMA_RATE);
    setIntensity(DEFAULT_INTENSITY);
    setGamma(DEFAULT_GAMMA);
}

void Phosphor::clear() {
    clearRequested = true;
}

void Phosphor::applyWaterfallFlags() {
    // The persistence display replaces the grid and the filled trace. The live line is optional.
    // Both persistence views share these flags, so take the other one into account
    const bool on = gui::fosphor.isEnabled() || gui::phosphor.isEnabled();
    const bool trace = (gui::fosphor.isEnabled() && gui::fosphor.getShowTrace()) ||
                       (gui::phosphor.isEnabled() && gui::phosphor.getShowTrace());
    gui::waterfall.fftGridVisible = !on;
    gui::waterfall.fftTraceFillVisible = !on;
    gui::waterfall.fftTraceVisible = !on || trace;
}

void Phosphor::fftPushed(ImGui::WaterFall::FFTPushedArgs args, void* ctx) {
    ((Phosphor*)ctx)->accumulate(args);
}

void Phosphor::fftPreDraw(ImGui::WaterFall::FFTRedrawArgs args, void* ctx) {
    ((Phosphor*)ctx)->draw(args);
}

// DSP thread
void Phosphor::accumulate(const ImGui::WaterFall::FFTPushedArgs& args) {
    if (!enabled || !args.data || args.width <= 0) { return; }

    std::lock_guard<std::mutex> lck(mtx);

    const bool changed = (args.width != sigWidth) || (args.rawFFTSize != sigRawSize) ||
                         (args.viewBandwidth != sigViewBw) || (args.viewOffset != sigViewOffset) ||
                         (args.centerFrequency != sigCenter);
    if (clearRequested.exchange(false) || changed) {
        sigWidth = args.width;
        sigRawSize = args.rawFFTSize;
        sigViewBw = args.viewBandwidth;
        sigViewOffset = args.viewOffset;
        sigCenter = args.centerFrequency;
        buffer.resize(args.width);
    }

    buffer.addFrame(args.data, args.width, emaRate);
}

// UI thread, before the grid and trace are drawn
void Phosphor::draw(const ImGui::WaterFall::FFTRedrawArgs& args) {
    if (!enabled) { return; }

    // The plot area below the top border line
    const int w = (int)roundf(args.max.x - args.min.x);
    const int h = (int)roundf(args.max.y - args.min.y) - 1;
    const float levelMin = gui::waterfall.getFFTMin();
    const float levelMax = gui::waterfall.getFFTMax();
    if (w <= 0 || h <= 0 || levelMax <= levelMin) { return; }

    const float g = gamma;
    if (g != lutGamma || lut.empty()) {
        PhosphorBuffer::buildLut(lut, g);
        lutGamma = g;
    }

    {
        std::lock_guard<std::mutex> lck(mtx);
        // Not caught up with a resize yet, nothing to show for this frame
        if (buffer.width() != w) { return; }
        pixels.resize((size_t)w * h);
        buffer.render(pixels.data(), h, levelMin, levelMax, intensity, lut.data());
    }

    GLuint tex = (GLuint)texture;
    if (!tex) {
        glGenTextures(1, &tex);
        texture = (unsigned int)tex;
    }
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());

    args.window->DrawList->AddImage((void*)(intptr_t)tex, ImVec2(args.min.x, args.min.y + 1), ImVec2(args.max.x, args.max.y));
}
