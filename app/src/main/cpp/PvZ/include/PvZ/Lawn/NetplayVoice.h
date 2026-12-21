#ifndef PVZ_LAWN_NETPLAY_VOICE_H
#define PVZ_LAWN_NETPLAY_VOICE_H

#include "PvZ/NetPlay.h"

class LawnApp;
namespace Sexy {
class Graphics;
}

namespace netplay::voice {

enum class VoicePreset : uint8_t {
    NORMAL = 0,
    CARTOON_HIGH = 1,
    ROUGH_LOW = 2,
};

// Initial push-to-talk transport: 8 kHz mono G.711 mu-law, 20 ms per frame.
void BeginPushToTalk(LawnApp *app);
void EndPushToTalk();
VoicePreset CyclePreset();
VoicePreset GetPreset();
void Update(LawnApp *app);
void Draw(LawnApp *app, Sexy::Graphics *g);
void OnNetworkEvent(const BaseEvent *event);
void Reset();

} // namespace netplay::voice

#endif // PVZ_LAWN_NETPLAY_VOICE_H
