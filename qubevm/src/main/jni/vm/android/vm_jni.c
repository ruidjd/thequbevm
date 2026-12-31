// Android JNI bridge for libvm.so, the standalone Windows ARM64 engine
#include <android/log.h>
#include <jni.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(__ARM_NEON) || defined(__ARM_NEON__)
#include <arm_neon.h>
#endif

#include "args.h"
#include "fb_display.h"
#include "net_slirp.h"
#include "vm.h"

#undef LOGI
#undef LOGE
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "VM", __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "VM", __VA_ARGS__)

static int g_created = 0;
static pthread_mutex_t g_exit_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_exit_cv = PTHREAD_COND_INITIALIZER;
static int g_exited = 0;

static void on_vm_exit(int reason) {
    LOGI("vm exited reason=%d (%s)", reason, vm_vm_reason_name(reason));
    pthread_mutex_lock(&g_exit_mu);
    g_exited = 1;
    pthread_cond_broadcast(&g_exit_cv);
    pthread_mutex_unlock(&g_exit_mu);
}

// cfg points into these strings, so they live as long as the VM
static char **g_argv;
static int g_argc;

static void free_args(void) {
    for (int i = 0; i < g_argc; i++) free(g_argv[i]);
    free(g_argv);
    g_argv = NULL;
    g_argc = 0;
}

static int copy_args(JNIEnv *env, jobjectArray args) {
    int n = (*env)->GetArrayLength(env, args);
    int alloc_n = n;
    if (alloc_n <= 0) alloc_n = 1;
    g_argv = calloc(alloc_n, sizeof(*g_argv));
    if (!g_argv) return -1;
    for (g_argc = 0; g_argc < n; g_argc++) {
        jstring s = (*env)->GetObjectArrayElement(env, args, g_argc);
        if (!s) return -1;
        const char *utf = (*env)->GetStringUTFChars(env, s, NULL);
        if (!utf) return -1;
        g_argv[g_argc] = strdup(utf);
        (*env)->ReleaseStringUTFChars(env, s, utf);
        (*env)->DeleteLocalRef(env, s);
        if (!g_argv[g_argc]) return -1;
    }
    return 0;
}

JNIEXPORT void JNICALL
Java_com_max2idea_android_qube_jni_VMExecutor_nativeSetBaseDir(
        JNIEnv *env, jclass clazz, jstring path) {
    (void)clazz;
    if (!path) return;
    const char *utf = (*env)->GetStringUTFChars(env, path, NULL);
    if (!utf) return;
    vm_net_set_base_dir(utf);
    (*env)->ReleaseStringUTFChars(env, path, utf);
}

// Returns null on success, otherwise the error message
JNIEXPORT jstring JNICALL
Java_com_max2idea_android_qube_jni_VMExecutor_nativeCreate(
        JNIEnv *env, jclass clazz, jobjectArray args) {
    (void)clazz;
    if (g_created) return NULL;

    VmVmConfig cfg;
    char err[512] = {0};
    free_args();
    if (copy_args(env, args) != 0)
        return (*env)->NewStringUTF(env, "Cannot read the VM arguments");
    if (vm_args_parse(g_argc, g_argv, &cfg, err, sizeof(err)) != 0
            || vm_vm_create(&cfg, err, sizeof(err)) != 0) {
        LOGE("create failed: %s", err);
        return (*env)->NewStringUTF(env, err);
    }
    pthread_mutex_lock(&g_exit_mu);
    g_exited = 0;
    pthread_mutex_unlock(&g_exit_mu);
    g_created = 1;
    LOGI("created vm ncpus=%d ram=%lluMB jit=%zuMB",
         cfg.ncpus, (unsigned long long)cfg.ram_mb, cfg.jit_bytes >> 20);
    return NULL;
}

JNIEXPORT void JNICALL
Java_com_max2idea_android_qube_jni_VMExecutor_nativeStart(JNIEnv *env, jclass clazz) {
    (void)env;
    (void)clazz;
    if (!g_created) return;
    vm_vm_start(1, on_vm_exit);
    // The Java side runs the VM on its worker thread, so wait until it stops
    pthread_mutex_lock(&g_exit_mu);
    while (!g_exited) {
        pthread_cond_wait(&g_exit_cv, &g_exit_mu);
    }
    pthread_mutex_unlock(&g_exit_mu);
    LOGI("vm start returned");
}

JNIEXPORT void JNICALL
Java_com_max2idea_android_qube_jni_VMExecutor_nativeStop(JNIEnv *env, jclass clazz) {
    (void)env;
    (void)clazz;
    if (!g_created) return;
    vm_vm_stop();
    vm_vm_flush_disks();
    g_created = 0;
}

