#pragma once

#include <Geode/Geode.hpp>
#include <cstdint>
#include <vector>

namespace image_importer {

    geode::Result<int> importImage(
        LevelEditorLayer* editorLayer,
        std::vector<std::uint8_t> const& bytes,
        int triangleCount,
        bool removeBackground
    );

}