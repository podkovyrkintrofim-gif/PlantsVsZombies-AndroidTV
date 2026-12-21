#ifndef PVZ_LAWN_WIDGET_VOICE_CHAT_WIDGET_H
#define PVZ_LAWN_WIDGET_VOICE_CHAT_WIDGET_H

#include "PvZ/SexyAppFramework/Widget/Widget.h"

class Board;

class VoiceChatWidget : public Sexy::Widget {
public:
    Board *mBoard = nullptr;
    bool mPressedToTalk = false;

    explicit VoiceChatWidget(Board *board);
    ~VoiceChatWidget();

    void MouseDown(int x, int y, int theClickCount);
    void MouseUp(int x, int y, int theClickCount);

protected:
    void _destructor();
    void _destructor2();
};

#endif // PVZ_LAWN_WIDGET_VOICE_CHAT_WIDGET_H
