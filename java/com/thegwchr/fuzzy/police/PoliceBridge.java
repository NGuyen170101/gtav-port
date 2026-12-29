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

    public static void ensureLoaded() {
        if (!loaded) {
            try {
                System.loadLibrary("police_mod");
                loaded = true;
            } catch (Throwable ignored) {
            }
        }
    }

    public static void send(int cmd) {
        ensureLoaded();
        if (loaded) {
            nativeCommand(cmd);
        }
    }

    public static String status() {
        ensureLoaded();
        return loaded ? nativeGetStatus() : "Not loaded";
    }

    public static native void nativeCommand(int cmd);
    public static native String nativeGetStatus();
}
