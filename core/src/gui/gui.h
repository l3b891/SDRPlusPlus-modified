#pragma once
#include <gui/widgets/waterfall.h>
#include <gui/widgets/frequency_select.h>
#include <gui/widgets/menu.h>
#include <gui/dialogs/loading_screen.h>
#include <module.h>
#include <gui/main_window.h>
#include <gui/theme_manager.h>
#include <gui/auto_range.h>
#include <gui/fosphor.h>
#include <gui/phosphor.h>

namespace gui {
    SDRPP_EXPORT ImGui::WaterFall waterfall;
    SDRPP_EXPORT FrequencySelect freqSelect;
    SDRPP_EXPORT Menu menu;
    SDRPP_EXPORT ThemeManager themeManager;
    SDRPP_EXPORT MainWindow mainWindow;
    SDRPP_EXPORT AutoRange autoRange;
    SDRPP_EXPORT Fosphor fosphor;
    SDRPP_EXPORT Phosphor phosphor;

    void selectSource(std::string name);
};