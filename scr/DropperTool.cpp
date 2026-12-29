#include "DropperTool.hpp"

#include <Geode/utils/general.hpp>

#include <cmath>
#include <cstdio>
#include <algorithm>
#include <string>

#if CC_TARGET_PLATFORM == CC_PLATFORM_ANDROID || \
    CC_TARGET_PLATFORM == CC_PLATFORM_IOS
    #include <GLES2/gl2.h>
#elif CC_TARGET_PLATFORM == CC_PLATFORM_MAC
    #include <OpenGL/gl.h>
#else
    #include <GL/gl.h>
#endif

namespace dropper_tool {

    static bool s_active = false;
    static int s_touchID = -1;

    static CCSprite* s_buttonBackground = nullptr;
    static CCDrawNode* s_previewNode = nullptr;

    static ccColor4B s_sampledColor = {
        255, 255, 255, 255
    };

    static bool s_hasSample = false;


    // --------------------------------------------------------
    // BUTTON
    // --------------------------------------------------------

    void setButtonBackground(CCSprite* background) {
        s_buttonBackground = background;
        updateButtonVisual();
    }

    void updateButtonVisual() {
        if (!s_buttonBackground) return;

        s_buttonBackground->setColor(
            s_active
                ? ccc3(75, 75, 75)
                : ccc3(155, 220, 255)
        );
    }


    // --------------------------------------------------------
    // STATE
    // --------------------------------------------------------

    bool isActive() {
        return s_active;
    }

    void setActive(bool active) {
        s_active = active;

        s_touchID = -1;
        s_hasSample = false;

        if (s_previewNode) {
            s_previewNode->clear();
        }

        updateButtonVisual();
    }

    void setPreviewNode(CCDrawNode* node) {
        s_previewNode = node;
    }


    // --------------------------------------------------------
    // SCREEN PIXEL SAMPLING
    // --------------------------------------------------------

    static bool sampleScreenPixel(
        cocos2d::CCTouch* touch,
        ccColor4B& result
    ) {
        if (!touch) return false;

        auto director = CCDirector::get();

        if (!director) return false;

        auto winSize = director->getWinSize();
        auto pixelSize = director->getWinSizeInPixels();

        if (
            winSize.width <= 0.f ||
            winSize.height <= 0.f ||
            pixelSize.width <= 0.f ||
            pixelSize.height <= 0.f
        ) {
            return false;
        }

        auto glPoint = director->convertToGL(
            touch->getLocationInView()
        );

        float scaleX = pixelSize.width / winSize.width;
        float scaleY = pixelSize.height / winSize.height;

        int pixelX = static_cast<int>(
            std::floor(glPoint.x * scaleX)
        );

        int pixelY = static_cast<int>(
            std::floor(glPoint.y * scaleY)
        );

        int width = static_cast<int>(pixelSize.width);
        int height = static_cast<int>(pixelSize.height);

        if (
            pixelX < 0 ||
            pixelY < 0 ||
            pixelX >= width ||
            pixelY >= height
        ) {
            return false;
        }

        GLubyte pixel[4] = {
            0, 0, 0, 255
        };

        GLint previousPackAlignment = 4;

        glGetIntegerv(
            GL_PACK_ALIGNMENT,
            &previousPackAlignment
        );

        glPixelStorei(
            GL_PACK_ALIGNMENT,
            1
        );

        glReadPixels(
            pixelX,
            pixelY,
            1,
            1,
            GL_RGBA,
            GL_UNSIGNED_BYTE,
            pixel
        );

        glPixelStorei(
            GL_PACK_ALIGNMENT,
            previousPackAlignment
        );

        GLenum error = glGetError();

        if (error != GL_NO_ERROR) {
            return false;
        }

        result = {
            pixel[0],
            pixel[1],
            pixel[2],
            pixel[3]
        };

        return true;
    }


    // --------------------------------------------------------
    // PREVIEW POSITION
    // --------------------------------------------------------

