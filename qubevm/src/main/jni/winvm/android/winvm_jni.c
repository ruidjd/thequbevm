// Android JNI bridge for libwinvm.so, the standalone Windows ARM64 engine
#include <android/log.h>
#include <jni.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fb_display.h"
#include "winvm.h"

#undef LOGI
#undef LOGE
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "WinVM", __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "WinVM", __VA_ARGS__)

static int g_created = 0;
static pthread_mutex_t g_exit_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_exit_cv = PTHREAD_COND_INITIALIZER;
static int g_exited = 0;

static void on_winvm_exit(int reason) {
    LOGI("vm exited reason=%d (%s)", reason, hv_winvm_reason_name(reason));
    pthread_mutex_lock(&g_exit_mu);
    g_exited = 1;
    pthread_cond_broadcast(&g_exit_cv);
    pthread_mutex_unlock(&g_exit_mu);
}

static const char *dup_jstr(JNIEnv *env, jstring s) {
    if (!s) return NULL;
    const char *utf = (*env)->GetStringUTFChars(env, s, NULL);
    if (!utf) return NULL;
    char *copy = strdup(utf);
    (*env)->ReleaseStringUTFChars(env, s, utf);
    return copy;
}

JNIEXPORT jint JNICALL
Java_com_max2idea_android_qube_jni_VMExecutor_nativeCreate(
        JNIEnv *env, jclass clazz,
        jstring codeFd, jstring varsFd, jstring disk0, jstring disk1,
        jint disk0Virtio, jint disk1Virtio,
        jint ncpus, jlong ramMb, jint jitMb, jboolean enableSound, jboolean enableVirtualDisplay,
        jboolean log) {
    (void)clazz;
    if (g_created) return 0;

    HvWinVmConfig cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.code_fd = dup_jstr(env, codeFd);
    cfg.vars_fd = dup_jstr(env, varsFd);
    cfg.disk0 = dup_jstr(env, disk0);
    cfg.disk1 = dup_jstr(env, disk1);
    cfg.disk0_virtio = disk0Virtio ? 1 : 0;
    cfg.disk1_virtio = disk1Virtio ? 1 : 0;
    cfg.ncpus = ncpus > 0 ? ncpus : 4;
    cfg.ram_mb = ramMb > 0 ? (uint64_t)ramMb : 4096;
    cfg.jit_bytes = (jitMb > 0 ? (size_t)jitMb : 128) * 1024u * 1024u;
    cfg.no_net = 1;
    cfg.enable_sound = enableSound ? 1 : 0;
    cfg.enable_virtual_display = enableVirtualDisplay ? 1 : 0;
    cfg.log = log ? 1 : 0;
    cfg.stats_interval = log ? 5 : 0;

    char err[512] = {0};
    int rc = hv_winvm_create(&cfg, err, sizeof(err));
    if (rc != 0) {
        LOGE("hv_winvm_create failed: %s", err);
        return rc;
    }
    pthread_mutex_lock(&g_exit_mu);
    g_exited = 0;
    pthread_mutex_unlock(&g_exit_mu);
    g_created = 1;
    LOGI("created winvm ncpus=%d ram=%lluMB jit=%zuMB",
         cfg.ncpus, (unsigned long long)cfg.ram_mb, cfg.jit_bytes >> 20);
    return 0;
}

JNIEXPORT void JNICALL
Java_com_max2idea_android_qube_jni_VMExecutor_nativeStart(JNIEnv *env, jclass clazz) {
    (void)env;
    (void)clazz;
    if (!g_created) return;
    hv_winvm_start(1, on_winvm_exit);
    // The Java side runs the VM on its worker thread, so wait until it stops
    pthread_mutex_lock(&g_exit_mu);
    while (!g_exited) {
        pthread_cond_wait(&g_exit_cv, &g_exit_mu);
    }
    pthread_mutex_unlock(&g_exit_mu);
    LOGI("winvm start returned");
}

