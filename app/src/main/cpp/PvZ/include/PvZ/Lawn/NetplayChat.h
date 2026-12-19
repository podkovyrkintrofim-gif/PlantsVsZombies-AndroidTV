#ifndef PVZ_LAWN_NETPLAY_CHAT_H
#define PVZ_LAWN_NETPLAY_CHAT_H

#include "PvZ/NetPlay.h"
#include <cstdint>

class LawnApp;
namespace Sexy {
class Graphics;
} // namespace Sexy

inline constexpr std::size_t kChatMaxMessageLen = 96;
inline constexpr std::size_t kChatMaxSenderLen = 32;

struct ChatMessageEvent : BaseEvent {
    char sender[kChatMaxSenderLen];
    char text[kChatMaxMessageLen];
};

namespace netplay::chat {

void LoadResources(LawnApp *app);
void Reset();
void Update(LawnApp *app);

// Отрисовка кнопки чата и сообщений (withDimBackground = true для экрана выбора карт)
void Draw(LawnApp *app, Sexy::Graphics *g, bool withDimBackground = false);

// Обработка касания (возвращает true, если нажали на иконку чата)
bool HandleTouchDown(LawnApp *app, int x, int y);

void OnNetworkEvent(const BaseEvent *event);
void OpenInput(LawnApp *app);
void SendLocalMessage(LawnApp *app, const char *text);

} // namespace netplay::chat

#endif // PVZ_LAWN_NETPLAY_CHAT_H
