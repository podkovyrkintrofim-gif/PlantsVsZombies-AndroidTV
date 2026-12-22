#include "PvZ/Lawn/NetplayVoice.h"

#include "PvZ/Android/Native/BridgeApp.h"
#include "PvZ/Android/Native/AudioOutput.h"
#include "PvZ/Android/Native/NativeApp.h"
#include "PvZ/GlobalVariable.h"
#include "PvZ/Lawn/Board/Board.h"
#include "PvZ/Lawn/Common/Resources.h"
#include "PvZ/Lawn/LawnApp.h"
#include "PvZ/SexyAppFramework/Graphics/Font.h"
#include "PvZ/SexyAppFramework/Graphics/Graphics.h"
#include "PvZ/Symbols.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>
#include <deque>
#include <mutex>

using namespace Sexy;

namespace {
constexpr Rect kVoiceButtonRect = {850, 84, 54, 46};
constexpr Rect kVoicePresetRect = {850, 134, 54, 26};
constexpr std::size_t kVoiceQueueMaxFrames = 5;

using VoicePayload = std::array<uint8_t, kNetplayVoiceSamplesPerFrame>;
std::atomic_bool gPushToTalkActive = false;
std::atomic<netplay::voice::VoicePreset> gVoicePreset = netplay::voice::VoicePreset::NORMAL;
std::mutex gVoiceQueueMutex;
std::deque<VoicePayload> gOutgoingVoiceFrames;
uint16_t gVoiceSequence = 0;

bool CanUseVoiceChat(const LawnApp *app) {
    return app != nullptr && app->mBoard != nullptr && !gIsReplayMode && !gIsServerModeSpectator
        && app->mGameScene == GameScenes::SCENE_PLAYING && (app->IsVSMode() || app->IsCoopMode())
        && (IsRemoteServer() || IsRemoteClient());
}

uint8_t EncodeMuLaw(int16_t sample) {
    constexpr int kBias = 0x84;
    constexpr int kClip = 32635;
    int value = sample;
    int sign = (value < 0) ? 0x80 : 0;
    if (value < 0) {
        value = -value;
    }
    value = std::min(value, kClip) + kBias;

    int exponent = 7;
    for (int mask = 0x4000; exponent > 0 && (value & mask) == 0; --exponent, mask >>= 1) {}
    const int mantissa = (value >> (exponent + 3)) & 0x0F;
    return static_cast<uint8_t>(~(sign | (exponent << 4) | mantissa));
}

int16_t DecodeMuLaw(uint8_t value) {
    value = static_cast<uint8_t>(~value);
    const int sign = value & 0x80;
    const int exponent = (value >> 4) & 0x07;
    const int mantissa = value & 0x0F;
    int sample = ((mantissa << 3) + 0x84) << exponent;
    sample -= 0x84;
    return static_cast<int16_t>(sign ? -sample : sample);
}

void ApplyVoicePreset(std::array<int16_t, kNetplayVoiceSamplesPerFrame> &pcm, uint8_t presetValue) {
    if (presetValue > static_cast<uint8_t>(netplay::voice::VoicePreset::ROUGH_LOW)) {
        return;
    }
    const auto preset = static_cast<netplay::voice::VoicePreset>(presetValue);
    if (preset == netplay::voice::VoicePreset::NORMAL) {
        return;
    }

    // A tiny frame-local resampler gives the prototype a clear high/low pitch
    // character without adding a native codec dependency. The low preset also
    // adds mild saturation for the requested rougher sound.
    const float ratio = preset == netplay::voice::VoicePreset::CARTOON_HIGH ? 1.28f : 0.76f;
    const auto source = pcm;
    constexpr float sampleCount = static_cast<float>(kNetplayVoiceSamplesPerFrame);
    for (std::size_t i = 0; i < pcm.size(); ++i) {
        float sourcePos = std::fmod(static_cast<float>(i) * ratio, sampleCount);
        const std::size_t first = static_cast<std::size_t>(sourcePos);
        const std::size_t second = (first + 1) % pcm.size();
        const float fraction = sourcePos - static_cast<float>(first);
        float sample = static_cast<float>(source[first]) * (1.0f - fraction) + static_cast<float>(source[second]) * fraction;
        if (preset == netplay::voice::VoicePreset::ROUGH_LOW) {
            sample *= 1.6f;
            if (sample > 18000.0f) sample = 18000.0f + (sample - 18000.0f) * 0.2f;
            if (sample < -18000.0f) sample = -18000.0f + (sample + 18000.0f) * 0.2f;
        }
        pcm[i] = static_cast<int16_t>(std::clamp(sample, -32768.0f, 32767.0f));
    }
}

void EnqueueCapturedPcm(JNIEnv *env, jshortArray samples) {
    if (!gPushToTalkActive.load(std::memory_order_relaxed) || env == nullptr || samples == nullptr
        || env->GetArrayLength(samples) != static_cast<jsize>(kNetplayVoiceSamplesPerFrame)) {
        return;
    }

    std::array<jshort, kNetplayVoiceSamplesPerFrame> pcm{};
    env->GetShortArrayRegion(samples, 0, static_cast<jsize>(pcm.size()), pcm.data());
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        return;
    }

