/*
Copyright (C) Max Kastanas 2012
Copyright (C) Rhn 2026
 */
package com.max2idea.android.qube.jni;

import android.content.Context;
import android.content.ContentResolver;
import android.content.Intent;
import android.net.Uri;
import android.provider.DocumentsContract;
import android.os.Environment;
import android.system.ErrnoException;
import android.system.Os;
import android.os.Bundle;
import android.util.Log;
import android.view.Gravity;

import com.qube.emu.lib.BuildConfig;
import com.qube.emu.lib.R;
import com.max2idea.android.qube.files.FileUtils;
import com.max2idea.android.qube.machine.GraphicsCapabilities;
import com.max2idea.android.qube.machine.Machine;
import com.max2idea.android.qube.machine.MachineController;
import com.max2idea.android.qube.machine.MachineService;
import com.max2idea.android.qube.machine.MachineExecutor;
import com.max2idea.android.qube.machine.StorageDeviceConfig;
import com.max2idea.android.qube.main.Config;
import com.max2idea.android.qube.main.QubeApplication;
import com.max2idea.android.qube.main.QubeSettingsManager;
import com.max2idea.android.qube.toast.ToastUtils;


import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.Arrays;


/**
 * Class is used to start and stop the WinVM engine and communicate file descriptions, mouse,
 * and keyboard events.
 */
public class VMExecutor extends MachineExecutor {
    private static final String TAG = "VMExecutor";

    private static boolean loaded;

    public static synchronized boolean load() {
        if (!loaded) {
            System.loadLibrary("winvm");
            loaded = true;
        }
        return true;
    }

    public static native int nativeCreate(
            String codeFd,
            String varsFd,
            String disk0,
            String disk1,
            int disk0Virtio,
            int disk1Virtio,
            int ncpus,
            long ramMb,
            int jitMb,
            boolean enableSound,
            boolean enableVirtualDisplay,
            boolean log);

    public static native void nativeStart();
    public static native void nativeStop();
    public static native void nativePowerButton();

    public static native int nativeGetDisplayWidth();
    public static native int nativeGetDisplayHeight();

    /** Copies active ramfb BGRX scanout into a direct RGBA ByteBuffer for QGE. */
    public static native int nativeCopyFrameRGBA(java.nio.ByteBuffer dstBuf, int[] outWH);

    public static native void nativeKeyLinux(int code, boolean down);
    public static native void nativeKeyHid(int usage, boolean down);
    public static native void nativeTablet(double xNorm, double yNorm, int buttons, int wheel);

    //TODO: make this a proper singleton but the views should not be able to access it
    private static VMExecutor mInstance;

    VMExecutor(MachineController machineController) {
        super(machineController);
        mInstance = this;
    }

    /**
     * Prints the VM parameters
     *
     * @param params Parameters to be printed
     */
    public void printParams(String[] params) {
        Log.d(TAG, "Params:");
        for (int i = 0; i < params.length; i++) {
            Log.d(TAG, i + ": " + params[i]);
        }
    }

    private String resolveUefiFirmware(String configuredPath, boolean vars) {
        if (configuredPath != null && !configuredPath.trim().isEmpty()) {
            String p = getDriveFilePath(configuredPath);
            if (p != null && new File(p).isFile()) {
                return p;
            }
        }
        // fall back to bundled firmware name
        String name = vars ? "QUBE_ARM_VARS.fd" : "QUBE_ARM_EFI.fd";
        File f = new File(QubeApplication.getBasefileDir(), name);
        return f.isFile() ? f.getAbsolutePath() : null;
    }

    // The engine calls open() itself, so it needs a real filesystem path, not a content:// URI
    public String getDriveFilePath(String driveFilePath) {
        if (driveFilePath == null) return null;
        String path = FileUtils.decodeDocumentFilePath(driveFilePath);
        if (!path.startsWith("content://")) return path;

        Uri uri = Uri.parse(path);
        if ("com.android.externalstorage.documents".equals(uri.getAuthority())) {
            // document id looks like "primary:folder/disk.qcow2" or "1A2B-3C4D:disk.qcow2"
            String[] id = DocumentsContract.getDocumentId(uri).split(":", 2);
            if (id.length == 2) {
                String root = "primary".equalsIgnoreCase(id[0])
                        ? Environment.getExternalStorageDirectory().getAbsolutePath()
                        : "/storage/" + id[0];
                return root + "/" + id[1];
            }
        }
        // other providers have no real path, hand the engine an open descriptor
        int fd = FileUtils.get_fd(path);
        return fd > 0 ? "/proc/self/fd/" + fd : path;
    }

    public void startService() {
        Intent i = new Intent(Config.ACTION_START, null, QubeApplication.getInstance(),
                MachineController.getInstance().getServiceClass());
        Machine machine = MachineController.getInstance().getMachine();
        if (machine != null) {
            i.putExtra(Config.EXTRA_MACHINE_NAME, machine.getName());
        }
        i.putExtra(Config.EXTRA_ARCH, QubeApplication.arch.name());
        Log.d(TAG, "Starting VM service");
        QubeApplication.getInstance().startService(i);
    }

