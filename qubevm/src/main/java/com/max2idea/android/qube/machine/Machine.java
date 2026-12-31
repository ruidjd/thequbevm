/*
Copyright (C) Max Kastanas 2012
Copyright (C) Rhn 2026
 */
package com.max2idea.android.qube.machine;

import com.max2idea.android.qube.main.Config;

import java.util.HashSet;
import java.util.Set;

/**
 * Class holds the machine properties and notifies registered change listeners.
 */
public class Machine {
    private static String TAG = "Machine";
    private final Set<ChangeListener> changeListeners = new HashSet<>();

    private String name;
    // System / Board
    private String extraParams;
    private int jitBuffer = 0; // JIT buffer in MB, 0 uses the engine default
    private String machineType;
    private String cpu = Config.DEFAULT;
    private int cpuNum = 1;
    private int memory = 64;
    private int prio;
    private int disableFdBootChk = 0;
    // Input
    private String mouse = "ps2";
    // Storage
    private String defaultDiskCache = "default";
    private String defaultInterfaceType = "nvme";
    private String hdaImagePath;
    private String hdbImagePath;
    private String hdaInterface = "nvme";
    private String hdbInterface = "nvme";
    private String usbImagePath;
    // Default Settings
    private String biosCode;
    private String biosVars;
    // net
    private String network = null;
    private String networkCard = "e1000";
    private String dns = Config.defaultDNSServer;
    private String guestFwd;
    private String hostFwd;
    //display
    private String vga = "std";
    //sound
    private String soundCard = null;
    //extra params

    public Machine(String name, boolean loadDefaults) {
        this.name = name;
        if (loadDefaults) {
            setDefaults();
        }
    }

    public String getName() {
        return name;
    }

    void setName(String name) {
        this.name = name;
    }

    public String getExtraParams() {
        return extraParams;
    }

    void setExtraParams(String extraParams) {
        if (this.extraParams == null || !this.extraParams.equals(extraParams)) {
            this.extraParams = extraParams;
            notifyChanged(MachineProperty.EXTRA_PARAMS, extraParams);
        }
    }

    public int getJitBuffer() {
        return jitBuffer;
    }

    void setJitBuffer(int jitBuffer) {
        if (this.jitBuffer != jitBuffer) {
            this.jitBuffer = jitBuffer;
            notifyChanged(MachineProperty.JIT_BUFFER, jitBuffer);
        }
    }

    public String getMachineType() {
        return machineType;
    }

    void setMachineType(String machineType) {
        if (this.machineType == null || !this.machineType.equals(machineType)) {
            this.machineType = machineType;
            notifyChanged(MachineProperty.MACHINETYPE, machineType);
        }
    }

    public String getCpu() {
        return cpu;
    }

    void setCpu(String cpu) {
        if (!this.cpu.equals(cpu)) {
            this.cpu = cpu;
            notifyChanged(MachineProperty.CPU, cpu);
        }
    }

    public int getCpuNum() {
        return cpuNum;
    }

    void setCpuNum(int cpuNum) {
        if (this.cpuNum != cpuNum) {
            this.cpuNum = cpuNum;
            notifyChanged(MachineProperty.CPUNUM, cpuNum);
        }
    }

    public int getMemory() {
        return memory;
    }

    void setMemory(int memory) {
        if (this.memory != memory) {
            this.memory = memory;
            notifyChanged(MachineProperty.MEMORY, memory);
        }
    }

    public int getPrio() {
        return prio;
    }

    void setPrio(int prio) {
        if (this.prio != prio) {
            this.prio = prio;
            notifyChanged(MachineProperty.PRIO, prio);
        }
    }

    public int getDisableFdBootChk() {
        return disableFdBootChk;
    }

    void setDisableFdBootChk(int disableFdBootChk) {
        if (this.disableFdBootChk != disableFdBootChk) {
            this.disableFdBootChk = disableFdBootChk;
            notifyChanged(MachineProperty.DISABLE_FD_BOOT_CHK, disableFdBootChk);
        }

    }

    public String getDefaultInterfaceType() {
        return defaultInterfaceType;
    }

    void setDefaultInterfaceType(String defaultInterfaceType) {
        this.defaultInterfaceType = defaultInterfaceType;
    }

    public String getBiosCode() {
        return biosCode;
    }

    void setBiosCode(String biosCode) {
        if (this.biosCode == null || !this.biosCode.equals(biosCode)) {
            this.biosCode = biosCode;
            notifyChanged(MachineProperty.BIOS_CODE, biosCode);
        }
    }

    public String getBiosVars() {
        return biosVars;
    }

    void setBiosVars(String biosVars) {
        if (this.biosVars == null || !this.biosVars.equals(biosVars)) {
            this.biosVars = biosVars;
            notifyChanged(MachineProperty.BIOS_VARS, biosVars);
        }
    }

    public String getNetwork() {
        return network;
    }

    void setNetwork(String network) {
        if (this.network == null || !this.network.equals(network)) {
            this.network = network;
            notifyChanged(MachineProperty.NETCONFIG, network);
        }

    }

    public String getNetworkCard() {
        return networkCard;
    }

    void setNetworkCard(String networkCard) {
        if (this.networkCard == null || !this.networkCard.equals(networkCard)) {
            this.networkCard = networkCard;
            notifyChanged(MachineProperty.NICCONFIG, networkCard);
        }

    }

