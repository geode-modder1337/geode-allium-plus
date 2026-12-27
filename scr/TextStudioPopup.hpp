
#pragma once

#include "TextStudioCore.hpp"
#include "TextStudioShape.hpp"
#include "TextStudioOutlineAdapter.hpp"

#include <Geode/utils/async.hpp>
#include <Geode/utils/file.hpp>
#include <Geode/ui/TextInput.hpp>

#include <functional>
#include <optional>
#include <string>
#include <vector>
#include <utility>

using namespace geode::prelude;

class TextStudioPopup : public geode::Popup {
protected:
    cocos2d::CCLabelBMFont* m_fontLabel = nullptr;
    cocos2d::CCLabelBMFont* m_status = nullptr;
    geode::TextInput* m_textInput = nullptr;

    // Фон области предпросмотра.
    cocos2d::CCDrawNode* m_fontPreviewBackground = nullptr;

    // Обычный растровый текст, созданный выбранным TTF.
    cocos2d::CCLabelTTF* m_fontPreview = nullptr;

    void addButton(
        const char* text,
        float x,
        float y,
        std::function<void()> callback
    ) {
        auto menu = cocos2d::CCMenu::create();
        menu->setPosition({x, y});

        auto sprite = ButtonSprite::create(
            text,
            75,
            0,
            0.32f,
            false,
            "bigFont.fnt",
            "GJ_button_01.png",
            0.f
        );

        auto button = geode::cocos::CCMenuItemExt::createSpriteExtra(
            sprite,
            [callback](auto*) {
                callback();
            }
        );

        menu->addChild(button);
        m_mainLayer->addChild(menu);
    }

    void updateFontInfo() {
        auto paths = text_studio::getFontPaths();
        auto names = text_studio::getFontNames();

        if (paths.empty()) {
            m_fontLabel->setString("NO FONTS IMPORTED");
        }
        else {
            int selected = text_studio::getSelectedFont();

            if (
                selected < 0 ||
                selected >= static_cast<int>(paths.size())
            ) {
                selected = 0;
                text_studio::setSelectedFont(0);
            }

            std::string name =
                selected < static_cast<int>(names.size())
                    ? names[selected]
                    : "UNKNOWN FONT";

            m_fontLabel->setString(
                fmt::format(
                    "{} / {}: {}",
                    selected + 1,
                    paths.size(),
                    name
                ).c_str()
            );
        }

        m_status->setString(
            paths.empty()
                ? "IMPORT A FONT TO BEGIN"
                : "FONT READY"
        );

        updateFontPreview();
    }

    void saveText() {
        if (!m_textInput) {
            return;
        }

        Mod::get()->setSavedValue(
            "text-studio-text",
            m_textInput->getString()
        );
    }

    void openFontPicker() {
        saveText();
        this->onClose(nullptr);

        geode::async::spawn(
            geode::utils::file::pick(
                geode::utils::file::PickMode::OpenFile,
                geode::utils::file::FilePickOptions {
                    .filters = {
                        geode::utils::file::FilePickOptions::Filter {
                            .description = "TrueType fonts",
                            .files = {"*.ttf"}
                        }
                    }
                }
            ),
            [](geode::Result<std::optional<asp::fs::Path>> result) {
                if (!result) {
                    FLAlertLayer::create(
                        "Text Editor",
                        "Could not open the font picker.",
                        "OK"
                    )->show();

                    return;
                }

                auto selected = std::move(result).unwrap();

                if (
                    selected.has_value() &&
                    !text_studio::importFont(*selected)
                ) {
                    FLAlertLayer::create(
                        "Text Editor",
                        "Could not import this font. Make sure it is a valid TTF file.",
                        "OK"
                    )->show();
                }

                auto popup = TextStudioPopup::create();

                if (popup) {
                    popup->show();
                }
            }
        );
    }