    static bool getPreviewPosition(
        EditorUI* editor,
        cocos2d::CCTouch* touch,
        CCPoint& result
    ) {
        if (!editor || !touch) return false;

        if (!editor->m_editorLayer) return false;

        if (!editor->m_editorLayer->m_objectLayer) {
            return false;
        }

        auto glPoint = CCDirector::get()->convertToGL(
            touch->getLocationInView()
        );

        auto editorWorld = editor->convertToWorldSpace(
            glPoint
        );

        result =
            editor->m_editorLayer->m_objectLayer
                ->convertToNodeSpace(editorWorld);

        return true;
    }


    // --------------------------------------------------------
    // COLOR PREVIEW
    // --------------------------------------------------------

    static void updatePreview(
        EditorUI* editor,
        cocos2d::CCTouch* touch
    ) {
        if (!s_previewNode) return;

        s_previewNode->clear();

        CCPoint position;

        if (!getPreviewPosition(
            editor,
            touch,
            position
        )) {
            return;
        }

        ccColor4F color = {
            s_sampledColor.r / 255.f,
            s_sampledColor.g / 255.f,
            s_sampledColor.b / 255.f,
            1.f
        };

        /*
         * Рисуем кольцо, а не закрашенную точку.
         * Благодаря пустому центру предыдущий preview
         * не перекрывает пиксель, который считывает пипетка.
         */

        constexpr int SEGMENTS = 32;
        constexpr float RADIUS = 13.f;
        constexpr float THICKNESS = 2.5f;

        constexpr float PI = 3.14159265358979323846f;

        for (int i = 0; i < SEGMENTS; i++) {
            float a1 =
                (static_cast<float>(i) / SEGMENTS) *
                PI * 2.f;

            float a2 =
                (static_cast<float>(i + 1) / SEGMENTS) *
                PI * 2.f;

            CCPoint p1 = ccp(
                position.x + std::cos(a1) * RADIUS,
                position.y + std::sin(a1) * RADIUS
            );

            CCPoint p2 = ccp(
                position.x + std::cos(a2) * RADIUS,
                position.y + std::sin(a2) * RADIUS
            );

            s_previewNode->drawSegment(
                p1,
                p2,
                THICKNESS,
                color
            );
        }
    }


    // --------------------------------------------------------
    // HSV
    // --------------------------------------------------------

    static ArtStudioHSV colorToHSV(
        ccColor4B color
    ) {
        return rgbToHSV({
            color.r,
            color.g,
            color.b
        });
    }


    // --------------------------------------------------------
    // COLOR POPUP
    // --------------------------------------------------------

    class DropperColorPopup : public geode::Popup {
    protected:
        ccColor4B m_color = {
            255, 255, 255, 255
        };

        CCLabelBMFont* m_copyStatus = nullptr;

        void addLabel(
            const char* text,
            float x,
            float y,
            float scale = 0.32f
        ) {
            auto label = CCLabelBMFont::create(
                text,
                "bigFont.fnt"
            );

            if (!label) return;

            label->setScale(scale);
            label->setPosition({x, y});

            m_mainLayer->addChild(label);
        }

        void addButton(
            const char* text,
            float x,
            float y,
            std::function<void()> callback,
            float scale = 0.32f
        ) {
            auto menu = CCMenu::create();

            menu->setPosition({x, y});

            auto sprite = ButtonSprite::create(
                text,
                90,
                0,
                scale,
                false,
                "bigFont.fnt",
                "GJ_button_01.png",
                0.f
            );

            auto button = CCMenuItemExt::createSpriteExtra(
                sprite,
                [callback](CCMenuItemSpriteExtra*) {
                    callback();
                }
            );

            menu->addChild(button);

            m_mainLayer->addChild(menu);
        }

        std::string getHex() const {
            char buffer[16];

            std::snprintf(
                buffer,
                sizeof(buffer),
                "#%02X%02X%02X",
                m_color.r,
                m_color.g,
                m_color.b
            );

            return buffer;
        }

        void copyColor() {
            auto hex = getHex();

            geode::utils::clipboard::write(hex);

            if (m_copyStatus) {
                m_copyStatus->setString(
                    "COPIED TO CLIPBOARD"
                );
            }
        }

