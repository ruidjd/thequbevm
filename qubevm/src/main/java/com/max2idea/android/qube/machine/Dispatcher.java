/*
Copyright (C) Max Kastanas 2012
Copyright (C) Rhn 2026
 */
package com.max2idea.android.qube.machine;

import com.max2idea.android.qube.main.ViewListener;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/** Routes UI changes through the backend controller without allowing direct model writes. */
public final class Dispatcher implements ViewListener {
    private static final Dispatcher INSTANCE = new Dispatcher();
    private final ExecutorService dispatcher = Executors.newFixedThreadPool(1);

    private Dispatcher() {
    }

    public static synchronized Dispatcher getInstance() {
        return INSTANCE;
    }

    @Override
    public void onFieldChange(final MachineProperty property, final Object value) {
        dispatcher.submit(() -> requestFieldChange(property, value));
    }

    private void requestFieldChange(MachineProperty property, Object value) {
        Machine machine = getMachine();
        if (machine == null) {
            return;
        }
        switch (property) {
            case SOUNDCARD:
                machine.setSoundCard(convertString(property, value));
                break;
            case JIT_BUFFER:
                machine.setJitBuffer(convertInt(property, value));
                break;
            case EXTRA_PARAMS:
                machine.setExtraParams(convertString(property, value));
                break;
            case CPU:
                machine.setCpu(convertString(property, value));
                break;
            case MEMORY:
                machine.setMemory(convertInt(property, value));
                break;
            case CPUNUM:
                machine.setCpuNum(convertInt(property, value));
                break;
            case BIOS_CODE:
                machine.setBiosCode(convertString(property, value));
                break;
            case BIOS_VARS:
                machine.setBiosVars(convertString(property, value));
                break;
            case NETCONFIG:
                machine.setNetwork(convertString(property, value));
                break;
            case NICCONFIG:
                machine.setNetworkCard(convertString(property, value));
                break;
            case VGA:
                machine.setVga(convertString(property, value));
                break;
            case DISABLE_FD_BOOT_CHK:
                machine.setDisableFdBootChk(convertBoolean(property, value) ? 1 : 0);
                break;
            case PRIO:
                machine.setPrio(convertBoolean(property, value) ? 1 : 0);
                break;
            case HOSTFWD:
                machine.setHostFwd(convertString(property, value));
                break;
            case DNS:
                machine.setDns(convertString(property, value));
                break;
            case MOUSE:
                changeMouse(convertString(property, value));
                break;
            case MACHINETYPE:
                machine.setMachineType(convertString(property, value));
                break;
            case HDA:
                machine.setHdaImagePath(convertStringOrNull(property, value));
                break;
            case HDB:
                machine.setHdbImagePath(convertStringOrNull(property, value));
                break;
            case HDA_INTERFACE:
                machine.setHdaInterface(convertStringOrNull(property, value));
                break;
            case HDB_INTERFACE:
                machine.setHdbInterface(convertStringOrNull(property, value));
                break;
            case USB:
                machine.setUsbImagePath(convertStringOrNull(property, value));
                break;
            default:
                throw new RuntimeException("Unmapped UI field: " + property);
        }
    }

    private void changeMouse(String mouseCfg) {
        String[] values = mouseCfg.split(" ");
        getMachine().setMouse(values[0]);
    }

    @Override
    public void onAction(final MachineAction action, final Object value) {
        dispatcher.submit(() -> requestAction(action, value));
    }

    private void requestAction(MachineAction action, Object value) {
        switch (action) {
            case DELETE_VM:
                deleteVM((Machine) value);
                break;
            case CREATE_VM:
                createVM(convertString(action, value));
                break;
            case STOP_VM:
                MachineController.getInstance().stopvm();
                break;
            case START_VM:
                MachineController.getInstance().startvm();
                break;
            case RESET_VM:
                MachineController.getInstance().restartvm();
                break;
            case LOAD_VM:
                MachineController.getInstance().setStoredMachine((String) value);
                break;
            case INSERT_FAV:
                addDriveToList(value);
                break;
            case UPDATE_NOTIFICATION:
                Machine machine = MachineController.getInstance().getMachine();
                MachineService service = MachineService.getService();
                if (machine != null && service != null) {
                    service.updateServiceNotification(machine.getName() + ": " + (String) value);
                }
                break;
            case FULLSCREEN:
                MachineController.getInstance().setFullscreen();
                break;
            default:
                break;
        }
    }

    private void addDriveToList(Object value) {
        Object[] params = (Object[]) value;
        Machine.FileType fileType = (Machine.FileType) params[0];
        String filePath = (String) params[1];
        MachineFilePaths.insertRecentFilePath(fileType, filePath);
    }

    private boolean deleteVM(Machine machine) {
        return MachineController.getInstance().deleteMachine(machine);
    }

    private boolean createVM(String machineName) {
        return MachineController.getInstance().createVM(machineName);
    }

    private Machine getMachine() {
        return MachineController.getInstance().getMachine();
    }

    private String convertStringOrNull(MachineProperty property, Object value) {
        if (value == null || value instanceof String) {
            return (String) value;
        }
        throw new RuntimeException("Unknown property value: " + value + " for: " + property);
    }

    private String convertString(MachineProperty property, Object value) {
        if (value instanceof String) {
            return (String) value;
        }
        throw new RuntimeException("Unknown property value: " + value + " for: " + property);
    }

    private String convertString(MachineAction action, Object value) {
        if (value == null || value instanceof String) {
            return (String) value;
        }
        throw new RuntimeException("Unknown action value: " + value + " for: " + action);
    }

    private int convertInt(MachineProperty property, Object value) {
        if (value instanceof String) {
            return Integer.parseInt((String) value);
        }
        if (value instanceof Number) {
            return ((Number) value).intValue();
        }
        throw new RuntimeException("Unknown property value: " + value + " for: " + property);
    }

    private boolean convertBoolean(MachineProperty property, Object value) {
        if (value instanceof Boolean) {
            return (Boolean) value;
        }
        throw new RuntimeException("Unknown property value: " + value + " for: " + property);
    }
}
