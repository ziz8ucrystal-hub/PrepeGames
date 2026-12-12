#include <jni.h>
#include <android/native_window_jni.h>
#include <android/asset_manager_jni.h>
#include "vulkan_renderer.h"

static VulkanRenderer gRenderer;

extern "C" {

JNIEXPORT jboolean JNICALL
Java_com_aaa_highwayvulkan_MainActivity_nativeInit(JNIEnv* env, jobject, jobject surface, jobject assetManager) {
    ANativeWindow* win = ANativeWindow_fromSurface(env, surface);
    AAssetManager* mgr = AAssetManager_fromJava(env, assetManager);
    return gRenderer.init(win, mgr) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_com_aaa_highwayvulkan_MainActivity_nativeResize(JNIEnv* env, jobject, jobject surface, jint w, jint h) {
    ANativeWindow* win = ANativeWindow_fromSurface(env, surface);
    gRenderer.resize(win, static_cast<uint32_t>(w), static_cast<uint32_t>(h));
}

JNIEXPORT void JNICALL
Java_com_aaa_highwayvulkan_MainActivity_nativeRender(JNIEnv*, jobject) {
    gRenderer.renderFrame();
}

JNIEXPORT void JNICALL
Java_com_aaa_highwayvulkan_MainActivity_nativeDestroy(JNIEnv*, jobject) {
    gRenderer.destroy();
}

JNIEXPORT void JNICALL
Java_com_aaa_highwayvulkan_MainActivity_nativeOnTouchOrbit(JNIEnv*, jobject, jfloat dx, jfloat dy) {
    gRenderer.onTouchOrbit(dx, dy);
}

JNIEXPORT void JNICALL
Java_com_aaa_highwayvulkan_MainActivity_nativeOnTouchPan(JNIEnv*, jobject, jfloat dx, jfloat dy) {
    gRenderer.onTouchPan(dx, dy);
}

JNIEXPORT void JNICALL
Java_com_aaa_highwayvulkan_MainActivity_nativeOnPinchZoom(JNIEnv*, jobject, jfloat factor) {
    gRenderer.onPinchZoom(factor);
}

JNIEXPORT void JNICALL
Java_com_aaa_highwayvulkan_MainActivity_nativeSetCameraPreset(JNIEnv*, jobject, jint presetIdx) {
    gRenderer.setCameraPreset(presetIdx);
}

JNIEXPORT void JNICALL
Java_com_aaa_highwayvulkan_MainActivity_nativeApplyQualityTier(JNIEnv*, jobject, jint tier) {
    gRenderer.applyQualityTier(tier);
}

JNIEXPORT void JNICALL
Java_com_aaa_highwayvulkan_MainActivity_nativeSetBakeParams(JNIEnv*, jobject,
    jfloat macroCrack, jfloat microCrack, jfloat warpStrength, jfloat tarAmount,
    jfloat edgeChip, jfloat dirtFill, jfloat paintWear) {
    gRenderer.setBakeParams(macroCrack, microCrack, warpStrength, tarAmount, edgeChip, dirtFill, paintWear);
}

JNIEXPORT void JNICALL
Java_com_aaa_highwayvulkan_MainActivity_nativeSetRoadParams(JNIEnv*, jobject,
    jfloat pomDepth, jfloat normalStrength, jfloat detailStrength, jfloat wetness) {
    gRenderer.setRoadParams(pomDepth, normalStrength, detailStrength, wetness);
}

JNIEXPORT void JNICALL
Java_com_aaa_highwayvulkan_MainActivity_nativeSetSunParams(JNIEnv*, jobject,
    jfloat elevDeg, jfloat azimDeg, jfloat cloudShadow) {
    gRenderer.setSunParams(elevDeg, azimDeg, cloudShadow);
}

JNIEXPORT void JNICALL
Java_com_aaa_highwayvulkan_MainActivity_nativeSetPostParams(JNIEnv*, jobject,
    jint enableTAA, jint enableSSR, jint enableGTAO, jint enableBloom, jfloat bloomStrength, jfloat dofAmount) {
    gRenderer.setPostParams(enableTAA, enableSSR, enableGTAO, enableBloom, bloomStrength, dofAmount);
}

JNIEXPORT void JNICALL
Java_com_aaa_highwayvulkan_MainActivity_nativeSetCityParams(JNIEnv*, jobject,
    jfloat density, jfloat speedMul, jint enableLOD, jint streamRadius) {
    gRenderer.setCityParams(density, speedMul, enableLOD, streamRadius);
}

JNIEXPORT void JNICALL
Java_com_aaa_highwayvulkan_MainActivity_nativeSetDriveMode(JNIEnv*, jobject, jboolean enabled) {
    gRenderer.setDriveMode(enabled == JNI_TRUE);
}

JNIEXPORT void JNICALL
Java_com_aaa_highwayvulkan_MainActivity_nativeSetDriveControls(JNIEnv*, jobject,
    jfloat throttle, jfloat brake, jfloat steer, jboolean handbrake) {
    gRenderer.setDriveControls(throttle, brake, steer, handbrake == JNI_TRUE);
}

JNIEXPORT void JNICALL
Java_com_aaa_highwayvulkan_MainActivity_nativeRegenerateCity(JNIEnv*, jobject, jint seed) {
    gRenderer.regenerateCity(static_cast<uint32_t>(seed));
}

JNIEXPORT void JNICALL
Java_com_aaa_highwayvulkan_MainActivity_nativeSetDebugMode(JNIEnv*, jobject, jint mode) {
    gRenderer.setDebugMode(mode);
}

JNIEXPORT jbyteArray JNICALL
Java_com_aaa_highwayvulkan_MainActivity_nativeExportPbrMap(JNIEnv* env, jobject, jint mode) {
    auto bytes = gRenderer.exportPbrMap(mode);
    jbyteArray arr = env->NewByteArray(static_cast<jsize>(bytes.size()));
    env->SetByteArrayRegion(arr, 0, static_cast<jsize>(bytes.size()), reinterpret_cast<const jbyte*>(bytes.data()));
    return arr;
}

JNIEXPORT jstring JNICALL
Java_com_aaa_highwayvulkan_MainActivity_nativeGetHudStats(JNIEnv* env, jobject) {
    return env->NewStringUTF(gRenderer.getHudStats().c_str());
}

} // extern "C"