JNIEXPORT void JNICALL
Java_com_max2idea_android_qube_jni_VMExecutor_nativeStop(JNIEnv *env, jclass clazz) {
    (void)env;
    (void)clazz;
    if (!g_created) return;
    hv_winvm_stop();
    hv_winvm_flush_disks();
    g_created = 0;
}

JNIEXPORT void JNICALL
Java_com_max2idea_android_qube_jni_VMExecutor_nativePowerButton(JNIEnv *env, jclass clazz) {
    (void)env;
    (void)clazz;
    hv_winvm_power_button();
}

JNIEXPORT jint JNICALL
Java_com_max2idea_android_qube_jni_VMExecutor_nativeGetDisplayWidth(JNIEnv *env, jclass clazz) {
    (void)env;
    (void)clazz;
    uint32_t w = 0, h = 0;
    return hv_winvm_display_size(&w, &h) == 0 ? (jint)w : 0;
}

JNIEXPORT jint JNICALL
Java_com_max2idea_android_qube_jni_VMExecutor_nativeGetDisplayHeight(JNIEnv *env, jclass clazz) {
    (void)env;
    (void)clazz;
    uint32_t w = 0, h = 0;
    return hv_winvm_display_size(&w, &h) == 0 ? (jint)h : 0;
}

// Copy the active ramfb BGRX scanout into a caller-provided RGBA direct buffer
JNIEXPORT jint JNICALL
Java_com_max2idea_android_qube_jni_VMExecutor_nativeCopyFrameRGBA(
        JNIEnv *env, jclass clazz, jobject dstBuf, jintArray outWH) {
    (void)clazz;
    HvWinVirt *b = hv_winvm_board();
    if (!b || !b->fb) return -1;

    const uint8_t *src = NULL;
    uint32_t w = 0, h = 0, stride = 0;
    if (hv_fb_display_lock_frame(b->fb, &src, &w, &h, &stride, NULL) != 0 || !src) return -1;

    jlong cap = (*env)->GetDirectBufferCapacity(env, dstBuf);
    uint8_t *dst = (uint8_t *)(*env)->GetDirectBufferAddress(env, dstBuf);
    if (!dst || cap < (jlong)w * h * 4) {
        hv_fb_display_unlock_frame(b->fb);
        return -2;
    }

    for (uint32_t y = 0; y < h; y++) {
        const uint8_t *sr = src + (size_t)y * stride;
        uint8_t *dr = dst + (size_t)y * w * 4;
        for (uint32_t x = 0; x < w; x++) {
            dr[0] = sr[2];
            dr[1] = sr[1];
            dr[2] = sr[0];
            dr[3] = 255;
            sr += 4;
            dr += 4;
        }
    }

    if (outWH && (*env)->GetArrayLength(env, outWH) >= 2) {
        jint wh[2] = {(jint)w, (jint)h};
        (*env)->SetIntArrayRegion(env, outWH, 0, 2, wh);
    }
    hv_fb_display_unlock_frame(b->fb);
    return 0;
}

JNIEXPORT void JNICALL
Java_com_max2idea_android_qube_jni_VMExecutor_nativeKeyLinux(
        JNIEnv *env, jclass clazz, jint code, jboolean down) {
    (void)env;
    (void)clazz;
    hv_winvm_key_linux((uint16_t)code, down ? 1 : 0);
}

JNIEXPORT void JNICALL
Java_com_max2idea_android_qube_jni_VMExecutor_nativeKeyHid(
        JNIEnv *env, jclass clazz, jint usage, jboolean down) {
    (void)env;
    (void)clazz;
    hv_winvm_key_hid((uint8_t)usage, down ? 1 : 0);
}

JNIEXPORT void JNICALL
Java_com_max2idea_android_qube_jni_VMExecutor_nativeTablet(
        JNIEnv *env, jclass clazz, jdouble xNorm, jdouble yNorm, jint buttons, jint wheel) {
    (void)env;
    (void)clazz;
    hv_winvm_tablet((double)xNorm, (double)yNorm, (uint8_t)buttons, (int8_t)wheel);
}