        bool init(ccColor4B color) {
            if (!Popup::init(300.f, 245.f)) {
                return false;
            }

            m_color = color;

            setTitle("DROPPER");

            // ------------------------------------------------
            // COLOR SWATCH
            // ------------------------------------------------

            auto swatch = CCLayerColor::create(
                {
                    m_color.r,
                    m_color.g,
                    m_color.b,
                    255
                },
                76.f,
                76.f
            );

            if (swatch) {
                swatch->setPosition({
                    112.f,
                    137.f
                });

                m_mainLayer->addChild(swatch);
            }

            // ------------------------------------------------
            // HEX
            // ------------------------------------------------

            auto hex = getHex();

            auto hexLabel = CCLabelBMFont::create(
                hex.c_str(),
                "bigFont.fnt"
            );

            if (hexLabel) {
                hexLabel->setScale(0.42f);
                hexLabel->setPosition({
                    150.f,
                    119.f
                });

                m_mainLayer->addChild(hexLabel);
            }

            // ------------------------------------------------
            // HSV
            // ------------------------------------------------

            auto hsv = colorToHSV(m_color);

            addLabel(
                fmt::format(
                    "HUE: {:.0f}",
                    hsv.h
                ).c_str(),
                150.f,
                91.f,
                0.28f
            );

            addLabel(
                fmt::format(
                    "SATURATION: {:.1f}%",
                    hsv.s * 100.f
                ).c_str(),
                150.f,
                70.f,
                0.28f
            );

            addLabel(
                fmt::format(
                    "BRIGHTNESS: {:.1f}%",
                    hsv.v * 100.f
                ).c_str(),
                150.f,
                49.f,
                0.28f
            );

            // ------------------------------------------------
            // COPY BUTTON
            // ------------------------------------------------

            addButton(
                "COPY COLOR",
                150.f,
                20.f,
                [this]() {
                    copyColor();
                },
                0.34f
            );

            m_copyStatus = CCLabelBMFont::create(
                "",
                "bigFont.fnt"
            );

            if (m_copyStatus) {
                m_copyStatus->setScale(0.22f);
                m_copyStatus->setPosition({
                    150.f,
                    2.f
                });

                m_mainLayer->addChild(m_copyStatus);
            }

            return true;
        }

    public:
        static DropperColorPopup* create(
            ccColor4B color
        ) {
            auto ret = new DropperColorPopup();

            if (ret->init(color)) {
                ret->autorelease();
                return ret;
            }

            delete ret;
            return nullptr;
        }
    };


    // --------------------------------------------------------
    // FINISH PICK
    // --------------------------------------------------------

    static void finishPick() {
        if (s_previewNode) {
            s_previewNode->clear();
        }

        s_touchID = -1;

        if (!s_hasSample) {
            return;
        }

        auto popup = DropperColorPopup::create(
            s_sampledColor
        );

        if (popup) {
            popup->show();
        }
    }


    // --------------------------------------------------------
    // TOUCH BEGAN
    // --------------------------------------------------------

    bool touchBegan(
        EditorUI* editor,
        cocos2d::CCTouch* touch
    ) {
        if (!s_active) return false;
        if (!touch) return false;

        s_touchID = touch->getID();
        s_hasSample = false;

        ccColor4B sampled;

        if (sampleScreenPixel(touch, sampled)) {
            s_sampledColor = sampled;
            s_hasSample = true;
        }

        updatePreview(editor, touch);

        return true;
    }


    // --------------------------------------------------------
    // TOUCH MOVED
    // --------------------------------------------------------

    bool touchMoved(
        EditorUI* editor,
        cocos2d::CCTouch* touch
    ) {
        if (!s_active) return false;
        if (!touch) return false;

        if (touch->getID() != s_touchID) {
            return false;
        }

        ccColor4B sampled;

        if (sampleScreenPixel(touch, sampled)) {
            s_sampledColor = sampled;
            s_hasSample = true;
        }

        updatePreview(editor, touch);

        return true;
    }


    // --------------------------------------------------------
    // TOUCH ENDED
    // --------------------------------------------------------

    bool touchEnded(
        EditorUI* editor,
        cocos2d::CCTouch* touch
    ) {
        if (!s_active) return false;
        if (!touch) return false;

        if (touch->getID() != s_touchID) {
            return false;
        }

        ccColor4B sampled;

        if (sampleScreenPixel(touch, sampled)) {
            s_sampledColor = sampled;
            s_hasSample = true;
        }

        if (s_previewNode) {
            s_previewNode->clear();
        }

        finishPick();

        return true;
    }

}