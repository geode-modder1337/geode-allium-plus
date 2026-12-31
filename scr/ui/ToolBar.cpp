#include "ToolBar.hpp"
#include "UIHelpers.hpp"
#include "EditorInput.hpp"

#include "../ArtStudioPopup.hpp"
#include "../ArtStudioSettingsPopup.hpp"
#include "../ObjectBrushPopup.hpp"
#include "../ShapeEditorPopup.hpp"
#include "../ShapePresetsPopup.hpp"
#include "../TextStudioPopup.hpp"

#include "../LassoTool.hpp"
#include "../FillTool.hpp"
#include "../ShapePresets.hpp"
#include "../DropperTool.hpp"
#include "../ReferenceImage.hpp"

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

            if (!button) return;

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

        addButton(
            "Settings.png"_spr,
            "allium-plus-brush-settings",
            [](CCMenuItemSpriteExtra*) {
                reference_tool::setActive(false);

                if (auto popup = ArtStudioSettingsPopup::create()) {
                    popup->show();
                }
            }
        );

        addButton(
            "ParameterTool.png"_spr,
            "allium-plus-object-settings",
            [](CCMenuItemSpriteExtra*) {
                reference_tool::setActive(false);

                if (auto popup = ArtStudioPopup::create()) {
                    popup->show();
                }
            }
        );

        addButton(
            "BrushTool.png"_spr,
            "allium-plus-object-brush",
            [](CCMenuItemSpriteExtra*) {
                reference_tool::setActive(false);

                g_brushSource = static_cast<BrushSource>(
                    std::clamp(
                        Mod::get()->getSavedValue<int>(
                            "brush-source", 0
                        ),
                        0,
                        1
                    )
                );

                g_brushMode = static_cast<BrushMode>(
                    std::clamp(
                        Mod::get()->getSavedValue<int>(
                            "brush-mode", 0
                        ),
                        0,
                        3
                    )
                );

                g_geometryBrushWidth = std::clamp(
                    Mod::get()->getSavedValue<float>(
                        "brush-geometry-width", 30.f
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

        addButton(
            "PolygonTool.png"_spr,
            "allium-plus-shape-editor",
            [](CCMenuItemSpriteExtra*) {
                reference_tool::setActive(false);

                if (auto popup = ShapeEditorPopup::create()) {
                    popup->show();
                }
            }
        );

        addButton(
            "ShapeTool.png"_spr,
            "allium-plus-shape-presets",
            [](CCMenuItemSpriteExtra*) {
                reference_tool::setActive(false);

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

        addButton(
            "LassoTool.png"_spr,
            "allium-plus-lasso-tool",
            [](CCMenuItemSpriteExtra*) {
                reference_tool::setActive(false);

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

        addButton(
            "FillTool.png"_spr,
            "allium-plus-fill-tool",
            [](CCMenuItemSpriteExtra*) {
                reference_tool::setActive(false);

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

        addButton(
            "DropperTool.png"_spr,
            "allium-plus-dropper-tool",
            [](CCMenuItemSpriteExtra*) {
                reference_tool::setActive(false);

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

        // REFERENCE IMAGE — SEPARATE TOOL

        addButton(
            "ReferenceTool.png"_spr,
            "allium-plus-reference-image",
            [](CCMenuItemSpriteExtra*) {
                reference_tool::buttonPressed(
                    EditorUI::get()
                );
            }
        );

        // IMAGE IMPORTER — EXISTING PLACEHOLDER

        addButton(
            "ImageTool.png"_spr,
            "allium-plus-image-importer",
            [](CCMenuItemSpriteExtra*) {
                // Intentionally does nothing.
            }
        );

        addButton(
            "TextTool.png"_spr,
            "allium-plus-text-studio",
            [](CCMenuItemSpriteExtra*) {
                reference_tool::setActive(false);

                if (auto popup = TextStudioPopup::create()) {
                    popup->show();
                }
            }
        );

        return buttons;
    }

}