#if defined(__ANDROID__)
#include <jni.h>
#include "lingualive.h"

extern "C" {

JNIEXPORT jint JNICALL
Java_com_lingualive_audio_NativeAudioBridge_pushPcmNative(
    JNIEnv* env, jclass /*cls*/, jlong enginePtr, jfloatArray samples, jint nSamples, jint sampleRate) {
    auto* engine = reinterpret_cast<ll_engine_t*>(enginePtr);
    if (!engine || !samples || nSamples <= 0) return LL_ERR_INVALID_ARG;
    jfloat* buf = env->GetFloatArrayElements(samples, nullptr);
    if (!buf) return LL_ERR_OUT_OF_MEMORY;
    ll_status_t st = ll_audio_push_pcm(engine, buf, static_cast<size_t>(nSamples), sampleRate);
    env->ReleaseFloatArrayElements(samples, buf, JNI_ABORT);
    return static_cast<jint>(st);
}

JNIEXPORT jint JNICALL
Java_com_lingualive_audio_NativeAudioBridge_setPlaybackRefNative(
    JNIEnv* env, jclass /*cls*/, jlong enginePtr, jfloatArray samples, jint nSamples, jint sampleRate) {
    auto* engine = reinterpret_cast<ll_engine_t*>(enginePtr);
    if (!engine || !samples || nSamples <= 0) return LL_ERR_INVALID_ARG;
    jfloat* buf = env->GetFloatArrayElements(samples, nullptr);
    if (!buf) return LL_ERR_OUT_OF_MEMORY;
    ll_status_t st = ll_audio_set_playback_reference(engine, buf, static_cast<size_t>(nSamples), sampleRate);
    env->ReleaseFloatArrayElements(samples, buf, JNI_ABORT);
    return static_cast<jint>(st);
}

} // extern "C"
#endif