    void updateFontPreview() {
        // Удаляем предыдущую растровую надпись.
        if (m_fontPreview) {
            m_fontPreview->removeFromParentAndCleanup(true);
            m_fontPreview = nullptr;
        }

        if (!m_fontPreviewBackground) {
            return;
        }

        // Рисуем только фон области предпросмотра.
        // Здесь больше нет построения полигонов или треугольников.
        m_fontPreviewBackground->clear();

        auto size = m_fontPreviewBackground->getContentSize();

        cocos2d::CCPoint corners[4] = {
            {-size.width * 0.5f, -size.height * 0.5f},
            { size.width * 0.5f, -size.height * 0.5f},
            { size.width * 0.5f,  size.height * 0.5f},
            {-size.width * 0.5f,  size.height * 0.5f}
        };

        m_fontPreviewBackground->drawPolygon(
            corners,
            4,
            ccc4f(0.025f, 0.045f, 0.075f, 0.92f),
            1.f,
            ccc4f(0.18f, 0.42f, 0.62f, 0.9f)
        );

        // Получаем текст.
        std::string text = m_textInput
            ? m_textInput->getString()
            : std::string{};

        if (text.empty()) {
            return;
        }

        // Получаем выбранный шрифт.
        auto paths = text_studio::getFontPaths();
        int selected = text_studio::getSelectedFont();

        if (
            paths.empty() ||
            selected < 0 ||
            selected >= static_cast<int>(paths.size())
        ) {
            return;
        }

        std::string const& fontPath = paths[selected];

        // Проверяем, что файл существует, читается
        // и хотя бы имеет корректную сигнатуру шрифта.
        auto fontDataResult = utils::file::readBinary(
            asp::fs::Path{fontPath}
        );

        if (!fontDataResult) {
            return;
        }

        auto fontData = std::move(fontDataResult).unwrap();

        if (fontData.size() < 12) {
            return;
        }

        auto const* bytes =
            reinterpret_cast<unsigned char const*>(fontData.data());

        bool validSignature =
            (
                bytes[0] == 0x00 &&
                bytes[1] == 0x01 &&
                bytes[2] == 0x00 &&
                bytes[3] == 0x00
            ) ||
            (
                bytes[0] == 'O' &&
                bytes[1] == 'T' &&
                bytes[2] == 'T' &&
                bytes[3] == 'O'
            ) ||
            (
                bytes[0] == 't' &&
                bytes[1] == 'r' &&
                bytes[2] == 'u' &&
                bytes[3] == 'e'
            ) ||
            (
                bytes[0] == 't' &&
                bytes[1] == 'y' &&
                bytes[2] == 'p' &&
                bytes[3] == '1'
            );

        if (!validSignature) {
            return;
        }

        // ВАЖНО:
        // CCLabelTTF самостоятельно растеризует текст
        // выбранным TTF-файлом.
        //
        // Мы НЕ вызываем:
        // - TTFFontParser::parse_data()
        // - buildGlyphShapes()
        // - triangulateGlyph()
        // - textStudioDrawFontPreview()
        //
        // Поэтому мини-предпросмотр больше не зависит
        // от геометрического генератора Text Studio.

        auto label = cocos2d::CCLabelTTF::create(
            text.c_str(),
            fontPath.c_str(),
            25.f,
            cocos2d::CCSizeMake(280.f, 40.f),
            kCCTextAlignmentCenter,
            kCCVerticalTextAlignmentCenter
        );

        if (!label) {
            return;
        }

        label->setAnchorPoint({0.5f, 0.5f});
        label->setPosition({170.f, 112.f});
        label->setFontFillColor(ccc3(115, 195, 255));

        m_mainLayer->addChild(label);
        m_fontPreview = label;
    }

    void removeSelectedFont() {
        auto paths = text_studio::getFontPaths();

        if (paths.empty()) {
            return;
        }

        int selected = text_studio::getSelectedFont();

        if (
            selected < 0 ||
            selected >= static_cast<int>(paths.size())
        ) {
            return;
        }

        auto names = text_studio::getFontNames();

        std::string fontName =
            selected < static_cast<int>(names.size())
                ? names[selected]
                : "selected font";

        geode::createQuickPopup(
            "REMOVE FONT",
            fmt::format(
                "Remove <cy>{}</c> from your font library? The imported font file will also be deleted.",
                fontName
            ),
            "CANCEL",
            "REMOVE",
            [this, selected](FLAlertLayer*, bool confirmed) {
                if (!confirmed) {
                    return;
                }

                if (!text_studio::removeFont(selected)) {
                    FLAlertLayer::create(
                        "Text Editor",
                        "Could not remove this font file.",
                        "OK"
                    )->show();

                    return;
                }

                updateFontInfo();
            }
        );
    }

