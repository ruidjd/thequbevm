/*
Copyright (C) Max Kastanas 2012
Copyright (C) Rhn 2026
 */
package com.max2idea.android.qube.machine;

import android.annotation.SuppressLint;
import android.content.ContentValues;
import android.content.Context;
import android.database.Cursor;
import android.database.sqlite.SQLiteDatabase;
import android.database.sqlite.SQLiteOpenHelper;
import android.util.Log;

import com.max2idea.android.qube.main.Config;
import java.text.SimpleDateFormat;

import java.util.ArrayList;
import java.util.Date;

/**
 * DAO implementation for storing our machines into an SQLite database
 */
public class MachineOpenHelper extends SQLiteOpenHelper implements IMachineDatabase, Machine.ChangeListener {
    private static final String TAG = "MachineOpenHelper";

    private static final String DATABASE_NAME = "QUBE";
    private static final String MACHINE_TABLE_NAME = "machines";

    private static class ColumnDef {
        final MachineProperty property;
        final String sqlType;

        ColumnDef(MachineProperty property, String sqlType) {
            this.property = property;
            this.sqlType = sqlType;
        }
    }

    // Active schema columns, synced automatically in onOpen
    private static final ColumnDef[] COLUMNS = new ColumnDef[]{
            new ColumnDef(MachineProperty.MACHINE_NAME, "TEXT"),
            new ColumnDef(MachineProperty.STATUS, "TEXT"),
            new ColumnDef(MachineProperty.LAST_UPDATED, "DATE"),
            new ColumnDef(MachineProperty.MACHINETYPE, "TEXT"),
            new ColumnDef(MachineProperty.CPU, "TEXT"),
            new ColumnDef(MachineProperty.CPUNUM, "INTEGER"),
            new ColumnDef(MachineProperty.MEMORY, "TEXT"),
            new ColumnDef(MachineProperty.BOOT_CONFIG, "TEXT"),
            new ColumnDef(MachineProperty.BOOT_MENU, "INTEGER"),
            new ColumnDef(MachineProperty.NETCONFIG, "TEXT"),
            new ColumnDef(MachineProperty.NICCONFIG, "TEXT"),
            new ColumnDef(MachineProperty.HOSTFWD, "TEXT"),
            new ColumnDef(MachineProperty.GUESTFWD, "TEXT"),
            new ColumnDef(MachineProperty.DNS, "TEXT"),
            new ColumnDef(MachineProperty.VGA, "TEXT"),
            new ColumnDef(MachineProperty.VIDEO_MEMORY, "INTEGER"),
            new ColumnDef(MachineProperty.SOUNDCARD, "TEXT"),
            new ColumnDef(MachineProperty.UI, "TEXT"),
            new ColumnDef(MachineProperty.MOUSE, "TEXT"),
            new ColumnDef(MachineProperty.KEYBOARD, "TEXT"),
            new ColumnDef(MachineProperty.DISABLE_FD_BOOT_CHK, "INTEGER"),
            new ColumnDef(MachineProperty.PRIO, "INTEGER"),
            new ColumnDef(MachineProperty.ENABLE_VENUS, "INTEGER"),
            new ColumnDef(MachineProperty.VENUS_HOST_MEM, "INTEGER"),
            new ColumnDef(MachineProperty.BIOS, "TEXT"),
            new ColumnDef(MachineProperty.BIOS_TYPE, "TEXT"),
            new ColumnDef(MachineProperty.BIOS_CODE, "TEXT"),
            new ColumnDef(MachineProperty.BIOS_VARS, "TEXT"),
            new ColumnDef(MachineProperty.VK_DRIVER, "TEXT"),
            new ColumnDef(MachineProperty.JIT_BUFFER, "INTEGER"),
            new ColumnDef(MachineProperty.HDA, "TEXT"),
            new ColumnDef(MachineProperty.HDB, "TEXT"),
            new ColumnDef(MachineProperty.HDA_INTERFACE, "TEXT"),
            new ColumnDef(MachineProperty.HDB_INTERFACE, "TEXT"),
            new ColumnDef(MachineProperty.USB, "TEXT"),
            new ColumnDef(MachineProperty.EXTRA_PARAMS, "TEXT")
    };

    private static MachineOpenHelper sInstance;
    private SQLiteDatabase db;

    private MachineOpenHelper(Context context) {
        // Fixed floor version, schema is synced by COLUMNS in onOpen
        super(context, DATABASE_NAME, null, 29);
        setWriteAheadLoggingEnabled(true);
        getDB();
    }

    public static MachineOpenHelper getInstance() {
        return sInstance;
    }

    public static synchronized void initialize(Context context) {
        if (sInstance == null) {
            sInstance = new MachineOpenHelper(context.getApplicationContext());
        }
    }