    public String getGuestFwd() {
        return guestFwd;
    }

    void setGuestFwd(String guestFwd) {
        if (this.guestFwd == null || !this.guestFwd.equals(guestFwd)) {
            this.guestFwd = guestFwd;
            notifyChanged(MachineProperty.GUESTFWD, guestFwd);
        }

    }

    public String getHostFwd() {
        return hostFwd;
    }

    void setHostFwd(String hostFwd) {
        if (this.hostFwd == null || !this.hostFwd.equals(hostFwd)) {
            this.hostFwd = hostFwd;
            notifyChanged(MachineProperty.HOSTFWD, hostFwd);
        }

    }

    public String getVga() {
        return vga;
    }

    void setVga(String vga) {
        if (this.vga == null || !this.vga.equals(vga)) {
            this.vga = vga;
            notifyChanged(MachineProperty.VGA, vga);
        }

    }

    public String getDefaultDiskCache() {
        return defaultDiskCache;
    }

    public String getHdaImagePath() {
        return hdaImagePath;
    }

    public void setHdaImagePath(String hdaImagePath) {
        if ((this.hdaImagePath == null && hdaImagePath != null)
                || (this.hdaImagePath != null && !this.hdaImagePath.equals(hdaImagePath))) {
            this.hdaImagePath = hdaImagePath;
            notifyChanged(MachineProperty.HDA, hdaImagePath);
        }
    }

    public String getHdbImagePath() {
        return hdbImagePath;
    }

    public void setHdbImagePath(String hdbImagePath) {
        if ((this.hdbImagePath == null && hdbImagePath != null)
                || (this.hdbImagePath != null && !this.hdbImagePath.equals(hdbImagePath))) {
            this.hdbImagePath = hdbImagePath;
            notifyChanged(MachineProperty.HDB, hdbImagePath);
        }
    }

    public String getHdaInterface() {
        if (hdaInterface == null || hdaInterface.isEmpty()) {
            return "nvme";
        }
        return hdaInterface;
    }

    public void setHdaInterface(String hdaInterface) {
        if ((this.hdaInterface == null && hdaInterface != null)
                || (this.hdaInterface != null && !this.hdaInterface.equals(hdaInterface))) {
            this.hdaInterface = hdaInterface;
            notifyChanged(MachineProperty.HDA_INTERFACE, hdaInterface);
        }
    }

    public String getHdbInterface() {
        if (hdbInterface == null || hdbInterface.isEmpty()) {
            return "nvme";
        }
        return hdbInterface;
    }

    public void setHdbInterface(String hdbInterface) {
        if ((this.hdbInterface == null && hdbInterface != null)
                || (this.hdbInterface != null && !this.hdbInterface.equals(hdbInterface))) {
            this.hdbInterface = hdbInterface;
            notifyChanged(MachineProperty.HDB_INTERFACE, hdbInterface);
        }
    }

    public String getUsbImagePath() {
        return usbImagePath;
    }

    public void setUsbImagePath(String usbImagePath) {
        if ((this.usbImagePath == null && usbImagePath != null)
                || (this.usbImagePath != null && !this.usbImagePath.equals(usbImagePath))) {
            this.usbImagePath = usbImagePath;
            notifyChanged(MachineProperty.USB, usbImagePath);
        }
    }

    public boolean hasRemovableDevices() {
        return usbImagePath != null && !usbImagePath.isEmpty();
    }

    // nographic means headless, so no display, no QGE
    public static boolean isNoGraphic(String vga) {
        return "nographic".equals(vga);
    }

    void setDefaults() {
        resetBoardDefaults();
    }

    public void resetBoardDefaults() {
        setMachineType("virt");
        setCpu("cortex-a76");
        setVga("ramfb");
        setMouse("usb-tablet");
        // Overriding interfaces because we change that in setDefaults
        setDefaultInterfaceType("nvme");
    }

    public String getSoundCard() {
        return soundCard;
    }

    void setSoundCard(String soundCard) {
        if (this.soundCard == null || !this.soundCard.equals(soundCard)) {
            this.soundCard = soundCard;
            notifyChanged(MachineProperty.SOUNDCARD, soundCard);
        }
    }

    public String getMouse() {
        return mouse;
    }

    void setMouse(String mouse) {
        if (this.mouse == null || !this.mouse.equals(mouse)) {
            this.mouse = mouse;
            notifyChanged(MachineProperty.MOUSE, mouse);
        }
    }

    public String getDns() {
        return dns;
    }

    void setDns(String dns) {
        if (this.dns == null || !this.dns.equals(dns)) {
            this.dns = dns;
            notifyChanged(MachineProperty.DNS, dns);
        }
    }

    public void addChangeListener(ChangeListener listener) {
        changeListeners.add(listener);
    }

    public void removeChangeListener(ChangeListener listener) {
        changeListeners.remove(listener);
    }

    private void notifyChanged(MachineProperty property, Object value) {
        for (ChangeListener listener : new HashSet<>(changeListeners)) {
            listener.onMachineChanged(this, property, value);
        }
    }

    public interface ChangeListener {
        void onMachineChanged(Machine machine, MachineProperty property, Object value);
    }

    public enum FileType {
        FDA, FDB, USB,
        HDA, HDB, HDC, HDD, SHARED_DIR,
        BIOS, BIOS_CODE, BIOS_VARS, VK_DRIVER,
        IMAGE_DIR, LOG_DIR
    }

}
