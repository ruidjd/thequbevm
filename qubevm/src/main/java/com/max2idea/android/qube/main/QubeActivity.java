/*
Copyright (C) Max Kastanas 2012
Copyright (C) Rhn 2026
 */
package com.max2idea.android.qube.main;

import android.Manifest;
import android.app.Activity;
import android.app.NotificationManager;
import android.content.Context;
import android.content.DialogInterface;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.content.res.Configuration;
import android.os.Build;
import android.os.Bundle;
import android.text.Html;
import android.os.Handler;
import android.os.Looper;
import android.os.StrictMode;
import android.util.Log;
import android.view.KeyEvent;
import android.view.Menu;
import android.view.MenuItem;
import android.view.View;
import android.view.Display;
import android.view.View.OnClickListener;
import android.view.ViewGroup;
import android.view.WindowInsets;
import android.animation.ArgbEvaluator;
import android.animation.ValueAnimator;
import android.content.res.ColorStateList;
import android.graphics.Color;
import android.graphics.Rect;
import android.graphics.drawable.RippleDrawable;
import android.view.animation.OvershootInterpolator;
import android.view.animation.PathInterpolator;
import com.google.android.material.color.MaterialColors;
import com.google.android.material.shape.MaterialShapeDrawable;
import com.google.android.material.shape.ShapeAppearanceModel;
import android.view.inputmethod.InputMethodManager;
import android.widget.AdapterView;
import android.widget.AdapterView.OnItemSelectedListener;
import android.widget.ArrayAdapter;
import android.widget.Button;
import android.widget.CompoundButton;
import android.widget.CompoundButton.OnCheckedChangeListener;
import android.widget.EditText;
import com.google.android.material.button.MaterialButton;
import android.widget.ImageButton;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.Spinner;
import android.widget.TextView;
import android.widget.ScrollView;

import android.content.BroadcastReceiver;
import android.content.IntentFilter;
import androidx.appcompat.app.AlertDialog;
import androidx.core.content.ContextCompat;
import androidx.appcompat.app.AppCompatActivity;
import androidx.activity.result.ActivityResultLauncher;
import androidx.activity.result.contract.ActivityResultContracts;
import android.net.Uri;
import android.os.Environment;
import android.provider.Settings;
import androidx.core.widget.NestedScrollView;

import com.max2idea.android.qube.utils.EdgeToEdgeUtils;
import com.max2idea.android.qube.utils.ThemeUtils;
import com.max2idea.android.qube.utils.ToolbarUtils;

import com.google.android.material.dialog.MaterialAlertDialogBuilder;
import com.google.android.material.materialswitch.MaterialSwitch;
import com.qube.emu.lib.BuildConfig;
import com.qube.emu.lib.R;
import com.max2idea.android.qube.files.FileInstaller;
import com.max2idea.android.qube.files.FileUtils;
import com.max2idea.android.qube.help.Help;
import com.max2idea.android.qube.install.Installer;
import com.max2idea.android.qube.keyboard.KeyboardUtils;
import com.max2idea.android.qube.log.Logger;
import com.max2idea.android.qube.machine.ArchDefinitions;
import com.max2idea.android.qube.machine.GraphicsCapabilities;
import com.max2idea.android.qube.machine.Machine;
import com.max2idea.android.qube.machine.Machine.FileType;
import com.max2idea.android.qube.machine.MachineAction;
import com.max2idea.android.qube.machine.MachineController;
import com.max2idea.android.qube.machine.MachineController.MachineStatus;
import com.max2idea.android.qube.machine.MachineFilePaths;
import com.max2idea.android.qube.machine.MachineOpenHelper;
import com.google.android.material.button.MaterialButton;
import com.google.android.material.textfield.TextInputLayout;
import com.max2idea.android.qube.machine.MachineProperty;
import com.max2idea.android.qube.screen.ScreenResolutionDialog;
import com.max2idea.android.qube.machine.StorageDeviceConfig;
import com.max2idea.android.qube.server.SharedFolderServer;
import com.max2idea.android.qube.utils.ClipboardUtils;
import com.max2idea.android.qube.network.NetworkUtils;
import com.max2idea.android.qube.toast.ToastUtils;
import com.max2idea.android.qube.ui.SpinnerAdapter;
import com.max2idea.android.qube.ui.TextInputs;
import com.max2idea.android.qube.updates.UpdateChecker;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.util.ArrayList;
import java.util.Hashtable;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

