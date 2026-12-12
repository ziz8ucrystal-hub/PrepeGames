#pragma once
#include "vulkan_context.h"
#include "mesh_gen.h"
#include "world_manager.h"
#include "physics_engine.h"
#include "animation_system.h"
#include "gltf_loader.h"
#include "audio_engine.h"
#include "lighting_system.h"
#include <chrono>
#include <vector>
#include <string>

struct GPUMesh {
    VulkanBuffer vb;
    VulkanBuffer ib;
    uint32_t indexCount = 0;
};

struct alignas(16) BakeUBO {
    int32_t uBakePass = 0;
    float uMacroCrack = 0.78f;
    float uMicroCrack = 0.70f;
    float uWarpStrength = 0.42f;
    float uTarAmount = 0.45f;
    float uEdgeChip = 0.75f;
    float uDirtFill = 0.52f;
    float uPaintWear = 0.48f;
};

struct alignas(16) SkyUBO {
    Mat4 uViewProj;
    Vec4 uCameraPos;
    Vec4 uSunDir;
    float uTime = 0.0f;
    float uCloudShadow = 0.45f;
    float pad[2]{};
    Vec4 uSunColor{2.6f, 2.3f, 1.9f, 2.2f}; // rgb radiance, w turbidity
    Vec4 uAtmo{0.0035f, 0.55f, 0.0f, 0.0f}; // fogDensity, cloudCover
};

struct alignas(16) RoadUBO {
    Mat4 uViewProj;
    Mat4 uShadowMatrix;
    Vec4 uCameraPos;
    Vec4 uSunDir;
    float uTime = 0.0f;
    float uPomDepth = 0.016f;
    float uNormalStrength = 2.40f;
    float uDetailStrength = 0.85f;
    float uWetness = 0.38f;
    float uCloudShadow = 0.45f;
    float uShadowTexel = 1.0f / 2048.0f;
    int32_t uDebugMode = 0;
    int32_t uIsBaking = 0;
    int32_t uUseProbe = 1;
    int32_t uPomMaxSteps = 12;
    int32_t uPad = 0;
    Mat4 uCascade[4];
    Vec4 uCascadeSplits{16.2f, 34.3f, 65.2f, 180.0f};
    Vec4 uSunColor{2.6f, 2.3f, 1.9f, 1.0f};
    Vec4 uFog{0.58f, 0.67f, 0.78f, 0.0035f};
    Vec4 uResolution{1.0f, 1.0f, 0.05f, 280.0f};
};

struct alignas(16) ShadowUBO {
    Mat4 uShadowViewProj;
};

struct alignas(16) CityUBO {
    Mat4 uViewProj;
    Mat4 uShadowMatrix;
    Vec4 uCameraPos;
    Vec4 uSunDir;
    float uTime = 0.0f;
    float uShadowTexel = 1.0f / 2048.0f;
    int32_t uUseProbe = 1;
    int32_t uShadowEnabled = 1;
    Mat4 uCascade[4];
    Vec4 uCascadeSplits{16.2f, 34.3f, 65.2f, 180.0f};
    Vec4 uSunColor{2.6f, 2.3f, 1.9f, 1.0f};
    Vec4 uFog{0.58f, 0.67f, 0.78f, 0.0035f};
    Vec4 uResolution{1.0f, 1.0f, 0.05f, 280.0f};
};

struct alignas(16) CullUBO {
    Vec4 uFrustumPlanes[6];
    Vec4 uCameraPos; // xyz = camPos, w = maxDrawDist
    uint32_t uTotalInstances = 0;
    uint32_t uMaxPerBatch = 512;
    uint32_t uCullMode = 0; // 0 = Main + LOD, 1 = Shadow
    uint32_t uEnableLOD = 1;
};

struct alignas(16) BloomUBO {
    Vec2 uSunScreenPos;
    float uSunVisible = 1.0f;
    float uBloomStrength = 0.45f;
};

