#pragma once
#include <atomic>
#include <mutex>
#include <vector>
#include <string>
#include <cstdint>
#include <gui/widgets/waterfall.h>
#include <gui/fosphor_buffer.h>
#include <utils/event.h>

// Fosphor view: replaces the spectrum plot (grid + trace) with a persistence display in the style of
// gr-fosphor. Every FFT frame, after the waterfall has reduced it to display resolution, is accumulated into
// a histogram whose cells are exponential moving averages (see FosphorBuffer), and the histogram is drawn
// behind the spectrum with the classic fosphor color map.
// Turning it off restores the normal spectrum plot.
class Fosphor {
public:
    void init();

    void setEnabled(bool enabled);
    bool isEnabled() const { return enabled; }

    // Per displayed FFT frame (0.0001 - 0.95). Lower = longer persistence.
    void setEmaRate(float rate);
    float getEmaRate() const { return emaRate; }

    // Brightness: scales the accumulated intensity before the color lookup
    void setIntensity(float intensity);
    float getIntensity() const { return intensity; }

    // Color table used for the persistence: the name of any color map in colormaps::maps
    // (the built-in "Fosphor" map by default). UI thread only.
    void setColorMap(const std::string& name);
    const std::string& getColorMap() const { return colorMapName; }

    // Draw the live (instantaneous) trace line on top of the persistence
    void setShowTrace(bool show);
    bool getShowTrace() const { return showTrace; }

    void resetSettings();

    // Drop the accumulated persistence
    void clear();

    static constexpr float DEFAULT_EMA_RATE = 0.01f;
    static constexpr float DEFAULT_INTENSITY = 1.5f;
    static constexpr const char* DEFAULT_COLOR_MAP = "Fosphor";

private:
    static void fftPushed(ImGui::WaterFall::FFTPushedArgs args, void* ctx);
    static void fftPreDraw(ImGui::WaterFall::FFTRedrawArgs args, void* ctx);
    void accumulate(const ImGui::WaterFall::FFTPushedArgs& args);
    void draw(const ImGui::WaterFall::FFTRedrawArgs& args);
    void applyWaterfallFlags();

    std::atomic<bool> enabled{ false };
    std::atomic<bool> showTrace{ false };
    std::atomic<float> emaRate{ DEFAULT_EMA_RATE };
    std::atomic<float> intensity{ DEFAULT_INTENSITY };
    std::atomic<bool> clearRequested{ true };

    // Shared between the DSP thread (accumulate) and the UI thread (draw)
    std::mutex mtx;
    FosphorBuffer buffer;

    // What the accumulated columns refer to. Persistence is stored per screen column of the current view, so
    // anything that changes this invalidates it.
    int sigWidth = 0;
    int sigRawSize = 0;
    double sigViewBw = 0.0;
    double sigViewOffset = 0.0;
    double sigCenter = 0.0;

    // UI thread only
    std::string colorMapName = DEFAULT_COLOR_MAP;
    bool lutDirty = true;
    std::vector<uint32_t> lut;
    std::vector<uint32_t> pixels;
    unsigned int texture = 0;

    EventHandler<ImGui::WaterFall::FFTPushedArgs> pushedHandler;
    EventHandler<ImGui::WaterFall::FFTRedrawArgs> preDrawHandler;
};
