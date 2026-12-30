
#pragma once

#include <Geode/Geode.hpp>
#include <Geode/ui/SliderNode.hpp>

#include <algorithm>
#include <functional>
#include <string>

#include "ui/EditorInput.hpp"
#include "PolygonSettings.hpp"
#include "ObjectBrushPopup.hpp"

using namespace geode::prelude;

extern bool g_brushFreePlacement;
extern float g_geometryBrushOverlapSetting;

class ArtStudioSettingsPopup : public geode::Popup {
protected:
    CCScrollView* m_scroll = nullptr;
    CCNode* m_content = nullptr;
    CCNode* m_pages[3] = {nullptr, nullptr, nullptr};

    CCMenuItemToggler* m_freePlacementToggler = nullptr;
    CCLabelBMFont* m_setNameLabel = nullptr;

    int m_activeTab = 0;

    static constexpr float VIEW_WIDTH = 400.f;
    static constexpr float VIEW_HEIGHT = 178.f;
    static constexpr float CONTENT_HEIGHT = 340.f;

    void addSmallButton(
        CCNode* parent,
        const char* text,
        float x,
        float y,
        std::function<void()> callback
    ) {
        auto menu = CCMenu::create();
        menu->setPosition({x, y});

        auto sprite = ButtonSprite::create(
            text,
            24,
            0,
            0.24f,
            false,
            "bigFont.fnt",
            "GJ_button_01.png",
            0.f
        );

        auto item = CCMenuItemExt::createSpriteExtra(
            sprite,
            [callback](CCMenuItemSpriteExtra*) {
                callback();
            }
        );

        menu->addChild(item);
        parent->addChild(menu, 5);
    }

    void addWideButton(
        CCNode* parent,
        const char* text,
        float x,
        float y,
        std::function<void()> callback
    ) {
        auto menu = CCMenu::create();
        menu->setPosition({x, y});

        auto sprite = ButtonSprite::create(
            text,
            65,
            0,
            0.29f,
            false,
            "bigFont.fnt",
            "GJ_button_01.png",
            0.f
        );

        auto item = CCMenuItemExt::createSpriteExtra(
            sprite,
            [callback](CCMenuItemSpriteExtra*) {
                callback();
            }
        );

        menu->addChild(item);
        parent->addChild(menu, 5);
    }

    void addSection(
        CCNode* parent,
        const char* title,
        float y
    ) {
        auto background = CCLayerColor::create(
            {75, 35, 22, 190},
            370.f,
            25.f
        );

        background->setPosition({10.f, y - 12.f});
        parent->addChild(background);

        auto label = CCLabelBMFont::create(
            title,
            "bigFont.fnt"
        );

        label->setAnchorPoint({0.f, 0.5f});
        label->setScale(0.34f);
        label->setPosition({22.f, y});
        label->setColor({255, 205, 65});

        parent->addChild(label);
    }

    void addSliderRow(
        CCNode* parent,
        const char* title,
        float* value,
        float minimum,
        float maximum,
        float step,
        float y,
        int precision,
        std::function<void(float)> save
    ) {
        auto label = CCLabelBMFont::create(
            title,
            "bigFont.fnt"
        );

        label->setAnchorPoint({0.f, 0.5f});
        label->setScale(0.25f);
        label->setPosition({22.f, y});

        parent->addChild(label);

        auto valueLabel = CCLabelBMFont::create(
            "",
            "bigFont.fnt"
        );

        valueLabel->setScale(0.23f);
        valueLabel->setPosition({320.f, y});

        parent->addChild(valueLabel);

        auto update = [
            value,
            minimum,
            maximum,
            valueLabel,
            precision,
            save
        ]() {
            *value = std::clamp(
                *value,
                minimum,
                maximum
            );

            valueLabel->setString(
                fmt::format(
                    "{:.{}f}",
                    *value,
                    precision
                ).c_str()
            );

            save(*value);
        };

        auto slider = geode::SliderNode::create(
            [value, minimum, maximum, update](
                geode::SliderNode*,
                float next
            ) {
                *value = std::clamp(
                    next,
                    minimum,
                    maximum
                );

                update();
            }
        );

        if (slider) {
            slider->setMin(minimum);
            slider->setMax(maximum);
            slider->setSnapStep(step);
            slider->setContentSize({105.f, 10.f});
            slider->setPosition({220.f, y});
            slider->setTouchPriority(
                kCCMenuHandlerPriority - 1
            );

            parent->addChild(slider, 4);
            slider->setValue(*value);
        }

        addSmallButton(
            parent,
            "<",
            355.f,
            y,
            [value, minimum, step, update]() {
                *value = std::max(
                    minimum,
                    *value - step
                );

                update();
            }
        );

        addSmallButton(
            parent,
            ">",
            385.f,
            y,
            [value, maximum, step, update]() {
                *value = std::min(
                    maximum,
                    *value + step
                );

                update();
            }
        );

        update();
    }

