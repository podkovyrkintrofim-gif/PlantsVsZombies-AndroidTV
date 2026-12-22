#include "PvZ/Lawn/Widget/VoiceChatWidget.h"

#include "Homura/MemberUtils.h"
#include "PvZ/Lawn/Board/Board.h"
#include "PvZ/Lawn/LawnApp.h"
#include "PvZ/Lawn/NetplayVoice.h"
#include "PvZ/Symbols.h"

#include <cstring>
#include <mutex>

VoiceChatWidget::VoiceChatWidget(Board *board) {
    Widget::_constructor();

    static void *sVoiceChatWidgetVTable[122];
    static std::once_flag vtableInitFlag;
    std::call_once(vtableInitFlag, [this] {
        std::memcpy(sVoiceChatWidgetVTable, vTable, sizeof(sVoiceChatWidgetVTable));
        sVoiceChatWidgetVTable[0] = (void *)homura::ExtractMemFuncPtr(&VoiceChatWidget::_destructor);
        sVoiceChatWidgetVTable[1] = (void *)homura::ExtractMemFuncPtr(&VoiceChatWidget::_destructor2);
        sVoiceChatWidgetVTable[76] = (void *)homura::ExtractMemFuncPtr(&VoiceChatWidget::MouseDown);
        sVoiceChatWidgetVTable[79] = (void *)homura::ExtractMemFuncPtr(&VoiceChatWidget::MouseUp);
    });
    vTable = sVoiceChatWidgetVTable;

    mBoard = board;
    mClip = false;
}

VoiceChatWidget::~VoiceChatWidget() {
    Widget::_destructor();
}

void VoiceChatWidget::_destructor() {
    Widget::_destructor();
}

void VoiceChatWidget::_destructor2() {
    delete this;
}

void VoiceChatWidget::MouseDown(int x, int y, int theClickCount) {
    (void)x;
    (void)theClickCount;
    if (y >= 50) {
        netplay::voice::CyclePreset();
        return;
    }
    if (y >= 46 || mBoard == nullptr || mBoard->mApp == nullptr) {
        return;
    }
    // Start the live stream on press; MouseUp ends capture and flushes its tail.
    if (!mPressedToTalk) {
        mPressedToTalk = true;
        netplay::voice::BeginPushToTalk(mBoard->mApp);
    }
}

void VoiceChatWidget::MouseUp(int x, int y, int theClickCount) {
    (void)x;
    (void)y;
    (void)theClickCount;
    if (mPressedToTalk) {
        mPressedToTalk = false;
        netplay::voice::EndPushToTalk();
    }
}