struct alignas(16) EffectUBO {
    Mat4 uInvProj;
    Mat4 uProj;
    Vec2 uResolution;
    float uTime = 0.0f;
    float uDofAmount = 0.0f;
    float uWetness = 0.38f;
    int32_t uEnableGTAO = 0;
    int32_t uEnableSSR = 0;
    int32_t uDebugMode = 0;
};

struct alignas(16) TaaUBO {
    Mat4 uInvViewProj_NoJitter;
    Mat4 uPrevViewProj_NoJitter;
    Vec2 uCurrentJitter;
    Vec2 uPreviousJitter;
    Vec2 uResolution;
    int32_t uHistoryValid = 0;
    int32_t pad = 0;
};

struct alignas(16) PostUBO {
    float uTime = 0.0f;
    int32_t uEnableBloom = 1;
    int32_t uDebugMode = 0;
    int32_t pad = 0;
    float uExposure = 1.0f;
    float pad2[3]{};
};

struct alignas(16) HistUBO {
    Vec2 uResolution;
    Vec2 pad;
};

class VulkanRenderer {
public:
    static constexpr int MAX_FRAMES_IN_FLIGHT = 2;
    static constexpr uint32_t MAX_PER_BATCH = 512;
    static constexpr uint32_t MAX_VISIBLE_SLOTS = NUM_CITY_MESHES * MAX_PER_BATCH;

    bool init(ANativeWindow* window, AAssetManager* assets);
    void resize(ANativeWindow* window, uint32_t w, uint32_t h);
    void renderFrame();
    void destroy();

    // Camera controls
    void onTouchOrbit(float dx, float dy);
    void onTouchPan(float dx, float dy);
    void onPinchZoom(float factor);
    void setCameraPreset(int presetIdx);

    // Quality & Parameters
    void applyQualityTier(int tier); // 0=low, 1=medium, 2=high, 3=epic
    void setBakeParams(float macroCrack, float microCrack, float warpStrength,
                       float tarAmount, float edgeChip, float dirtFill, float paintWear);
    void setRoadParams(float pomDepth, float normalStrength, float detailStrength, float wetness);
    void setSunParams(float elevDeg, float azimDeg, float cloudShadow);
    void setPostParams(int enableTAA, int enableSSR, int enableGTAO, int enableBloom,
                       float bloomStrength, float dofAmount);
    void setCityParams(float trafficDensity, float trafficSpeed, int enableLOD, int streamRadius);
    void setDriveMode(bool enabled);
    void setDriveControls(float throttle, float brake, float steer, bool handbrake);
    void regenerateCity(uint32_t seed);
    void setDebugMode(int mode);

    std::vector<uint8_t> exportPbrMap(int debugMode);
    std::string getHudStats() const;

private:
    bool createMeshes();
    bool createRenderTargets();
    void destroyRenderTargets();
    bool createPipelines();
    void updateDescriptors();
    void bakeDetailMap();
    void bakeBrdfLUT(); // GPU Monte-Carlo split-sum LUT (merged from B)
    void bakeRoadMaps(bool highRes);
    void updateEnvProbe();
    void resetTAAHistory();
    void updateCameraPosition();
    void updateSunDir();
    GPUMesh uploadMesh(const MeshData& m);
    void destroyMesh(GPUMesh& m);

    VulkanContext ctx;
    bool initialized = false;
    WorldManager world;
    PhysicsEngine physics;
    AnimationSystem animSystem;
    GltfModel loadedGltf;
    AudioEngine audio;

    // Framebuffers & Offscreen Targets
    VulkanImage texA_Low, texB_Low;
    VulkanImage texA_Med, texB_Med;
    VulkanImage texA_Epic, texB_Epic;
    VulkanImage texDetail;
    VulkanImage texContactAO;
    VulkanImage texBRDFLut;
    VkFramebuffer fbBrdfLUT = VK_NULL_HANDLE; // GPU BRDF LUT bake (from B)
    VulkanImage cubeEnvProbe;
    VkImageView cubeFaceViews[6]{};
    VkFramebuffer cubeFaceFBs[6]{};

