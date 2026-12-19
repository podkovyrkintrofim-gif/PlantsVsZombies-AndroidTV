#include "PvZ/Lawn/NetplayChat.h"

#include "PvZ/Android/Native/BridgeApp.h"
#include "PvZ/Android/Native/NativeApp.h"
#include "PvZ/GlobalVariable.h"
#include "PvZ/Lawn/Board/Board.h"
#include "PvZ/Lawn/LawnApp.h"
#include "PvZ/SexyAppFramework/Graphics/Font.h"
#include "PvZ/SexyAppFramework/Graphics/Graphics.h"
#include "PvZ/SexyAppFramework/Graphics/Image.h"
#include "PvZ/Symbols.h"
#include "PvZ/TodLib/Common/TodCommon.h"
#include "PvZ/TodLib/Common/TodStringFile.h"

#include <cstdio>
#include <cstring>

using namespace Sexy;

namespace {

struct ChatEntry {
    char sender[kChatMaxSenderLen];
    char text[kChatMaxMessageLen];
    int lifeTicks;
};

constexpr int kMaxHistoryMessages = 5;
constexpr int kMessageDisplayTicks = 800;
constexpr Rect kChatButtonRect = {815, 6, 54, 46};

Image *gSpeechBubbleIcon = nullptr;
bool gTriedLoadIcon = false;
ChatEntry gChatHistory[kMaxHistoryMessages]{};
int gChatHistoryCount = 0;
bool gWaitingForChatInput = false;
int gUnreadPulseTicks = 0;

bool IsChatAllowedInCurrentMode(LawnApp *app) {
    if (app == nullptr || app->mBoard == nullptr || gIsReplayMode) {
        return false;
    }
    return app->IsVSMode() || app->IsCoopMode();
}

void PushMessage(const char *sender, const char *text) {
    if (text == nullptr || text[0] == '\0') {
        return;
    }

    if (gChatHistoryCount >= kMaxHistoryMessages) {
        std::memmove(&gChatHistory[0], &gChatHistory[1], sizeof(ChatEntry) * (kMaxHistoryMessages - 1));
        gChatHistoryCount = kMaxHistoryMessages - 1;
    }

    ChatEntry &entry = gChatHistory[gChatHistoryCount++];
    std::memset(&entry, 0, sizeof(entry));

    const char *safeSender = (sender != nullptr && sender[0] != '\0') ? sender : "Player";
    std::strncpy(entry.sender, safeSender, kChatMaxSenderLen - 1);
    std::strncpy(entry.text, text, kChatMaxMessageLen - 1);
    entry.lifeTicks = kMessageDisplayTicks;

    gUnreadPulseTicks = 60;
}

void ShowAndroidChatInput() {
    Native::BridgeApp *bridgeApp = Native::BridgeApp::getSingleton();
    if (bridgeApp == nullptr || bridgeApp->mNativeApp == nullptr) {
        return;
    }
    JNIEnv *env = bridgeApp->getJNIEnv();
    jobject view = bridgeApp->mNativeApp->getView();
    if (env == nullptr || view == nullptr) {
        return;
    }

    jclass viewCls = env->GetObjectClass(view);
    jmethodID mid = env->GetMethodID(viewCls, "showTextInputDialog2", "(ILjava/lang/String;Ljava/lang/String;Ljava/lang/String;)V");
    if (mid != nullptr) {
        jstring jTitle = env->NewStringUTF("Chat");
        jstring jHint = env->NewStringUTF("Enter message...");
        jstring jInitial = env->NewStringUTF("");
        env->CallVoidMethod(view, mid, 0, jTitle, jHint, jInitial);
        env->DeleteLocalRef(jTitle);
        env->DeleteLocalRef(jHint);
        env->DeleteLocalRef(jInitial);
    }
    env->DeleteLocalRef(viewCls);
}

Image *GetChatIcon(LawnApp *app) {
    if (!gTriedLoadIcon && app != nullptr) {
        gTriedLoadIcon = true;
        // Используем GetImage(..., false) — без принудительной загрузки из диска, чтобы не крашить при отсутствии файла
        gSpeechBubbleIcon = app->GetImage("reanim/plantspeechbubble", false);
        if (gSpeechBubbleIcon == nullptr) {
            gSpeechBubbleIcon = app->GetImage("images/plantspeechbubble", false);
        }
    }
    return gSpeechBubbleIcon;
}

} // namespace

void netplay::chat::LoadResources(LawnApp *app) {
    (void)app;
}

void netplay::chat::Reset() {
    gChatHistoryCount = 0;
    std::memset(gChatHistory, 0, sizeof(gChatHistory));
    gWaitingForChatInput = false;
    gUnreadPulseTicks = 0;
}

void netplay::chat::OpenInput(LawnApp *app) {
    if (!IsChatAllowedInCurrentMode(app) || gIsServerModeSpectator) {
        return;
    }
    gWaitingForChatInput = true;
    app->PlaySample(Sexy::SOUND_GRAVEBUTTON);
    ShowAndroidChatInput();
}

