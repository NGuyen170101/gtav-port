package com.thegwchr.fuzzy.police;

public final class PoliceBridge {
    public static final int CMD_OPEN_MENU       = 1;
    public static final int CMD_TOGGLE_DUTY     = 2;
    public static final int CMD_UP              = 3;
    public static final int CMD_DOWN            = 4;
    public static final int CMD_LEFT            = 5;
    public static final int CMD_RIGHT           = 6;
    public static final int CMD_ACCEPT          = 7;
    public static final int CMD_BACK            = 8;
    public static final int CMD_LB              = 9;
    public static final int CMD_RB              = 10;
    public static final int CMD_PULLOVER        = 11;
    public static final int CMD_INTERACT        = 12;
    public static final int CMD_SIREN           = 13;
    public static final int CMD_DISPATCH        = 14;
    public static final int CMD_BACKUP_MENU     = 15;
    public static final int CMD_MDT             = 16;

    // Realism Suite commands (20..39)
    public static final int CMD_REAL_IND_L      = 20;
    public static final int CMD_REAL_IND_R      = 21;
    public static final int CMD_REAL_HAZARD     = 22;
    public static final int CMD_REAL_CRUISE     = 23;
    public static final int CMD_REAL_REFUEL     = 24;
    public static final int CMD_REAL_WASH       = 25;
    public static final int CMD_REAL_RESCUE_GAS = 26;
    public static final int CMD_REAL_RESCUE_FIX = 27;
    public static final int CMD_REAL_CAM_LOCK   = 28;
    public static final int CMD_REAL_CAM_ANGLE  = 29;
    public static final int CMD_REAL_JOB_GRAB   = 30;
    public static final int CMD_REAL_JOB_DELIV  = 31;
    public static final int CMD_REAL_JOB_BOUNTY = 32;
    public static final int CMD_REAL_JOB_CANCEL = 33;
    public static final int CMD_REAL_CALL_115   = 34;
    public static final int CMD_REAL_CALL_114   = 35;
    public static final int CMD_REAL_BLACKOUT   = 36;
    public static final int CMD_REAL_WITNESS    = 37;
    public static final int CMD_REAL_FUEL_TOG   = 38;
    public static final int CMD_REAL_CRASH_TOG  = 39;
    public static final int CMD_REAL_CAM_PLUS   = 40;
    public static final int CMD_REAL_SPAWN_EVENT = 41;

    private static volatile boolean loaded = false;
    private static volatile String loadErr = null;

    public static void ensureLoaded() {
        if (!loaded) {
            try {
                System.loadLibrary("police_mod");
                loaded = true;
                loadErr = null;
            } catch (Throwable t) {
                loadErr = t.getClass().getSimpleName() + ": " + t.getMessage();
            }
        }
    }

    public static void send(int cmd) {
        ensureLoaded();
        if (loaded) {
            try { nativeCommand(cmd); } catch (Throwable t) { loadErr = t.getMessage(); }
        }
    }

    public static String status() {
        ensureLoaded();
        if (!loaded) return "LSPDNX|Duty:OFF|Veh:0|N:0|F:0|H:ERR " + loadErr;
        try { return nativeGetStatus(); } catch (Throwable t) { return "LSPDNX|Duty:OFF|Veh:0|N:0|F:0|H:ERR"; }
    }

    public static native void nativeCommand(int cmd);
    public static native String nativeGetStatus();
}