    VulkanImage shadowImage;
    VulkanImage sceneColor, sceneDepth;
    VulkanImage bloomColor;
    VulkanImage compositeColor;
    VulkanImage historyColorA, historyColorB;

    // RenderPasses
    VkRenderPass rpRGBA8 = VK_NULL_HANDLE;
    VkRenderPass rpHDRColor = VK_NULL_HANDLE;
    VkRenderPass rpSceneHDR = VK_NULL_HANDLE;
    VkRenderPass rpShadow = VK_NULL_HANDLE;

    VkFramebuffer fbBakeALow = VK_NULL_HANDLE, fbBakeBLow = VK_NULL_HANDLE;
    VkFramebuffer fbBakeAMed = VK_NULL_HANDLE, fbBakeBMed = VK_NULL_HANDLE;
    VkFramebuffer fbBakeAEpic = VK_NULL_HANDLE, fbBakeBEpic = VK_NULL_HANDLE;
    VkFramebuffer fbDetail = VK_NULL_HANDLE;
    VkFramebuffer fbShadow = VK_NULL_HANDLE;
    VkFramebuffer fbScene = VK_NULL_HANDLE;
    VkFramebuffer fbBloom = VK_NULL_HANDLE;
    VkFramebuffer fbComposite = VK_NULL_HANDLE;
    VkFramebuffer fbHistoryA = VK_NULL_HANDLE;
    VkFramebuffer fbHistoryB = VK_NULL_HANDLE;

    // Descriptor Set Layouts & Pipeline Layouts
    VkDescriptorSetLayout dslBake = VK_NULL_HANDLE, dslBrdfLUT = VK_NULL_HANDLE, dslSky = VK_NULL_HANDLE, dslRoad = VK_NULL_HANDLE;
    VkDescriptorSetLayout dslCityShadow = VK_NULL_HANDLE, dslCity = VK_NULL_HANDLE, dslCull = VK_NULL_HANDLE;
    VkDescriptorSetLayout dslSkinnedShadow = VK_NULL_HANDLE, dslSkinned = VK_NULL_HANDLE;
    VkDescriptorSetLayout dslBloom = VK_NULL_HANDLE, dslEffect = VK_NULL_HANDLE;
    VkDescriptorSetLayout dslCluster = VK_NULL_HANDLE, dslHistogram = VK_NULL_HANDLE;
    VkDescriptorSetLayout dslTaa = VK_NULL_HANDLE, dslPost = VK_NULL_HANDLE;

    VkPipelineLayout plBake = VK_NULL_HANDLE, plBrdfLUT = VK_NULL_HANDLE, plSky = VK_NULL_HANDLE, plRoad = VK_NULL_HANDLE;
    VkPipelineLayout plCityShadow = VK_NULL_HANDLE, plCity = VK_NULL_HANDLE, plCull = VK_NULL_HANDLE;
    VkPipelineLayout plSkinnedShadow = VK_NULL_HANDLE, plSkinned = VK_NULL_HANDLE;
    VkPipelineLayout plBloom = VK_NULL_HANDLE, plEffect = VK_NULL_HANDLE;
    VkPipelineLayout plCluster = VK_NULL_HANDLE, plHistogram = VK_NULL_HANDLE;
    VkPipelineLayout plTaa = VK_NULL_HANDLE, plPost = VK_NULL_HANDLE;