public class QubeActivity extends AppCompatActivity
        implements MachineController.OnMachineStatusChangeListener,
        MachineController.OnEventListener, Machine.ChangeListener {

    private static final String TAG = "QubeActivity";
    private static final int HELP = 0;
    private static final int QUIT = 1;
    private static final int INSTALL = 2;
    private static final int DELETE = 3;
    private static final int RENAME = 4;

    private static final int CHANGELOG = 6;
    private static final int LICENSE = 7;
    private static final int VIEWLOG = 8;
    private static final int CREATE = 9;
    private static final int SETTINGS = 13;
    private static final int TOOLS = 14;
    private static final int ABOUT = 15;
    private static final int POST_NOTIFICATIONS_REQUEST = 16;

    // sync running and stopped state from the vm process
    private final BroadcastReceiver vmStateReceiver = new BroadcastReceiver() {
        @Override
        public void onReceive(Context context, Intent intent) {
            if (intent == null || intent.getAction() == null) {
                return;
            }
            if (Config.ACTION_VM_STARTED.equals(intent.getAction())) {
                MachineController.getInstance().setRemoteStatus(MachineStatus.Running);
                changeStatus(MachineStatus.Running);
                String machineName = intent.getStringExtra(Config.EXTRA_MACHINE_NAME);
                if (getMachine() == null && machineName != null) {
                    if (mMachine.getAdapter() != null && mMachine.getAdapter().getCount() > 1) {
                        SpinnerAdapter.setDiskAdapterValue(mMachine, machineName);
                    } else {
                        pendingActiveMachine = machineName;
                    }
                }
            } else if (Config.ACTION_VM_STOPPED.equals(intent.getAction())) {
                MachineStatus nextStatus = MachineStatus.Stopped;
                if (getMachine() != null) {
                    nextStatus = MachineStatus.Ready;
                }
                MachineController.getInstance().setRemoteStatus(nextStatus);
                changeStatus(nextStatus);
                int exitCode = intent.getIntExtra(Config.EXTRA_EXIT_CODE, Config.EXIT_UNKNOWN);
                QubeSettingsManager.setExitCode(QubeActivity.this, exitCode);
                if (exitCode != Config.EXIT_SUCCESS) {
                    checkLog();
                }
            }
        }
    };

    private final ActivityResultLauncher<Intent> qgeActivityLauncher =
            registerForActivityResult(new ActivityResultContracts.StartActivityForResult(), result ->
                    handleActivityResult(Config.QGE_REQUEST_CODE, result.getResultCode(), result.getData()));


    // disk mapping
    private static final Hashtable<FileType, DiskInfo> diskMapping = new Hashtable<>();

    private boolean machineLoaded;
    private String pendingActiveMachine;
    private FileType browseFileType = null;

    //Widgets
    private ImageView mStatus;
    private EditText mDNS;
    private EditText mHOSTFWD;
    private TextView mStatusText;
    private View mStatusChip;
    private Spinner mMachine;
    private View mMachinePill;
    private TextView mMachinePillName;
    private ImageView mMachinePillChevron;
    private Spinner mArchitecture;
    private Spinner mCPU;
    private Spinner mMachineType;
    private com.google.android.material.slider.Slider mCPUNum;
    private TextView mCPUNumDisplay;
    private Spinner mBiosCode;
    private Spinner mBiosVars;

    // HDD
    private LinearLayout mStorageDevicesList;
    private TextView mStorageDevicesEmptyStr;
    private Button mBtnAddStorageDevice;
    private Button mBtnChangeScreenResolution;
    private interface StorageFileCallback { void onFileSelected(String path); }
    private StorageFileCallback pendingStorageFileCallback;
    private boolean fieldsEnabled = false;

    // misc
    private com.google.android.material.slider.Slider mRamSize;
    private TextView mRamSizeDisplay;
    private ArrayList<String> mRamValues;
    private Spinner mNetworkCard;
    private Spinner mNetConfig;
    private Spinner mVGAConfig;
    private ImageView mVGAConfigInfo;
    private Spinner mSoundCard;
    private MaterialSwitch mHighPrio;
    private Spinner mMouse;

    // buttons
    private MaterialButton mStart;
    private MaterialButton mStop;
    private MaterialButton mRestart;

    //sections
    private LinearLayout mCPUSectionDetails;
    private LinearLayout mStorageSectionDetails;
    private LinearLayout mUserInterfaceSectionDetails;
    private LinearLayout mAdvancedSectionDetails;
    private LinearLayout mGraphicsSectionDetails;
    private LinearLayout mBiosSectionDetails;
    private LinearLayout mNetworkSectionDetails;
    private LinearLayout mAudioSectionDetails;

    //summary
    private TextView mUISectionSummary;
    private TextView mCPUSectionSummary;
    private TextView mStorageSectionSummary;
    private TextView mBiosSectionSummary;
    private TextView mGraphicsSectionSummary;
    private TextView mAudioSectionSummary;
    private TextView mNetworkSectionSummary;
    private TextView mAdvancedSectionSummary;

    //layouts
    private NestedScrollView mScrollView;
    private ViewGroup mFormContent;
    private ViewListener viewListener;

    public void changeStatus(final MachineStatus status_changed) {
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                if (MachineController.getInstance().isRunning() || status_changed == MachineStatus.Running) {
                    mStatus.setImageResource(R.drawable.power_settings_new_24px);
                    mStatusText.setText(R.string.Running);
                    //XXX: we block the user from changing the drives from this activity
                    // while running, since the VM thread will block on it
                    enableNonRemovableDeviceOptions(false);
                    mMachine.setEnabled(false);
                    updateStatusLayout(true);
                    updateMachinePill();
                    } else if (status_changed == MachineStatus.Ready || status_changed == MachineStatus.Stopped) {
                        mStatus.setImageResource(R.drawable.power_settings_new_24px);
                        mStatusText.setText(R.string.Stopped);
                        updateStatusLayout(false);
                        mMachine.setEnabled(true);
                        updateMachinePill();
                        if (getMachine() != null) {
                                    enableNonRemovableDeviceOptions(true);
                        } else {
                                    enableNonRemovableDeviceOptions(false);
                        }
                    }
                }
            });
        }

    public void setUserPressed(boolean pressed) {
        if (pressed) {
            setupMiscOptions();
        } else {
            disableListeners();
        }
    }

    private void setupMiscOptions() {

        mArchitecture.setOnItemSelectedListener(new OnItemSelectedListener() {
            public void onItemSelected(AdapterView<?> parentView, View selectedItemView, int position, long id) {
                if (getMachine() == null)
                    return;
                String archName = (String) ((ArrayAdapter<?>) mArchitecture.getAdapter()).getItem(position);
                onArchitectureSelected(archName);
            }

            public void onNothingSelected(AdapterView<?> parentView) {
            }
        });

        mCPU.setOnItemSelectedListener(new OnItemSelectedListener() {
            public void onItemSelected(AdapterView<?> parentView, View selectedItemView, int position, long id) {
                if (getMachine() == null)
                    return;
                String cpu = SpinnerAdapter.getStoredValue(mCPU, (String) ((ArrayAdapter<?>) mCPU.getAdapter()).getItem(position));
                notifyFieldChange(MachineProperty.CPU, cpu);
            }

            public void onNothingSelected(AdapterView<?> parentView) {
            }
        });

        mMachineType.setOnItemSelectedListener(new OnItemSelectedListener() {
            public void onItemSelected(AdapterView<?> parentView, View selectedItemView, int position, long id) {
                if (getMachine() == null)
                    return;
                String machineType = SpinnerAdapter.getStoredValue(mMachineType, (String) ((ArrayAdapter<?>) mMachineType.getAdapter()).getItem(position));
                notifyFieldChange(MachineProperty.MACHINETYPE, machineType);
            }

            public void onNothingSelected(AdapterView<?> parentView) {
            }
        });

        mCPUNum.clearOnChangeListeners();
        mCPUNum.addOnChangeListener(new com.google.android.material.slider.Slider.OnChangeListener() {
            public void onValueChange(com.google.android.material.slider.Slider slider, float value, boolean fromUser) {
                if (getMachine() == null || !fromUser)
                    return;
                vibrateTick();
                final int cpuNumInt = (int) value;
                final String cpuNum = cpuNumInt + "";
                mCPUNumDisplay.setText(cpuNum);
                notifyFieldChange(MachineProperty.CPUNUM, cpuNum);
            }
        });

        mRamSize.clearOnChangeListeners();
        mRamSize.addOnChangeListener(new com.google.android.material.slider.Slider.OnChangeListener() {
            public void onValueChange(com.google.android.material.slider.Slider slider, float value, boolean fromUser) {
                if (getMachine() == null || !fromUser)
                    return;
                vibrateTick();
                String ram = mRamValues.get((int) value);
                mRamSizeDisplay.setText(ram + "M");
                notifyFieldChange(MachineProperty.MEMORY, ram);
            }
        });


        setupUefiFileListener(mBiosCode, MachineProperty.BIOS_CODE, FileType.BIOS_CODE);
        setupUefiFileListener(mBiosVars, MachineProperty.BIOS_VARS, FileType.BIOS_VARS);
        mNetConfig.setOnItemSelectedListener(new OnItemSelectedListener() {
            public void onItemSelected(AdapterView<?> parentView, View selectedItemView, int position, long id) {
                if (getMachine() == null)
                    return;

                String netcfg = SpinnerAdapter.getStoredValue(mNetConfig, (String) ((ArrayAdapter<?>) mNetConfig.getAdapter()).getItem(position));
                notifyFieldChange(MachineProperty.NETCONFIG, netcfg);
                if (position > 0
                        && MachineController.getInstance().getCurrStatus() != MachineStatus.Running) {
                    mNetworkCard.setEnabled(true);
                    mDNS.setEnabled(true);
                    mHOSTFWD.setEnabled(true);
                } else {
                    mNetworkCard.setEnabled(false);
                    mDNS.setEnabled(false);
                    mHOSTFWD.setEnabled(false);
                }

            }

            public void onNothingSelected(AdapterView<?> parentView) {
            }
        });

        mNetworkCard.setOnItemSelectedListener(new OnItemSelectedListener() {
            public void onItemSelected(AdapterView<?> parentView, View selectedItemView, int position, long id) {
                if (getMachine() == null)
                    return;
                if (position < 0 || position >= mNetworkCard.getCount()) {
                    mNetworkCard.setSelection(0);
                    return;
                }
                String niccfg = (String) ((ArrayAdapter<?>) mNetworkCard.getAdapter()).getItem(position);
                notifyFieldChange(MachineProperty.NICCONFIG, niccfg);
            }

            public void onNothingSelected(final AdapterView<?> parentView) {
            }
        });

        mVGAConfig.setOnItemSelectedListener(new OnItemSelectedListener() {
            public void onItemSelected(AdapterView<?> parentView, View selectedItemView, int position, long id) {
                if (getMachine() == null)
                    return;
                String vgacfg = SpinnerAdapter.getStoredValue(mVGAConfig, (String) ((ArrayAdapter<?>) mVGAConfig.getAdapter()).getItem(position));
                notifyFieldChange(MachineProperty.VGA, vgacfg);
                if (GraphicsCapabilities.isVirglGpu(vgacfg)) {
                }
            }

            public void onNothingSelected(AdapterView<?> parentView) {
            }
        });

        // setupMiscOptions runs on every section toggle, drop old listeners first
        if (mVGAConfigInfo != null) {
            mVGAConfigInfo.setOnClickListener(new OnClickListener() {
                @Override
                public void onClick(View v) {
                    CharSequence message = Html.fromHtml(getString(R.string.videoDisplayInfoMessage), Html.FROM_HTML_MODE_LEGACY);
                    new MaterialAlertDialogBuilder(QubeActivity.this)
                            .setTitle(R.string.videoDisplayInfoTitle)
                            .setIcon(R.drawable.desktop_windows_24px)
                            .setMessage(message)
                            .setCancelable(false)
                            .setNeutralButton(R.string.GoToDocs, (dialog, which) ->
                                    QubeActivityCommon.goToURL(QubeActivity.this, Config.videoLink))
                            .setPositiveButton(android.R.string.ok, null)
                            .show();
                }
            });
        }



        mSoundCard.setOnItemSelectedListener(new OnItemSelectedListener() {
            public void onItemSelected(AdapterView<?> parentView, View selectedItemView, int position, long id) {
                if (getMachine() == null)
                    return;
                String sndcfg = SpinnerAdapter.getStoredValue(mSoundCard, (String) ((ArrayAdapter<?>) mSoundCard.getAdapter()).getItem(position));
                notifyFieldChange(MachineProperty.SOUNDCARD, sndcfg);
            }

            public void onNothingSelected(AdapterView<?> parentView) {
            }
        });


        mDNS.setOnFocusChangeListener(new View.OnFocusChangeListener() {
            @Override
            public void onFocusChange(View view, boolean hasFocus) {
                if (getMachine() == null)
                    return;
                if (!hasFocus) {
                    setDNSServer(mDNS.getText().toString());
                    notifyFieldChange(MachineProperty.DNS, mDNS.getText().toString());
                    updateNetworkSummary(false);
                }
            }
        });

        mHOSTFWD.setOnFocusChangeListener(new View.OnFocusChangeListener() {
            @Override
            public void onFocusChange(View view, boolean hasFocus) {
                if (getMachine() == null)
                    return;
                if (!hasFocus) {
                    notifyFieldChange(MachineProperty.HOSTFWD, mHOSTFWD.getText().toString());
                }
            }
        });

        OnClickListener resetClickListener = new OnClickListener() {
            @Override
            public void onClick(View view) {
                view.setFocusableInTouchMode(true);
                view.setFocusable(true);
            }
        };

        mDNS.setOnClickListener(resetClickListener);
        mHOSTFWD.setOnClickListener(resetClickListener);
        mHighPrio.setOnCheckedChangeListener(new OnCheckedChangeListener() {
            @Override
            public void onCheckedChanged(CompoundButton buttonView, boolean isChecked) {
                if (getMachine() == null)
                    return;
                if (isChecked) {
                    new MaterialAlertDialogBuilder(QubeActivity.this)
                            .setTitle(R.string.HighPriority)
                            .setMessage(R.string.highPriorityWarning)
                            .setIcon(R.drawable.info_24px)
                            .setPositiveButton(android.R.string.ok, new DialogInterface.OnClickListener() {
                                @Override
                                public void onClick(DialogInterface dialog, int which) {
                                    notifyFieldChange(MachineProperty.PRIO, true);
                                }
                            })
                            .setNegativeButton(android.R.string.cancel, new DialogInterface.OnClickListener() {
                                @Override
                                public void onClick(DialogInterface dialog, int which) {
                                    mHighPrio.setChecked(false);
                                }
                            })
                            .setCancelable(false)
                            .show();
                } else {
                    notifyFieldChange(MachineProperty.PRIO, false);
                }
            }
        });

        mMouse.setOnItemSelectedListener(new OnItemSelectedListener() {
            public void onItemSelected(AdapterView<?> parentView, View selectedItemView, int position, long id) {
                String mouseCfg = (String) ((ArrayAdapter<?>) mMouse.getAdapter()).getItem(position);
                notifyFieldChange(MachineProperty.MOUSE, mouseCfg);
            }

            public void onNothingSelected(AdapterView<?> parentView) {
            }
        });
    }

    private void setupUefiFileListener(final Spinner spinner, final MachineProperty property,
                                        final FileType fileType) {
        spinner.setOnItemSelectedListener(new OnItemSelectedListener() {
            public void onItemSelected(AdapterView<?> parentView, View selectedItemView, int position, long id) {
                if (getMachine() == null)
                    return;
                String value = (String) ((ArrayAdapter<?>) spinner.getAdapter()).getItem(position);
                if (position == 0) {
                    notifyFieldChange(property, Config.DEFAULT);
                } else if (position == 1) {
                    browseFileType = fileType;
                    FileUtils.browse(QubeActivity.this, browseFileType, Config.OPEN_IMAGE_FILE_REQUEST_CODE);
                    spinner.setSelection(0);
                } else {
                    notifyFieldChange(property, value);
                }
            }

            public void onNothingSelected(AdapterView<?> parentView) {
            }
        });
    }

    private void ensureDefaultUefiFirmware() {
        if (getMachine() == null)
            return;

        if (isUnsetUefiFirmware(getMachine().getBiosCode())) {
            notifyFieldChange(MachineProperty.BIOS_CODE, Config.DEFAULT);
            seMachineDriveValue(FileType.BIOS_CODE, Config.DEFAULT);
        }
        if (isUnsetUefiFirmware(getMachine().getBiosVars())) {
            notifyFieldChange(MachineProperty.BIOS_VARS, Config.DEFAULT);
            seMachineDriveValue(FileType.BIOS_VARS, Config.DEFAULT);
        }
    }

    private boolean isUnsetUefiFirmware(String value) {
        return value == null || value.trim().isEmpty();
    }

    private void setArchOptions() {
        if (!machineLoaded) {
            populateArchitecture(getMachine().getArch());
            refreshArchDependentSpinners();
        }
    }

    // Refresh options for the selected guest architecture
    private void refreshArchDependentSpinners() {
        populateMachineType(getMachine().getMachineType());
        populateCPUs(getMachine().getCpu());
        populateNetDevices(getMachine().getNetworkCard());
        populateVGA();
        SpinnerAdapter.setDiskAdapterValue(mVGAConfig, getMachine().getVga());
        populateMouse();
        SpinnerAdapter.setDiskAdapterValue(mMouse, getMachine().getMouse());
        populateSoundcardConfig();
        SpinnerAdapter.setDiskAdapterValue(mSoundCard, getMachine().getSoundCard());
        ensureDefaultUefiFirmware();
        updateSummary();
    }

    private void populateArchitecture(String archValue) {
        ArrayList<String> arrList = ArchDefinitions.getArchitectureValues(this);
        ArrayAdapter<String> archAdapter = new ArrayAdapter<>(this, R.layout.custom_spinner_item, arrList);
        archAdapter.setDropDownViewResource(R.layout.custom_spinner_dropdown_item);
        mArchitecture.setAdapter(archAdapter);
        mArchitecture.invalidate();
        Config.Arch resolved = ArchDefinitions.parseStoredArch(archValue);
        String selection = (resolved != null ? resolved : QubeApplication.arch).name();
        int pos = archAdapter.getPosition(selection);
        mArchitecture.setSelection(Math.max(pos, 0));
    }

    private void onArchitectureSelected(String archName) {
        if (getMachine() == null)
            return;
        final Config.Arch selectedArch = ArchDefinitions.parseStoredArch(archName);
        if (selectedArch == null || selectedArch == QubeApplication.arch)
            return;
        QubeApplication.arch = selectedArch;
        QubeApplication.applyArchQuirks();
        Thread thread = new Thread(new Runnable() {
            public void run() {
                ArrayList<StorageDeviceConfig> devices = getMachine().getStorageDevices();
                boolean storageChanged = false;
                // remove floppy devices when unavailable
                if (!Config.enableEmulatedFloppy) {
                    for (int i = devices.size() - 1; i >= 0; i--) {
                        if (StorageDeviceConfig.TYPE_FLOPPY.equals(devices.get(i).getDeviceType())) {
                            devices.remove(i);
                            storageChanged = true;
                        }
                    }
                }
                // remove extra cdroms when the new arch has a lower limit so the list stays valid
                int maxCdrom = StorageDeviceConfig.getMaxDevices(StorageDeviceConfig.TYPE_CDROM);
                if (maxCdrom >= 0) {
                    int cdromCount = 0;
                    for (int i = 0; i < devices.size(); ) {
                        if (StorageDeviceConfig.TYPE_CDROM.equals(devices.get(i).getDeviceType())) {
                            cdromCount++;
                            if (cdromCount > maxCdrom) {
                                devices.remove(i);
                                storageChanged = true;
                                continue;
                            }
                        }
                        i++;
                    }
                }
                if (storageChanged) {
                    getMachine().setStorageDevices(devices);
                }
                getMachine().resetBoardDefaultsForArchChange();
                runOnUiThread(new Runnable() {
                    public void run() {
                        refreshArchDependentSpinners();
                        // Refresh options for the selected architecture
                        enableNonRemovableDeviceOptions(true);
                                        updateStorageSummary(false);
                    }
                });
            }
        });
        thread.setPriority(Thread.MIN_PRIORITY);
        thread.start();
    }

    



    private void promptMultiCPU(final String cpuNum) {
        DialogInterface.OnClickListener okListener = new DialogInterface.OnClickListener() {
            public void onClick(DialogInterface dialog, int which) {
                notifyFieldChange(MachineProperty.CPUNUM, cpuNum);
            }
        };
        DialogInterface.OnClickListener cancelListener =
                new DialogInterface.OnClickListener() {
                    public void onClick(DialogInterface dialog, int which) {
                        mCPUNum.setValue(1);
                        mCPUNumDisplay.setText("1");
                    }
                };
        DialogInterface.OnClickListener helpListener =
                new DialogInterface.OnClickListener() {
                    public void onClick(DialogInterface dialog, int which) {
                        mCPUNum.setValue(1);
                        mCPUNumDisplay.setText("1");
                        QubeActivityCommon.goToURL(QubeActivity.this, Config.CpuLink);
                    }
                };
        PromptDialogHelper(getString(R.string.multipleVCPU),
                getString(R.string.multipleVCPUWarning)
                        + " " + getString(R.string.DoYouWantToContinue),
                getString(android.R.string.ok), okListener,
                getString(android.R.string.cancel), cancelListener,
                getString(R.string.help), helpListener);
    }

    private void PromptDialogHelper(String title, String body,
                                     String okTitle, DialogInterface.OnClickListener okListener,
                                     String cancelTitle, DialogInterface.OnClickListener cancelListener,
                                     String helpTitle, DialogInterface.OnClickListener helpListener) {
        TextView textView = new TextView(this);
        textView.setPadding(20, 20, 20, 20);
        textView.setTextSize(16);
        textView.setText(body);
        ScrollView scrollView = new ScrollView(this);
        scrollView.addView(textView);
        AlertDialog dialog = new MaterialAlertDialogBuilder(this)
                .setTitle(title)
                .setIcon(R.drawable.info_24px)
                .setView(scrollView)
                .setCancelable(false)
                .setPositiveButton(okTitle, okListener)
                .setNegativeButton(cancelTitle, cancelListener)
                .setNeutralButton(helpTitle, helpListener)
                .create();
        dialog.show();
    }

    protected synchronized void setDNSServer(String string) {

        File resolvConf = new File(QubeApplication.getBasefileDir() + "/etc/resolv.conf");
        FileOutputStream fileStream = null;
        try {
            fileStream = new FileOutputStream(resolvConf);
            String str = "nameserver " + string + "\n\n";
            byte[] data = str.getBytes();
            fileStream.write(data);
        } catch (Exception ex) {
            Log.e(TAG, "Could not write DNS to file: " + ex);
        } finally {
            if (fileStream != null)
                try {
                    fileStream.close();
                } catch (IOException e) {

                    e.printStackTrace();
                }
        }
    }

    private void disableListeners() {
        if (mMachine == null)
            return;
        mMouse.setOnItemSelectedListener(null);
        mMachineType.setOnItemSelectedListener(null);
        mCPU.setOnItemSelectedListener(null);
        mHighPrio.setOnCheckedChangeListener(null);
        mBiosCode.setOnItemSelectedListener(null);
        mBiosVars.setOnItemSelectedListener(null);
        mVGAConfig.setOnItemSelectedListener(null);
        mSoundCard.setOnItemSelectedListener(null);
        mNetConfig.setOnItemSelectedListener(null);
        mNetworkCard.setOnItemSelectedListener(null);
        mDNS.setOnFocusChangeListener(null);
        mHOSTFWD.setOnFocusChangeListener(null);
    }

    // Called when the activity is first created.
    @Override
    public void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        Config.clientClass = this.getClass();
        // before spinners are populated, they read the arch
        Machine.selectAvailableArch();
        QubeApplication.applyArchQuirks();
        ThemeUtils.trackNightMode(this);
        setupAppEnvironment();
        clearNotifications();
        setupStrictMode();
        setContentView(R.layout.qube_main);
        setupEdgeToEdge();
        setupWidgets();
        setupController();
        setupDiskMapping();
        createListeners();
        setupListeners();
        populateAttributesUI();
        checkFirstLaunch();
        setupToolbar();
        requestNotificationPermissionIfNeeded();
        checkUpdate();
        Logger.setupLogFile(Config.defaultLogFile);
        restore();
    }

    private void setupEdgeToEdge() {
        EdgeToEdgeUtils.apply(this, R.id.main_layout, R.id.top_app_bar, R.id.scroll_view);
    }

    private void requestNotificationPermissionIfNeeded() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU
                && checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS)
                != PackageManager.PERMISSION_GRANTED) {
            requestPermissions(
                    new String[]{Manifest.permission.POST_NOTIFICATIONS},
                    POST_NOTIFICATIONS_REQUEST);
        }
    }

    private void setupAppEnvironment() {
        QubeApplication.setupEnv(this);
    }

    private void setupController() {
        setViewListener(QubeApplication.getViewListener());
    }

    public void setViewListener(ViewListener viewListener) {
        this.viewListener = viewListener;
    }

    private void setupListeners() {
        MachineController.getInstance().addOnStatusChangeListener(this);
        MachineController.getInstance().addOnEventListener(this);
        IntentFilter filter = new IntentFilter();
        filter.addAction(Config.ACTION_VM_STARTED);
        filter.addAction(Config.ACTION_VM_STOPPED);
        ContextCompat.registerReceiver(this, vmStateReceiver, filter, ContextCompat.RECEIVER_NOT_EXPORTED);
        queryVmStatus();
    }

    // Ask the vm process if it is still alive and check the log if not
    private void queryVmStatus() {
        Intent queryIntent = new Intent(Config.ACTION_QUERY_STATUS);
        queryIntent.setPackage(getPackageName());
        sendOrderedBroadcast(queryIntent, null, new BroadcastReceiver() {
            @Override
            public void onReceive(Context context, Intent intent) {
                if (getResultCode() != Activity.RESULT_OK) {
                    // stop foreground service and notification if the vm process died abruptly
                    stopService(new Intent(QubeActivity.this, com.max2idea.android.qube.machine.MachineService.class));
                    clearNotifications();
                    checkLog();
                }
            }
        }, null, Activity.RESULT_CANCELED, null, null);
    }

    private void restoreUI(final String machine) {
        int position = SpinnerAdapter.getItemPosition(mMachine, machine);
        mMachine.setSelection(position);
    }

    private void restore() {
        new Handler(Looper.getMainLooper()).postDelayed(new Runnable() {
            @Override
            public void run() {
                if (MachineController.getInstance().isRunning()) {
                    restoreUI(MachineController.getInstance().getMachineName());
                }
            }
        }, 1000);
    }

    private void clearNotifications() {
        NotificationManager notificationManager = (NotificationManager) getApplicationContext().getSystemService(Context.NOTIFICATION_SERVICE);
        notificationManager.cancelAll();
    }

    private void setupDiskMapping() {
        diskMapping.clear();

        addDiskMapping(FileType.BIOS_CODE, mBiosCode, null, MachineProperty.BIOS_CODE);
        addDiskMapping(FileType.BIOS_VARS, mBiosVars, null, MachineProperty.BIOS_VARS);
    }

    private void addDiskMapping(FileType fileType, Spinner spinner,
                                MaterialSwitch enableCheckBox, MachineProperty dbColName) {
        spinner.setTag(fileType);

        diskMapping.put(fileType, new DiskInfo(spinner, enableCheckBox, dbColName));
    }

    private void createListeners() {

        mMachine.setOnItemSelectedListener(new OnItemSelectedListener() {
            public void onItemSelected(AdapterView<?> parentView, View selectedItemView, int position, long id) {
                String machineValue = (String) ((ArrayAdapter<?>) mMachine.getAdapter()).getItem(position);
                if (position == 0) {
                    enableNonRemovableDeviceOptions(false);
                    updateSummary();
                    if (!MachineController.getInstance().isRunning())
                        notifyAction(MachineAction.LOAD_VM, null);
                } else if (Config.NEW.equals(machineValue)) {
                    mMachine.setSelection(0);
                    promptMachineName(QubeActivity.this);
                } else {
                    final String machine = machineValue;
                    setUserPressed(false);
                    machineLoaded = true;
                    notifyAction(MachineAction.LOAD_VM, machine);
                }
            }

            public void onNothingSelected(AdapterView<?> parentView) {
            }
        });

        mScrollView.setOnScrollChangeListener(new NestedScrollView.OnScrollChangeListener() {
            @Override
            public void onScrollChange(NestedScrollView v, int scrollX, int scrollY, int oldScrollX, int oldScrollY) {
                savePendingEditText();
                WindowInsets insets = v.getRootWindowInsets();
                // Only clear input focus on scroll after the keyboard is closed
                if (insets == null || !insets.isVisible(WindowInsets.Type.ime())) {
                    View currentView = getCurrentFocus();
                    if (currentView instanceof EditText) {
                        currentView.setFocusable(false);
                    }
                }
            }
        });

        mStart.setOnClickListener(new OnClickListener() {
            public void onClick(View view) {
                if (mMachine.getSelectedItemPosition() == 0 || getMachine() == null) {
                    ToastUtils.toastShort(QubeActivity.this, getString(R.string.SelectOrCreateVirtualMachineFirst));
                    return;
                }
                Thread thread = new Thread(new Runnable() {
                    public void run() {
                        onStartButton();
                    }
                });
                thread.setPriority(Thread.MIN_PRIORITY);
                thread.start();
            }
        });
        mStop.setOnClickListener(new OnClickListener() {
            public void onClick(View view) {
                onStopButton(false);
            }
        });
        mRestart.setOnClickListener(new OnClickListener() {
            public void onClick(View view) {
                onRestartButton();
            }
        });
    }

    // Save focused text field directly without clearing focus on scroll
    private void savePendingEditText() {
        if (getMachine() == null) {
            return;
        }
        View currentView = getCurrentFocus();
        if (currentView == mDNS) {
            String dns = mDNS.getText().toString();
            setDNSServer(dns);
            notifyFieldChange(MachineProperty.DNS, dns);
            updateNetworkSummary(false);
        } else if (currentView == mHOSTFWD) {
            notifyFieldChange(MachineProperty.HOSTFWD, mHOSTFWD.getText().toString());
        
        }
    }

    private void checkFirstLaunch() {
        Thread t = new Thread(new Runnable() {
            public void run() {
                if (QubeSettingsManager.isFirstLaunch(QubeActivity.this)) {
                    onFirstLaunch();
                } else {
                    checkStoragePermission();
                }
            }
        });
        t.start();
    }

    private void checkLog() {
        Thread t = new Thread(new Runnable() {
            public void run() {
                if (QubeSettingsManager.getExitCode(QubeActivity.this) != Config.EXIT_SUCCESS) {
                    // skip the crash dialog while the vm is still running
                    if (MachineController.getInstance().isRunning()) {
                        return;
                    }
                    QubeSettingsManager.setExitCode(QubeActivity.this, Config.EXIT_SUCCESS);
                    if (QubeSettingsManager.getDisableSummaryLog(QubeActivity.this)) {
                        return;
                    }
                    runOnUiThread(new Runnable() {
                        @Override
                        public void run() {
                            com.max2idea.android.qube.log.Logger.promptShowLog(QubeActivity.this);
                        }
                    });
                }
            }
        });
        t.start();
    }

    public void setupToolbar() {
        ToolbarUtils.setup(this, ToolbarUtils.config());
    }

    public void checkUpdate() {
        Thread t = new Thread(new Runnable() {
            public void run() {
                UpdateChecker.checkNewVersion(QubeActivity.this);
            }
        });
        t.start();
    }

    private void setupStrictMode() {
        if (Config.debugStrictMode) {
            StrictMode.setThreadPolicy(
                    new StrictMode.ThreadPolicy.Builder().detectDiskReads().detectDiskWrites().detectNetwork()
                            .penaltyLog().build());
            StrictMode.setVmPolicy(new StrictMode.VmPolicy.Builder().detectLeakedSqlLiteObjects()
                    .detectLeakedClosableObjects().penaltyLog()
                    .build());
        }
    }

    private void populateAttributesUI() {
        populateMachines(null);
        populateArchitecture(QubeApplication.arch.name());
        populateMachineType(null);
        populateCPUs(null);
        populateCPUNum();
        populateRAM();
        populateDisks();
        populateNet();
        populateNetDevices(null);
        populateVGA();
        populateSoundcardConfig();
        populateMouse();
    }

    private void populateDisks() {


        //bios
        populateDiskAdapter(mBiosCode, FileType.BIOS_CODE, false);
        populateDiskAdapter(mBiosVars, FileType.BIOS_VARS, false);
        //boot

    }

    public void onFirstLaunch() {
        autoDetectAndSaveRefreshRate();
        runOnUiThread(() -> {
            Help.showHelp(this, () -> {
                // storage dialog only after the installer finishes, so it doesn't cover it
                Installer.installFiles(this, true, this::checkStoragePermission);
            });
            QubeSettingsManager.setFirstLaunch(this);
        });
    }

    // Detects the screen's own max refresh rate and saves it to settings
    // on first launch only
    private void autoDetectAndSaveRefreshRate() {
        if (QubeSettingsManager.hasRefreshRatePref(this)) {
            return; // already set, don't override
        }
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                float maxRefreshRate = 60f;
                Display display = getDisplay();
                if (display != null) {
                    for (Display.Mode mode : display.getSupportedModes()) {
                        if (mode.getRefreshRate() > maxRefreshRate) {
                            maxRefreshRate = mode.getRefreshRate();
                        }
                    }
                }
                int chosen = Config.SUPPORTED_REFRESH_RATES[0];
                for (int hz : Config.SUPPORTED_REFRESH_RATES) {
                    if (hz <= maxRefreshRate + 0.5f) {
                        chosen = hz;
                    }
                }
                QubeSettingsManager.setRefreshRate(QubeActivity.this, chosen);
            }
        });
    }

    private void createMachine(String machineName) {
        notifyAction(MachineAction.CREATE_VM, machineName);
    }

    private void machineCreated() {
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                populateMachines(getMachine().getName());
                enableNonRemovableDeviceOptions(true);
                setArchOptions();
            }
        });
    }

    private void onDeleteMachine() {
        if (getMachine() == null) {
            ToastUtils.toastShort(this, getString(R.string.SelectAMachineFirst));
            return;
        }
        Thread t = new Thread(new Runnable() {
            public void run() {
                final String name = getMachine().getName();
                notifyAction(MachineAction.DELETE_VM, getMachine());
                runOnUiThread(new Runnable() {
                    @Override
                    public void run() {
                        disableListeners();
                                    mMachine.setSelection(0);
                        notifyAction(MachineAction.LOAD_VM, null);
                        populateAttributesUI();
                        ToastUtils.toastShort(QubeActivity.this, getString(R.string.MachineDeleted) + ": " + name);
                        setupMiscOptions();
                                            }
                });
            }
        });
        t.start();

    }

    private void promptLicense() {
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                try {
                    QubeActivityCommon.promptLicense(QubeActivity.this, QubeActivity.this.getString(R.string.app_name) + " " + QubeApplication.getQubeVersionString(), FileUtils.LoadFile(QubeActivity.this, "LICENSE", false));
                } catch (IOException e) {

                    e.printStackTrace();
                }
            }
        });

    }

    public void exit() {
        if (MachineController.getInstance().isRunning()) {
            onStopButton(true);
        } else
            System.exit(0);
    }

    // Fade helper for enable/disable animations
    private void fadeViewEnabledState(final View view, final boolean enabled, boolean animate,
            final boolean toggleEnabled, long fadeInMs, long fadeOutMs) {
        if (view == null) return;
        final float targetAlpha = enabled ? 1.0f : 0.4f;
        boolean alreadyCorrect = (!toggleEnabled || view.isEnabled() == enabled)
                && Math.abs(view.getAlpha() - targetAlpha) < 0.01f;
        if (!animate) {
            view.setAlpha(targetAlpha);
            if (toggleEnabled) view.setEnabled(enabled);
            return;
        }
        if (alreadyCorrect) return;
        if (!enabled) {
            // Fade out then disable
            view.animate().alpha(0.4f).setDuration(fadeOutMs)
                    .withEndAction(() -> {
                        if (toggleEnabled) view.setEnabled(false);
                    })
                    .start();
        } else {
            // Enable immediately, then fade in
            if (toggleEnabled) view.setEnabled(true);
            view.animate().alpha(1.0f).setDuration(fadeInMs).start();
        }
    }

    private void updateSoundCardEnabledState(boolean enabled) {
        fadeViewEnabledState(mSoundCard, enabled, true, true, Config.FADE_IN_MS, Config.FADE_OUT_MS);
    }

    private void enableNonRemovableDeviceOptions(boolean flag) {
        boolean running = MachineController.getInstance().isRunning();
        if (running)
            flag = false;
        fieldsEnabled = flag;

        //ui, not used when headless
        // the layout can be switched seamlessly on QGE, disabled when headless
        mMouse.setEnabled(Config.enableMouseOption && flag);

        // Enable everything except removable devices
        mArchitecture.setEnabled(flag);
        mMachineType.setEnabled(flag);
        mCPU.setEnabled(flag);
        mCPUNum.setEnabled(flag);
        mRamSize.setEnabled(flag);

        //drives
        if (mBtnAddStorageDevice != null) mBtnAddStorageDevice.setEnabled(flag);
        if (mBtnChangeScreenResolution != null) mBtnChangeScreenResolution.setEnabled(flag);
        refreshStorageDevicesUI();

        //bios
        mBiosCode.setEnabled(flag);
        mBiosVars.setEnabled(flag);
        //boot
        //graphics
        mVGAConfig.setEnabled(flag);
        //audio
        if (Config.enableQGESound )
            mSoundCard.setEnabled(flag);
        else
            mSoundCard.setEnabled(false);

        //net
        mNetConfig.setEnabled(flag);
        mNetworkCard.setEnabled(flag && mNetConfig.getSelectedItemPosition() > 0);
        mDNS.setEnabled(flag && mNetConfig.getSelectedItemPosition() > 0);
        mHOSTFWD.setEnabled(flag && mNetConfig.getSelectedItemPosition() > 0);

        //advanced
        mHighPrio.setEnabled(flag);

    }

    // Main event function
    // Retrives values from saved preferences
    private void onStartButton() {

        // focus out of edit texts to make sure they are applied to the db
        mStart.requestFocus();

        if (!validateFiles()) {
            return;
        }

        try {
            createMachineDir(MachineController.getInstance().getMachineSaveDir());
        } catch (Exception ex) {
            ToastUtils.toastLong(QubeActivity.this, getString(R.string.Error) + ": " + ex);
            return;
        }

        //XXX: make sure that bios files are installed in case we ran out of space in the last run
        FileInstaller.installFiles(QubeActivity.this, false);

        startVM();
    }

    private void createMachineDir(String dir) throws Exception {
        File destDir = new File(dir);
        if (!destDir.exists()) {
            if (!destDir.mkdirs())
                throw new Exception(getString(R.string.failToCreateMachineDirError));
        }
    }

    private boolean isNoGraphic() {
        return getMachine() != null && Machine.isNoGraphic(getMachine().getVga());
    }


    public void startVM() {
        // mark unknown in the main process in case the vm process crashes silently
        QubeSettingsManager.setExitCode(this, Config.EXIT_UNKNOWN);
        if (isNoGraphic()) {
            // Headless, just start the VM without display
            notifyAction(MachineAction.START_VM, null);
        } else {
            startQGE();
        }
    }

    // Start QGE display wrapper if selected
    public void startQGE() {
        Intent intent = new Intent(QubeActivity.this, QubeQGEActivity.class);
        if (getMachine() != null) {
            intent.putExtra(Config.EXTRA_MACHINE_NAME, getMachine().getName());
        }
        intent.putExtra(Config.EXTRA_ARCH, QubeApplication.arch.name());
        qgeActivityLauncher.launch(intent);
    }

    // Verify all configured storage images and firmware exist before booting
    private boolean validateFiles() {
        for (StorageDeviceConfig dev : getMachine().getStorageDevices()) {
            if (StorageDeviceConfig.TYPE_SHARED.equals(dev.getDeviceType())) {
                String sharedPath = dev.getPath();
                if (Config.enableSharedFolder && sharedPath != null && !sharedPath.trim().isEmpty() && FileUtils.getRealPathForSharedFolder(this, sharedPath) == null) {
                    ToastUtils.toastLong(this, getString(R.string.SharedFolderNotSupported));
                    return false;
                }
                continue;
            }
            if (!FileUtils.fileValid(dev.getPath())) {
                return false;
            }
        }
        String code = getMachine().getBiosCode();
        String vars = getMachine().getBiosVars();
        if ((isCustomFile(code) && !FileUtils.fileValid(code))
                || (isCustomFile(vars) && !FileUtils.fileValid(vars))) {
            return false;
        }
        return true;
    }

    private boolean isCustomFile(String path) {
        return path != null && !path.trim().isEmpty()
                && !Config.DEFAULT.equalsIgnoreCase(path.trim())
                && !Config.NONE.equalsIgnoreCase(path.trim());
    }

    private void onStopButton(boolean exitApp) {
        KeyboardUtils.hideKeyboard(this, mScrollView);
        if (MachineController.getInstance().isRunning()) {
            QubeActivityCommon.promptStopVM(this, viewListener);
        } else {
            ToastUtils.toastShort(QubeActivity.this, getString(R.string.vmNotRunning));
        }
    }

    private void onRestartButton() {
        if (!MachineController.getInstance().isRunning()) {
            ToastUtils.toastShort(QubeActivity.this, getString(R.string.VMNotRunning));
            return;
        }
        QubeActivityCommon.promptResetVM(this, viewListener);
    }

    private static final PathInterpolator EMPHASIZED_DECEL = new PathInterpolator(0.05f, 0.7f, 0.1f, 1f);

    private static class SectionState {
        final View header;
        final boolean isFirst;
        final boolean isLast;
        boolean expanded;
        ValueAnimator anim;

        SectionState(View header, boolean isFirst, boolean isLast) {
            this.header = header;
            this.isFirst = isFirst;
            this.isLast = isLast;
        }
    }

    // Seamless Material 3 Segmented vertical fold animation (single unified animator)
    public void toggleSectionVisibility(final View view) {
        final SectionState state = (SectionState) view.getTag();
        if (state == null) return;
        final ViewGroup card = (ViewGroup) view.getParent();

        if (state.anim != null) {
            state.anim.cancel();
        }

        // Flip explicit target state so rapid clicks always reverse cleanly
        final boolean expanding = !state.expanded;
        state.expanded = expanding;
        if (!expanding) {
            // Save and dismiss keyboard when collapsing a section with an active input
            View currentView = getCurrentFocus();
            if (currentView instanceof EditText) {
                savePendingEditText();
                KeyboardUtils.hideKeyboard(this, currentView);
                currentView.setFocusable(false);
            }
        }

        // Measure full target height cleanly with WRAP_CONTENT
        final ViewGroup.MarginLayoutParams lp = (ViewGroup.MarginLayoutParams) view.getLayoutParams();
        // visible height is full height plus the negative margin
        int currentHeight = view.getVisibility() == View.VISIBLE ? Math.max(0, view.getHeight() + lp.bottomMargin) : 0;
        lp.height = ViewGroup.LayoutParams.WRAP_CONTENT;
        lp.bottomMargin = 0;
        view.setLayoutParams(lp);

        final int clipWidth = card.getWidth() > 0 ? card.getWidth() : mFormContent.getWidth();
        int widthSpec = View.MeasureSpec.makeMeasureSpec(clipWidth, View.MeasureSpec.EXACTLY);
        int heightSpec = View.MeasureSpec.makeMeasureSpec(0, View.MeasureSpec.UNSPECIFIED);
        view.measure(widthSpec, heightSpec);
        final int fullHeight = Math.max(1, view.getMeasuredHeight());

        float startProgress = view.getVisibility() == View.VISIBLE
                ? Math.min(1f, Math.max(0f, (float) currentHeight / fullHeight))
                : 0f;
        float endProgress = expanding ? 1f : 0f;

        // rows keep full size, the card shrinks through the margin
        lp.bottomMargin = currentHeight - fullHeight;
        view.setLayoutParams(lp);
        if (expanding) {
            view.setAlpha(1f);
            view.setTranslationY(0f);
            view.setVisibility(View.VISIBLE);
        }

        if (view instanceof ViewGroup) {
            ((ViewGroup) view).setClipChildren(true);
            ((ViewGroup) view).setClipToPadding(true);
        }

        updateHeader(state.header, state.isFirst, state.isLast, expanding);

        final ViewGroup outer = getSectionOuterContainer(card);
        final ViewGroup.MarginLayoutParams outerMlp = (ViewGroup.MarginLayoutParams) outer.getLayoutParams();
        final int collapsedMargin = dp(4);
        final int expandedMargin = state.isLast ? dp(4) : dp(10);

        final MaterialShapeDrawable cardBg = (card.getBackground() instanceof MaterialShapeDrawable)
                ? (MaterialShapeDrawable) card.getBackground()
                : null;
        final int fromSurface = MaterialColors.getColor(card, com.google.android.material.R.attr.colorSurfaceContainer);
        final int toSurface = MaterialColors.getColor(card, com.google.android.material.R.attr.colorSurfaceContainerHigh);
        final ArgbEvaluator argb = new ArgbEvaluator();
        final int rCollapsed = dp(6);
        final int rExpanded = dp(24);
        final int stackOffset = dp(24);

        long dur = Math.max(80L, Math.round(Config.SECTION_TOGGLE_MS * Math.abs(endProgress - startProgress)));
        ValueAnimator progressAnim = ValueAnimator.ofFloat(startProgress, endProgress);
        progressAnim.setDuration(dur);
        progressAnim.setInterpolator(EMPHASIZED_DECEL);
        // Clip strictly below paddingTop so rows/pills never bleed into the header while closing
        final int clipTop = view.getPaddingTop();
        final Rect clipRect = new Rect(0, clipTop, clipWidth, Math.max(clipTop, currentHeight));
        view.setClipBounds(clipRect);

        progressAnim.addUpdateListener(anim -> {
            float p = (float) anim.getAnimatedValue();
            int h = Math.round(fullHeight * p);

            lp.bottomMargin = h - fullHeight;
            outerMlp.topMargin = 0;
            outerMlp.bottomMargin = Math.round(collapsedMargin + (expandedMargin - collapsedMargin) * p);
            view.requestLayout();

            int w = view.getWidth() > 0 ? view.getWidth() : clipWidth;
            clipRect.set(0, clipTop, w, Math.max(clipTop, h));
            view.setClipBounds(clipRect);

            if (cardBg != null) {
                cardBg.setFillColor(ColorStateList.valueOf((int) argb.evaluate(p, fromSurface, toSurface)));
                float innerR = rCollapsed + (rExpanded - rCollapsed) * p;
                float top = state.isFirst ? rExpanded : innerR;
                float bot = state.isLast ? rExpanded : innerR;
                cardBg.setShapeAppearanceModel(cardBg.getShapeAppearanceModel().toBuilder()
                        .setTopLeftCornerSize(top).setTopRightCornerSize(top)
                        .setBottomLeftCornerSize(bot).setBottomRightCornerSize(bot)
                        .build());
            }

            if (view instanceof ViewGroup) {
                float remain = 1f - p;
                ViewGroup vg = (ViewGroup) view;
                int visibleIdx = 0;
                for (int i = 0; i < vg.getChildCount(); i++) {
                    View child = vg.getChildAt(i);
                    if (child.getVisibility() == View.VISIBLE) {
                        // Keep first visible row anchored (visibleIdx == 0) while lower rows tuck behind it
                        child.setTranslationY(-stackOffset * visibleIdx * remain);
                        visibleIdx++;
                    }
                }
            }
        });
        progressAnim.addListener(new android.animation.AnimatorListenerAdapter() {
            private boolean cancelled = false;

            @Override
            public void onAnimationCancel(android.animation.Animator animation) {
                cancelled = true;
            }

            @Override
            public void onAnimationEnd(android.animation.Animator animation) {
                if (cancelled) return;
                view.setClipBounds(null);
                lp.height = ViewGroup.LayoutParams.WRAP_CONTENT;
                lp.bottomMargin = 0;
                view.setLayoutParams(lp);
                if (view instanceof ViewGroup) {
                    ViewGroup vg = (ViewGroup) view;
                    for (int i = 0; i < vg.getChildCount(); i++) {
                        vg.getChildAt(i).setTranslationY(0f);
                    }
                }
                if (!expanding) {
                    view.setVisibility(View.GONE);
                }
                state.anim = null;
            }
        });
        state.anim = progressAnim;
        progressAnim.start();
    }

    private ViewGroup getSectionOuterContainer(ViewGroup card) {
        if (card.getParent() instanceof ViewGroup && ((ViewGroup) card.getParent()).getId() != R.id.form_content) {
            return (ViewGroup) card.getParent();
        }
        return card;
    }
    private void initSection(View header, View details, boolean isFirst, boolean isLast) {
        ViewGroup card = (ViewGroup) details.getParent();
        card.setClipChildren(true);
        card.setClipToPadding(true);
        card.setClipToOutline(true);

        int surface = MaterialColors.getColor(card, com.google.android.material.R.attr.colorSurfaceContainer);
        MaterialShapeDrawable cardBg = new MaterialShapeDrawable(buildSegmentedShape(isFirst, isLast, false));
        cardBg.setFillColor(ColorStateList.valueOf(surface));
        card.setBackground(cardBg);

        setCardExpandedMargins(card, isLast, false);

        int rippleColor = MaterialColors.getColor(header, com.google.android.material.R.attr.colorOnSurface);
        MaterialShapeDrawable rippleMask = new MaterialShapeDrawable(buildSegmentedShape(isFirst, isLast, false));
        rippleMask.setFillColor(ColorStateList.valueOf(Color.WHITE));
        header.setBackground(new RippleDrawable(
                ColorStateList.valueOf(Color.argb(32, Color.red(rippleColor), Color.green(rippleColor), Color.blue(rippleColor))),
                null,
                rippleMask
        ));

        if (header instanceof ViewGroup && ((ViewGroup) header).getChildCount() > 0) {
            View firstChild = ((ViewGroup) header).getChildAt(0);
            if (firstChild instanceof ImageView) {
                ImageView icon = (ImageView) firstChild;
                MaterialShapeDrawable iconBg = new MaterialShapeDrawable(
                        ShapeAppearanceModel.builder().setAllCornerSizes(dp(12)).build());
                iconBg.setFillColor(ColorStateList.valueOf(
                        MaterialColors.getColor(icon, com.google.android.material.R.attr.colorSecondaryContainer)));
                icon.setBackground(iconBg);
                icon.setImageTintList(ColorStateList.valueOf(
                        MaterialColors.getColor(icon, com.google.android.material.R.attr.colorOnSecondaryContainer)));
            }

            View chevron = header.findViewWithTag("m3_chevron");
            if (chevron instanceof ImageView) {
                ImageView chevImg = (ImageView) chevron;
                chevImg.setRotation(0f);
                chevImg.setImageTintList(ColorStateList.valueOf(
                        MaterialColors.getColor(chevImg, com.google.android.material.R.attr.colorOnSurfaceVariant)));
                MaterialShapeDrawable chevBg = new MaterialShapeDrawable(
                        ShapeAppearanceModel.builder().setAllCornerSizes(dp(16)).build());
                chevBg.setFillColor(ColorStateList.valueOf(Color.TRANSPARENT));
                chevImg.setBackground(chevBg);
            }
        }

        details.setTag(new SectionState(header, isFirst, isLast));
    }
    private void updateHeader(View header, boolean isFirst, boolean isLast, boolean expanding) {
        if (header instanceof ViewGroup) {
            if (header.getBackground() instanceof RippleDrawable) {
                RippleDrawable rd = (RippleDrawable) header.getBackground();
                android.graphics.drawable.Drawable mask = rd.findDrawableByLayerId(android.R.id.mask);
                if (mask instanceof MaterialShapeDrawable) {
                    float rTop = (expanding || isFirst) ? dp(24) : dp(6);
                    float rBot = expanding ? 0f : (isLast ? dp(24) : dp(6));
                    ((MaterialShapeDrawable) mask).setShapeAppearanceModel(
                            ShapeAppearanceModel.builder()
                                    .setTopLeftCornerSize(rTop).setTopRightCornerSize(rTop)
                                    .setBottomLeftCornerSize(rBot).setBottomRightCornerSize(rBot)
                                    .build());
                }
            }

            View chevron = header.findViewWithTag("m3_chevron");
            if (chevron instanceof ImageView) {
                ImageView chevImg = (ImageView) chevron;
                chevImg.animate().cancel();
                chevImg.animate().rotation(expanding ? 180f : 0f)
                        .setDuration(Config.SECTION_TOGGLE_MS).setInterpolator(new OvershootInterpolator(1.2f)).start();
                if (chevImg.getBackground() instanceof MaterialShapeDrawable) {
                    MaterialShapeDrawable chevBg = (MaterialShapeDrawable) chevImg.getBackground();
                    int priColor = MaterialColors.getColor(chevImg, androidx.appcompat.R.attr.colorPrimary);
                    int onSurfaceVar = MaterialColors.getColor(chevImg, com.google.android.material.R.attr.colorOnSurfaceVariant);
                    int pillActive = Color.argb(34, Color.red(priColor), Color.green(priColor), Color.blue(priColor));
                    chevBg.setFillColor(ColorStateList.valueOf(expanding ? pillActive : Color.TRANSPARENT));
                    chevImg.setImageTintList(ColorStateList.valueOf(expanding ? priColor : onSurfaceVar));
                }
            }
        }
    }
    private void initMachinePill() {
        mMachinePill = findViewById(R.id.m3_machine_pill);
        mMachinePillName = findViewById(R.id.m3_machine_name);
        mMachinePillChevron = findViewById(R.id.m3_machine_chevron);
        if (mMachinePill == null) return;

        int pillBgColor = MaterialColors.getColor(mMachinePill, com.google.android.material.R.attr.colorSurfaceContainerHigh);
        int rippleColor = MaterialColors.getColor(mMachinePill, com.google.android.material.R.attr.colorOnSurface);
        MaterialShapeDrawable pillBg = new MaterialShapeDrawable(
                ShapeAppearanceModel.builder().setAllCornerSizes(dp(999)).build());
        pillBg.setFillColor(ColorStateList.valueOf(pillBgColor));
        mMachinePill.setBackground(new RippleDrawable(
                ColorStateList.valueOf(Color.argb(32, Color.red(rippleColor), Color.green(rippleColor), Color.blue(rippleColor))),
                pillBg,
                null
        ));

        if (mMachinePillChevron != null) {
            mMachinePillChevron.setImageTintList(ColorStateList.valueOf(
                    MaterialColors.getColor(mMachinePillChevron, com.google.android.material.R.attr.colorOnSurfaceVariant)));
            MaterialShapeDrawable chevBg = new MaterialShapeDrawable(
                    ShapeAppearanceModel.builder().setAllCornerSizes(dp(14)).build());
            chevBg.setFillColor(ColorStateList.valueOf(Color.TRANSPARENT));
            mMachinePillChevron.setBackground(chevBg);
        }

        mMachinePill.setOnClickListener(v -> {
            if (mMachine == null || !mMachine.isEnabled()) return;
            mMachine.performClick();
        });
        updateMachinePill();
    }

    private void updateMachinePill() {
        if (mMachinePill == null || mMachine == null) return;
        // Fade the spinner, the pill is dimmed while the machine loads from the database
        fadeViewEnabledState(mMachinePill, mMachine.isEnabled(), true, false, Config.FADE_IN_MS, Config.FADE_OUT_MS);
        Object item = mMachine.getSelectedItem();
        if (mMachinePillName != null) {
            mMachinePillName.setText(item != null ? item.toString() : "");
        }
    }

    private void updateStatusLayout(boolean running) {
        if (mStatusChip == null) return;
        MaterialShapeDrawable chipBg = new MaterialShapeDrawable(
                ShapeAppearanceModel.builder().setAllCornerSizes(dp(999)).build());
        int fgColor;
        if (running) {
            chipBg.setFillColor(ColorStateList.valueOf(
                    MaterialColors.getColor(mStatusChip, com.google.android.material.R.attr.colorPrimaryContainer)));
            chipBg.setStrokeWidth(0f);
            fgColor = MaterialColors.getColor(mStatusChip, com.google.android.material.R.attr.colorOnPrimaryContainer);
        } else {
            chipBg.setFillColor(ColorStateList.valueOf(Color.TRANSPARENT));
            chipBg.setStroke(dp(1), MaterialColors.getColor(mStatusChip, com.google.android.material.R.attr.colorOutlineVariant));
            fgColor = MaterialColors.getColor(mStatusChip, com.google.android.material.R.attr.colorOnSurfaceVariant);
        }
        mStatusChip.setBackground(chipBg);
        if (mStatus != null) {
            mStatus.setImageTintList(ColorStateList.valueOf(fgColor));
        }
        if (mStatusText != null) {
            mStatusText.setTextColor(fgColor);
        }
    }

    private void setCardExpandedMargins(ViewGroup card, boolean isLast, boolean expanded) {
        ViewGroup target = getSectionOuterContainer(card);
        if (target != card) {
            ViewGroup.MarginLayoutParams innerLp = (ViewGroup.MarginLayoutParams) card.getLayoutParams();
            if (innerLp.topMargin != 0 || innerLp.bottomMargin != 0) {
                innerLp.topMargin = 0;
                innerLp.bottomMargin = 0;
                card.setLayoutParams(innerLp);
            }
        }
        ViewGroup.MarginLayoutParams lp = (ViewGroup.MarginLayoutParams) target.getLayoutParams();
        lp.topMargin = 0;
        lp.bottomMargin = expanded && !isLast ? dp(10) : dp(4);
        target.setLayoutParams(lp);
    }

    private ShapeAppearanceModel buildSegmentedShape(boolean isFirst, boolean isLast, boolean expanded) {
        float top = (expanded || isFirst) ? dp(24) : dp(6);
        float bot = (expanded || isLast) ? dp(24) : dp(6);
        return ShapeAppearanceModel.builder()
                .setTopLeftCornerSize(top).setTopRightCornerSize(top)
                .setBottomLeftCornerSize(bot).setBottomRightCornerSize(bot)
                .build();
    }

    private int dp(int value) {
        return Math.round(value * getResources().getDisplayMetrics().density);
    }
    public void setupWidgets() {
        setupSections();
        mScrollView = findViewById(R.id.scroll_view);
        mFormContent = findViewById(R.id.form_content);
        mStatus = findViewById(R.id.statusVal);
        mStatus.setImageResource(R.drawable.power_settings_new_24px);
        mStatusText = findViewById(R.id.statusStr);
        mStatusChip = findViewById(R.id.m3_status_chip);
        updateStatusLayout(MachineController.getInstance().isRunning());

        mStart = findViewById(R.id.startvm);
        mStop = findViewById(R.id.stopvm);
        mRestart = findViewById(R.id.restartvm);

        //Machine
        mMachine = findViewById(R.id.machineval);
        if (MachineController.getInstance().isRunning())
            mMachine.setEnabled(false);
        initMachinePill();

        //UI
        mMouse = findViewById(R.id.mouseval);

        //cpu/board
        mCPU = findViewById(R.id.cpuval);
        mArchitecture = findViewById(R.id.architectureval);
        mMachineType = findViewById(R.id.machinetypeval);
        mCPUNum = findViewById(R.id.cpunumval);
        mCPUNumDisplay = findViewById(R.id.cpunumValueDisplay);
        mRamSize = findViewById(R.id.rammemval);
        mRamSizeDisplay = findViewById(R.id.rammemValueDisplay);

        //bios
        mBiosCode = findViewById(R.id.bioscodeval);
        mBiosVars = findViewById(R.id.biosvarsval);
        //boot
        //display
        mVGAConfig = findViewById(R.id.vgacfgval);
        mVGAConfigInfo = findViewById(R.id.vgacfgInfo);
        mBtnChangeScreenResolution = findViewById(R.id.btnChangeScreenResolution);
        if (mBtnChangeScreenResolution != null) {
            mBtnChangeScreenResolution.setOnClickListener(new OnClickListener() {
                @Override
                public void onClick(View v) {
                    new ScreenResolutionDialog(QubeActivity.this).show();
                }
            });
        }
        if (BuildConfig.USE_VENUS) {
        }

        //share server



        //sound
        mSoundCard = findViewById(R.id.soundcfgval);

        //network
        mNetConfig = findViewById(R.id.netcfgval);
        mNetworkCard = findViewById(R.id.netDevicesVal);
        mDNS = findViewById(R.id.dnsval);
        mHOSTFWD = findViewById(R.id.hostfwdval);

        // advanced
        mHighPrio = findViewById(R.id.highprioval);

        enableNonRemovableDeviceOptions(false);
    }

    private void setRowVisibility(int viewId, int visibility) {
        View view = findViewById(viewId);
        if (view != null) {
            view.setVisibility(visibility);
        }
    }

    private void setupSections() {

        if (Config.collapseSections) {
            mCPUSectionDetails = findViewById(R.id.cpusectionDetails);
            mCPUSectionDetails.setVisibility(View.GONE);
            mCPUSectionSummary = findViewById(R.id.cpusectionsummaryStr);
            LinearLayout mCPUSectionHeader = findViewById(R.id.cpusectionheaderl);
            initSection(mCPUSectionHeader, mCPUSectionDetails, false, false);
            mCPUSectionHeader.setOnClickListener(new OnClickListener() {
                public void onClick(View view) {
                    disableListeners();
                            toggleSectionVisibility(mCPUSectionDetails);
                    enableListenersDelayed();
                }
            });

            mStorageSectionDetails = findViewById(R.id.storagesectionDetails);
            mStorageSectionDetails.setVisibility(View.GONE);
            mStorageSectionSummary = findViewById(R.id.storagesectionsummaryStr);
            LinearLayout mStorageSectionHeader = findViewById(R.id.storageheaderl);
            mStorageDevicesList = findViewById(R.id.storageDevicesList);
            mStorageDevicesEmptyStr = findViewById(R.id.storageDevicesEmptyStr);
            mBtnAddStorageDevice = findViewById(R.id.btnAddStorageDevice);
            if (mBtnAddStorageDevice != null) {
                mBtnAddStorageDevice.setOnClickListener(new OnClickListener() {
                    @Override
                    public void onClick(View v) {
                        promptStorageDeviceDialog(null);
                    }
                });
            }
            initSection(mStorageSectionHeader, mStorageSectionDetails, false, false);
            mStorageSectionHeader.setOnClickListener(new OnClickListener() {
                public void onClick(View view) {
                    disableListeners();
                            toggleSectionVisibility(mStorageSectionDetails);
                    enableListenersDelayed();
                }
            });

            mUserInterfaceSectionDetails = findViewById(R.id.userInterfaceDetails);
            mUserInterfaceSectionDetails.setVisibility(View.GONE);
            mUISectionSummary = findViewById(R.id.uisectionsummaryStr);
            LinearLayout mUserInterfaceSectionHeader = findViewById(R.id.userinterfaceheaderl);
            initSection(mUserInterfaceSectionHeader, mUserInterfaceSectionDetails, true, false);
            mUserInterfaceSectionHeader.setOnClickListener(new OnClickListener() {
                public void onClick(View view) {
                    disableListeners();
                            toggleSectionVisibility(mUserInterfaceSectionDetails);
                    enableListenersDelayed();
                }
            });


            mBiosSectionDetails = findViewById(R.id.biossectionDetails);
            mBiosSectionDetails.setVisibility(View.GONE);
            mBiosSectionSummary = findViewById(R.id.biossectionsummaryStr);
            View mBiosSectionHeader = findViewById(R.id.biosheaderl);
            initSection(mBiosSectionHeader, mBiosSectionDetails, false, false);
            mBiosSectionHeader.setOnClickListener(new OnClickListener() {
                public void onClick(View view) {
                    disableListeners();
                            toggleSectionVisibility(mBiosSectionDetails);
                    enableListenersDelayed();
                }
            });

            mGraphicsSectionDetails = findViewById(R.id.graphicssectionDetails);
            mGraphicsSectionDetails.setVisibility(View.GONE);
            mGraphicsSectionSummary = findViewById(R.id.graphicssectionsummaryStr);
            LinearLayout mGraphicsSectionHeader = findViewById(R.id.graphicsheaderl);
            initSection(mGraphicsSectionHeader, mGraphicsSectionDetails, false, false);
            mGraphicsSectionHeader.setOnClickListener(new OnClickListener() {
                public void onClick(View view) {
                    disableListeners();
                            toggleSectionVisibility(mGraphicsSectionDetails);
                    enableListenersDelayed();
                }
            });
            mAudioSectionDetails = findViewById(R.id.audiosectionDetails);
            mAudioSectionDetails.setVisibility(View.GONE);
            mAudioSectionSummary = findViewById(R.id.audiosectionsummaryStr);
            LinearLayout mAudioSectionHeader = findViewById(R.id.audioheaderl);
            initSection(mAudioSectionHeader, mAudioSectionDetails, false, false);
            mAudioSectionHeader.setOnClickListener(new OnClickListener() {
                public void onClick(View view) {
                    disableListeners();
                            toggleSectionVisibility(mAudioSectionDetails);
                    enableListenersDelayed();
                }
            });

            mNetworkSectionDetails = findViewById(R.id.networksectionDetails);
            mNetworkSectionDetails.setVisibility(View.GONE);
            mNetworkSectionSummary = findViewById(R.id.networksectionsummaryStr);
            View mNetworkSectionHeader = findViewById(R.id.networkheaderl);
            initSection(mNetworkSectionHeader, mNetworkSectionDetails, false, false);
            mNetworkSectionHeader.setOnClickListener(new OnClickListener() {
                public void onClick(View view) {
                    disableListeners();
                            toggleSectionVisibility(mNetworkSectionDetails);
                    enableListenersDelayed();
                }
            });


            mAdvancedSectionDetails = findViewById(R.id.advancedSectionDetails);
            mAdvancedSectionDetails.setVisibility(View.GONE);
            mAdvancedSectionSummary = findViewById(R.id.advancedsectionsummaryStr);
            LinearLayout mAdvancedSectionHeader = findViewById(R.id.advancedheaderl);
            initSection(mAdvancedSectionHeader, mAdvancedSectionDetails, false, true);
            mAdvancedSectionHeader.setOnClickListener(new OnClickListener() {
                public void onClick(View view) {
                    disableListeners();
                            toggleSectionVisibility(mAdvancedSectionDetails);
                    enableListenersDelayed();
                }
            });
        }
    }

    private void enableListenersDelayed() {
        new Handler(Looper.getMainLooper()).postDelayed(new Runnable() {
            @Override
            public void run() {
                setupMiscOptions();
                    }
        }, Config.SECTION_TOGGLE_MS + 60);
    }

    public void updateUISummary(boolean clear) {
        updateMachinePill();
        if (clear || getMachine() == null || mMachine.getSelectedItemPosition() < 2)
            mUISectionSummary.setText("");
        else {
            boolean headless = isNoGraphic();
            String text = getString(R.string.display) + ": "
                    + (headless ? "nographic" : "QGE");
            if (getMachine().getMouse() != null) {
                text += ", " + getString(R.string.mouse) + ": " + getMachine().getMouse();
            }
            mUISectionSummary.setText(text);
        }
    }

    private Machine getMachine() {
        return MachineController.getInstance().getMachine();
    }

    public void updateCPUSummary(boolean clear) {
        if (clear || getMachine() == null || mMachine.getSelectedItemPosition() < 2)
            mCPUSectionSummary.setText("");
        else {
            String text = getString(R.string.summary_machine_type) + ": " + SpinnerAdapter.getDisplayValue(mMachineType, getMachine().getMachineType())
                    + ", " + getString(R.string.summary_cpu) + ": " + SpinnerAdapter.getDisplayValue(mCPU, getMachine().getCpu())
                    + ", " + getMachine().getCpuNum() + " " + (getMachine().getCpuNum() > 1 ? getString(R.string.summary_cpu_plural) : getString(R.string.summary_cpu))
                    + ", " + getMachine().getMemory() + " " + getString(R.string.summary_mb);
            mCPUSectionSummary.setText(text);
        }
    }

    private String getDeviceTypeLabel(String deviceType) {
        if (StorageDeviceConfig.TYPE_CDROM.equals(deviceType)) {
            return getString(R.string.cdrom_label);
        } else if (StorageDeviceConfig.TYPE_USB.equals(deviceType)) {
            return getString(R.string.usb_label);
        } else if (StorageDeviceConfig.TYPE_FLOPPY.equals(deviceType)) {
            return getString(R.string.floppy_label);
        } else if (StorageDeviceConfig.TYPE_SHARED.equals(deviceType)) {
            return getString(R.string.SharedFolder);
        }
        return getString(R.string.hard_disk_label);
    }

    public void updateStorageSummary(boolean clear) {
        if (clear || getMachine() == null || mMachine.getSelectedItemPosition() < 2)
            mStorageSectionSummary.setText("");
        else {
            StringBuilder sb = new StringBuilder();
            ArrayList<StorageDeviceConfig> devs = getMachine().getStorageDevices();
            for (StorageDeviceConfig dev : devs) {
                String path = dev.getPath();
                String name = (path != null && !path.trim().isEmpty())
                        ? FileUtils.getFullPathFromDocumentFilePath(path)
                        : getString(R.string.none);
                if (name.contains("/")) {
                    name = name.substring(name.lastIndexOf('/') + 1);
                }
                if (sb.length() > 0) sb.append("\n");
                sb.append(getDeviceTypeLabel(dev.getDeviceType()));
                if (StorageDeviceConfig.hasInterface(dev.getDeviceType())) {
                    sb.append(" (").append(dev.getInterfaceType()).append(")");
                }
                sb.append(": ").append(name);
            }
            mStorageSectionSummary.setText(sb.length() > 0 ? sb.toString() : getString(R.string.none));
        }
    }


    private void refreshStorageDevicesUI() {
        if (mStorageDevicesList == null)
            return;
        mStorageDevicesList.removeAllViews();
        if (getMachine() == null) {
            if (mStorageDevicesEmptyStr != null)
                mStorageDevicesEmptyStr.setVisibility(View.VISIBLE);
            return;
        }
        final ArrayList<StorageDeviceConfig> devices = getMachine().getStorageDevices();
        if (mStorageDevicesEmptyStr != null) {
            mStorageDevicesEmptyStr.setVisibility(devices.isEmpty() ? View.VISIBLE : View.GONE);
        }
        final boolean rowEnabled = fieldsEnabled && !MachineController.getInstance().isRunning();
        for (int i = 0; i < devices.size(); i++) {
            final int index = i;
            final StorageDeviceConfig dev = devices.get(i);
            View row = getLayoutInflater().inflate(R.layout.item_storage_device, mStorageDevicesList, false);
            ImageView icon = row.findViewById(R.id.storageItemIcon);
            TextView title = row.findViewById(R.id.storageItemTitle);
            TextView subtitle = row.findViewById(R.id.storageItemSubtitle);
            Button ifaceBtn = row.findViewById(R.id.storageItemInterfaceBtn);
            ImageButton editBtn = row.findViewById(R.id.storageItemEditBtn);
            ImageButton delBtn = row.findViewById(R.id.storageItemDeleteBtn);

            if (StorageDeviceConfig.TYPE_CDROM.equals(dev.getDeviceType())) {
                icon.setImageResource(R.drawable.album_24px);
            } else if (StorageDeviceConfig.TYPE_USB.equals(dev.getDeviceType())) {
                icon.setImageResource(R.drawable.usb_24px);
            } else if (StorageDeviceConfig.TYPE_FLOPPY.equals(dev.getDeviceType())) {
                icon.setImageResource(R.drawable.save_24px);
            } else if (StorageDeviceConfig.TYPE_SHARED.equals(dev.getDeviceType())) {
                icon.setImageResource(R.drawable.folder_24px);
            } else {
                icon.setImageResource(R.drawable.hard_drive_24px);
            }

            String displayPath = dev.getPath();
            if (displayPath == null || displayPath.trim().isEmpty()) {
                displayPath = getString(R.string.none);
            } else {
                displayPath = FileUtils.getFullPathFromDocumentFilePath(displayPath);
                if (displayPath.contains("/")) {
                    displayPath = displayPath.substring(displayPath.lastIndexOf('/') + 1);
                }
            }
            title.setText(displayPath);
            // Keep interface only on the button alongside Edit to avoid repeating it
            subtitle.setText(getDeviceTypeLabel(dev.getDeviceType()) + (dev.isReadOnly() ? " (RO)" : ""));

            ifaceBtn.setText(dev.getInterfaceType());
            // Some drives has no interface so there is nothing to pick, hide it
            if (!StorageDeviceConfig.hasInterface(dev.getDeviceType())) {
                ifaceBtn.setVisibility(View.GONE);
            }
            ifaceBtn.setEnabled(rowEnabled);
            delBtn.setEnabled(rowEnabled);
            delBtn.setAlpha(rowEnabled ? 1.0f : 0.4f);
            // keep edit enabled for removable drives so media can be swapped while running
            if (rowEnabled) {
                editBtn.setEnabled(true);
                editBtn.setAlpha(1.0f);
            } else if (MachineController.getInstance().isRunning() && dev.isRemovable()) {
                editBtn.setEnabled(true);
                editBtn.setAlpha(1.0f);
            } else {
                editBtn.setEnabled(false);
                editBtn.setAlpha(0.4f);
            }

            ifaceBtn.setOnClickListener(new OnClickListener() {
                @Override
                public void onClick(View v) {
                    promptStorageDeviceInterface(index);
                }
            });
            editBtn.setOnClickListener(new OnClickListener() {
                @Override
                public void onClick(View v) {
                    promptStorageDeviceDialog(index);
                }
            });
            delBtn.setOnClickListener(new OnClickListener() {
                @Override
                public void onClick(View v) {
                    new MaterialAlertDialogBuilder(QubeActivity.this)
                            .setTitle(R.string.section_disks)
                            .setMessage(R.string.confirm_delete_device)
                            .setIcon(R.drawable.delete_24px)
                            .setCancelable(false)
                            .setPositiveButton(android.R.string.yes, new DialogInterface.OnClickListener() {
                                @Override
                                public void onClick(DialogInterface d, int w) {
                                    ArrayList<StorageDeviceConfig> updated = getMachine().getStorageDevices();
                                    if (index >= 0 && index < updated.size()) {
                                        updated.remove(index);
                                        getMachine().setStorageDevices(updated);
                                        refreshStorageDevicesUI();
                                        updateStorageSummary(false);
                                    }
                                }
                            })
                            .setNegativeButton(android.R.string.no, null)
                            .show();
                }
            });
            mStorageDevicesList.addView(row);
        }
    }

    private void promptStorageDeviceInterface(final int index) {
        if (getMachine() == null)
            return;
        final ArrayList<StorageDeviceConfig> devices = getMachine().getStorageDevices();
        if (index < 0 || index >= devices.size())
            return;
        final StorageDeviceConfig dev = devices.get(index);
        final String[] ifaces = StorageDeviceConfig.getAvailableInterfaces(QubeApplication.arch, dev.getDeviceType());
        int current = 0;
        for (int i = 0; i < ifaces.length; i++) {
            if (ifaces[i].equals(dev.getInterfaceType())) {
                current = i;
            }
        }
        new MaterialAlertDialogBuilder(this)
                .setTitle(R.string.storage_interface)
                .setIcon(R.drawable.hard_drive_24px)
                .setCancelable(false)
                .setSingleChoiceItems(ifaces, current, new DialogInterface.OnClickListener() {
                    @Override
                    public void onClick(DialogInterface dialog, int which) {
                        dev.setInterfaceType(ifaces[which]);
                        getMachine().setStorageDevices(devices);
                        refreshStorageDevicesUI();
                        updateStorageSummary(false);
                        dialog.dismiss();
                    }
                })
                .setNegativeButton(android.R.string.cancel, null)
                .show();
    }

    private void populateStorageInterfaces(String selType, String selectedIface,
            ArrayList<String> currentIfaceCodes, Spinner ifaceSpinner) {
        String[] avail = StorageDeviceConfig.getAvailableInterfaces(QubeApplication.arch, selType);
        currentIfaceCodes.clear();
        int selIdx = 0;
        for (int i = 0; i < avail.length; i++) {
            currentIfaceCodes.add(avail[i]);
            if (avail[i].equals(selectedIface)) {
                selIdx = i;
            }
        }
        ArrayAdapter<String> ifaceAdapter = new ArrayAdapter<>(this, R.layout.custom_spinner_item, currentIfaceCodes);
        ifaceAdapter.setDropDownViewResource(R.layout.custom_spinner_dropdown_item);
        ifaceSpinner.setAdapter(ifaceAdapter);
        ifaceSpinner.setSelection(selIdx);
    }

    private void updateStorageDialogVisibility(String selType, MaterialButton createBtn,
            MaterialButton ejectBtn, TextView cacheLbl, Spinner cacheSpinner, TextView ifaceLbl,
            Spinner ifaceSpinner, MaterialSwitch roSwitch) {
        if (StorageDeviceConfig.TYPE_DISK.equals(selType)) {
            createBtn.setVisibility(View.VISIBLE);
            cacheLbl.setVisibility(View.VISIBLE);
            cacheSpinner.setVisibility(View.VISIBLE);
        } else {
            createBtn.setVisibility(View.GONE);
            cacheLbl.setVisibility(View.GONE);
            cacheSpinner.setVisibility(View.GONE);
        }
        if (StorageDeviceConfig.hasInterface(selType)) {
            ifaceLbl.setVisibility(View.VISIBLE);
            ifaceSpinner.setVisibility(View.VISIBLE);
        } else {
            ifaceLbl.setVisibility(View.GONE);
            ifaceSpinner.setVisibility(View.GONE);
        }
        if (StorageDeviceConfig.TYPE_SHARED.equals(selType)) {
            roSwitch.setVisibility(View.GONE);
        } else {
            roSwitch.setVisibility(View.VISIBLE);
        }
        boolean isRemovable = StorageDeviceConfig.TYPE_CDROM.equals(selType)
                || StorageDeviceConfig.TYPE_FLOPPY.equals(selType);
        ejectBtn.setVisibility(isRemovable ? View.VISIBLE : View.GONE);
    }

    // Add or edit a storage device, hide cache option for non-disk types
    private void promptStorageDeviceDialog(final Integer editIndex) {
        if (getMachine() == null)
            return;
        final ArrayList<StorageDeviceConfig> devices = getMachine().getStorageDevices();
        final boolean isEdit = editIndex != null && editIndex >= 0 && editIndex < devices.size();
        final StorageDeviceConfig dev;
        if (isEdit) {
            dev = devices.get(editIndex);
        } else {
            // New hard disks start with the machine default interface from board settings
            dev = new StorageDeviceConfig(StorageDeviceConfig.nextDriveId(devices),
                    StorageDeviceConfig.TYPE_DISK,
                    getMachine().getDefaultInterfaceType(),
                    "", getMachine().getDefaultDiskCache(), false, -1);
        }

        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setPadding(48, 24, 48, 12);

        TextView typeLbl = new TextView(this);
        typeLbl.setText(R.string.device_type);
        root.addView(typeLbl);

        final String[] typeCodes;
        final String[] typeLabels;
        // floppy isn't available for some architectures
        if (Config.enableEmulatedFloppy) {
            typeCodes = new String[] {
                    StorageDeviceConfig.TYPE_DISK,
                    StorageDeviceConfig.TYPE_CDROM,
                    StorageDeviceConfig.TYPE_USB,
                    StorageDeviceConfig.TYPE_FLOPPY,
                    StorageDeviceConfig.TYPE_SHARED
            };
            typeLabels = new String[] {
                    getDeviceTypeLabel(StorageDeviceConfig.TYPE_DISK),
                    getDeviceTypeLabel(StorageDeviceConfig.TYPE_CDROM),
                    getDeviceTypeLabel(StorageDeviceConfig.TYPE_USB),
                    getDeviceTypeLabel(StorageDeviceConfig.TYPE_FLOPPY),
                    getDeviceTypeLabel(StorageDeviceConfig.TYPE_SHARED)
            };
        } else {
            typeCodes = new String[] {
                    StorageDeviceConfig.TYPE_DISK,
                    StorageDeviceConfig.TYPE_CDROM,
                    StorageDeviceConfig.TYPE_USB,
                    StorageDeviceConfig.TYPE_SHARED
            };
            typeLabels = new String[] {
                    getDeviceTypeLabel(StorageDeviceConfig.TYPE_DISK),
                    getDeviceTypeLabel(StorageDeviceConfig.TYPE_CDROM),
                    getDeviceTypeLabel(StorageDeviceConfig.TYPE_USB),
                    getDeviceTypeLabel(StorageDeviceConfig.TYPE_SHARED)
            };
        }
        final Spinner typeSpinner = new Spinner(this);
        ArrayAdapter<String> typeAdapter = new ArrayAdapter<>(this, R.layout.custom_spinner_item, typeLabels);
        typeAdapter.setDropDownViewResource(R.layout.custom_spinner_dropdown_item);
        typeSpinner.setAdapter(typeAdapter);
        for (int i = 0; i < typeCodes.length; i++) {
            if (typeCodes[i].equals(dev.getDeviceType())) {
                typeSpinner.setSelection(i);
                break;
            }
        }
        root.addView(typeSpinner);

        final TextView ifaceLbl = new TextView(this);
        ifaceLbl.setText(R.string.storage_interface);
        ifaceLbl.setPadding(0, 16, 0, 0);
        root.addView(ifaceLbl);

        final Spinner ifaceSpinner = new Spinner(this);
        root.addView(ifaceSpinner);
        final ArrayList<String> currentIfaceCodes = new ArrayList<>();

        populateStorageInterfaces(typeCodes[typeSpinner.getSelectedItemPosition()], dev.getInterfaceType(), currentIfaceCodes, ifaceSpinner);

        // Disk cache selector (only visible for Hard Disk)
        final TextView cacheLbl = new TextView(this);
        cacheLbl.setText(R.string.diskCache);
        cacheLbl.setPadding(0, 16, 0, 0);
        root.addView(cacheLbl);

        final String[] cacheLabels = getResources().getStringArray(R.array.diskCacheLabels);
        final String[] cacheValues = getResources().getStringArray(R.array.diskCacheValues);
        final Spinner cacheSpinner = new Spinner(this);
        ArrayAdapter<String> cacheAdapter = new ArrayAdapter<>(this, R.layout.custom_spinner_item, cacheLabels);
        cacheAdapter.setDropDownViewResource(R.layout.custom_spinner_dropdown_item);
        cacheSpinner.setAdapter(cacheAdapter);
        String curCache = dev.getCache();
        for (int i = 0; i < cacheValues.length; i++) {
            if (cacheValues[i].equals(curCache)) {
                cacheSpinner.setSelection(i);
                break;
            }
        }
        root.addView(cacheSpinner);

        final TextView pathView = new TextView(this);
        pathView.setPadding(0, 16, 0, 8);
        pathView.setText(dev.getPath() != null && !dev.getPath().isEmpty()
                ? FileUtils.getFullPathFromDocumentFilePath(dev.getPath())
                : getString(R.string.none));
        root.addView(pathView);

        final String[] chosenPath = {dev.getPath() != null ? dev.getPath() : ""};
        LinearLayout btnRow = new LinearLayout(this);
        btnRow.setOrientation(LinearLayout.HORIZONTAL);

        // Use Material3 tonal pill buttons matching the main screen's Add button
        MaterialButton browseBtn = new MaterialButton(
                this, null, com.google.android.material.R.attr.materialButtonTonalStyle);
        browseBtn.setText(R.string.browse_file);
        LinearLayout.LayoutParams browseLp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        browseLp.setMarginEnd(16);
        browseBtn.setLayoutParams(browseLp);
        browseBtn.setOnClickListener(new OnClickListener() {
            @Override
            public void onClick(View v) {
                String selType = typeCodes[typeSpinner.getSelectedItemPosition()];
                FileType ft = FileType.HDA;
                int reqCode = Config.OPEN_IMAGE_FILE_REQUEST_CODE;
                if (StorageDeviceConfig.TYPE_CDROM.equals(selType)) {
                    ft = FileType.CDROM;
                } else if (StorageDeviceConfig.TYPE_USB.equals(selType)) {
                    ft = FileType.USB;
                } else if (StorageDeviceConfig.TYPE_FLOPPY.equals(selType)) {
                    ft = FileType.FDA;
                } else if (StorageDeviceConfig.TYPE_SHARED.equals(selType)) {
                    ft = FileType.SHARED_DIR;
                    reqCode = Config.OPEN_SHARED_DIR_REQUEST_CODE;
                }
                pendingStorageFileCallback = new StorageFileCallback() {
                    @Override
                    public void onFileSelected(String path) {
                        chosenPath[0] = path;
                        pathView.setText(FileUtils.getFullPathFromDocumentFilePath(path));
                    }
                };
                browseFileType = ft;
                FileUtils.browse(QubeActivity.this, ft, reqCode);
            }
        });
        btnRow.addView(browseBtn);

        final MaterialButton createBtn = new MaterialButton(
                this, null, com.google.android.material.R.attr.materialButtonTonalStyle);
        final AlertDialog[] storageDialogRef = new AlertDialog[1];
        createBtn.setText(R.string.create_new_disk);
        createBtn.setOnClickListener(new OnClickListener() {
            @Override
            public void onClick(View v) {
                pendingStorageFileCallback = new StorageFileCallback() {
                    @Override
                    public void onFileSelected(String path) {
                        chosenPath[0] = path;
                        pathView.setText(FileUtils.getFullPathFromDocumentFilePath(path));
                    }
                };
                storageDialogRef[0].dismiss();
                promptImageName(QubeActivity.this, FileType.HDA, () -> storageDialogRef[0].show());
            }
        });
        btnRow.addView(createBtn);

        final MaterialButton ejectBtn = new MaterialButton(
                this, null, com.google.android.material.R.attr.materialButtonTonalStyle);
        ejectBtn.setText(R.string.eject);
        LinearLayout.LayoutParams ejectLp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        ejectLp.setMarginStart(16);
        ejectBtn.setLayoutParams(ejectLp);
        ejectBtn.setOnClickListener(new OnClickListener() {
            @Override
            public void onClick(View v) {
                chosenPath[0] = "";
                pathView.setText(getString(R.string.none));
            }
        });
        btnRow.addView(ejectBtn);

        root.addView(btnRow);

        final MaterialSwitch roSwitch = new MaterialSwitch(this);
        roSwitch.setText(R.string.read_only);
        roSwitch.setChecked(dev.isReadOnly());
        root.addView(roSwitch);

        updateStorageDialogVisibility(typeCodes[typeSpinner.getSelectedItemPosition()], createBtn, ejectBtn, cacheLbl, cacheSpinner, ifaceLbl, ifaceSpinner, roSwitch);
        // disable disk options while running so only the media path can change
        if (MachineController.getInstance().isRunning() && isEdit && dev.isRemovable()) {
            typeSpinner.setEnabled(false);
            ifaceSpinner.setEnabled(false);
            cacheSpinner.setEnabled(false);
            roSwitch.setEnabled(false);
        }

        typeSpinner.setOnItemSelectedListener(new OnItemSelectedListener() {
            @Override
            public void onItemSelected(AdapterView<?> parent, View view, int position, long id) {
                if (!isEdit) {
                    String selType = typeCodes[position];
                    // Select default interface for chosen device type so spinner follows type changes
                    if (StorageDeviceConfig.TYPE_DISK.equals(selType)) {
                        dev.setInterfaceType(getMachine().getDefaultInterfaceType());
                    } else {
                        dev.setInterfaceType(StorageDeviceConfig.getDefaultInterface(QubeApplication.arch, selType));
                    }
                    roSwitch.setChecked(StorageDeviceConfig.TYPE_CDROM.equals(selType));
                }
                String selType = typeCodes[position];
                populateStorageInterfaces(selType, dev.getInterfaceType(), currentIfaceCodes, ifaceSpinner);
                updateStorageDialogVisibility(selType, createBtn, ejectBtn, cacheLbl, cacheSpinner, ifaceLbl, ifaceSpinner, roSwitch);
            }

            @Override
            public void onNothingSelected(AdapterView<?> parent) {
            }
        });

        // scroll the form so the buttons stay reachable in landscape
        ScrollView scroll = new ScrollView(this);
        scroll.addView(root);
        storageDialogRef[0] = new MaterialAlertDialogBuilder(this)
                .setTitle(isEdit ? R.string.edit_storage_device : R.string.add_storage_device)
                .setIcon(R.drawable.hard_drive_24px)
                .setCancelable(false)
                .setView(scroll)
                .setPositiveButton(android.R.string.ok, new DialogInterface.OnClickListener() {
                    @Override
                    public void onClick(DialogInterface d, int w) {
                        String chosenType = typeCodes[typeSpinner.getSelectedItemPosition()];
                        String chosenIface = dev.getInterfaceType();
                        int ifacePos = ifaceSpinner.getSelectedItemPosition();
                        if (ifacePos >= 0 && ifacePos < currentIfaceCodes.size()) {
                            chosenIface = currentIfaceCodes.get(ifacePos);
                        }
                        int excludeIdx = -1;
                        if (isEdit) {
                            excludeIdx = editIndex;
                        }
                        // Cancel saving if the controller limit is reached
                        if (StorageDeviceConfig.isDeviceLimitReached(devices, chosenType, chosenIface, excludeIdx)) {
                            int max = StorageDeviceConfig.getMaxDevices(chosenType, chosenIface);
                            ToastUtils.toastShort(QubeActivity.this, getString(R.string.drive_limit_reached, max));
                            return;
                        }
                        dev.setDeviceType(chosenType);
                        if (ifacePos >= 0 && ifacePos < currentIfaceCodes.size()) {
                            dev.setInterfaceType(chosenIface);
                        }
                        int cachePos = cacheSpinner.getSelectedItemPosition();
                        if (cachePos >= 0 && cachePos < cacheValues.length) {
                            dev.setCache(cacheValues[cachePos]);
                        }
                        dev.setPath(chosenPath[0]);
                        dev.setReadOnly(roSwitch.isChecked());
                        if (!isEdit) {
                            devices.add(dev);
                        }
                        getMachine().setStorageDevices(devices);
                        refreshStorageDevicesUI();
                        updateStorageSummary(false);
                    }
                })
                .setNegativeButton(android.R.string.cancel, null)
                .create();
        storageDialogRef[0].show();
    }


    public void updateBiosSummary(boolean clear) {
        if (clear || getMachine() == null || mMachine.getSelectedItemPosition() < 2) {
            mBiosSectionSummary.setText("");
            return;
        }
        String text = appendDriveFilename(SpinnerAdapter.getDisplayValue(mBiosCode, getMachine().getBiosCode()), null, getString(R.string.bios_code_label), false);
        text = appendDriveFilename(SpinnerAdapter.getDisplayValue(mBiosVars, getMachine().getBiosVars()), text, getString(R.string.bios_vars_label), false);
        mBiosSectionSummary.setText(text);
    }

    private String appendDriveFilename(String driveFile, String text, String drive, boolean allowEmptyDrive) {

        String file = null;
        if (driveFile != null) {
            if ((driveFile.equals("") || driveFile.equals(Config.NONE)) && allowEmptyDrive) {
                file = drive + ": " + SpinnerAdapter.getDisplayValue(mMachine, Config.EMPTY);
            } else if (!driveFile.equals("") && !driveFile.equals(Config.NONE))
                file = drive + ": " + FileUtils.getFilenameFromPath(driveFile);
        }
        if (text == null && file != null)
            text = file;
        else if (file != null)
            text += (", " + file);
        return text;
    }

    public void updateGraphicsSummary(boolean clear) {
        if (clear || getMachine() == null || mMachine.getSelectedItemPosition() < 2)
            mGraphicsSectionSummary.setText("");
        else
            mGraphicsSectionSummary.setText(getString(R.string.summary_video_card) + ": "
                    + GraphicsCapabilities.getVgaDisplayName(getMachine().getVga()));
    }

    public void updateAudioSummary(boolean clear) {
        if (clear || getMachine() == null
                || mMachine.getSelectedItemPosition() < 2)
            mAudioSectionSummary.setText("");
        else {
            String soundCard = getMachine().getSoundCard();
            String text = getString(R.string.AudioCard) + ": " + (soundCard != null ? soundCard : getString(R.string.none));
            mAudioSectionSummary.setText(text);
        }
    }

    public void updateNetworkSummary(boolean clear) {
        if (clear || getMachine() == null
                || mMachine.getSelectedItemPosition() < 2)
            mNetworkSectionSummary.setText("");
        else {
            String netCfg = getMachine().getNetwork();
            String text = getString(R.string.Network) + ": " + (netCfg != null ? netCfg : getString(R.string.none));
            if (netCfg != null && !netCfg.equals(Config.NONE)) {
                String nicCard = getMachine().getNetworkCard();
                text += ", " + getString(R.string.NicCard) + ": " + (nicCard != null ? nicCard : getString(R.string.none));
                text += ", " + getString(R.string.DNSServer) + ": " + mDNS.getText();
                String hostFWD = getMachine().getHostFwd();
                if (hostFWD != null && !hostFWD.equals(""))
                    text += ", " + getString(R.string.HostForward) + ": " + hostFWD;
            }
            mNetworkSectionSummary.setText(text);
        }
    }

    public void updateAdvancedSummary(boolean clear) {
        if (clear || getMachine() == null || mMachine.getSelectedItemPosition() < 2)
            mAdvancedSectionSummary.setText("");
        else {
            String text = null;
            if (mHighPrio.isChecked())
                text = appendOption(getString(R.string.HighPriority), text);
            mAdvancedSectionSummary.setText(text != null ? text : "");
        }
    }

    private String appendOption(String option, String text) {

        if (text == null && option != null)
            text = option;
        else if (option != null)
            text += (", " + option);
        return text;
    }

    private void triggerUpdateSpinner(final Spinner spinner) {

        final int position = (int) spinner.getSelectedItemId();
        spinner.setSelection(0);

        new Handler(Looper.getMainLooper()).postDelayed(new Runnable() {
            @Override
            public void run() {
                spinner.setSelection(position);
            }
        }, 100);
    }

    private void loadMachine() {

        setUserPressed(false);
        if (getMachine() == null) {
            return;
        }
        new Handler(Looper.getMainLooper()).post(new Runnable() {
            public void run() {
                loadMachineUI();
                new Handler(Looper.getMainLooper()).postDelayed(new Runnable() {
                    @Override
                    public void run() {
                        postLoadMachineUI();
                    }
                }, 1000);
                        getMachine().addChangeListener(QubeActivity.this);
            }
        });
    }

    private void postLoadMachineUI() {
        boolean running = MachineController.getInstance().isRunning();
        changeStatus(MachineController.getInstance().getCurrStatus());
        enableNonRemovableDeviceOptions(!running);
        setUserPressed(true);
        machineLoaded = false;
        mMachine.setEnabled(!running);
        // Sync pill alpha after DB load re-enables mMachine
        updateMachinePill();
    }

    private void loadMachineUI() {
        Config.Arch loadedArch = ArchDefinitions.parseStoredArch(getMachine().getArch());
        if (loadedArch != null) {
            QubeApplication.arch = loadedArch;
            QubeApplication.applyArchQuirks();
        }
        populateArchitecture(getMachine().getArch());
        refreshArchDependentSpinners();
        refreshStorageDevicesUI();
        updateStorageSummary(false);
        int cpuNumValue = getMachine().getCpuNum();
        if (cpuNumValue < 1) cpuNumValue = 1;
        if (cpuNumValue > Config.MAX_CPU_NUM) cpuNumValue = Config.MAX_CPU_NUM;
        mCPUNum.setValue(cpuNumValue);
        mCPUNumDisplay.setText(cpuNumValue + "");

        int ramIndex = mRamValues.indexOf(getMachine().getMemory() + "");
        if (ramIndex < 0) ramIndex = 0;
        mRamSize.setValue(ramIndex);
        mRamSizeDisplay.setText(mRamValues.get(ramIndex) + "M");
        ensureDefaultUefiFirmware();
        populateDiskAdapter(mBiosCode, FileType.BIOS_CODE, false, getMachine().getBiosCode());
        populateDiskAdapter(mBiosVars, FileType.BIOS_VARS, false, getMachine().getBiosVars());
        if (getMachine().getHostFwd() != null)
            mHOSTFWD.setText(getMachine().getHostFwd());
        else
            mHOSTFWD.setText("");

        if (getMachine().getDns() != null)
            mDNS.setText(getMachine().getDns());
        else
            mDNS.setText(Config.defaultDNSServer);

        // Advanced
        SpinnerAdapter.setDiskAdapterValue(mNetConfig, getMachine().getNetwork());
        // motherboard settings
        mHighPrio.setChecked(getMachine().getPrio() == 1);
        enableNonRemovableDeviceOptions(true);

        if (Config.enableQGESound) {
            updateSoundCardEnabledState(true);
        } else
            mSoundCard.setEnabled(false);

        mMachine.setEnabled(false);
        updateMachinePill();
    }

    private synchronized void updateSummary() {
        updateUISummary(false);
        updateCPUSummary(false);
        updateStorageSummary(false);
        updateBiosSummary(false);
        updateGraphicsSummary(false);
        updateAudioSummary(false);
        updateNetworkSummary(false);
        updateAdvancedSummary(false);
    }

    public void promptMachineName(final Activity activity) {
        final AlertDialog alertDialog;
        alertDialog = new MaterialAlertDialogBuilder(activity).create();
        alertDialog.setTitle(getString(R.string.NewMachineName));
        alertDialog.setIcon(R.drawable.developer_board_24px);
        LinearLayout root = TextInputs.newContainer(activity);
        TextInputLayout nameInput = TextInputs.add(root);
        nameInput.setHint(R.string.MachineNameHint);
        final EditText vmNameTextView = nameInput.getEditText();
        alertDialog.setView(root);
        alertDialog.setCanceledOnTouchOutside(false);
        alertDialog.setButton(DialogInterface.BUTTON_POSITIVE, getString(R.string.Create), (DialogInterface.OnClickListener) null);

        alertDialog.show();

        Button button = alertDialog.getButton(DialogInterface.BUTTON_POSITIVE);
        button.setOnClickListener(new View.OnClickListener() {
            public void onClick(View view) {
                if (vmNameTextView.getText().toString().trim().equals(""))
                    ToastUtils.toastShort(activity, getString(R.string.MachineNameCannotBeEmpty));
                else {
                    createMachine(vmNameTextView.getText().toString());
                    alertDialog.dismiss();
                }
            }
        });
        alertDialog.setOnDismissListener(new DialogInterface.OnDismissListener() {
            @Override
            public void onDismiss(DialogInterface dialog) {
                InputMethodManager imm = (InputMethodManager) activity.getSystemService(Context.INPUT_METHOD_SERVICE);
                imm.hideSoftInputFromWindow(vmNameTextView.getWindowToken(), 0);
            }
        });
        KeyboardUtils.clearImeFocus(alertDialog.getWindow().getDecorView(), root);
    }

    public void promptImageName(final Activity activity, final FileType fileType) {
        promptImageName(activity, fileType, null);
    }

    private void promptImageName(final Activity activity, final FileType fileType,
            final Runnable onDismiss) {

        final AlertDialog alertDialog;
        alertDialog = new MaterialAlertDialogBuilder(activity).create();
        alertDialog.setTitle(getString(R.string.ImageName));
        alertDialog.setIcon(R.drawable.hard_drive_24px);

        LinearLayout mLayout = TextInputs.newContainer(activity);
        TextInputLayout imageNameLayout = TextInputs.add(mLayout);
        imageNameLayout.setHint(R.string.ImageNameHint);
        final EditText imageNameView = imageNameLayout.getEditText();

        final Spinner size = new Spinner(this);
        LinearLayout.LayoutParams spinnerParams = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);

        String[] arraySpinner = getResources().getStringArray(R.array.diskSizeOptions);

        ArrayAdapter<?> sizeAdapter = new ArrayAdapter<Object>(this, R.layout.custom_spinner_item, arraySpinner);
        sizeAdapter.setDropDownViewResource(R.layout.custom_spinner_dropdown_item);
        size.setAdapter(sizeAdapter);
        mLayout.addView(size, spinnerParams);

        alertDialog.setView(mLayout);
        if (onDismiss != null) {
            alertDialog.setOnDismissListener(dialog -> onDismiss.run());
        }

        alertDialog.setButton(DialogInterface.BUTTON_POSITIVE, getString(R.string.Create), (DialogInterface.OnClickListener) null);
        alertDialog.setButton(DialogInterface.BUTTON_NEGATIVE, getString(R.string.ChangeDirectory), (DialogInterface.OnClickListener) null);

        alertDialog.show();
        KeyboardUtils.clearImeFocus(alertDialog.getWindow().getDecorView(), mLayout);

        Button positiveButton = alertDialog.getButton(AlertDialog.BUTTON_POSITIVE);
        positiveButton.setOnClickListener(new View.OnClickListener() {

            @Override
            public void onClick(View view) {
                if (QubeSettingsManager.getImagesDir(QubeActivity.this) == null) {
                    changeImagesDir();
                    return;
                }

                int sizeSel = size.getSelectedItemPosition();
                String templateImage = "hd1g.qcow2";
                if (sizeSel == 0) {
                    templateImage = "hd1g.qcow2";
                } else if (sizeSel == 1) {
                    templateImage = "hd2g.qcow2";
                } else if (sizeSel == 2) {
                    templateImage = "hd4g.qcow2";
                } else if (sizeSel == 3) {
                    templateImage = "hd10g.qcow2";
                } else if (sizeSel == 4) {
                    templateImage = "hd16g.qcow2";
                } else if (sizeSel == 5) {
                    templateImage = "hd32g.qcow2";
                } else if (sizeSel == 6) {
                    templateImage = "hd48g.qcow2";
                } else if (sizeSel == 7) {
                    templateImage = "hd64g.qcow2";
                } else if (sizeSel == 8) {
                    templateImage = "hd128g.qcow2";
                } else if (sizeSel == 9) {
                    templateImage = "hd256g.qcow2";
                }

                String image = imageNameView.getText().toString();
                if (image.trim().equals(""))
                    ToastUtils.toastShort(activity, getString(R.string.ImageFilenameCannotBeEmpty));
                else {
                    if (!image.endsWith(".qcow2")) {
                        image += ".qcow2";
                    }
                    String filePath = FileUtils.createImgFromTemplate(QubeActivity.this, templateImage, image, fileType);
                    if (filePath!=null) {
                        updateDrive(fileType, filePath);
                        alertDialog.dismiss();
                    }

                }
            }
        });

        Button negativeButton = alertDialog.getButton(AlertDialog.BUTTON_NEGATIVE);
        negativeButton.setOnClickListener(new View.OnClickListener() {

            @Override
            public void onClick(View view) {
                changeImagesDir();

            }
        });
    }

    public void changeImagesDir() {
        ToastUtils.toastLong(QubeActivity.this, getString(R.string.chooseDirToCreateImage));
        FileUtils.browse(QubeActivity.this, FileType.IMAGE_DIR, Config.OPEN_IMAGE_DIR_REQUEST_CODE);
    }

    public boolean onKeyDown(int keyCode, KeyEvent event) {

        if (keyCode == KeyEvent.KEYCODE_BACK) {
            moveTaskToBack(true);
            return true; // return
        }

        return false;
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);

        handleActivityResult(requestCode, resultCode, data);
    }

    private void handleActivityResult(int requestCode, int resultCode, Intent data) {

        if (resultCode == Config.QGE_QUIT_RESULT_CODE) {
            finish();
            if (MachineController.getInstance().isRunning()) {
                notifyAction(MachineAction.STOP_VM, null);
            }
        } else if (requestCode == Config.OPEN_IMAGE_FILE_REQUEST_CODE || requestCode == Config.OPEN_IMAGE_FILE_ASF_REQUEST_CODE) {
            String file;
            if (requestCode == Config.OPEN_IMAGE_FILE_ASF_REQUEST_CODE) {
                file = FileUtils.getFileUriFromIntent(this, data, true);
            } else {
                browseFileType = FileUtils.getFileTypeFromIntent(data);
                file = FileUtils.getFilePathFromIntent(data);
            }
            if (file != null)
                updateDrive(browseFileType, file);
        } else if (requestCode == Config.OPEN_IMAGE_DIR_REQUEST_CODE || requestCode == Config.OPEN_IMAGE_DIR_ASF_REQUEST_CODE) {
            String imageDir;
            if (requestCode == Config.OPEN_IMAGE_DIR_ASF_REQUEST_CODE) {
                imageDir = FileUtils.getFileUriFromIntent(this, data, true);
            } else {
                imageDir = FileUtils.getDirPathFromIntent(data);
            }
            if (imageDir != null)
                QubeSettingsManager.setImagesDir(this, imageDir);

        } else if (requestCode == Config.OPEN_SHARED_DIR_REQUEST_CODE || requestCode == Config.OPEN_SHARED_DIR_ASF_REQUEST_CODE) {
            String file;
            if (requestCode == Config.OPEN_SHARED_DIR_ASF_REQUEST_CODE) {
                file = FileUtils.getFileUriFromIntent(this, data, true);
            } else {
                browseFileType = FileUtils.getFileTypeFromIntent(data);
                file = FileUtils.getDirPathFromIntent(data);
            }
            if (file != null) {
                updateDrive(browseFileType, file);
                QubeSettingsManager.setSharedDir(this, file);
            }
        } else if (requestCode == Config.OPEN_LOG_FILE_DIR_REQUEST_CODE || requestCode == Config.OPEN_LOG_FILE_DIR_ASF_REQUEST_CODE) {
            String file;
            if (requestCode == Config.OPEN_LOG_FILE_DIR_ASF_REQUEST_CODE) {
                file = FileUtils.getFileUriFromIntent(this, data, true);
            } else {
                file = FileUtils.getDirPathFromIntent(data);
            }
            if (file != null) {
                FileUtils.saveLogToFile(QubeActivity.this, file);
            }
        }
    }

    private void updateDrive(FileType fileType, String diskValue) {
        // Route file picker / create-image result back to the active storage device dialog
        if (pendingStorageFileCallback != null && diskValue != null && !diskValue.trim().isEmpty()) {
            StorageFileCallback cb = pendingStorageFileCallback;
            pendingStorageFileCallback = null;
            cb.onFileSelected(diskValue);
            return;
        }
        //FIXME: sometimes the array adapters try to set invalid values
        if (fileType == null || diskValue == null) {
            return;
        }
        Spinner spinner = getSpinner(fileType);
        if (!diskValue.trim().isEmpty()) {
            if (SpinnerAdapter.getPositionFromSpinner(spinner, diskValue) < 0) {
                android.widget.SpinnerAdapter adapter = spinner.getAdapter();
                if (adapter instanceof ArrayAdapter) {
                    SpinnerAdapter.addItem(spinner, diskValue);
                }
            }
            notifyAction(MachineAction.INSERT_FAV, new Object[]{diskValue, fileType});
            seMachineDriveValue(fileType, diskValue);
        }
        int res = spinner.getSelectedItemPosition();
        if (res == 1) {
            spinner.setSelection(0);
        }
    }

    private ArrayAdapter getAdapter(FileType fileType) {
        Spinner spinner = getSpinner(fileType);
        return (ArrayAdapter) spinner.getAdapter();
    }

    private Spinner getSpinner(FileType fileType) {
        if (diskMapping.containsKey(fileType))
            return diskMapping.get(fileType).spinner;
        return null;
    }

    private MachineProperty getProperty(FileType fileType) {
        if (diskMapping.containsKey(fileType))
            return diskMapping.get(fileType).colName;
        return null;
    }

    @Override
    public void onStop() {
        super.onStop();
    }

    @Override
    public void onDestroy() {
        savePendingEditText();
        unregisterReceiver(vmStateReceiver);
        MachineController.getInstance().removeOnStatusChangeListener(this);
        Machine machine = getMachine();
        if (machine != null) {
            machine.removeChangeListener(QubeActivity.this);
        }
        setViewListener(null);
        super.onDestroy();
    }

    private void populateRAM() {
        mRamValues = new ArrayList<>();
        // We add these because some OSes need lower ram size to boot
        mRamValues.add("64");
        mRamValues.add("128");
        for (int mb = Config.RAM_STEP_MB; mb <= Config.RAM_MAX_MB; mb += Config.RAM_STEP_MB) {
            mRamValues.add(mb + "");
        }
        mRamSize.setValueFrom(0);
        mRamSize.setValueTo(mRamValues.size() - 1);
        mRamSize.setStepSize(1);
        mRamSize.setLabelFormatter(value -> mRamValues.get((int) value) + " MB");
        mRamSize.setValue(0);
        mRamSizeDisplay.setText(mRamValues.get(0) + "M");
    }

    private void populateCPUNum() {
        mCPUNum.setValueFrom(1);
        mCPUNum.setValueTo(Config.MAX_CPU_NUM);
        mCPUNum.setStepSize(1);
        mCPUNum.setValue(1);
        mCPUNumDisplay.setText("1");
    }

    private void populateNet() {
        String[] arraySpinner = {getString(R.string.none), Config.USER};
        ArrayAdapter<String> netAdapter = new ArrayAdapter<>(this, R.layout.custom_spinner_item, arraySpinner);
        netAdapter.setDropDownViewResource(R.layout.custom_spinner_dropdown_item);
        mNetConfig.setAdapter(netAdapter);
        mNetConfig.invalidate();
    }

    private void populateVGA() {
        ArrayList<String> rawList = ArchDefinitions.getVGAValues(this);
        ArrayList<String> arrList = new ArrayList<>(rawList.size());
        for (String vga : rawList) {
            arrList.add(GraphicsCapabilities.getVgaDisplayName(vga));
        }
        ArrayAdapter<String> vgaAdapter = new ArrayAdapter<>(this, R.layout.custom_spinner_item, arrList);
        vgaAdapter.setDropDownViewResource(R.layout.custom_spinner_dropdown_item);
        mVGAConfig.setAdapter(vgaAdapter);
        mVGAConfig.invalidate();
    }

    private String getSelectedVga() {
        if (mVGAConfig == null || mVGAConfig.getSelectedItem() == null) {
            return null;
        }
        return SpinnerAdapter.getStoredValue(mVGAConfig, (String) mVGAConfig.getSelectedItem());
    }

    private void populateMouse() {
        ArrayList<String> arrList = ArchDefinitions.getMouseValues(this);
        ArrayAdapter<String> mouseAdapter = new ArrayAdapter<>(this, R.layout.custom_spinner_item, arrList);
        mouseAdapter.setDropDownViewResource(R.layout.custom_spinner_dropdown_item);
        mMouse.setAdapter(mouseAdapter);
        mMouse.invalidate();
    }

    private void populateSoundcardConfig() {
        ArrayList<String> soundCards = new ArrayList<>();
        soundCards.add(getString(R.string.none));
        soundCards.addAll(ArchDefinitions.getSoundcards(this));
        ArrayAdapter<String> sndAdapter = new ArrayAdapter<>(this, R.layout.custom_spinner_item, soundCards);
        sndAdapter.setDropDownViewResource(R.layout.custom_spinner_dropdown_item);
        mSoundCard.setAdapter(sndAdapter);
        mSoundCard.invalidate();
    }

    private void populateNetDevices(String nic) {
        ArrayList<String> networkCards = ArchDefinitions.getNetworkDevices(this);
        ArrayAdapter<String> nicCfgAdapter = new ArrayAdapter<>(this, R.layout.custom_spinner_item, networkCards);
        nicCfgAdapter.setDropDownViewResource(R.layout.custom_spinner_dropdown_item);
        mNetworkCard.setAdapter(nicCfgAdapter);
        mNetworkCard.invalidate();

        int pos = nicCfgAdapter.getPosition(nic);
        if (pos >= 0) {
            mNetworkCard.setSelection(pos);
        } else if (!networkCards.isEmpty()) {
            // stored card not valid for this arch, use the first one
            mNetworkCard.setSelection(0);
            notifyFieldChange(MachineProperty.NICCONFIG, networkCards.get(0));
        }
    }

    private void populateMachines(final String machineValue) {
        Thread thread = new Thread(new Runnable() {
            public void run() {
                final ArrayList<String> machinesList = ArchDefinitions.getMachineValues(QubeActivity.this);
                ArrayList<String> machinesDB = MachineController.getInstance().getStoredMachines();
                machinesList.addAll(machinesDB);
                new Handler(Looper.getMainLooper()).post(new Runnable() {
                    public void run() {
                        ArrayAdapter<String> machineAdapter = new ArrayAdapter<>(QubeActivity.this, R.layout.custom_spinner_item, machinesList);
                        machineAdapter.setDropDownViewResource(R.layout.custom_spinner_dropdown_item);
                        mMachine.setAdapter(machineAdapter);
                        mMachine.invalidate();
                        String targetMachine = machineValue;
                        if (targetMachine == null) {
                            targetMachine = pendingActiveMachine;
                        }
                        pendingActiveMachine = null;
                        if (targetMachine != null)
                            SpinnerAdapter.setDiskAdapterValue(mMachine, targetMachine);
                        updateMachinePill();
                        }
                });
            }
        });
        thread.setPriority(Thread.MIN_PRIORITY);
        thread.start();
    }

    private void seMachineDriveValue(FileType fileType, final String diskValue) {
        Spinner spinner = getSpinner(fileType);
        if (spinner != null)
            SpinnerAdapter.setDiskAdapterValue(spinner, diskValue);
    }

    private void populateCPUs(String cpu) {
        ArrayList<String> arrList = ArchDefinitions.getCpuValues(this);
        ArrayAdapter<String> cpuAdapter = new ArrayAdapter<>(this, R.layout.custom_spinner_item, arrList);
        cpuAdapter.setDropDownViewResource(R.layout.custom_spinner_dropdown_item);
        mCPU.setAdapter(cpuAdapter);
        mCPU.invalidate();
        int pos = cpuAdapter.getPosition(SpinnerAdapter.getDisplayValue(mCPU, cpu));
        if (pos >= 0) {
            mCPU.setSelection(pos);
        }
    }

    private void populateMachineType(String machineType) {
        ArrayList<String> arrList = ArchDefinitions.getMachineTypeValues(this);

        ArrayAdapter<String> machineTypeAdapter = new ArrayAdapter<>(this, R.layout.custom_spinner_item, arrList);
        machineTypeAdapter.setDropDownViewResource(R.layout.custom_spinner_dropdown_item);
        mMachineType.setAdapter(machineTypeAdapter);

        mMachineType.invalidate();
        int pos = machineTypeAdapter.getPosition(SpinnerAdapter.getDisplayValue(mMachineType, machineType));
        mMachineType.setSelection(Math.max(pos, 0));
    }

    public void populateDiskAdapter(final Spinner spinner, final FileType fileType, final boolean createOption) {
        populateDiskAdapter(spinner, fileType, createOption, null);
    }

    public void populateDiskAdapter(final Spinner spinner, final FileType fileType, final boolean createOption, final String selectedValue) {
        Thread t = new Thread(new Runnable() {
            public void run() {
                ArrayList<String> oldHDs = MachineFilePaths.getRecentFilePaths(fileType);
                final ArrayList<String> arraySpinner = new ArrayList<>();
                final boolean uefiFirmware = fileType == FileType.BIOS_CODE || fileType == FileType.BIOS_VARS;
                arraySpinner.add(uefiFirmware ? getString(R.string.default_option) : getString(R.string.none));
                if (createOption)
                    arraySpinner.add(Config.NEW);
                arraySpinner.add(getString(R.string.open));
                final int index = arraySpinner.size();
                if (oldHDs != null) {
                    for (String file : oldHDs) {
                        if (file != null && !(uefiFirmware && (Config.NONE.equalsIgnoreCase(file)
                                || Config.DEFAULT.equalsIgnoreCase(file)))) {
                            arraySpinner.add(file);
                        }
                    }
                }
                // Ensure current configured value is always present,
                // even if not in recent files, so the selection can find it
                if (selectedValue != null && !selectedValue.trim().isEmpty()
                        && !arraySpinner.contains(selectedValue)) {
                    arraySpinner.add(selectedValue);
                }
                new Handler(Looper.getMainLooper()).post(new Runnable() {
                    public void run() {
                        SpinnerAdapter adapter = new SpinnerAdapter(QubeActivity.this, R.layout.custom_spinner_item, arraySpinner, index);
                        adapter.setDropDownViewResource(R.layout.custom_spinner_dropdown_item);
                        spinner.setAdapter(adapter);
                        spinner.invalidate();
                        if (selectedValue != null) {
                            int pos = SpinnerAdapter.getPositionFromSpinner(spinner, selectedValue);
                            spinner.setSelection(Math.max(pos, 0));
                        }
                    }
                });
            }
        });
        t.start();
    }

    @Override
    public void onConfigurationChanged(Configuration newConfig) {
        super.onConfigurationChanged(newConfig);
        if (ThemeUtils.recreateIfThemeChanged(this, newConfig))
            return;
        invalidateOptionsMenu();
    }

    @Override
    public boolean onPrepareOptionsMenu(Menu menu) {
        menu.clear();
        menu.add(0, HELP, 0, R.string.help).setIcon(R.drawable.help_24px);
        menu.add(0, INSTALL, 0, R.string.InstallRoms).setIcon(R.drawable.archive_24px);
        if(!MachineController.getInstance().isRunning()) {
            menu.add(0, CREATE, 0, R.string.CreateMachine).setIcon(R.drawable.developer_board_24px);
            menu.add(0, RENAME, 0, R.string.renameMachine).setIcon(R.drawable.edit_note_24px);
            menu.add(0, DELETE, 0, R.string.DeleteMachine).setIcon(R.drawable.delete_24px);
        }
        menu.add(0, SETTINGS, 0, R.string.Settings).setIcon(R.drawable.settings_24px);
        menu.add(0, TOOLS, 0, R.string.advancedTools).setIcon(R.drawable.build_24px);
        if (!QubeSettingsManager.getDisableLogging(this)) {
            menu.add(0, VIEWLOG, 0, R.string.ViewLog).setIcon(R.drawable.notes_24px);
        }
        menu.add(0, HELP, 0, R.string.help).setIcon(R.drawable.help_24px);
        menu.add(0, CHANGELOG, 0, R.string.Changelog).setIcon(R.drawable.notes_24px);
        menu.add(0, LICENSE, 0, R.string.License).setIcon(R.drawable.copyright_24px);
        menu.add(0, ABOUT, 0, R.string.About).setIcon(R.drawable.info_24px);
        menu.add(0, QUIT, 0, R.string.Exit).setIcon(R.drawable.power_settings_new_24px);

        for (int i = 0; i < 2; i++) {
            menu.getItem(i).setShowAsAction(MenuItem.SHOW_AS_ACTION_IF_ROOM);
        }
        getWindow().getDecorView().post(() -> {
            View installView = findViewById(INSTALL);
            if (installView != null) {
                installView.setOnLongClickListener(v -> {
                    showRecoveryMenu();
                    return true;
                });
            }
        });
        return true;
    }

    private void showRecoveryMenu() {
        new MaterialAlertDialogBuilder(this)
                .setIcon(R.drawable.warning)
                .setTitle(R.string.recovery_menu_title)
                .setMessage(R.string.recovery_menu_message)
                .setNeutralButton(android.R.string.cancel, null)
                .setNegativeButton(R.string.bios_label, (dialog, which) -> {
                    new File(getFilesDir(), "bios.cmos").delete();
                    ToastUtils.toastShort(this, getString(R.string.recovery_bios_reset));
                })
                .setPositiveButton(R.string.uefi_label, (dialog, which) -> {
                    File filesDir = getFilesDir();
                    new File(filesDir, Config.UEFI_ARM_VARS).delete();
                    ToastUtils.toastShort(this, getString(R.string.recovery_uefi_reset));
                })
                .show();
    }

    @Override
    public boolean onOptionsItemSelected(final MenuItem item) {

        super.onOptionsItemSelected(item);
        if (item.getItemId() == INSTALL) {
            Installer.installFiles(this, true);
        } else if (item.getItemId() == DELETE) {
            promptDeleteMachine();
        } else if (item.getItemId() == CREATE) {
            promptMachineName(this);
        } else if (item.getItemId() == RENAME) {
            promptRenameMachine();
        } else if (item.getItemId() == SETTINGS) {
            showSettings();
        } else if (item.getItemId() == TOOLS) {
            QubeActivityCommon.goToURL(this, Config.toolsLink);
        } else if (item.getItemId() == HELP) {
            Help.showHelp(this);
        } else if (item.getItemId() == VIEWLOG) {
            Logger.viewQubeLog(QubeActivity.this);
        } else if (item.getItemId() == CHANGELOG) {
            QubeActivityCommon.showChangelog(QubeActivity.this);
        } else if (item.getItemId() == LICENSE) {
            promptLicense();
        } else if (item.getItemId() == ABOUT) {
            startActivity(new Intent(this, AboutActivity.class));
        } else if (item.getItemId() == QUIT) {
            exit();
        }
        return true;
    }

    private void showSettings() {
        Intent i = new Intent(this, QubeSettingsManager.class);
        startActivity(i);
    }

    private void promptRenameMachine() {
        Machine machine = getMachine();
        if (machine == null) {
            ToastUtils.toastShort(this, getString(R.string.NoMachineSelected));
            return;
        }
        LinearLayout content = TextInputs.newContainer(this);
        EditText nameInput = TextInputs.add(content).getEditText();
        TextInputLayout nameLayout = (TextInputLayout) content.getChildAt(0);
        nameLayout.setHint(R.string.MachineNameHint);
        nameInput.setText(machine.getName());
        nameInput.setSelectAllOnFocus(true);
        AlertDialog dialog = new MaterialAlertDialogBuilder(this)
                .setTitle(R.string.renameMachine)
                .setIcon(R.drawable.edit_note_24px)
                .setView(content)
                .setPositiveButton(R.string.Save, null)
                .setNegativeButton(android.R.string.cancel, null)
                .create();
        dialog.setOnShowListener(ignored -> dialog.getButton(DialogInterface.BUTTON_POSITIVE).setOnClickListener(v -> {
            String newName = nameInput.getText().toString().trim();
            if (newName.isEmpty()) {
                ToastUtils.toastShort(this, getString(R.string.MachineNameCannotBeEmpty));
                return;
            }
            if (!MachineController.getInstance().renameMachine(machine, newName)) {
                ToastUtils.toastShort(this, getString(R.string.VMNameExistsChooseAnother));
                return;
            }
            dialog.dismiss();
            populateMachines(newName);
        }));
        dialog.show();
        KeyboardUtils.clearImeFocus(dialog.getWindow().getDecorView(), content);
    }

    public void promptDeleteMachine() {
        if (getMachine() == null) {
            ToastUtils.toastShort(this, getString(R.string.NoMachineSelected));
            return;
        }
        new MaterialAlertDialogBuilder(this).setTitle(getString(R.string.DeleteVM) + ": " + getMachine().getName())
                .setIcon(R.drawable.delete_24px)
                .setMessage(R.string.deleteVMWarning)
                .setPositiveButton(R.string.Yes, new DialogInterface.OnClickListener() {
                    public void onClick(DialogInterface dialog, int which) {
                        onDeleteMachine();
                    }
                }).setNegativeButton(R.string.No, new DialogInterface.OnClickListener() {
            public void onClick(DialogInterface dialog, int which) {
            }
        }).show();
    }

    public void onPause() {
        savePendingEditText();
        super.onPause();
    }

    public void onResume() {
        super.onResume();
        updateValues();
        // catch a silent vm crash on return instead of waiting for next launch
        if (QubeSettingsManager.getExitCode(this) != Config.EXIT_SUCCESS) {
            queryVmStatus();
        }
    }

    private void updateValues() {
        // reload storage devices from db so changes in the vm process appear here
        if (getMachine() != null) {
            Machine fresh = MachineOpenHelper.getInstance().getMachine(getMachine().getName());
            if (fresh != null) {
                String freshJson = fresh.getStorageDevicesJson();
                String curJson = getMachine().getStorageDevicesJson();
                if (freshJson == null) {
                    if (curJson != null) {
                        getMachine().setStorageDevicesJson(null);
                    }
                } else if (!freshJson.equals(curJson)) {
                    getMachine().setStorageDevicesJson(freshJson);
                }
            }
        }
        MachineStatus status = MachineController.getInstance().getCurrStatus();
        changeStatus(status);
        updateSummary();
    }

    public boolean isLandscapeOrientation(Activity activity) {
        return activity.getResources().getConfiguration().orientation
                == Configuration.ORIENTATION_LANDSCAPE;
    }

    @Override
    public void onMachineStatusChanged(Machine machine, MachineStatus status, Object o) {
        changeStatus(status);
    }

    @Override
    public void onEvent(Machine machine, MachineController.Event event, Object o) {
        switch (event) {
            case MachineCreateFailed:
                if (o instanceof Integer) {
                    ToastUtils.toastShort(QubeActivity.this, getString((int) o));
                } else if (o instanceof String) {
                    ToastUtils.toastShort(QubeActivity.this, (String) o);
                }
                break;
            case MachineCreated:
                machineCreated();
                break;
            case MachineLoaded:
                loadMachine();
                break;
        }
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                updateSummary();
            }
        });
    }


    @Override
    public void onMachineChanged(Machine machine, final MachineProperty property, final Object value) {
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                if (property == MachineProperty.UI) {

                    mSoundCard.setEnabled(true);
                
                }
                updateSummary();
            }
        });

    }

    public void notifyFieldChange(MachineProperty property, Object value) {
        if (viewListener != null)
            viewListener.onFieldChange(property, value);
    }

    private void vibrateTick() {
        android.os.Vibrator vibrator = getSystemService(android.os.Vibrator.class);
        if (vibrator != null && vibrator.hasVibrator()) {
            vibrator.vibrate(android.os.VibrationEffect.createPredefined(
                    android.os.VibrationEffect.EFFECT_CLICK));
        }
    }

    public void notifyAction(MachineAction action, Object value) {
        if (viewListener != null)
            viewListener.onAction(action, value);
    }

    //check permissions before start
    private void checkStoragePermission() {
        runOnUiThread(() -> {
            if (!Environment.isExternalStorageManager()) {
                new MaterialAlertDialogBuilder(this)
                    .setTitle(R.string.WriteAccess)
                    .setIcon(R.drawable.folder_24px)
                    .setMessage(R.string.FullAccessWarning)
                    .setCancelable(false)
                    .setPositiveButton(R.string.OkIUnderstand, (dialog, which) -> {
                        Intent intent = new Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION);
                        intent.setData(Uri.parse("package:" + getPackageName()));
                        startActivity(intent);
                    })
                    .show();
            }
        });
    }

    static class DiskInfo {
        public MaterialSwitch enableCheckBox;
        public Spinner spinner;
        public MachineProperty colName;

        public DiskInfo(Spinner spinner, MaterialSwitch enableCheckbox, MachineProperty dbColName) {
            this.spinner = spinner;
            this.enableCheckBox = enableCheckbox;
            this.colName = dbColName;
        }
    }

}
