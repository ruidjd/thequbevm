/*
Copyright (C) Max Kastanas 2012
Copyright (C) Rhn 2026
 */
package com.max2idea.android.qube.main;

import android.app.Activity;
import androidx.appcompat.app.AlertDialog;
import android.content.DialogInterface;
import android.os.Handler;
import android.os.Looper;
import android.view.Gravity;
import android.view.View;
import android.widget.AdapterView;
import android.widget.AdapterView.OnItemSelectedListener;
import android.widget.ArrayAdapter;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.Spinner;

import com.google.android.material.dialog.MaterialAlertDialogBuilder;
import com.qube.emu.lib.R;
import com.max2idea.android.qube.files.FileUtils;
import com.max2idea.android.qube.machine.Machine;
import com.max2idea.android.qube.machine.Machine.FileType;
import com.max2idea.android.qube.machine.MachineAction;
import com.max2idea.android.qube.machine.MachineController;
import com.max2idea.android.qube.machine.MachineFilePaths;
import com.max2idea.android.qube.machine.MachineProperty;
import com.max2idea.android.qube.ui.SpinnerAdapter;

import java.util.ArrayList;

/** Dialog to view or swap the removable USB drive slot. */
public class DrivesDialogBox {

    private final Machine currMachine;
    private final AlertDialog dialog;
    private LinearLayout container;
    public FileType fileType = FileType.USB;
    private Spinner usbSpinner;
    private int lastSelectedPosition = 0;
    private Activity activity;
    private ViewListener viewListener;

    public DrivesDialogBox(Activity activity, Machine currMachine) {
        this.activity = activity;
        this.currMachine = currMachine;

        View view = activity.getLayoutInflater().inflate(R.layout.dev_dialog, null);
        container = view.findViewById(R.id.removable_drives);
        dialog = new MaterialAlertDialogBuilder(activity)
                .setTitle(R.string.RemovableDrives)
                .setIcon(R.drawable.hard_drive_24px)
                .setView(view)
                .create();
        dialog.setCanceledOnTouchOutside(true);
        dialog.setOnDismissListener(new DialogInterface.OnDismissListener() {
            @Override
            public void onDismiss(DialogInterface dialogInterface) {
                setViewListener(null);
            }
        });
    }

    public void show() {
        if (container != null) {
            container.removeAllViews();
        }
        initUI();
        dialog.show();
    }

    public void dismiss() {
        dialog.dismiss();
    }

    private void setViewListener(ViewListener viewListener) {
        this.viewListener = viewListener;
    }

    private void initUI() {
        if (container == null || currMachine == null) {
            return;
        }
        float density = activity.getResources().getDisplayMetrics().density;
        LinearLayout row = new LinearLayout(activity);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setGravity(Gravity.CENTER_VERTICAL);
        int rowPad = (int) (10 * density);
        row.setPadding(rowPad, rowPad, rowPad, rowPad);
        LinearLayout.LayoutParams rowParams = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        row.setLayoutParams(rowParams);

        ImageView icon = new ImageView(activity);
        int size = (int) (48 * density);
        LinearLayout.LayoutParams iconParams = new LinearLayout.LayoutParams(size, size);
        icon.setLayoutParams(iconParams);
        icon.setPadding(0, 0, (int) (5 * density), 0);
        icon.setImageResource(R.drawable.usb_24px);
        row.addView(icon);

        usbSpinner = new Spinner(activity);
        LinearLayout.LayoutParams spParams = new LinearLayout.LayoutParams(
                0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f);
        usbSpinner.setLayoutParams(spParams);
        row.addView(usbSpinner);

        container.addView(row);
        populateUsbAdapter(currMachine.getUsbImagePath());
        usbSpinner.setOnItemSelectedListener(new OnItemSelectedListener() {
            @Override
            public void onItemSelected(AdapterView<?> parent, View view, int pos, long id) {
                String value = (String) ((ArrayAdapter<?>) usbSpinner.getAdapter()).getItem(pos);
                String stored = SpinnerAdapter.getStoredValue(usbSpinner, value);
                if (Config.EMPTY.equals(stored)) {
                    lastSelectedPosition = pos;
                    MachineController.getInstance().changeRemovableDevice(MachineProperty.USB, null);
                } else if (Config.OPEN.equals(stored)) {
                    usbSpinner.setSelection(lastSelectedPosition);
                    fileType = FileType.USB;
                    FileUtils.browse(activity, FileType.USB, Config.OPEN_IMAGE_FILE_REQUEST_CODE);
                } else {
                    lastSelectedPosition = pos;
                    MachineController.getInstance().changeRemovableDevice(MachineProperty.USB, stored);
                }
            }

            @Override
            public void onNothingSelected(AdapterView<?> parent) {
            }
        });
    }

    private void populateUsbAdapter(String currentValue) {
        ArrayList<String> files = MachineFilePaths.getRecentFilePaths(FileType.USB);
        ArrayList<String> displayList = new ArrayList<>();
        displayList.add(SpinnerAdapter.getDisplayValue(usbSpinner, Config.EMPTY));
        displayList.add(SpinnerAdapter.getDisplayValue(usbSpinner, Config.OPEN));
        for (String path : files) {
            displayList.add(path);
        }
        ArrayAdapter<String> adapter = new ArrayAdapter<>(activity, R.layout.custom_spinner_item, displayList);
        adapter.setDropDownViewResource(R.layout.custom_spinner_dropdown_item);
        usbSpinner.setAdapter(adapter);
        if (currentValue != null && !currentValue.isEmpty()) {
            int pos = adapter.getPosition(currentValue);
            if (pos < 0) {
                adapter.add(currentValue);
                pos = adapter.getPosition(currentValue);
            }
            lastSelectedPosition = pos;
            usbSpinner.setSelection(pos);
        } else {
            lastSelectedPosition = 0;
            usbSpinner.setSelection(0);
        }
    }

    public void setFileName(final String fileName) {
        new Handler(Looper.getMainLooper()).post(new Runnable() {
            @Override
            public void run() {
                if (fileName == null || fileName.isEmpty()) {
                    return;
                }
                if (viewListener != null) {
                    viewListener.onAction(MachineAction.INSERT_FAV, new Object[]{FileType.USB, fileName});
                } else {
                    MachineFilePaths.insertRecentFilePath(FileType.USB, fileName);
                }
                populateUsbAdapter(fileName);
                MachineController.getInstance().changeRemovableDevice(MachineProperty.USB, fileName);
            }
        });
    }
}