    VkPipeline pipeBake = VK_NULL_HANDLE, pipeBrdfLUT = VK_NULL_HANDLE, pipeSky = VK_NULL_HANDLE, pipeSkyProbe = VK_NULL_HANDLE, pipeRoad = VK_NULL_HANDLE;
    VkPipeline pipeClusterCull = VK_NULL_HANDLE, pipeHistogram = VK_NULL_HANDLE;
    VkPipeline pipeCityShadow = VK_NULL_HANDLE, pipeCity = VK_NULL_HANDLE, pipeCityAlpha = VK_NULL_HANDLE;
    VkPipeline pipeSkinnedShadow = VK_NULL_HANDLE, pipeSkinned = VK_NULL_HANDLE;
    VkPipeline pipeCull = VK_NULL_HANDLE;
    VkPipeline pipeBloom = VK_NULL_HANDLE, pipeEffect = VK_NULL_HANDLE;
    VkPipeline pipeTaa = VK_NULL_HANDLE, pipePost = VK_NULL_HANDLE;

    // Single-shot Bake Descriptor Set & UBO
    VkDescriptorSet dsBake = VK_NULL_HANDLE;
    VulkanBuffer uboBakeBuf;
    VkDescriptorSet dsProbe = VK_NULL_HANDLE;
    VulkanBuffer uboProbeBuf;
    VkDescriptorSet dsCluster[MAX_FRAMES_IN_FLIGHT]{};
    VkDescriptorSet dsHistogram[MAX_FRAMES_IN_FLIGHT]{};
    VulkanBuffer uboClusterBuf[MAX_FRAMES_IN_FLIGHT]{};
    VulkanBuffer uboHistBuf[MAX_FRAMES_IN_FLIGHT]{};
    VulkanBuffer ssboLights[MAX_FRAMES_IN_FLIGHT]{};
    VulkanBuffer ssboClusters[MAX_FRAMES_IN_FLIGHT]{};
    VulkanBuffer ssboHistogram[MAX_FRAMES_IN_FLIGHT]{};
    lighting::AutoExposure autoExposure;
    uint32_t gpuLightCount = 0;

    // Per-Frame Resources (MAX_FRAMES_IN_FLIGHT = 2)
    VkDescriptorSet dsSky[MAX_FRAMES_IN_FLIGHT]{};
    VkDescriptorSet dsRoad[MAX_FRAMES_IN_FLIGHT]{};
    VkDescriptorSet dsCityShadow[MAX_FRAMES_IN_FLIGHT]{};
    VkDescriptorSet dsCity[MAX_FRAMES_IN_FLIGHT]{};
    VkDescriptorSet dsSkinnedShadow[MAX_FRAMES_IN_FLIGHT]{};
    VkDescriptorSet dsSkinned[MAX_FRAMES_IN_FLIGHT]{};
    VkDescriptorSet dsCullMain[MAX_FRAMES_IN_FLIGHT]{};
    VkDescriptorSet dsCullShadow[MAX_FRAMES_IN_FLIGHT]{};
    VkDescriptorSet dsBloom[MAX_FRAMES_IN_FLIGHT]{};
    VkDescriptorSet dsEffect[MAX_FRAMES_IN_FLIGHT]{};
    VkDescriptorSet dsTaaA[MAX_FRAMES_IN_FLIGHT]{};
    VkDescriptorSet dsTaaB[MAX_FRAMES_IN_FLIGHT]{};
    VkDescriptorSet dsPostA[MAX_FRAMES_IN_FLIGHT]{};
    VkDescriptorSet dsPostB[MAX_FRAMES_IN_FLIGHT]{};
    VkDescriptorSet dsPostComp[MAX_FRAMES_IN_FLIGHT]{};

    VulkanBuffer uboSkyBuf[MAX_FRAMES_IN_FLIGHT]{};
    VulkanBuffer uboRoadBuf[MAX_FRAMES_IN_FLIGHT]{};
    VulkanBuffer uboShadowBuf[MAX_FRAMES_IN_FLIGHT]{};
    VulkanBuffer uboCityBuf[MAX_FRAMES_IN_FLIGHT]{};
    VulkanBuffer uboCullMainBuf[MAX_FRAMES_IN_FLIGHT]{};
    VulkanBuffer uboCullShadowBuf[MAX_FRAMES_IN_FLIGHT]{};
    VulkanBuffer uboBloomBuf[MAX_FRAMES_IN_FLIGHT]{};
    VulkanBuffer uboEffectBuf[MAX_FRAMES_IN_FLIGHT]{};
    VulkanBuffer uboTaaBuf[MAX_FRAMES_IN_FLIGHT]{};
    VulkanBuffer uboPostBuf[MAX_FRAMES_IN_FLIGHT]{};

