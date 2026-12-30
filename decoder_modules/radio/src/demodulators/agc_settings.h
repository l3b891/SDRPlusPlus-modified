#pragma once
#include <dsp/loop/agc.h>
#include <config.h>
#include <imgui.h>
#include <gui/style.h>
#include <algorithm>
#include <cmath>
#include <string>

namespace demod {
    // AGC options shared by the AM, SSB and CW demodulators
    struct AGCSettings {
        int type = dsp::loop::AGC_INSTANT_ATTACK;
        float rate = 5.0f; // Hz, MU = rate / audio samplerate

        dsp::loop::AGCType getType() const { return (dsp::loop::AGCType)type; }

        // 'conf' is the config object of one demodulator. The config must be acquired.
        void load(json& conf) {
            if (conf.contains("agcType")) { type = std::clamp<int>(conf["agcType"], 0, 2); }
            // Older configs only have "agcDecay", which was in the same unit
            if (conf.contains("agcDecay")) { rate = conf["agcDecay"]; }
            if (conf.contains("agcRate")) { rate = conf["agcRate"]; }
        }

        template <class D>
        void draw(const std::string& id, ConfigManager* config, const std::string& name, const char* mode, D& dsp, double samplerate) {
            float menuWidth = ImGui::GetContentRegionAvail().x;
            bool changed = false;

            ImGui::LeftLabel("AGC");
            ImGui::SetNextItemWidth(menuWidth - ImGui::GetCursorPosX());
            if (ImGui::Combo(("##_radio_agc_type_" + id).c_str(), &type, "Off\0On\0On With Instant Attack\0")) {
                dsp.setAGCType(getType());
                changed = true;
            }

            bool off = (type == dsp::loop::AGC_OFF);
            if (off) { style::beginDisabled(); }
            ImGui::LeftLabel("EMA Rate");
            ImGui::SetNextItemWidth(menuWidth - ImGui::GetCursorPosX());
            float value = rate;
            if (ImGui::InputFloat(("##_radio_agc_rate_" + id).c_str(), &value, 0.0f, 0.0f, "%g") && std::isfinite(value)) {
                rate = std::max<float>(value, 0.0f);
                dsp.setAGCMu(rate / samplerate);
                changed = true;
            }
            if (off) { style::endDisabled(); }

            if (changed) {
                config->acquire();
                config->conf[name][mode]["agcType"] = type;
                config->conf[name][mode]["agcRate"] = rate;
                config->release(true);
            }
        }
    };
}