    void addChoiceRow(
        CCNode* parent,
        const char* title,
        CCLabelBMFont* valueLabel,
        float y,
        std::function<void(int)> change
    ) {
        auto label = CCLabelBMFont::create(
            title,
            "bigFont.fnt"
        );

        label->setAnchorPoint({0.f, 0.5f});
        label->setScale(0.25f);
        label->setPosition({22.f, y});

        parent->addChild(label);

        valueLabel->setScale(0.25f);
        valueLabel->setPosition({220.f, y});

        parent->addChild(valueLabel);

        addSmallButton(
            parent,
            "<",
            355.f,
            y,
            [change]() {
                change(-1);
            }
        );

        addSmallButton(
            parent,
            ">",
            385.f,
            y,
            [change]() {
                change(1);
            }
        );
    }

    void saveBrushMode() {
        Mod::get()->setSavedValue<int>(
            "brush-mode",
            static_cast<int>(g_brushMode)
        );
    }

    void saveBrushSource() {
        Mod::get()->setSavedValue<int>(
            "brush-source",
            static_cast<int>(g_brushSource)
        );
    }

    void updateSetLabel() {
        if (!m_setNameLabel) {
            return;
        }

        loadBrushSetNames();

        if (
            g_brushSelectedSet < 0 ||
            g_brushSelectedSet >=
                static_cast<int>(g_brushSetNames.size())
        ) {
            m_setNameLabel->setString("NO SET SELECTED");
            return;
        }

        m_setNameLabel->setString(
            fmt::format(
                "{} / {}: {}",
                g_brushSelectedSet + 1,
                g_brushSetNames.size(),
                g_brushSetNames[g_brushSelectedSet]
            ).c_str()
        );
    }

    void changeBrushSet(int direction) {
        loadBrushSetNames();

        if (g_brushSetNames.empty()) {
            g_brushSelectedSet = -1;
            updateSetLabel();
            return;
        }

        if (
            g_brushSelectedSet < 0 ||
            g_brushSelectedSet >=
                static_cast<int>(g_brushSetNames.size())
        ) {
            g_brushSelectedSet = 0;
        }
        else {
            int count = static_cast<int>(
                g_brushSetNames.size()
            );

            g_brushSelectedSet =
                (g_brushSelectedSet + direction + count) % count;
        }

        Mod::get()->setSavedValue<int>(
            "brush-selected-set",
            g_brushSelectedSet
        );

        loadSelectedBrushSet();
        updateSetLabel();
    }

    const char* getBrushModeName() const {
        switch (g_brushMode) {
            case BrushMode::Stamp:
                return "STAMP";

            case BrushMode::Line:
                return "LINE";

            case BrushMode::LinearPoints:
                return "LINEAR POINTS";

            case BrushMode::CurvePoints:
                return "CURVE POINTS";

            default:
                return "STAMP";
        }
    }

