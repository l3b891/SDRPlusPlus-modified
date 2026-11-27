#include <gui/menus/fosphor.h>
#include <imgui.h>
#include <gui/gui.h>
#include <gui/style.h>
#include <gui/fosphor.h>
#include <gui/colormaps.h>
#include <string>
#include <vector>

namespace fosphormenu {
    std::vector<std::string> colorMapNames;
    std::string colorMapNamesTxt;
    int colorMapId = 0;

    void init() {
        gui::fosphor.init();

        // Color maps are all loaded before the menus are initialized
        colorMapNames.clear();
        colorMapNamesTxt.clear();
        colorMapId = 0;
        for (auto const& [name, map] : colormaps::maps) {
            colorMapNames.push_back(name);
            colorMapNamesTxt += name;
            colorMapNamesTxt += '\0';
            if (name == gui::fosphor.getColorMap()) { colorMapId = (int)colorMapNames.size() - 1; }
        }
    }

    void draw(void* ctx) {
        float menuWidth = ImGui::GetContentRegionAvail().x;

        bool enabled = gui::fosphor.isEnabled();
        if (ImGui::Checkbox("Enabled##_sdrpp_fosphor", &enabled)) {
            gui::fosphor.setEnabled(enabled);
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Replaces the spectrum plot with a persistence display\n(frames averaged over time, gr-fosphor style).");
        }

        if (!colorMapNames.empty()) {
            // Follow the setting (it also changes through Reset to default)
            for (size_t i = 0; i < colorMapNames.size(); i++) {
                if (colorMapNames[i] == gui::fosphor.getColorMap()) { colorMapId = (int)i; }
            }
            ImGui::LeftLabel("Color table");
            ImGui::FillWidth();
            if (ImGui::Combo("##_sdrpp_fosphor_cmap", &colorMapId, colorMapNamesTxt.c_str())) {
                gui::fosphor.setColorMap(colorMapNames[colorMapId]);
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("Any color map. The same list is used for the waterfall (Display menu).");
            }
        }

        float rate = gui::fosphor.getEmaRate();
        ImGui::LeftLabel("EMA rate");
        ImGui::FillWidth();
        if (ImGui::InputFloat("##_sdrpp_fosphor_ema", &rate, 0.001f, 0.01f, "%.4f")) {
            gui::fosphor.setEmaRate(rate);
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Smoothing factor per displayed FFT frame (0.0001 - 0.95).\nLower = longer persistence, higher = shorter trails.");
        }

        float intensity = gui::fosphor.getIntensity();
        ImGui::LeftLabel("Intensity");
        ImGui::FillWidth();
        if (ImGui::InputFloat("##_sdrpp_fosphor_intensity", &intensity, 0.1f, 0.5f, "%.2f")) {
            gui::fosphor.setIntensity(intensity);
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Brightness of the persistence.\nHigher = weak traces reach the hotter colors.");
        }

        bool trace = gui::fosphor.getShowTrace();
        if (ImGui::Checkbox("Show live trace##_sdrpp_fosphor_trace", &trace)) {
            gui::fosphor.setShowTrace(trace);
        }

        if (ImGui::Button("Clear persistence##_sdrpp_fosphor_clear", ImVec2(menuWidth, 0))) {
            gui::fosphor.clear();
        }

        if (ImGui::Button("Reset to default##_sdrpp_fosphor_reset", ImVec2(menuWidth, 0))) {
            gui::fosphor.resetSettings();
        }
    }
}
