/*
Copyright (C) Max Kastanas 2012
Copyright (C) Rhn 2026
 */
package com.max2idea.android.qube.machine;

import android.content.Context;

import com.qube.emu.lib.R;
import com.max2idea.android.qube.main.Config;
import com.max2idea.android.qube.main.QubeApplication;

import java.io.IOException;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Collections;

/**
 * A simple utility class to retrieved often long architecture attribute lists
 */
public class ArchDefinitions {
    private static String TAG = "ArchDefinitions";

    public static ArrayList<String> getSoundcards(Context context) {
        ArrayList<String> values = new ArrayList<>();
        values.add("default");
        return values;
    }

    public static ArrayList<String> getNetworkDevices(Context context) {
        ArrayList<String> values = new ArrayList<>();
        values.add("virtio-net-pci");
        return values;
    }

    public static ArrayList<String> getVGAValues(Context context) {
        ArrayList<String> values = new ArrayList<>();
        values.add("ramfb");
        return values;
    }

    public static ArrayList<String> getMouseValues(Context context) {
        ArrayList<String> values = new ArrayList<>();
        values.add("usb-tablet");
        return values;
    }

    public static Config.Arch parseStoredArch(String stored) {
        if (stored == null) {
            return null;
        }
        if ("aarch64-windows".equals(stored)) {
            return Config.Arch.aarch64_windows;
        }
        try {
            return Config.Arch.valueOf(stored);
        } catch (IllegalArgumentException ex) {
            return null;
        }
    }

    public static ArrayList<String> getArchitectureValues(Context context) {
        ArrayList<String> arrList = new ArrayList<>();
        dalvik.system.BaseDexClassLoader loader = (dalvik.system.BaseDexClassLoader) context.getClassLoader();

        if (loader.findLibrary("winvm") != null) {
            arrList.add("aarch64-windows");
        }
        return arrList;
    }

    public static ArrayList<String> getMachineValues(Context context) {
        ArrayList<String> machinesList = new ArrayList<>();
        machinesList.add(context.getString(R.string.none));
        machinesList.add(Config.NEW);
        return machinesList;
    }

    public static ArrayList<String> getCpuValues(Context context) {
        ArrayList<String> values = new ArrayList<>();
        values.add("cortex-a76");
        return values;
    }

    public static ArrayList<String> getMachineTypeValues(Context context) {
        ArrayList<String> values = new ArrayList<>();
        values.add("virt");
        return values;
    }

}