    void changeBrushMode(int direction) {
        int mode = static_cast<int>(g_brushMode);

        mode = (mode + direction + 4) % 4;

        g_brushMode = static_cast<BrushMode>(mode);

        saveBrushMode();
    }

    void changeBrushSource(int) {
        g_brushSource =
            g_brushSource == BrushSource::BlockSet
                ? BrushSource::Geometry
                : BrushSource::BlockSet;

        saveBrushSource();
    }

    void onFreePlacementToggled(CCObject*) {
        g_brushFreePlacement = !g_brushFreePlacement;

        Mod::get()->setSavedValue<bool>(
            "brush-free-placement",
            g_brushFreePlacement
        );
    }

    void showTab(int tab) {
        m_activeTab = std::clamp(tab, 0, 2);

        for (int i = 0; i < 3; i++) {
            if (m_pages[i]) {
                m_pages[i]->setVisible(i == m_activeTab);
            }
        }

        if (m_scroll) {
            m_scroll->setContentOffset(
                ccp(
                    0.f,
                    VIEW_HEIGHT - CONTENT_HEIGHT
                )
            );
        }
    }

    void addTabButton(
        const char* title,
        float x,
        int tab
    ) {
        auto menu = CCMenu::create();
        menu->setPosition({x, 244.f});

        auto sprite = ButtonSprite::create(
            title,
            75,
            0,
            0.29f,
            false,
            "bigFont.fnt",
            "GJ_button_01.png",
            0.f
        );

        auto item = CCMenuItemExt::createSpriteExtra(
            sprite,
            [this, tab](CCMenuItemSpriteExtra*) {
                showTab(tab);
            }
        );

        menu->addChild(item);
        m_mainLayer->addChild(menu, 10);
    }

    void buildObjectBrushPage(CCNode* page) {
        addSection(
            page,
            "OBJECT BRUSH",
            315.f
        );

        auto sourceLabel = CCLabelBMFont::create(
            "",
            "bigFont.fnt"
        );

        auto updateSourceLabel = [sourceLabel]() {
            sourceLabel->setString(
                g_brushSource == BrushSource::Geometry
                    ? "GEOMETRY"
                    : "BLOCK SET"
            );
        };

        updateSourceLabel();

        addChoiceRow(
            page,
            "Brush Source",
            sourceLabel,
            270.f,
            [this, updateSourceLabel](int direction) {
                changeBrushSource(direction);
                updateSourceLabel();
            }
        );

        m_setNameLabel = CCLabelBMFont::create(
            "",
            "bigFont.fnt"
        );

        addChoiceRow(
            page,
            "Brush Set",
            m_setNameLabel,
            225.f,
            [this](int direction) {
                changeBrushSet(direction);
            }
        );

        updateSetLabel();

        auto distributionLabel = CCLabelBMFont::create(
            "",
            "bigFont.fnt"
        );

        auto updateDistribution = [distributionLabel]() {
            distributionLabel->setString(
                g_brushRandomMode
                    ? "RANDOM"
                    : "SEQUENTIAL"
            );
        };

        updateDistribution();

        auto distributionTitle = CCLabelBMFont::create(
            "Distribution",
            "bigFont.fnt"
        );

        distributionTitle->setAnchorPoint({0.f, 0.5f});
        distributionTitle->setScale(0.25f);
        distributionTitle->setPosition({22.f, 180.f});

        page->addChild(distributionTitle);

        distributionLabel->setScale(0.25f);
        distributionLabel->setPosition({220.f, 180.f});
        page->addChild(distributionLabel);

        addSmallButton(
            page,
            "SWITCH",
            355.f,
            180.f,
            [updateDistribution]() {
                g_brushRandomMode = !g_brushRandomMode;

                Mod::get()->setSavedValue<bool>(
                    "brush-random-mode",
                    g_brushRandomMode
                );

                updateDistribution();
            }
        );

        auto modeLabel = CCLabelBMFont::create(
            getBrushModeName(),
            "bigFont.fnt"
        );

        addChoiceRow(
            page,
            "Brush Mode",
            modeLabel,
            135.f,
            [this, modeLabel](int direction) {
                changeBrushMode(direction);
                modeLabel->setString(getBrushModeName());
            }
        );

        auto freePlacementLabel = CCLabelBMFont::create(
            "Free Placement",
            "bigFont.fnt"
        );

        freePlacementLabel->setScale(0.27f);
        freePlacementLabel->setAnchorPoint({0.f, 0.5f});
        freePlacementLabel->setPosition({220.f, 90.f});

        page->addChild(freePlacementLabel, 5);

        auto freePlacementMenu = CCMenu::create();
        freePlacementMenu->setPosition({180.f, 90.f});
        freePlacementMenu->setTouchPriority(
            kCCMenuHandlerPriority - 1
        );

        m_freePlacementToggler =
            CCMenuItemToggler::createWithStandardSprites(
                this,
                menu_selector(
                    ArtStudioSettingsPopup::onFreePlacementToggled
                ),
                0.65f
            );

        if (!m_freePlacementToggler) {
            return;
        }

        m_freePlacementToggler->toggle(
            g_brushFreePlacement
        );

        freePlacementMenu->addChild(
            m_freePlacementToggler
        );

        page->addChild(freePlacementMenu, 6);

        addWideButton(
            page,
            "MANAGE SETS",
            200.f,
            45.f,
            [this]() {
                auto popup = ObjectBrushPopup::create();

                if (popup) {
                    popup->show();
                }
            }
        );
    }

