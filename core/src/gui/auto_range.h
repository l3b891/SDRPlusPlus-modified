#pragma once
#include <atomic>
#include <vector>
#include <gui/widgets/waterfall.h>
#include <utils/event.h>

// Built-in auto range. Every FFT frame, after the waterfall has reduced it to display resolution
// (one value per plot pixel, zoom/pan applied), is passed through process(), which updates the smoothed
// (EMA) noise floor (median) and peak of the frame and sets the spectrum/waterfall min/max levels from them.
// It therefore measures exactly the values that are drawn, and its cost depends on the plot width rather
// than the FFT size.
class AutoRange {
public:
    void init();

    // Called from the DSP thread for each FFT frame (via WaterFall::onFFTPushed) with the display-resolution data.
    // rawFFTSize is the size of the FFT the data was reduced from (a change shifts the absolute noise floor).
    void process(const float* data, int width, int rawFFTSize);

    void setEnabled(bool enabled);
    bool isEnabled() const { return enabled; }

    void setDrawLines(bool draw);
    bool getDrawLines() const { return drawLines; }

    void setEmaRate(float rate);
    float getEmaRate() const { return emaRate; }

    // dB margin kept below the noise floor / above the peak
    void setMinPadding(float db);
    void setMaxPadding(float db);
    float getMinPadding() const { return minPadding; }
    float getMaxPadding() const { return maxPadding; }
    void resetPadding();
    // Resets padding and EMA rate
    void resetSettings();

    // One-shot: on the next FFT frame, recompute median/peak and apply the range immediately
    // (works whether auto-range is enabled or not).
    void snapToCurrent();

    // Latest computed values (valid when hasStats() is true)
    bool hasStats() const { return haveStats; }
    float getNoiseFloor() const { return emaFloor; }
    float getPeak() const { return emaPeak; }
    float getMin() const { return rangeMin; }
    float getMax() const { return rangeMax; }

    // Default dB margins around the noise floor / peak
    static constexpr float DEFAULT_MIN_PADDING = 6.0f;
    static constexpr float DEFAULT_MAX_PADDING = 32.0f;
    static constexpr float DEFAULT_EMA_RATE = 0.05f;

private:
    static void fftRedraw(ImGui::WaterFall::FFTRedrawArgs args, void* ctx);
    static void fftPushed(ImGui::WaterFall::FFTPushedArgs args, void* ctx);
    void drawLevelLines(const ImGui::WaterFall::FFTRedrawArgs& args);

    std::atomic<bool> enabled{ false };
    std::atomic<bool> drawLines{ false };
    std::atomic<float> emaRate{ DEFAULT_EMA_RATE };
    std::atomic<float> minPadding{ DEFAULT_MIN_PADDING };
    std::atomic<float> maxPadding{ DEFAULT_MAX_PADDING };
    std::atomic<bool> resetRequested{ true };
    std::atomic<bool> snapRequested{ false };

    std::atomic<bool> haveStats{ false };
    std::atomic<float> emaFloor{ 0.0f };
    std::atomic<float> emaPeak{ 0.0f };
    std::atomic<float> rangeMin{ -120.0f };
    std::atomic<float> rangeMax{ 0.0f };

    std::vector<float> scratch;
    int lastSize = 0;
    EventHandler<ImGui::WaterFall::FFTRedrawArgs> redrawHandler;
    EventHandler<ImGui::WaterFall::FFTPushedArgs> pushedHandler;
};
