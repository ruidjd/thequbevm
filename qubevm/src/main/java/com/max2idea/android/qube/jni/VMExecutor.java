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
import com.max2idea.android.qube.machine.Machine;
import com.max2idea.android.qube.machine.MachineController;
import com.max2idea.android.qube.machine.MachineService;
import com.max2idea.android.qube.machine.MachineExecutor;
import com.max2idea.android.qube.machine.MachineProperty;
import com.max2idea.android.qube.main.Config;
import com.max2idea.android.qube.main.QubeApplication;
import com.max2idea.android.qube.toast.ToastUtils;
import com.max2idea.android.qube.main.QubeSettingsManager;


import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.regex.Matcher;
import java.util.regex.Pattern;


/**
 * Class is used to start and stop the VM engine and communicate file descriptions, mouse,
 * and keyboard events.
 */
public class VMExecutor extends MachineExecutor {
    private static final String TAG = "VMExecutor";

    private static boolean loaded;

    public static synchronized boolean load() {
        if (!loaded) {
            System.loadLibrary("vm");
            loaded = true;
        }
        return true;
    }

    /** Takes QEMU-style arguments, returns null on success or the error message */
    public static native void nativeSetBaseDir(String path);
    public static native String nativeCreate(String[] args);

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
    public static native void nativeMouse(int dx, int dy, int buttons, int wheel);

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
        String name = "QUBE_ARM_EFI.fd";
        if (vars) {
            name = "QUBE_ARM_VARS.fd";
        }
        File f = new File(QubeApplication.getBasefileDir(), name);
        if (f.isFile()) {
            return f.getAbsolutePath();
        }
        return null;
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
                String root = "/storage/" + id[0];
                if ("primary".equalsIgnoreCase(id[0])) {
                    root = Environment.getExternalStorageDirectory().getAbsolutePath();
                }
                return root + "/" + id[1];
            }
        }
        // other providers have no real path, hand the engine an open descriptor
        int fd = FileUtils.get_fd(path);
        if (fd > 0) {
            return "/proc/self/fd/" + fd;
        }
        return path;
    }

    public void startService() {
        Intent i = new Intent(Config.ACTION_START, null, QubeApplication.getInstance(),
                MachineController.getInstance().getServiceClass());
        Machine machine = MachineController.getInstance().getMachine();
        if (machine != null) {
            i.putExtra(Config.EXTRA_MACHINE_NAME, machine.getName());
        }
        Log.d(TAG, "Starting VM service");
        QubeApplication.getInstance().startService(i);
    }

    // QEMU separates options with commas, so a literal comma is doubled
    private static String escape(String path) {
        return path.replace(",", ",,");
    }

    private String[] prepareParams() {
        Machine m = getMachine();
        ArrayList<String> params = new ArrayList<>();
        addFirmware(params, m);
        addCpuBoardOptions(params, m);
        addStorageOptions(params, m);
        addDeviceOptions(params, m);
        addExtraOptions(params, m); // last, so they override the options above
        return params.toArray(new String[0]);
    }

    // UEFI code and NVRAM, the order of the two pflash drives matters
    private void addFirmware(ArrayList<String> params, Machine m) {
        String code = resolveUefiFirmware(m.getBiosCode(), false);
        if (code == null) {
            throw new IllegalStateException("VM needs UEFI code firmware (QUBE_ARM_EFI.fd)");
        }
        String vars = resolveUefiFirmware(m.getBiosVars(), true);
        if (vars == null) {
            throw new IllegalStateException("VM needs UEFI vars firmware (QUBE_ARM_VARS.fd)");
        }
        params.add("-drive");
        params.add("if=pflash,readonly=on,file=" + escape(code));
        params.add("-drive");
        params.add("if=pflash,file=" + escape(vars));
    }

    private void addCpuBoardOptions(ArrayList<String> params, Machine m) {
        if (m.getMachineType() != null && !m.getMachineType().isEmpty()) {
            params.add("-machine");
            params.add(m.getMachineType());
        }
        params.add("-smp");
        params.add(String.valueOf(Math.max(m.getCpuNum(), 1)));
        params.add("-m");
        int ramMb = m.getMemory();
        if (ramMb <= 0) {
            ramMb = 4096;
        }
        params.add(String.valueOf(ramMb));
        if (m.getJitBuffer() > 0) {
            params.add("-jitbuffer");
            params.add(String.valueOf(m.getJitBuffer()));
        }
    }

    // fixed slots match the vm engine limits: two pci disks plus removable usb
    private void addStorageOptions(ArrayList<String> params, Machine m) {
        int disks = 0;
        disks += addFixedDisk(params, m.getHdaImagePath(), m.getHdaInterface(), "hd" + disks);
        disks += addFixedDisk(params, m.getHdbImagePath(), m.getHdbInterface(), "hd" + disks);

        String usbPath = m.getUsbImagePath();
        if (usbPath != null && !usbPath.trim().isEmpty()) {
            String path = getDriveFilePath(usbPath);
            if (path == null || path.trim().isEmpty()) {
                path = usbPath;
            }
            String id = "hd" + disks;
            String media = "usb";
            boolean readOnly = false;
            // mount .iso images on usb as optical media so uefi and installers can boot them
            if (path.toLowerCase().endsWith(".iso")) {
                media = "cdrom";
                readOnly = true;
            }
            params.add("-drive");
            params.add("if=none,id=" + id + ",media=" + media + ",readonly=" + readOnly + ",file=" + escape(path));
            params.add("-device");
            params.add("usb,drive=" + id);
            disks++;
        }
        if (disks == 0) {
            Log.w(TAG, "No disk image configured for VM, booting without a disk");
        }
    }

    private int addFixedDisk(ArrayList<String> params, String rawPath, String iface, String id) {
        if (rawPath == null || rawPath.trim().isEmpty()) {
            return 0;
        }
        String path = getDriveFilePath(rawPath);
        if (path == null || path.trim().isEmpty()) {
            path = rawPath;
        }
        if (iface == null || iface.trim().isEmpty()) {
            iface = "nvme";
        }
        params.add("-drive");
        params.add("if=none,id=" + id + ",media=disk,readonly=false,file=" + escape(path));
        params.add("-device");
        params.add(iface + ",drive=" + id);
        return 1;
    }

    private void addDeviceOptions(ArrayList<String> params, Machine m) {
        if (m.getSoundCard() != null && !m.getSoundCard().equalsIgnoreCase(Config.NONE)) {
            params.add("-device");
            params.add("intel-hda");
        }
        String vga = m.getVga();
        if (vga != null && !vga.equalsIgnoreCase(Config.NONE)) {
            params.add("-device");
            params.add(vga);
        }
        if (m.getMouse() != null) {
            params.add("-device");
            params.add(m.getMouse());
        }
        params.add("-nic");
        if (m.getNetwork() != null && !m.getNetwork().equalsIgnoreCase(Config.NONE)) {
            String nicOpt = "user";
            String hostFwd = m.getHostFwd();
            if (hostFwd != null && !hostFwd.trim().isEmpty()) {
                nicOpt += ",hostfwd=" + hostFwd.trim();
            }
            params.add(nicOpt);
        } else {
            params.add("none");
        }
    }

    // Split on spaces, single or double quotes keep a path with spaces together
    private void addExtraOptions(ArrayList<String> params, Machine m) {
        String extra = m.getExtraParams();
        if (extra == null) return;
        Matcher matcher = Pattern.compile("(?:[^\\s\"']|\"[^\"]*\"|'[^']*')+").matcher(extra);
        while (matcher.find()) {
            params.add(matcher.group().replace("\"", "").replace("'", ""));
        }
    }

    private String startVm() {
        String[] params = prepareParams();
        printParams(params);
        load();
        nativeSetBaseDir(QubeApplication.getBasefileDir());
        String error = nativeCreate(params);
        if (error != null) {
            throw new IllegalStateException("VM create failed: " + error);
        }
        // Blocks until the guest stops or stopvm() is called
        nativeStart();
        return "VM shutdown";
    }



    public String start() {
        try {
            return startVm();
        } catch (Exception ex) {
            Log.e(TAG, "VM start failed", ex);
            ToastUtils.toastLong(QubeApplication.getInstance(), ex.getMessage());
            return null;
        } catch (Error err) {
            Log.e(TAG, "VM start crashed", err);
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

    @Override
    public boolean changeRemovableDevice(final MachineProperty drive, final String imagePath) {
        // Media change isn't supported on the vm engine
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
