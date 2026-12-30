package com.thegwchr.fuzzy.police;

public final class PoliceBridge {
    public static final int CMD_TOGGLE_DUTY      = 1;
    public static final int CMD_DISPATCH_CALLOUT = 2;
    public static final int CMD_TRAFFIC_STOP     = 3;
    public static final int CMD_ARREST_CUFF      = 4;
    public static final int CMD_ESCORT_VEHICLE   = 5;
    public static final int CMD_CALL_BACKUP      = 6;
    public static final int CMD_CLEAR_OR_TICKET  = 7;
    public static final int CMD_TOGGLE_AUTO      = 8;
    public static final int CMD_RADAR_ALPR       = 9;
    public static final int CMD_ID_FRISK         = 10;
    public static final int CMD_TRANSPORT        = 11;
    public static final int CMD_SPIKE_STRIP      = 12;
    public static final int CMD_CALL_SWAT        = 13;
    public static final int CMD_CYCLE_CAR        = 14;
    public static final int CMD_CYCLE_UNIFORM    = 15;
    public static final int CMD_K9_TOGGLE        = 16;
    public static final int CMD_K9_ATTACK        = 17;
    public static final int CMD_K9_SNIFF         = 18;
    public static final int CMD_AIR1_HELI        = 19;
    public static final int CMD_ROADBLOCK        = 20;
    public static final int CMD_EMS_TOW          = 21;
    public static final int CMD_FIX_CAR          = 22;
    public static final int CMD_CLEAN_SCENE      = 23;
    public static final int CMD_SET_DUTY_LSPD_M  = 24;
    public static final int CMD_SET_DUTY_LSPD_F  = 25;
    public static final int CMD_SET_DUTY_SHER_M  = 26;
    public static final int CMD_SET_DUTY_SHER_F  = 27;
    public static final int CMD_SET_DUTY_HWAY    = 28;
    public static final int CMD_SET_DUTY_SWAT    = 29;
    public static final int CMD_OFF_DUTY         = 30;
    public static final int CMD_STEP_OUT         = 31;
    public static final int CMD_KNEEL_SURRENDER  = 32;
    public static final int CMD_CODE2_SIREN      = 33;
    public static final int CMD_AIRHORN          = 34;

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
        if (!loaded) return "[Cadet] Duty:OFF | Auto:OFF | Bat:0 | Phat:0\nERR: " + loadErr;
        try { return nativeGetStatus(); } catch (Throwable t) { return "[Cadet] Duty:OFF\nERR: " + t.getMessage(); }
    }

    public static native void nativeCommand(int cmd);
    public static native String nativeGetStatus();
}