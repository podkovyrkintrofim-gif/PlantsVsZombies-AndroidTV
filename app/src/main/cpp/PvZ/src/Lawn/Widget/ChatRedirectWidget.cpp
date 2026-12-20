#include "PvZ/Lawn/Widget/ChatRedirectWidget.h"

#include "Homura/MemberUtils.h"
#include "PvZ/Lawn/Board/Board.h"
#include "PvZ/Lawn/NetplayChat.h"
#include "PvZ/Lawn/LawnApp.h"
#include "PvZ/Symbols.h"

#include <cstring>
#include <mutex>

ChatRedirectWidget::ChatRedirectWidget(Board *board) {
    Widget::_constructor();

    static void *sChatRedirectWidgetVTable[122];
    static std::once_flag vtableInitFlag;
    std::call_once(vtableInitFlag, [this] {
        std::memcpy(sChatRedirectWidgetVTable, vTable, sizeof(sChatRedirectWidgetVTable));
        sChatRedirectWidgetVTable[0] = (void *)homura::ExtractMemFuncPtr(&ChatRedirectWidget::_destructor);
        sChatRedirectWidgetVTable[1] = (void *)homura::ExtractMemFuncPtr(&ChatRedirectWidget::_destructor2);
        sChatRedirectWidgetVTable[76] = (void *)homura::ExtractMemFuncPtr(&ChatRedirectWidget::MouseDown);
    });
    vTable = sChatRedirectWidgetVTable;

    mBoard = board;
    mClip = false;
}

ChatRedirectWidget::~ChatRedirectWidget() {
    Widget::_destructor();
}

void ChatRedirectWidget::_destructor() {
    Widget::_destructor();
}

void ChatRedirectWidget::_destructor2() {
    delete this;
}

void ChatRedirectWidget::MouseDown(int x, int y, int theClickCount) {
    (void)x;
    (void)y;
    (void)theClickCount;
    if (mBoard != nullptr && mBoard->mApp != nullptr) {
        netplay::chat::OpenInput(mBoard->mApp);
    }
}
