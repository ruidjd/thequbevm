package com.max2idea.android.qube.jni;

import java.nio.ByteBuffer;

/**
 * JNI bridge to standalone libwinvm.so (WindowsiOS ARM64 engine for aarch64-windows).
 */
public final class WinVmNative {
    private static boolean loaded;

    public static synchronized boolean load() {
        if (!loaded) {
            System.loadLibrary("winvm");
            loaded = true;
        }
        return true;
    }

    private WinVmNative() {}

    public static native int nativeCreate(
            String codeFd,
            String varsFd,
            String disk0,
            String disk1,
            int ncpus,
            long ramMb,
            int jitMb,
            boolean enableSound,
            boolean log);

    public static native void nativeStart();
    public static native void nativeStop();
    public static native void nativePowerButton();

    public static native int nativeGetDisplayWidth();
    public static native int nativeGetDisplayHeight();

    /** Copies active ramfb BGRX scanout into a direct RGBA ByteBuffer for QGE. */
    public static native int nativeCopyFrameRGBA(ByteBuffer dstBuf, int[] outWH);

    public static native void nativeKeyLinux(int code, boolean down);
    public static native void nativeKeyHid(int usage, boolean down);
    public static native void nativeTablet(double xNorm, double yNorm, int buttons, int wheel);
}
