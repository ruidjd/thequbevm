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
        values.add("virtio-gpu-pci");
        return values;
    }

    public static final String USB_TABLET = "usb-tablet";
    public static final String USB_MOUSE = "usb-mouse";

    public static ArrayList<String> getMouseValues(Context context) {
        ArrayList<String> values = new ArrayList<>();
        values.add(USB_TABLET);
        values.add(USB_MOUSE);
        return values;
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
