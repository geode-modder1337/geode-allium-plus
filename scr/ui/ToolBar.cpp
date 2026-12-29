#include "ToolBar.hpp"
#include "UIHelpers.hpp"
#include "EditorInput.hpp"

#include "../ArtStudioPopup.hpp"
#include "../ArtStudioSettingsPopup.hpp"
#include "../ObjectBrushPopup.hpp"
#include "../ShapeEditorPopup.hpp"
#include "../ShapePresetsPopup.hpp"
#include "../TextStudioPopup.hpp"
#include "../ImageImporterPopup.hpp"

#include "../LassoTool.hpp"
#include "../FillTool.hpp"
#include "../ShapePresets.hpp"
#include "../DropperTool.hpp"

#include "../tools/LassoToolUI.hpp"
#include "../tools/ShapePresetsUI.hpp"

namespace art_studio_ui {

    std::vector<geode::Ref<CCNode>> createToolButtons() {
        std::vector<geode::Ref<CCNode>> buttons;

        auto addButton = [&](
            const char* icon,
            const char* id,
            std::function<void(CCMenuItemSpriteExtra*)> callback
        ) {
            CCSprite* background = nullptr;

            auto button = createIconButton(
                icon,
                id,
                callback,
                &background
            );

            if (!button) {
                return;
            }

            if (std::string(id) == "allium-plus-object-brush") {
                g_brushButtonBackground = background;
            }
            else if (std::string(id) == "allium-plus-lasso-tool") {
                lasso_tool_ui::setButtonBackground(background);
            }
            else if (std::string(id) == "allium-plus-shape-presets") {
                shape_presets_ui::setButtonBackground(background);
            }
            else if (std::string(id) == "allium-plus-fill-tool") {
                fill_tool::setButtonBackground(background);
            }
            else if (std::string(id) == "allium-plus-dropper-tool") {
                dropper_tool::setButtonBackground(background);
            }

            buttons.push_back(button);
        };

        // SETTINGS

        addButton(
            "Settings.png"_spr,
            "allium-plus-brush-settings",
            [](CCMenuItemSpriteExtra*) {
                if (auto popup = ArtStudioSettingsPopup::create()) {
                    popup->show();
                }
            }
        );

        // OBJECT SETTINGS

        addButton(
            "ParameterTool.png"_spr,
            "allium-plus-object-settings",
            [](CCMenuItemSpriteExtra*) {
                if (auto popup = ArtStudioPopup::create()) {
                    popup->show();
                }
            }
        );

        // OBJECT BRUSH

        addButton(
            "BrushTool.png"_spr,
            "allium-plus-object-brush",
            [](CCMenuItemSpriteExtra*) {
                g_brushSource = static_cast<BrushSource>(
                    std::clamp(
                        Mod::get()->getSavedValue<int>(
                            "brush-source",
                            0
                        ),
                        0,
                        1
                    )
                );

                g_brushMode = static_cast<BrushMode>(
                    std::clamp(
                        Mod::get()->getSavedValue<int>(
                            "brush-mode",
                            0
                        ),
                        0,
                        3
                    )
                );

                g_geometryBrushWidth = std::clamp(
                    Mod::get()->getSavedValue<float>(
                        "brush-geometry-width",
                        30.f
                    ),
                    3.f,
                    300.f
                );

                if (
                    !g_brushActive &&
                    g_brushSource == BrushSource::BlockSet
                ) {
                    if (!loadSelectedBrushSet()) {
                        if (auto popup = ObjectBrushPopup::create()) {
                            popup->show();
                        }

                        return;
                    }
                }

                dropper_tool::setActive(false);

                editor_input::toggleBrushTool(
                    EditorUI::get()
                );
            }
        );

        // SHAPE EDITOR

        addButton(
            "PolygonTool.png"_spr,
            "allium-plus-shape-editor",
            [](CCMenuItemSpriteExtra*) {
                if (auto popup = ShapeEditorPopup::create()) {
                    popup->show();
                }
            }
        );

        // SHAPE PRESETS

        addButton(
            "ShapeTool.png"_spr,
            "allium-plus-shape-presets",
            [](CCMenuItemSpriteExtra*) {
                if (shape_presets::isActive()) {
                    shape_presets::setActive(false);
                    shape_presets::cancel();

                    updatePresetButtonVisual();
                    return;
                }

                dropper_tool::setActive(false);

                if (auto popup = ShapePresetsPopup::create()) {
                    popup->show();
                }
            }
        );

        // LASSO TOOL

        addButton(
            "LassoTool.png"_spr,
            "allium-plus-lasso-tool",
            [](CCMenuItemSpriteExtra*) {
                bool enable = !lasso_tool::isActive();

                if (enable) {
                    g_brushActive = false;
                    clearGlobalBrushPreview();
                    updateBrushButtonVisual();

                    dropper_tool::setActive(false);

                    lasso_tool::setActive(false);
                    fill_tool::setActive(false);

                    shape_presets::setActive(false);
                    shape_presets::cancel();
                }

                lasso_tool::setActive(enable);

                updateLassoButtonVisual();
                updatePresetButtonVisual();
                fill_tool::updateButtonVisual();
            }
        );

        // FILL TOOL

        addButton(
            "FillTool.png"_spr,
            "allium-plus-fill-tool",
            [](CCMenuItemSpriteExtra*) {
                bool enable = !fill_tool::isActive();

                if (enable) {
                    g_brushActive = false;
                    clearGlobalBrushPreview();
                    updateBrushButtonVisual();

                    dropper_tool::setActive(false);

                    lasso_tool::setActive(false);
                    updateLassoButtonVisual();

                    shape_presets::setActive(false);
                    shape_presets::cancel();
                    updatePresetButtonVisual();
                }

                fill_tool::setActive(enable);
            }
        );

        // DROPPER TOOL

        addButton(
            "DropperTool.png"_spr,
            "allium-plus-dropper-tool",
            [](CCMenuItemSpriteExtra*) {
                bool enable = !dropper_tool::isActive();

                if (enable) {
                    g_brushActive = false;
                    clearGlobalBrushPreview();
                    updateBrushButtonVisual();

                    lasso_tool::setActive(false);
                    updateLassoButtonVisual();

                    fill_tool::setActive(false);
                    fill_tool::updateButtonVisual();

                    shape_presets::setActive(false);
                    shape_presets::cancel();
                    updatePresetButtonVisual();
                }

                dropper_tool::setActive(enable);
            }
        );

        // IMAGE IMPORTER

        addButton(
            "ImageTool.png"_spr,
            "allium-plus-image-importer",
            [](CCMenuItemSpriteExtra*) {
                // Disable other drawing tools before opening the importer.
                g_brushActive = false;
                clearGlobalBrushPreview();
                updateBrushButtonVisual();

                lasso_tool::setActive(false);
                updateLassoButtonVisual();

                fill_tool::setActive(false);
                fill_tool::updateButtonVisual();

                dropper_tool::setActive(false);
                dropper_tool::updateButtonVisual();

                shape_presets::setActive(false);
                shape_presets::cancel();
                updatePresetButtonVisual();

                if (auto popup = ImageImporterPopup::create()) {
                    popup->show();
                }
            }
        );

        // TEXT STUDIO

        addButton(
            "TextTool.png"_spr,
            "allium-plus-text-studio",
            [](CCMenuItemSpriteExtra*) {
                if (auto popup = TextStudioPopup::create()) {
                    popup->show();
                }
            }
        );

        return buttons;
    }

}