    VoicePayload payload{};
    for (std::size_t i = 0; i < payload.size(); ++i) {
        payload[i] = EncodeMuLaw(pcm[i]);
    }

    std::lock_guard lock(gVoiceQueueMutex);
    if (gOutgoingVoiceFrames.size() >= kVoiceQueueMaxFrames) {
        gOutgoingVoiceFrames.pop_front(); // Do not let a slow frame stall build up microphone latency.
    }
    gOutgoingVoiceFrames.push_back(payload);
}

void RequestJavaPtt(bool begin) {
    Native::BridgeApp *bridgeApp = Native::BridgeApp::getSingleton();
    if (bridgeApp == nullptr || bridgeApp->mNativeApp == nullptr) {
        return;
    }
    JNIEnv *env = bridgeApp->getJNIEnv();
    jobject activity = bridgeApp->mNativeApp->getActivity();
    if (env == nullptr || activity == nullptr) {
        return;
    }

    jclass activityClass = env->GetObjectClass(activity);
    if (activityClass == nullptr || env->ExceptionCheck()) {
        env->ExceptionClear();
        return;
    }
    const char *methodName = begin ? "beginVoicePtt" : "endVoicePtt";
    jmethodID method = env->GetMethodID(activityClass, methodName, "()V");
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        method = nullptr;
    }
    if (method != nullptr) {
        env->CallVoidMethod(activity, method);
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
        }
    }
    env->DeleteLocalRef(activityClass);
}

void EnqueuePlayback(const std::array<int16_t, kNetplayVoiceSamplesPerFrame> &pcm) {
    Native::BridgeApp *bridgeApp = Native::BridgeApp::getSingleton();
    if (bridgeApp == nullptr || bridgeApp->mNativeApp == nullptr) {
        return;
    }
    JNIEnv *env = bridgeApp->getJNIEnv();
    jobject activity = bridgeApp->mNativeApp->getActivity();
    if (env == nullptr || activity == nullptr) {
        return;
    }

    jclass activityClass = env->GetObjectClass(activity);
    if (activityClass == nullptr || env->ExceptionCheck()) {
        env->ExceptionClear();
        return;
    }
    jmethodID method = env->GetMethodID(activityClass, "enqueueVoicePcmFrame", "([S)V");
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        method = nullptr;
    }
    if (method != nullptr) {
        jshortArray frame = env->NewShortArray(static_cast<jsize>(pcm.size()));
        if (frame != nullptr) {
            env->SetShortArrayRegion(frame, 0, static_cast<jsize>(pcm.size()), pcm.data());
            if (!env->ExceptionCheck()) {
                env->CallVoidMethod(activity, method, frame);
            }
            if (env->ExceptionCheck()) {
                env->ExceptionClear();
            }
            env->DeleteLocalRef(frame);
        } else if (env->ExceptionCheck()) {
            env->ExceptionClear();
        }
    }
    env->DeleteLocalRef(activityClass);
}

} // namespace

