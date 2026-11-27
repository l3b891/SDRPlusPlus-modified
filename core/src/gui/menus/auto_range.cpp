#include <gui/menus/auto_range.h>
#include <imgui.h>
#include <gui/gui.h>
#include <gui/style.h>
#include <gui/auto_range.h>
#include <algorithm>

namespace autorangemenu {
    void init() {
        gui::autoRange.init();
    }

    void draw(void* ctx) {
        float menuWidth = ImGui::GetContentRegionAvail().x;
        bool enabled = gui::autoRange.isEnabled();
        if (ImGui::Checkbox("Continuous Auto Range##_sdrpp_auto_range", &enabled)) {
            gui::autoRange.setEnabled(enabled);
        }

        bool lines = gui::autoRange.getDrawLines();
        if (ImGui::Checkbox("Show noise floor / max lines##_sdrpp_auto_range_lines", &lines)) {
            gui::autoRange.setDrawLines(lines);
        }

        float rate = gui::autoRange.getEmaRate();
        ImGui::LeftLabel("EMA rate");
        ImGui::FillWidth();
        if (ImGui::InputFloat("##_sdrpp_auto_range_ema", &rate, 0.01f, 0.1f, "%.4f")) {
            gui::autoRange.setEmaRate(rate);
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Smoothing factor per displayed FFT frame (0.0001 - 1.0).\nLower = smoother/slower, 1.0 = no smoothing.");
        }

        float minPad = gui::autoRange.getMinPadding();
        ImGui::LeftLabel("Min padding (dB)");
        ImGui::FillWidth();
        if (ImGui::InputFloat("##_sdrpp_auto_range_minpad", &minPad, 1.0f, 5.0f, "%.1f")) {
            gui::autoRange.setMinPadding(minPad);
        }
        if (ImGui::IsItemHovered()) { ImGui::SetTooltip("Extra dB shown below the noise floor.\n0 = nothing below the floor is visible."); }

        float maxPad = gui::autoRange.getMaxPadding();
        ImGui::LeftLabel("Max padding (dB)");
        ImGui::FillWidth();
        if (ImGui::InputFloat("##_sdrpp_auto_range_maxpad", &maxPad, 1.0f, 5.0f, "%.1f")) {
            gui::autoRange.setMaxPadding(maxPad);
        }
        if (ImGui::IsItemHovered()) { ImGui::SetTooltip("Extra dB shown above the max.\n0 = nothing above the max is visible."); }

        if (ImGui::Button("Fit to current##_sdrpp_auto_range_snap", ImVec2(menuWidth, 0))) {
            gui::autoRange.snapToCurrent();
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Recompute noise floor / peak from the next FFT frame\nand set the range immediately (one-shot).");
        }

        if (ImGui::Button("Reset to default##_sdrpp_auto_range_reset", ImVec2(menuWidth, 0))) {
            gui::autoRange.resetSettings();
        }

        if ((enabled || lines) && gui::autoRange.hasStats()) {
            ImGui::Text("Noise floor: %.1f dB   Max: %.1f dB", gui::autoRange.getNoiseFloor(), gui::autoRange.getPeak());
        }
    }
}