    private synchronized void getDB() {
        if (db == null)
            db = getWritableDatabase();
    }

    @Override
    public void onCreate(SQLiteDatabase db) {
        createTable(db, MACHINE_TABLE_NAME);
    }

    private void createTable(SQLiteDatabase db, String tableName) {
        StringBuilder sql = new StringBuilder();
        sql.append("CREATE TABLE IF NOT EXISTS ").append(tableName).append(" (");
        for (int i = 0; i < COLUMNS.length; i++) {
            if (i > 0) {
                sql.append(", ");
            }
            sql.append(COLUMNS[i].property.name()).append(" ").append(COLUMNS[i].sqlType);
        }
        sql.append(");");
        db.execSQL(sql.toString());
    }

    @Override
    public void onUpgrade(SQLiteDatabase db, int oldVersion, int newVersion) {
        // Schema sync runs in onOpen
    }

    @Override
    public void onDowngrade(SQLiteDatabase db, int oldVersion, int newVersion) {
        // Ignore version mismatch, schema sync runs in onOpen
    }

    @Override
    public void onOpen(SQLiteDatabase db) {
        super.onOpen(db);
        if (!db.isReadOnly()) {
            syncSchema(db);
        }
    }

    private boolean isDefinedColumn(String colName) {
        for (int i = 0; i < COLUMNS.length; i++) {
            if (COLUMNS[i].property.name().equals(colName)) {
                return true;
            }
        }
        return false;
    }

    // Sync table columns with COLUMNS so version bumps are never needed
    private void syncSchema(SQLiteDatabase db) {
        ArrayList<String> existing = new ArrayList<String>();
        Cursor cur = db.rawQuery("PRAGMA table_info(" + MACHINE_TABLE_NAME + ");", null);
        try {
            int nameIdx = cur.getColumnIndex("name");
            while (cur.moveToNext()) {
                if (nameIdx >= 0) {
                    existing.add(cur.getString(nameIdx));
                }
            }
        } finally {
            cur.close();
        }

        if (existing.isEmpty()) {
            onCreate(db);
            return;
        }

        boolean hasExtraColumns = false;
        for (int i = 0; i < existing.size(); i++) {
            if (!isDefinedColumn(existing.get(i))) {
                hasExtraColumns = true;
                break;
            }
        }

        if (hasExtraColumns) {
            rebuildTable(db, existing);
            return;
        }

        for (int i = 0; i < COLUMNS.length; i++) {
            String colName = COLUMNS[i].property.name();
            if (!existing.contains(colName)) {
                db.execSQL("ALTER TABLE " + MACHINE_TABLE_NAME
                        + " ADD COLUMN " + colName + " " + COLUMNS[i].sqlType + ";");
            }
        }
    }

    // Rebuild table to drop removed columns while keeping matching data
    private void rebuildTable(SQLiteDatabase db, ArrayList<String> existing) {
        String tempTable = MACHINE_TABLE_NAME + "_sync_tmp";
        StringBuilder commonCols = new StringBuilder();
        for (int i = 0; i < COLUMNS.length; i++) {
            String colName = COLUMNS[i].property.name();
            if (existing.contains(colName)) {
                if (commonCols.length() > 0) {
                    commonCols.append(", ");
                }
                commonCols.append(colName);
            }
        }

        db.beginTransaction();
        try {
            db.execSQL("DROP TABLE IF EXISTS " + tempTable + ";");
            createTable(db, tempTable);
            if (commonCols.length() > 0) {
                String cols = commonCols.toString();
                db.execSQL("INSERT INTO " + tempTable + " (" + cols + ") SELECT " + cols + " FROM " + MACHINE_TABLE_NAME + ";");
            }
            db.execSQL("DROP TABLE " + MACHINE_TABLE_NAME + ";");
            db.execSQL("ALTER TABLE " + tempTable + " RENAME TO " + MACHINE_TABLE_NAME + ";");
            db.setTransactionSuccessful();
        } finally {
            db.endTransaction();
        }
    }

