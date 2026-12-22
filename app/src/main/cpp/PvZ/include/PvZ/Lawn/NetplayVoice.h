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

// Hold-to-talk live stream: capture and transmit 8 kHz mono G.711 mu-law
// in 20 ms frames while pressed; flush the final queued frames on release.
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
