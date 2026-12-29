package com.thegwchr.fuzzy.police;

public final class PoliceBridge {
    public static final int CMD_TOGGLE_DUTY      = 1;
    public static final int CMD_DISPATCH_CALLOUT = 2;
    public static final int CMD_TRAFFIC_STOP     = 3;
    public static final int CMD_ARREST_CUFF      = 4;
    public static final int CMD_ESCORT_VEHICLE   = 5;
    public static final int CMD_CALL_BACKUP      = 6;
    public static final int CMD_CLEAR_CALLOUT    = 7;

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
            try {
                nativeCommand(cmd);
            } catch (Throwable t) {
                loadErr = t.getClass().getSimpleName() + ": " + t.getMessage();
            }
        }
    }

    public static String status() {
        ensureLoaded();
        if (!loaded) {
            return "ERR: " + (loadErr != null ? loadErr : "lib not loaded");
        }
        try {
            return nativeGetStatus();
        } catch (Throwable t) {
            return "ERR: " + t.getClass().getSimpleName() + ": " + t.getMessage();
        }
    }

    public static native void nativeCommand(int cmd);
    public static native String nativeGetStatus();
}