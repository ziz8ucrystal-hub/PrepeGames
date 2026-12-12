#pragma once
#include <SLES/OpenSLES.h>
#include <SLES/OpenSLES_Android.h>
#include <atomic>
#include <cstdint>

class AudioEngine {
public:
    bool init();
    void update(float carSpeedKmh, float throttle, bool driving, float nearestTrafficDist);
    void destroy();

private:
    static void playerCallback(SLAndroidSimpleBufferQueueItf bq, void* context);
    void fillAudioBuffer(int16_t* dst, int numFrames);

    SLObjectItf engineObj = nullptr;
    SLEngineItf engineItf = nullptr;
    SLObjectItf outputMixObj = nullptr;
    SLObjectItf playerObj = nullptr;
    SLPlayItf playerPlay = nullptr;
    SLAndroidSimpleBufferQueueItf playerBQ = nullptr;

    static constexpr int SAMPLE_RATE = 22050;
    static constexpr int BUF_FRAMES = 512;
    int16_t buffers[2][BUF_FRAMES * 2]{}; // Stereo 16-bit PCM
    int activeBuf = 0;

    std::atomic<float> rpmTarget{800.0f};
    std::atomic<float> throttleTarget{0.0f};
    std::atomic<float> driveActive{0.0f};
    std::atomic<float> trafficGain{0.25f};

    float phaseEngine = 0.0f;
    float phaseHarmonic = 0.0f;
    uint32_t noiseState = 1337u;
    bool initialized = false;
};
