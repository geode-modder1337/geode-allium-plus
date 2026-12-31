#pragma once

#include "ArtStudioCore.hpp"

namespace reference_tool {
    void reset(CCNode* objectLayer);
    void setActive(bool active);
    bool isActive();

    void buttonPressed(EditorUI* editor);

    bool touchBegan(EditorUI* editor, cocos2d::CCTouch* touch);
    bool touchMoved(EditorUI* editor, cocos2d::CCTouch* touch);
    bool touchEnded(EditorUI* editor, cocos2d::CCTouch* touch);
}