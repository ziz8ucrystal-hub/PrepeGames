#include "audio_engine.h"
#include <cmath>
#include <algorithm>

bool AudioEngine::init() {
    if (initialized) return true;
    if (slCreateEngine(&engineObj, 0, nullptr, 0, nullptr, nullptr) != SL_RESULT_SUCCESS) return false;
    if ((*engineObj)->Realize(engineObj, SL_BOOLEAN_FALSE) != SL_RESULT_SUCCESS) return false;
    if ((*engineObj)->GetInterface(engineObj, SL_IID_ENGINE, &engineItf) != SL_RESULT_SUCCESS) return false;

    if ((*engineItf)->CreateOutputMix(engineItf, &outputMixObj, 0, nullptr, nullptr) != SL_RESULT_SUCCESS) return false;
    (*outputMixObj)->Realize(outputMixObj, SL_BOOLEAN_FALSE);

    SLDataLocator_AndroidSimpleBufferQueue locBQ{SL_DATALOCATOR_ANDROIDSIMPLEBUFFERQUEUE, 2};
    SLDataFormat_PCM fmtPCM{
        SL_DATAFORMAT_PCM, 2, SL_SAMPLINGRATE_22_05,
        SL_PCMSAMPLEFORMAT_FIXED_16, SL_PCMSAMPLEFORMAT_FIXED_16,
        SL_SPEAKER_FRONT_LEFT | SL_SPEAKER_FRONT_RIGHT, SL_BYTEORDER_LITTLEENDIAN
    };
    SLDataSource audioSrc{&locBQ, &fmtPCM};
    SLDataLocator_OutputMix locOut{SL_DATALOCATOR_OUTPUTMIX, outputMixObj};
    SLDataSink audioSnk{&locOut, nullptr};

    const SLInterfaceID ids[1] = {SL_IID_BUFFERQUEUE};
    const SLboolean req[1] = {SL_BOOLEAN_TRUE};
    if ((*engineItf)->CreateAudioPlayer(engineItf, &playerObj, &audioSrc, &audioSnk, 1, ids, req) != SL_RESULT_SUCCESS) {
        return false;
    }
    (*playerObj)->Realize(playerObj, SL_BOOLEAN_FALSE);
    (*playerObj)->GetInterface(playerObj, SL_IID_PLAY, &playerPlay);
    (*playerObj)->GetInterface(playerObj, SL_IID_BUFFERQUEUE, &playerBQ);
    (*playerBQ)->RegisterCallback(playerBQ, playerCallback, this);

    fillAudioBuffer(buffers[0], BUF_FRAMES);
    fillAudioBuffer(buffers[1], BUF_FRAMES);
    (*playerBQ)->Enqueue(playerBQ, buffers[0], sizeof(buffers[0]));
    (*playerBQ)->Enqueue(playerBQ, buffers[1], sizeof(buffers[1]));
    (*playerPlay)->SetPlayState(playerPlay, SL_PLAYSTATE_PLAYING);

    initialized = true;
    return true;
}

void AudioEngine::update(float carSpeedKmh, float throttle, bool driving, float nearestTrafficDist) {
    float rpm = 850.0f + std::min(6200.0f, carSpeedKmh * 52.0f + std::abs(throttle) * 1400.0f);
    rpmTarget.store(rpm, std::memory_order_relaxed);
    throttleTarget.store(std::abs(throttle), std::memory_order_relaxed);
    driveActive.store(driving ? 1.0f : 0.0f, std::memory_order_relaxed);

    float atten = 1.0f / (1.0f + 0.08f * nearestTrafficDist * nearestTrafficDist * 0.05f);
    trafficGain.store(std::clamp(atten * 0.35f, 0.04f, 0.35f), std::memory_order_relaxed);
}

void AudioEngine::playerCallback(SLAndroidSimpleBufferQueueItf bq, void* context) {
    auto* self = static_cast<AudioEngine*>(context);
    int idx = self->activeBuf;
    self->activeBuf = 1 - self->activeBuf;
    self->fillAudioBuffer(self->buffers[idx], BUF_FRAMES);
    (*bq)->Enqueue(bq, self->buffers[idx], sizeof(self->buffers[idx]));
}

void AudioEngine::fillAudioBuffer(int16_t* dst, int numFrames) {
    float rpm = rpmTarget.load(std::memory_order_relaxed);
    float thr = throttleTarget.load(std::memory_order_relaxed);
    float drv = driveActive.load(std::memory_order_relaxed);
    float amb = trafficGain.load(std::memory_order_relaxed);

    float baseFreq = (rpm / 60.0f) * 2.0f; // 4-cylinder firing frequency
    float dt = 1.0f / static_cast<float>(SAMPLE_RATE);

    for (int i = 0; i < numFrames; ++i) {
        phaseEngine = std::fmod(phaseEngine + baseFreq * dt, 1.0f);
        phaseHarmonic = std::fmod(phaseHarmonic + baseFreq * 2.0f * dt, 1.0f);

        noiseState = noiseState * 1664525u + 1013904223u;
        float white = (static_cast<float>(noiseState & 0xFFFFu) / 32768.0f) - 1.0f;

        // Engine growl + harmonic + road wind noise
        float eng = (std::sin(phaseEngine * 6.283185f) * 0.65f +
                     std::sin(phaseHarmonic * 6.283185f) * 0.35f) * (0.12f + 0.22f * thr) * drv;
        float cityWind = white * (0.04f + amb * 0.08f);

        float sample = std::clamp(eng + cityWind, -0.8f, 0.8f);
        int16_t pcm = static_cast<int16_t>(sample * 18000.0f);
        dst[i * 2 + 0] = pcm;
        dst[i * 2 + 1] = pcm;
    }
}

void AudioEngine::destroy() {
    if (!initialized) return;
    if (playerPlay) (*playerPlay)->SetPlayState(playerPlay, SL_PLAYSTATE_STOPPED);
    if (playerObj) (*playerObj)->Destroy(playerObj);
    if (outputMixObj) (*outputMixObj)->Destroy(outputMixObj);
    if (engineObj) (*engineObj)->Destroy(engineObj);
    playerObj = nullptr;
    outputMixObj = nullptr;
    engineObj = nullptr;
    initialized = false;
}
