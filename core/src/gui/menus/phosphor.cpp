#include <gui/menus/phosphor.h>
#include <imgui.h>
#include <gui/gui.h>
#include <gui/style.h>
#include <gui/phosphor.h>

namespace phosphormenu {
    void init() {
        gui::phosphor.init();
    }

    void draw(void* ctx) {
        float menuWidth = ImGui::GetContentRegionAvail().x;

        bool enabled = gui::phosphor.isEnabled();
        if (ImGui::Checkbox("Enabled##_sdrpp_phosphor", &enabled)) {
            gui::phosphor.setEnabled(enabled);
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Replaces the spectrum plot with a persistence display\n(frames averaged over time, gr-fosphor colors).");
        }

        float rate = gui::phosphor.getEmaRate();
        ImGui::LeftLabel("EMA rate");
        ImGui::FillWidth();
        if (ImGui::InputFloat("##_sdrpp_phosphor_ema", &rate, 0.001f, 0.01f, "%.4f")) {
            gui::phosphor.setEmaRate(rate);
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Smoothing factor per displayed FFT frame (0.0001 - 0.95).\nLower = longer persistence, higher = shorter trails.");
        }

        float intensity = gui::phosphor.getIntensity();
        ImGui::LeftLabel("Intensity");
        ImGui::FillWidth();
        if (ImGui::InputFloat("##_sdrpp_phosphor_intensity", &intensity, 0.1f, 0.5f, "%.2f")) {
            gui::phosphor.setIntensity(intensity);
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Brightness of the persistence.\nHigher = weak traces reach the hotter colors.");
        }

        float gamma = gui::phosphor.getGamma();
        ImGui::LeftLabel("Gamma");
        ImGui::FillWidth();
        if (ImGui::InputFloat("##_sdrpp_phosphor_gamma", &gamma, 0.05f, 0.2f, "%.2f")) {
            gui::phosphor.setGamma(gamma);
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Intensity response curve (0.2 - 3.0).\n1 = linear, lower = weak traces are lifted.");
        }

        bool trace = gui::phosphor.getShowTrace();
        if (ImGui::Checkbox("Show live trace##_sdrpp_phosphor_trace", &trace)) {
            gui::phosphor.setShowTrace(trace);
        }

        if (ImGui::Button("Clear persistence##_sdrpp_phosphor_clear", ImVec2(menuWidth, 0))) {
            gui::phosphor.clear();
        }

        if (ImGui::Button("Reset to default##_sdrpp_phosphor_reset", ImVec2(menuWidth, 0))) {
            gui::phosphor.resetSettings();
        }
    }
}
