
#pragma once

#include "ArtStudioCore.hpp"

namespace reference_tool {
    void reset(CCNode* objectLayer);
    void setActive(bool active);
    bool isActive();

    void buttonPressed(EditorUI* editor);
    void addMoreImages();

    bool hasSelection();
    float getSelectedScale();
    int getSelectedOpacity();
    void setSelectedScale(float scale);
    void setSelectedOpacity(int opacity);
    void deleteSelected();

    bool touchBegan(EditorUI* editor, cocos2d::CCTouch* touch);
    bool touchMoved(EditorUI* editor, cocos2d::CCTouch* touch);
    bool touchEnded(EditorUI* editor, cocos2d::CCTouch* touch);
}
