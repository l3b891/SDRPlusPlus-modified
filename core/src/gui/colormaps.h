#pragma once
#include <string>
#include <vector>
#include <module.h>
#include <map>

namespace colormaps {
    struct Map {
        std::string name;
        std::string author;
        float* map;
        int entryCount;
    };

    void loadMap(std::string path);

    // Registers the color maps that are built into the program (currently the gr-fosphor one, "Fosphor")
    // unless a map with the same name was already loaded.
    void addBuiltinMaps();

    SDRPP_EXPORT std::map<std::string, Map> maps;
}