void netplay::chat::SendLocalMessage(LawnApp *app, const char *text) {
    if (app == nullptr || text == nullptr) {
        return;
    }

    char cleanMsg[kChatMaxMessageLen]{};
    const char *start = text;
    while (*start == ' ' || *start == '\n' || *start == '\r' || *start == '\t') {
        ++start;
    }
    std::strncpy(cleanMsg, start, kChatMaxMessageLen - 1);

    size_t len = std::strlen(cleanMsg);
    while (len > 0 && (cleanMsg[len - 1] == ' ' || cleanMsg[len - 1] == '\n' || cleanMsg[len - 1] == '\r' || cleanMsg[len - 1] == '\t')) {
        cleanMsg[--len] = '\0';
    }

    if (len == 0) {
        return;
    }

    const char *myName = (app->mPlayerInfo != nullptr && app->mPlayerInfo->mName != nullptr) ? app->mPlayerInfo->mName : "Player";

    PushMessage(myName, cleanMsg);
    app->PlaySample(Sexy::SOUND_CHIME);

    if (IsRemoteServer() || IsRemoteClient()) {
        ChatMessageEvent ev{};
        ev.type = EventType::EVENT_NETPLAY_CHAT_MESSAGE;
        std::strncpy(ev.sender, myName, kChatMaxSenderLen - 1);
        std::strncpy(ev.text, cleanMsg, kChatMaxMessageLen - 1);
        netplay::PutEvent(ev);
    }
}

void netplay::chat::OnNetworkEvent(const BaseEvent *event) {
    if (event == nullptr || event->type != EventType::EVENT_NETPLAY_CHAT_MESSAGE) {
        return;
    }
    if (event->size < sizeof(ChatMessageEvent)) {
        return;
    }
    const auto *chatEv = static_cast<const ChatMessageEvent *>(event);
    char safeSender[kChatMaxSenderLen]{};
    char safeText[kChatMaxMessageLen]{};
    std::memcpy(safeSender, chatEv->sender, kChatMaxSenderLen - 1);
    std::memcpy(safeText, chatEv->text, kChatMaxMessageLen - 1);

    PushMessage(safeSender, safeText);
    if (gLawnApp != nullptr) {
        gLawnApp->PlaySample(Sexy::SOUND_CHIME);
    }
}

void netplay::chat::Update(LawnApp *app) {
    if (gUnreadPulseTicks > 0) {
        --gUnreadPulseTicks;
    }

    int writeIdx = 0;
    for (int i = 0; i < gChatHistoryCount; ++i) {
        --gChatHistory[i].lifeTicks;
        if (gChatHistory[i].lifeTicks > 0) {
            if (writeIdx != i) {
                gChatHistory[writeIdx] = gChatHistory[i];
            }
            ++writeIdx;
        }
    }
    gChatHistoryCount = writeIdx;

    if (gWaitingForChatInput && gHasInputContent) {
        char buf[kChatMaxMessageLen]{};
        std::strncpy(buf, gInputString.c_str(), kChatMaxMessageLen - 1);
        gInputString.clear();
        gHasInputContent = false;
        gHasInputContent.notify_one();
        gWaitingForChatInput = false;

        if (IsChatAllowedInCurrentMode(app)) {
            SendLocalMessage(app, buf);
        }
    }
}

bool netplay::chat::HandleTouchDown(LawnApp *app, int x, int y) {
    if (!IsChatAllowedInCurrentMode(app)) {
        return false;
    }
    if (kChatButtonRect.Contains(x, y)) {
        OpenInput(app);
        return true;
    }
    return false;
}

void netplay::chat::Draw(LawnApp *app, Graphics *g, bool withDimBackground) {
    if (!IsChatAllowedInCurrentMode(app) || g == nullptr) {
        return;
    }

    // 1. Кнопка чата
    if (!gIsServerModeSpectator) {
        g->SetColor(Color(40, 25, 15, withDimBackground ? 215 : 175));
        g->FillRect(kChatButtonRect);
        g->SetColor(gUnreadPulseTicks > 0 ? Color(120, 255, 120) : Color(210, 165, 90));
        g->DrawRect(kChatButtonRect);

        Image *icon = GetChatIcon(app);
        if (icon != nullptr) {
            Rect srcRect(0, 0, icon->mWidth, icon->mHeight);
            Rect dstRect(kChatButtonRect.mX + 5, kChatButtonRect.mY + 4, kChatButtonRect.mWidth - 10, kChatButtonRect.mHeight - 8);
            g->DrawImage(icon, dstRect, srcRect);
        } else {
            TodDrawString(g, "CHAT", kChatButtonRect.mX + kChatButtonRect.mWidth / 2, kChatButtonRect.mY + 30, FONT_DWARVENTODCRAFT18, Color(255, 240, 180), DS_ALIGN_CENTER);
        }
    }

    // 2. Список сообщений
    if (gChatHistoryCount <= 0) {
        return;
    }

    Font *chatFont = addonFonts.JN_BOBO_HEI20 != nullptr ? static_cast<Font *>(addonFonts.JN_BOBO_HEI20) : FONT_HOUSEOFTERROR16;
    const int startX = 24;
    int currentY = 560;
    const int lineHeight = 28;

    for (int i = gChatHistoryCount - 1; i >= 0; --i) {
        const ChatEntry &entry = gChatHistory[i];
        const int alpha = entry.lifeTicks < 100 ? (entry.lifeTicks * 255 / 100) : 255;
        pvzstl::string line = StrFormat("[%s]: %s", entry.sender, entry.text);

        int textW = chatFont->GetVTable()->StringWidth(chatFont, line);
        g->SetColor(Color(15, 15, 15, alpha * (withDimBackground ? 210 : 165) / 255));
        g->FillRect(Rect(startX - 6, currentY - 20, textW + 12, lineHeight - 2));

        TodDrawString(g, line, startX + 1, currentY + 1, chatFont, Color(0, 0, 0, alpha), DS_ALIGN_LEFT);
        TodDrawString(g, line, startX, currentY, chatFont, Color(255, 245, 190, alpha), DS_ALIGN_LEFT);

        currentY -= lineHeight;
    }
}