    void onPreviewOrApply() {
        saveText();

        if (textStudioIsActive()) {
            textStudioPrepareOutline();
            textStudioApply();
            textStudioGeneratePreparedOutline();

            this->onClose(nullptr);
            return;
        }

        if (!textStudioCreatePreview()) {
            FLAlertLayer::create(
                "TEXT EDITOR",
                "Could not create the text preview. Check that a font is imported and the text is not empty.",
                "OK"
            )->show();

            return;
        }

        this->onClose(nullptr);
    }

    bool init() {
        if (!Popup::init(340.f, 230.f)) {
            return false;
        }

        setTitle("TEXT EDITOR");

        m_fontLabel = cocos2d::CCLabelBMFont::create(
            "FONT LIBRARY",
            "bigFont.fnt"
        );

        m_fontLabel->setScale(0.32f);
        m_fontLabel->setPosition({170.f, 197.f});
        m_mainLayer->addChild(m_fontLabel);

        m_textInput = geode::TextInput::create(
            285.f,
            "Type your text...",
            "chatFont.fnt"
        );

        m_textInput->setPosition({170.f, 158.f});
        m_textInput->setScale(0.8f);
        m_textInput->setMaxCharCount(100);

        m_textInput->setCallback(
            [this](std::string const&) {
                saveText();
                updateFontPreview();
            }
        );

        m_mainLayer->addChild(m_textInput);

        auto savedText =
            Mod::get()->getSavedValue<std::string>(
                "text-studio-text",
                ""
            );

        m_textInput->setString(savedText);

        // Создаём отдельный узел фона предпросмотра.
        m_fontPreviewBackground = cocos2d::CCDrawNode::create();

        if (m_fontPreviewBackground) {
            m_fontPreviewBackground->setContentSize({300.f, 48.f});
            m_fontPreviewBackground->setPosition({170.f, 112.f});
            m_mainLayer->addChild(m_fontPreviewBackground);
        }

        addButton("PREV", 48.f, 75.f, [this]() {
            auto paths = text_studio::getFontPaths();

            if (paths.empty()) {
                return;
            }

            int selected = text_studio::getSelectedFont() - 1;

            if (selected < 0) {
                selected = static_cast<int>(paths.size()) - 1;
            }

            text_studio::setSelectedFont(selected);
            updateFontInfo();
        });

        addButton("IMPORT", 128.f, 75.f, [this]() {
            openFontPicker();
        });

        addButton("REMOVE", 212.f, 75.f, [this]() {
            removeSelectedFont();
        });

        addButton("NEXT", 292.f, 75.f, [this]() {
            auto paths = text_studio::getFontPaths();

            if (paths.empty()) {
                return;
            }

            int selected = text_studio::getSelectedFont() + 1;

            if (selected >= static_cast<int>(paths.size())) {
                selected = 0;
            }

            text_studio::setSelectedFont(selected);
            updateFontInfo();
        });

        addButton(
            textStudioIsActive() ? "APPLY" : "PREVIEW",
            170.f,
            39.f,
            [this]() {
                onPreviewOrApply();
            }
        );

        m_status = cocos2d::CCLabelBMFont::create(
            "READY",
            "bigFont.fnt"
        );

        m_status->setScale(0.25f);
        m_status->setPosition({170.f, 13.f});
        m_mainLayer->addChild(m_status);

        updateFontInfo();

        if (textStudioIsActive()) {
            m_status->setString(
                "DRAG OUTER HANDLES TO DEFORM / CENTER TO MOVE"
            );
        }

        return true;
    }

public:
    static TextStudioPopup* create() {
        auto ret = new TextStudioPopup();

        if (ret->init()) {
            ret->autorelease();
            return ret;
        }

        delete ret;
        return nullptr;
    }
};
