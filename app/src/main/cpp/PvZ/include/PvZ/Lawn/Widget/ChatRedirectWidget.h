#ifndef PVZ_LAWN_WIDGET_CHAT_REDIRECT_WIDGET_H
#define PVZ_LAWN_WIDGET_CHAT_REDIRECT_WIDGET_H

#include "PvZ/SexyAppFramework/Widget/Widget.h"

class Board;

class ChatRedirectWidget : public Sexy::Widget {
public:
    Board *mBoard = nullptr;

    explicit ChatRedirectWidget(Board *board);
    ~ChatRedirectWidget();

    void MouseDown(int x, int y, int theClickCount);

protected:
    void _destructor();
    void _destructor2();
};

#endif // PVZ_LAWN_WIDGET_CHAT_REDIRECT_WIDGET_H