    VulkanBuffer ssboInstances[MAX_FRAMES_IN_FLIGHT]{};
    VulkanBuffer ssboVisibleMain[MAX_FRAMES_IN_FLIGHT]{};
    VulkanBuffer ssboVisibleShadow[MAX_FRAMES_IN_FLIGHT]{};
    VulkanBuffer ssboDrawCmdsMain[MAX_FRAMES_IN_FLIGHT]{};
    VulkanBuffer ssboDrawCmdsShadow[MAX_FRAMES_IN_FLIGHT]{};
    VulkanBuffer ssboNPCs[MAX_FRAMES_IN_FLIGHT]{};
    VulkanBuffer ssboBones[MAX_FRAMES_IN_FLIGHT]{};

    // Meshes
    GPUMesh meshQuad, meshRoad, meshCurb, meshSky;
    GPUMesh cityMeshes[NUM_CITY_MESHES]{};
    GPUMesh meshSkinnedNPC;

    // Sync (Double-Buffered)
    VkCommandBuffer frameCmd[MAX_FRAMES_IN_FLIGHT]{};
    VkSemaphore semImageAvailable[MAX_FRAMES_IN_FLIGHT]{};
    VkSemaphore semRenderFinished[MAX_FRAMES_IN_FLIGHT]{};
    VkFence fenceInFlight[MAX_FRAMES_IN_FLIGHT]{};

    // Simulation & Camera State
    BakeUBO bakeParams{};
    RoadUBO roadParams{};
    EffectUBO effectParams{};
    PostUBO postParams{};
    float sunElevDeg = 18.0f, sunAzimDeg = 142.0f, cloudShadow = 0.45f;
    float bloomStrength = 0.45f;
    float trafficDensity = 0.85f;
    float trafficSpeedMul = 1.0f;
    int enableLOD = 1;
    int enableTAA = 1, enableBloom = 1;
    int currentQuality = 2; // high
    // Dynamic resolution governor (Auto-60): internal HDR targets render
    // at renderScale of the swapchain; post upscales. Scale adapts by
    // frame-time EMA between 0.55 and the quality tier's cap.
    float renderScale = 0.80f;
    float frameMsEma = 16.7f;
    int governorCooldown = 0;
    bool effectPassNeeded() const {
        return effectParams.uEnableGTAO == 1 || effectParams.uEnableSSR == 1 ||
               effectParams.uDofAmount > 0.001f;
    }
    int shadowRes = 2048;
    bool shadowEnabled = true;
    bool bakePending = false;
    bool probeDirty = true;
    bool driveMode = false;

    Vec3 camTarget{0.2f, 0.1f, 0.0f}, camDestTarget{0.2f, 0.1f, 0.0f};
    float camTheta = 0.42f, camPhi = 0.62f, camRadius = 8.5f;
    float camDestTheta = 0.42f, camDestPhi = 0.62f, camDestRadius = 8.5f;
    bool camAnimating = false;
    Vec3 camPos{0, 5, 8}, sunDir{0.5f, 0.3f, 0.7f};

    Mat4 viewProjNoJitter = Mat4::identity();
    Mat4 prevViewProjNoJitter = Mat4::identity();
    Vec2 currentJitter{0, 0}, prevJitter{0, 0};
    int frameIdx = 0;
    int historyIdx = 0;
    bool historyValid = false;

    std::chrono::steady_clock::time_point startTime, lastFpsTime, lastFrameTime;
    int fpsFrames = 0, currentFps = 60;
    uint32_t lastOpaqueCount = 0;
};
