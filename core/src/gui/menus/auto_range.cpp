#include <gui/menus/auto_range.h>
#include <imgui.h>
#include <gui/gui.h>
#include <gui/style.h>
#include <core.h>
#include <algorithm>
#include <cmath>

namespace autorangemenu {
    // dB shown below the noise floor, and dB from the noise floor up to the top of the range
    float below = 6.0f;
    float above = 48.0f;

    void init() {
        core::configManager.acquire();
        below = core::configManager.conf["autoRangeMinPadding"];
        above = core::configManager.conf["autoRangeMaxAboveFloor"];
        core::configManager.release();
    }

    static void save() {
        core::configManager.acquire();
        core::configManager.conf["autoRangeMinPadding"] = below;
        core::configManager.conf["autoRangeMaxAboveFloor"] = above;
        core::configManager.release(true);
    }

    static void fit() {
        float floor;
        if (!gui::waterfall.getNoiseFloor(floor)) { return; }

        // Keep inside the range of the Min/Max sliders
        float min = std::clamp<float>(floor - below, -160.0f, -1.0f);
        float max = std::clamp<float>(floor + above, min + 1.0f, 0.0f);
        gui::mainWindow.setFFTRange(min, max);
    }

    void draw(void* ctx) {
        float menuWidth = ImGui::GetContentRegionAvail().x;

        ImGui::LeftLabel("Min below floor (dB)");
        ImGui::FillWidth();
        if (ImGui::InputFloat("##_sdrpp_auto_range_below", &below, 0.0f, 0.0f, "%.1f")) {
            below = std::isfinite(below) ? std::max<float>(below, 0.0f) : 6.0f;
            save();
        }

        ImGui::LeftLabel("Max above floor (dB)");
        ImGui::FillWidth();
        if (ImGui::InputFloat("##_sdrpp_auto_range_above", &above, 0.0f, 0.0f, "%.1f")) {
            above = std::isfinite(above) ? std::max<float>(above, 1.0f) : 48.0f;
            save();
        }

        if (ImGui::Button("Fit to current data##_sdrpp_auto_range_fit", ImVec2(menuWidth, 0))) {
            fit();
        }
    }
}