    void buildGeometryBrushPage(CCNode* page) {
        addSection(
            page,
            "GEOMETRY BRUSH",
            315.f
        );

        addSliderRow(
            page,
            "Brush Width",
            &g_geometryBrushWidth,
            3.f,
            300.f,
            1.f,
            260.f,
            0,
            [](float value) {
                Mod::get()->setSavedValue<float>(
                    "brush-geometry-width",
                    value
                );
            }
        );

        addSliderRow(
            page,
            "Object Overlap",
            &g_geometryBrushOverlapSetting,
            0.f,
            5.f,
            0.05f,
            205.f,
            2,
            [](float value) {
                Mod::get()->setSavedValue<float>(
                    "brush-geometry-overlap",
                    value
                );
            }
        );

        auto hint = CCLabelBMFont::create(
            "CONTROLS HOW MUCH NEIGHBORING RECTANGLES OVERLAP",
            "bigFont.fnt"
        );

        hint->setScale(0.18f);
        hint->setPosition({200.f, 155.f});

        page->addChild(hint);
    }

    void buildPolygonPage(CCNode* page) {
        addSection(
            page,
            "POLYGON GENERATION",
            315.f
        );

        addSliderRow(
            page,
            "Triangle Padding",
            &g_polygonGenerationSettings.trianglePadding,
            0.f,
            12.f,
            0.25f,
            265.f,
            2,
            [](float value) {
                Mod::get()->setSavedValue<float>(
                    "polygon-triangle-padding",
                    value
                );
            }
        );

        addSliderRow(
            page,
            "Random Anchors",
            &g_polygonGenerationSettings.randomAnchors,
            0.f,
            100.f,
            1.f,
            215.f,
            0,
            [](float value) {
                Mod::get()->setSavedValue<float>(
                    "polygon-random-anchors",
                    value
                );
            }
        );

        addSliderRow(
            page,
            "Extra Anchor Points",
            &g_polygonGenerationSettings.extraAnchorPoints,
            0.f,
            100.f,
            1.f,
            165.f,
            0,
            [](float value) {
                Mod::get()->setSavedValue<float>(
                    "polygon-extra-anchor-points",
                    value
                );
            }
        );

        auto hint = CCLabelBMFont::create(
            "MORE ANCHORS = MORE TRIANGLES",
            "bigFont.fnt"
        );

        hint->setScale(0.20f);
        hint->setPosition({200.f, 105.f});

        page->addChild(hint);
    }