    public synchronized int insertMachine(Machine machine) {
        int seqnum = -1;
        SQLiteDatabase db = getWritableDatabase();

        Log.d(TAG, "inserting machine: " + machine.getName());
        ContentValues stateValues = new ContentValues();
        stateValues.put(MachineProperty.MACHINE_NAME.name(), machine.getName()); //Legacy
        stateValues.put(MachineProperty.CPU.name(), machine.getCpu());
        stateValues.put(MachineProperty.CPUNUM.name(), machine.getCpuNum());
        stateValues.put(MachineProperty.MEMORY.name(), machine.getMemory());
        stateValues.put(MachineProperty.NETCONFIG.name(), machine.getNetwork());
        stateValues.put(MachineProperty.NICCONFIG.name(), machine.getNetworkCard());
        stateValues.put(MachineProperty.VGA.name(), machine.getVga());
        stateValues.put(MachineProperty.JIT_BUFFER.name(), machine.getJitBuffer());
        stateValues.put(MachineProperty.EXTRA_PARAMS.name(), machine.getExtraParams());
        stateValues.put(MachineProperty.DISABLE_FD_BOOT_CHK.name(), machine.getDisableFdBootChk());
        stateValues.put(MachineProperty.SOUNDCARD.name(), machine.getSoundCard());
        stateValues.put(MachineProperty.MACHINETYPE.name(), machine.getMachineType());
        stateValues.put(MachineProperty.HOSTFWD.name(), machine.getHostFwd());
        stateValues.put(MachineProperty.GUESTFWD.name(), machine.getGuestFwd());
        stateValues.put(MachineProperty.MOUSE.name(), machine.getMouse());
        stateValues.put(MachineProperty.PRIO.name(), machine.getPrio());
        stateValues.put(MachineProperty.BIOS_CODE.name(), machine.getBiosCode());
        stateValues.put(MachineProperty.BIOS_VARS.name(), machine.getBiosVars());
        stateValues.put(MachineProperty.DNS.name(), machine.getDns());
        stateValues.put(MachineProperty.HDA.name(), machine.getHdaImagePath());
        stateValues.put(MachineProperty.HDB.name(), machine.getHdbImagePath());
        stateValues.put(MachineProperty.HDA_INTERFACE.name(), machine.getHdaInterface());
        stateValues.put(MachineProperty.HDB_INTERFACE.name(), machine.getHdbInterface());
        stateValues.put(MachineProperty.USB.name(), machine.getUsbImagePath());

        @SuppressLint("SimpleDateFormat")
        SimpleDateFormat dateFormat = new SimpleDateFormat("yyyy-MM-dd HH:mm:ss");

        Date date = new Date();
        stateValues.put(MachineProperty.LAST_UPDATED.name(), dateFormat.format(date));
        stateValues.put(MachineProperty.STATUS.name(), Config.STATUS_CREATED);

        try {
            seqnum = (int) db.insertOrThrow(MACHINE_TABLE_NAME, null, stateValues);
        } catch (Exception e) {
            Log.w(TAG, "Error while Insert machine: " + e.getMessage());
            e.printStackTrace();
        }
        return seqnum;
    }

    public void updateMachineFieldAsync(final Machine machine, final MachineProperty property,
                                 final String value) {
        Thread t = new Thread(new Runnable() {
            public void run() {
                updateMachineField(machine, property, value);
            }
        });
        t.start();
    }

    public void updateMachineField(Machine machine, MachineProperty property, String value) {
        if (machine == null)
            return;
        ContentValues stateValues = new ContentValues();
        stateValues.put(property.name(), value);
        try {
            db.beginTransaction();
            db.update(MACHINE_TABLE_NAME, stateValues,
                    MachineProperty.MACHINE_NAME.name() + "=\"" + machine.getName() + "\" ",
                    null);
            db.setTransactionSuccessful();
        } catch (Exception e) {
            Log.w(TAG, "Error while Updating value: " + e.getMessage());
            if (Config.debug)
                e.printStackTrace();
        } finally {
            db.endTransaction();
        }
    }

    private String getStringCol(Cursor cur, MachineProperty prop) {
        int idx = cur.getColumnIndex(prop.name());
        if (idx < 0 || cur.isNull(idx)) {
            return null;
        }
        return cur.getString(idx);
    }

    private int getIntCol(Cursor cur, MachineProperty prop) {
        int idx = cur.getColumnIndex(prop.name());
        if (idx < 0 || cur.isNull(idx)) {
            return 0;
        }
        return cur.getInt(idx);
    }