namespace netplay::voice {

void BeginPushToTalk(LawnApp *app) {
    if (!CanUseVoiceChat(app) || gPushToTalkActive.exchange(true, std::memory_order_relaxed)) {
        return;
    }
    RequestJavaPtt(true);
}

void EndPushToTalk() {
    const bool wasActive = gPushToTalkActive.exchange(false, std::memory_order_relaxed);
    // Keep already captured frames queued: Update() flushes them after release.
    if (wasActive) {
        RequestJavaPtt(false);
    }
}

VoicePreset CyclePreset() {
    const auto current = gVoicePreset.load(std::memory_order_relaxed);
    const auto next = static_cast<VoicePreset>((static_cast<uint8_t>(current) + 1) % 3);
    gVoicePreset.store(next, std::memory_order_relaxed);
    return next;
}

VoicePreset GetPreset() {
    return gVoicePreset.load(std::memory_order_relaxed);
}

void Update(LawnApp *app) {
    if (gPushToTalkActive.load(std::memory_order_relaxed) && !CanUseVoiceChat(app)) {
        EndPushToTalk();
    }

    // Drain captured 20 ms frames continuously, including the final queued
    // frames after the user releases the talk control.
    for (int sent = 0; sent < 4; ++sent) {
        VoicePayload payload{};
        {
            std::lock_guard lock(gVoiceQueueMutex);
            if (gOutgoingVoiceFrames.empty()) {
                break;
            }
            payload = gOutgoingVoiceFrames.front();
            gOutgoingVoiceFrames.pop_front();
        }

        VoiceFrameEvent event{};
        event.type = EventType::EVENT_NETPLAY_VOICE_FRAME;
        event.sequence = gVoiceSequence++;
        event.preset = static_cast<uint8_t>(gVoicePreset.load(std::memory_order_relaxed));
        std::memcpy(event.mulaw, payload.data(), payload.size());
        netplay::PutEvent(event);
    }
}

void OnNetworkEvent(const BaseEvent *event) {
    if (event == nullptr || event->type != EventType::EVENT_NETPLAY_VOICE_FRAME || event->size != sizeof(VoiceFrameEvent)) {
        return;
    }
    if (!CanUseVoiceChat(gLawnApp)) {
        return;
    }

    const auto *voiceEvent = static_cast<const VoiceFrameEvent *>(event);
    std::array<int16_t, kNetplayVoiceSamplesPerFrame> pcm{};
    for (std::size_t i = 0; i < pcm.size(); ++i) {
        pcm[i] = DecodeMuLaw(voiceEvent->mulaw[i]);
    }
    ApplyVoicePreset(pcm, voiceEvent->preset);
    // Raise incoming voice before playback; clamp to prevent clipping.
    for (auto &sample : pcm) {
        sample = static_cast<int16_t>(std::clamp(static_cast<int>(sample) * 3 / 2, -32768, 32767));
    }
    SetVoiceDuckingActive();
    EnqueuePlayback(pcm);
}

void Draw(LawnApp *app, Graphics *g) {
    if (g == nullptr || !CanUseVoiceChat(app)) {
        return;
    }

    const bool active = gPushToTalkActive.load(std::memory_order_relaxed);
    g->PushState();
    g->SetColor(active ? Color(95, 140, 40, 235) : Color(40, 25, 15, 190));
    g->FillRect(kVoiceButtonRect);
    g->SetColor(active ? Color(180, 255, 100, 255) : Color(210, 165, 90, 230));
    g->DrawRect(kVoiceButtonRect);
    g->SetFont(FONT_DWARVENTODCRAFT18);
    g->SetColor(Color(255, 245, 190, 255));
    const pvzstl::string label = active ? "TALK" : "MIC";
    g->DrawString(label, kVoiceButtonRect.mX + 9, kVoiceButtonRect.mY + 29);

    g->SetColor(Color(40, 25, 15, 205));
    g->FillRect(kVoicePresetRect);
    g->SetColor(Color(210, 165, 90, 230));
    g->DrawRect(kVoicePresetRect);
    g->SetFont(FONT_DWARVENTODCRAFT12);
    g->SetColor(Color(255, 245, 190, 255));
    const auto preset = GetPreset();
    const pvzstl::string presetLabel = preset == VoicePreset::CARTOON_HIGH ? "V:HIGH"
        : preset == VoicePreset::ROUGH_LOW ? "V:LOW" : "V:NORM";
    g->DrawString(presetLabel, kVoicePresetRect.mX + 3, kVoicePresetRect.mY + 18);
    g->PopState();
}

void Reset() {
    EndPushToTalk();
    gVoiceSequence = 0;
}

} // namespace netplay::voice

extern "C" JNIEXPORT void JNICALL Java_com_transmension_mobile_VoiceChatAudio_nativeOnPcmFrame(JNIEnv *env, jclass, jshortArray samples) {
    EnqueueCapturedPcm(env, samples);
}

extern "C" JNIEXPORT void JNICALL Java_com_transmension_mobile_VoiceChatAudio_nativeOnPttCancelled(JNIEnv *, jclass) {
    gPushToTalkActive.store(false, std::memory_order_relaxed);
    std::lock_guard lock(gVoiceQueueMutex);
    gOutgoingVoiceFrames.clear();
}