    private String startWinVm() {
        Machine m = getMachine();
        // UEFI code (64MB pflash) and vars (64MB NVRAM). Default uses the bundled ARM firmware.
        String code = resolveUefiFirmware(m.getBiosCode(), false);
        String vars = resolveUefiFirmware(m.getBiosVars(), true);
        if (code == null || !new File(code).isFile()) {
            throw new IllegalStateException("WinVM needs UEFI code firmware (QUBE_ARM_EFI.fd)");
        }
        if (vars == null || !new File(vars).isFile()) {
            throw new IllegalStateException("WinVM needs UEFI vars firmware (QUBE_ARM_VARS.fd)");
        }
        String disk0 = null;
        String disk1 = null;
        int disk0Virtio = 0;
        int disk1Virtio = 0;
        java.util.ArrayList<StorageDeviceConfig> devs = m.getStorageDevices();
        if (devs != null) {
            for (StorageDeviceConfig dev : devs) {
                if (dev == null) {
                    continue;
                }
                String path = dev.getPath();
                if (path == null || path.trim().isEmpty()) {
                    continue;
                }
                // The WinVM board has two disk slots, each virtio-blk or NVMe
                String iface = dev.getInterfaceType();
                boolean virtio = StorageDeviceConfig.IFACE_VIRTIO.equals(iface);
                boolean nvme = StorageDeviceConfig.IFACE_NVME.equals(iface);
                String devType = dev.getDeviceType();
                boolean isDiskType = StorageDeviceConfig.TYPE_DISK.equals(devType);
                if (!virtio && !nvme) {
                    if (isDiskType) {
                        Log.w(TAG, "disk has unsupported iface for WinVM, treating as nvme: " + iface);
                        nvme = true;
                    } else {
                        Log.d(TAG, "skip storage device, iface not supported by WinVM: " + iface + " type=" + devType);
                        continue;
                    }
                }
                String resolved = getDriveFilePath(path);
                if (resolved == null || resolved.trim().isEmpty()) {
                    resolved = path;
                }
                File f = new File(resolved);
                Log.d(TAG, "WinVM disk candidate iface=" + iface + " type=" + devType + " path=" + path + " resolved=" + resolved + " exists=" + f.exists() + " isFile=" + f.isFile());
                if (!f.canRead() || !f.canWrite()) {
                    throw new IllegalStateException("Cannot open disk image: " + resolved
                            + ". Check that the file exists and QubeVM has All files access.");
                }
                if (disk0 == null) {
                    disk0 = resolved;
                    disk0Virtio = virtio ? 1 : 0;
                } else if (disk1 == null) {
                    disk1 = resolved;
                    disk1Virtio = virtio ? 1 : 0;
                    break;
                }
            }
        }
        boolean soundOn = m.getSoundCard() != null && !m.getSoundCard().equalsIgnoreCase(Config.NONE);
        if (disk0 == null) {
            Log.w(TAG, "No disk image configured for WinVM, booting without a disk");
        }
        String[] params = new String[] {
            "code=" + code,
            "vars=" + vars,
            "disk0=" + disk0 + (disk0Virtio != 0 ? " (virtio)" : " (nvme)"),
            "disk1=" + disk1 + (disk1Virtio != 0 ? " (virtio)" : " (nvme)"),
            "cpus=" + m.getCpuNum(),
            "ramMb=" + m.getMemory(),
            "sound=" + soundOn
        };
        printParams(params);
        Log.d(TAG, "startWinVm code=" + code + " vars=" + vars
                + " disk0=" + disk0 + (disk0Virtio != 0 ? " (virtio)" : " (nvme)")
                + " disk1=" + disk1 + (disk1Virtio != 0 ? " (virtio)" : " (nvme)")
                + " cpus=" + m.getCpuNum() + " ramMb=" + m.getMemory());
        load();
        int rc = nativeCreate(
                code,
                vars,
                disk0,
                disk1,
                disk0Virtio,
                disk1Virtio,
                Math.max(m.getCpuNum(), 1),
                m.getMemory(),
                128,
                soundOn,
                true,
                true);
        if (rc != 0) {
            throw new IllegalStateException("WinVM create failed (rc=" + rc + ")");
        }
        // Blocks until the guest stops or stopvm() is called
        nativeStart();
        return "VM shutdown";
    }



    public String start() {
        try {
            return startWinVm();
        } catch (Exception ex) {
            Log.e(TAG, "WinVM start failed", ex);
            ToastUtils.toastLong(QubeApplication.getInstance(), ex.getMessage());
            return null;
        } catch (Error err) {
            Log.e(TAG, "WinVM start crashed", err);
            ToastUtils.toastLong(QubeApplication.getInstance(), err.toString());
            return null;
        }
    }

    public void stopvm(final int restart) {
        // forward stop and reset to the vm process from the main process
        if (MachineService.getService() == null) {
            String action = Config.ACTION_STOP;
            if (restart != 0) {
                action = Config.ACTION_RESET;
            }
            Intent i = new Intent(action, null, QubeApplication.getInstance(),
                    MachineController.getInstance().getServiceClass());
            QubeApplication.getInstance().startService(i);
            return;
        }
        new Thread(new Runnable() {
            @Override
            public void run() {
                nativeStop();
            }
        }).start();
    }

    // Eject or swap media on a StorageDeviceConfig drive
    @Override
    public boolean changeRemovableStorageDevice(final StorageDeviceConfig dev, final String imagePath) {
        // Media change is not supported on the WinVM engine
        return false;
    }

    /**
     * Fuction is a pass thru from the c get_fd() function called from native code
     * This is bridged to the java code because it's the only way to open a file descriptor
     * from the native code
     *
     * @param path File path
     * @return Return value of FileUtils.get_fd()
     */
    public int get_fd(String path) {
        return FileUtils.get_fd(path);
    }

    /**
     * Fuction is a pass thru from the c close_fd() function called from native code
     * This is similar to the above get_fd but perhaps not needed.
     *
     * @param fd File Descriptor to be closed
     * @return Return value of FileUtils.close_fd()
     */
    public int close_fd(int fd) {
        return FileUtils.close_fd(fd);
    }


}