JNIEXPORT void JNICALL
Java_com_max2idea_android_qube_jni_VMExecutor_nativePowerButton(JNIEnv *env, jclass clazz) {
    (void)env;
    (void)clazz;
    vm_vm_power_button();
}

JNIEXPORT jint JNICALL
Java_com_max2idea_android_qube_jni_VMExecutor_nativeGetDisplayWidth(JNIEnv *env, jclass clazz) {
    (void)env;
    (void)clazz;
    uint32_t w = 0, h = 0;
    if (vm_vm_display_size(&w, &h) == 0) return (jint)w;
    return 0;
}

JNIEXPORT jint JNICALL
Java_com_max2idea_android_qube_jni_VMExecutor_nativeGetDisplayHeight(JNIEnv *env, jclass clazz) {
    (void)env;
    (void)clazz;
    uint32_t w = 0, h = 0;
    if (vm_vm_display_size(&w, &h) == 0) return (jint)h;
    return 0;
}

// Copy the active ramfb BGRX scanout into a caller-provided RGBA direct buffer
JNIEXPORT jint JNICALL
Java_com_max2idea_android_qube_jni_VMExecutor_nativeCopyFrameRGBA(
        JNIEnv *env, jclass clazz, jobject dstBuf, jintArray outWH) {
    (void)clazz;
    VmVirt *b = vm_vm_board();
    if (!b || !b->fb) return -1;

    const uint8_t *src = NULL;
    uint32_t w = 0, h = 0, stride = 0;
    if (vm_fb_display_lock_frame(b->fb, &src, &w, &h, &stride, NULL) != 0 || !src) return -1;

    jlong cap = (*env)->GetDirectBufferCapacity(env, dstBuf);
    uint8_t *dst = (uint8_t *)(*env)->GetDirectBufferAddress(env, dstBuf);
    if (!dst || cap < (jlong)w * h * 4) {
        vm_fb_display_unlock_frame(b->fb);
        return -2;
    }

#if defined(__ARM_NEON) || defined(__ARM_NEON__)
    const uint8x16_t alpha = vdupq_n_u8(255);
#endif
    for (uint32_t y = 0; y < h; y++) {
        const uint8_t *sr = src + (size_t)y * stride;
        uint8_t *dr = dst + (size_t)y * w * 4;
        uint32_t x = 0;
#if defined(__ARM_NEON) || defined(__ARM_NEON__)
        for (; x + 16 <= w; x += 16) {
            uint8x16x4_t p = vld4q_u8(sr);
            uint8x16x4_t out;
            out.val[0] = p.val[2];
            out.val[1] = p.val[1];
            out.val[2] = p.val[0];
            out.val[3] = alpha;
            vst4q_u8(dr, out);
            sr += 64;
            dr += 64;
        }
#endif
        for (; x < w; x++) {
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
    vm_fb_display_unlock_frame(b->fb);
    return 0;
}

JNIEXPORT void JNICALL
Java_com_max2idea_android_qube_jni_VMExecutor_nativeKeyLinux(
        JNIEnv *env, jclass clazz, jint code, jboolean down) {
    (void)env;
    (void)clazz;
    int pressed = 0;
    if (down) pressed = 1;
    vm_vm_key_linux((uint16_t)code, pressed);
}

JNIEXPORT void JNICALL
Java_com_max2idea_android_qube_jni_VMExecutor_nativeKeyHid(
        JNIEnv *env, jclass clazz, jint usage, jboolean down) {
    (void)env;
    (void)clazz;
    int pressed = 0;
    if (down) pressed = 1;
    vm_vm_key_hid((uint8_t)usage, pressed);
}

JNIEXPORT void JNICALL
Java_com_max2idea_android_qube_jni_VMExecutor_nativeTablet(
        JNIEnv *env, jclass clazz, jdouble xNorm, jdouble yNorm, jint buttons, jint wheel) {
    (void)env;
    (void)clazz;
    vm_vm_tablet((double)xNorm, (double)yNorm, (uint8_t)buttons, (int8_t)wheel);
}

JNIEXPORT void JNICALL
Java_com_max2idea_android_qube_jni_VMExecutor_nativeMouse(JNIEnv *env, jclass clazz, jint dx, jint dy, jint buttons, jint wheel) {
    (void)env;
    (void)clazz;
    vm_vm_mouse(dx, dy, (uint8_t)buttons, (int8_t)wheel);
}
