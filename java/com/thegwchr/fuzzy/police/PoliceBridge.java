package com.thegwchr.fuzzy.police;

public final class PoliceBridge {
    public static final int CMD_OPEN_MENU   = 1;
    public static final int CMD_TOGGLE_DUTY = 2;
    public static final int CMD_UP          = 3;
    public static final int CMD_DOWN        = 4;
    public static final int CMD_LEFT        = 5;
    public static final int CMD_RIGHT       = 6;
    public static final int CMD_ACCEPT      = 7;
    public static final int CMD_BACK        = 8;
    public static final int CMD_LB          = 9;
    public static final int CMD_RB          = 10;
    public static final int CMD_PULLOVER    = 11;
    public static final int CMD_INTERACT    = 12;
    public static final int CMD_SIREN       = 13;
    public static final int CMD_DISPATCH    = 14;
    public static final int CMD_BACKUP_MENU = 15;
    public static final int CMD_MDT         = 16;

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