    bool init() {
        if (!Popup::init(430.f, 285.f)) {
            return false;
        }

        setTitle("ALLIUM PLUS SETTINGS");

        // Загружаем настройки Object Brush.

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

        g_brushRandomMode =
            Mod::get()->getSavedValue<bool>(
                "brush-random-mode",
                g_brushRandomMode
            );

        g_brushFreePlacement =
            Mod::get()->getSavedValue<bool>(
                "brush-free-placement",
                false
            );

        loadBrushSetNames();

        int savedSet = Mod::get()->getSavedValue<int>(
            "brush-selected-set",
            g_brushSelectedSet
        );

        if (
            savedSet >= 0 &&
            savedSet < static_cast<int>(g_brushSetNames.size())
        ) {
            g_brushSelectedSet = savedSet;
        }
        else if (g_brushSetNames.empty()) {
            g_brushSelectedSet = -1;
        }
        else {
            g_brushSelectedSet = 0;
        }

        loadSelectedBrushSet();

        // Загружаем настройки Geometry Brush.

        g_geometryBrushWidth = std::clamp(
            Mod::get()->getSavedValue<float>(
                "brush-geometry-width",
                30.f
            ),
            3.f,
            300.f
        );

        g_geometryBrushOverlapSetting = std::clamp(
            Mod::get()->getSavedValue<float>(
                "brush-geometry-overlap",
                0.35f
            ),
            0.f,
            5.f
        );

        // Загружаем независимые настройки полигонов.

        g_polygonGenerationSettings.trianglePadding =
            std::clamp(
                Mod::get()->getSavedValue<float>(
                    "polygon-triangle-padding",
                    0.f
                ),
                0.f,
                12.f
            );

        g_polygonGenerationSettings.randomAnchors =
            std::clamp(
                Mod::get()->getSavedValue<float>(
                    "polygon-random-anchors",
                    0.f
                ),
                0.f,
                100.f
            );

        g_polygonGenerationSettings.extraAnchorPoints =
            std::clamp(
                Mod::get()->getSavedValue<float>(
                    "polygon-extra-anchor-points",
                    0.f
                ),
                0.f,
                100.f
            );

        // Создаём прокручиваемую область.

        m_content = CCNode::create();

        m_content->setContentSize({
            VIEW_WIDTH,
            CONTENT_HEIGHT
        });

        m_scroll = CCScrollView::create(
            CCSizeMake(
                VIEW_WIDTH,
                VIEW_HEIGHT
            )
        );

        if (!m_scroll) {
            return false;
        }

        m_scroll->setPosition({15.f, 43.f});
        m_scroll->setDirection(
            kCCScrollViewDirectionVertical
        );

        m_scroll->setBounceable(true);
        m_scroll->setTouchEnabled(true);
        m_scroll->setContainer(m_content);

        m_mainLayer->addChild(m_scroll);

        // Создаём три независимые страницы.

        for (int i = 0; i < 3; i++) {
            m_pages[i] = CCNode::create();

            m_pages[i]->setContentSize({
                VIEW_WIDTH,
                CONTENT_HEIGHT
            });

            m_pages[i]->setVisible(i == 0);

            m_content->addChild(m_pages[i]);
        }

        buildObjectBrushPage(m_pages[0]);
        buildGeometryBrushPage(m_pages[1]);
        buildPolygonPage(m_pages[2]);

        // Переключатели вкладок.

        addTabButton("OBJECT BRUSH", 85.f, 0);
        addTabButton("GEOMETRY", 215.f, 1);
        addTabButton("POLYGONS", 345.f, 2);

        showTab(0);

        return true;
    }

public:
    static ArtStudioSettingsPopup* create() {
        auto ret = new ArtStudioSettingsPopup();

        if (ret->init()) {
            ret->autorelease();
            return ret;
        }

        delete ret;
        return nullptr;
    }
};