    public Machine getMachine(String machine) {
        StringBuilder qry = new StringBuilder();
        qry.append("select ");
        for (int i = 0; i < COLUMNS.length; i++) {
            if (i > 0) {
                qry.append(", ");
            }
            qry.append(COLUMNS[i].property.name());
        }
        qry.append(" from ").append(MACHINE_TABLE_NAME)
                .append(" where ").append(MachineProperty.STATUS).append(" = ").append(Config.STATUS_CREATED)
                .append(" and ").append(MachineProperty.MACHINE_NAME).append("=\"").append(machine).append("\";");

        Machine myMachine = null;

        Cursor cur = db.rawQuery(qry.toString(), null);

        cur.moveToFirst();
        if (!cur.isAfterLast()) {
            String machinename = getStringCol(cur, MachineProperty.MACHINE_NAME);
            myMachine = new Machine(machinename, false);

            myMachine.setCpu(getStringCol(cur, MachineProperty.CPU));
            myMachine.setMemory(getIntCol(cur, MachineProperty.MEMORY));

            myMachine.setNetwork(getStringCol(cur, MachineProperty.NETCONFIG));
            myMachine.setNetworkCard(getStringCol(cur, MachineProperty.NICCONFIG));
            myMachine.setVga(getStringCol(cur, MachineProperty.VGA));
            myMachine.setJitBuffer(getIntCol(cur, MachineProperty.JIT_BUFFER));
            myMachine.setExtraParams(getStringCol(cur, MachineProperty.EXTRA_PARAMS));
            myMachine.setSoundCard(getStringCol(cur, MachineProperty.SOUNDCARD));
            myMachine.setCpuNum(getIntCol(cur, MachineProperty.CPUNUM));
            myMachine.setMachineType(getStringCol(cur, MachineProperty.MACHINETYPE));
            myMachine.setDisableFdBootChk(getIntCol(cur, MachineProperty.DISABLE_FD_BOOT_CHK));

            myMachine.setHostFwd(getStringCol(cur, MachineProperty.HOSTFWD));
            myMachine.setGuestFwd(getStringCol(cur, MachineProperty.GUESTFWD));
            myMachine.setMouse(getStringCol(cur, MachineProperty.MOUSE));
            myMachine.setPrio(getIntCol(cur, MachineProperty.PRIO));
            myMachine.setBiosCode(getStringCol(cur, MachineProperty.BIOS_CODE));
            myMachine.setBiosVars(getStringCol(cur, MachineProperty.BIOS_VARS));
            myMachine.setDns(getStringCol(cur, MachineProperty.DNS));
            myMachine.setHdaImagePath(getStringCol(cur, MachineProperty.HDA));
            myMachine.setHdbImagePath(getStringCol(cur, MachineProperty.HDB));
            myMachine.setHdaInterface(getStringCol(cur, MachineProperty.HDA_INTERFACE));
            myMachine.setHdbInterface(getStringCol(cur, MachineProperty.HDB_INTERFACE));
            myMachine.setUsbImagePath(getStringCol(cur, MachineProperty.USB));
        }
        cur.close();

        return myMachine;
    }

    public ArrayList<String> getMachineNames() {
        String qry = "select " + MachineProperty.MACHINE_NAME + " " + " from " + MACHINE_TABLE_NAME
                + " where " + MachineProperty.STATUS + " = " + Config.STATUS_CREATED + " order by 1; ";

        ArrayList<String> arrStr = new ArrayList<>();
        Cursor cur = db.rawQuery(qry, null);
        cur.moveToFirst();
        while (!cur.isAfterLast()) {
            String machinename = cur.getString(0);
            cur.moveToNext();
            arrStr.add(machinename);
        }
        cur.close();

        return arrStr;
    }

    public boolean deleteMachine(Machine machine) {
        int rowsAffected = 0;
        try {
            rowsAffected = db.delete(MACHINE_TABLE_NAME, MachineProperty.MACHINE_NAME + "=\"" + machine.getName() + "\"", null);
        } catch (Exception e) {
            Log.w(TAG, "Error while deleting VM: " + e.getMessage());
            if (Config.debug)
                e.printStackTrace();
        }

        boolean deleted = rowsAffected > 0;
        return deleted;
    }

    public synchronized boolean renameMachine(Machine machine, String newName) {
        if (machine == null || newName == null)
            return false;
        if (getMachine(newName) != null)
            return false;

        int rowsAffected = 0;
        try {
            ContentValues stateValues = new ContentValues();
            stateValues.put(MachineProperty.MACHINE_NAME.name(), newName);
            db.beginTransaction();
            rowsAffected = db.update(MACHINE_TABLE_NAME, stateValues,
                    MachineProperty.MACHINE_NAME.name() + "=\"" + machine.getName() + "\" ",
                    null);
            db.setTransactionSuccessful();
        } catch (Exception e) {
            Log.w(TAG, "Error while renaming VM: " + e.getMessage());
            if (Config.debug)
                e.printStackTrace();
        } finally {
            db.endTransaction();
        }

        boolean renamed = rowsAffected > 0;
        if (renamed)
            machine.setName(newName);
        return renamed;
    }


    @Override
    public void onMachineChanged(Machine machine, MachineProperty property, Object value) {
        switch(property) {
            case OTHER:
                return;
        }
        if(value instanceof Integer)
            updateMachineField(machine, property, ((int) value)+"");
        else
            updateMachineField(machine, property, (String) value);

    }
}
