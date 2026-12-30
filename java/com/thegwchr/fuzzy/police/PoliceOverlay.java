package com.thegwchr.fuzzy.police;

import android.content.Context;
import android.graphics.Color;
import android.graphics.PixelFormat;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.os.Handler;
import android.os.Looper;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowManager;
import android.widget.LinearLayout;
import android.widget.TextView;

public final class PoliceOverlay {
    public static volatile String lastError = null;
    private static final Handler MAIN = new Handler(Looper.getMainLooper());
    private static WindowManager wm;
    private static WindowManager.LayoutParams savedSrcLp;
    private static Context appCtx;

    private static LinearLayout badgeRoot;
    private static WindowManager.LayoutParams badgeLp;
    private static TextView badgeCodeTv;

    private static LinearLayout panelRoot;
    private static WindowManager.LayoutParams panelLp;
    private static TextView statusTv;

    // Slim Smart Context Action Bar (optimized for 20:9 120Hz)
    private static LinearLayout smartBar;
    private static WindowManager.LayoutParams smartLp;
    private static String lastSmartMode = "";
    private static String lastStatusRaw = "";
    private static boolean smartHidden = false;

    private static boolean panelOpen = false;
    private static boolean attached = false;

    private static int dp(Context c, float v) {
        return Math.round(TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, v, c.getResources().getDisplayMetrics()));
    }

    private static GradientDrawable pill(int fill, int stroke, float strokeDp, float radDp, Context c) {
        GradientDrawable d = new GradientDrawable();
        d.setColor(fill);
        d.setCornerRadius(dp(c, radDp));
        if (stroke != 0 && strokeDp > 0f) d.setStroke(Math.max(1, dp(c, strokeDp)), stroke);
        return d;
    }

    private static WindowManager.LayoutParams applySrcWindow(WindowManager.LayoutParams lp) {
        if (savedSrcLp != null) {
            lp.type = savedSrcLp.type;
            if (savedSrcLp.token != null) lp.token = savedSrcLp.token;
        }
        return lp;
    }

    public static void attach(final Context ctx, final WindowManager.LayoutParams srcLp) {
        if (srcLp != null) savedSrcLp = srcLp;
        attach(ctx);
    }

    public static void attach(final Context ctx) {
        if (ctx == null) return;
        MAIN.post(new Runnable() {
            @Override public void run() {
                if (attached) return;
                try {
                    appCtx = ctx;
                    wm = (WindowManager) ctx.getSystemService(Context.WINDOW_SERVICE);
                    if (wm == null) { lastError = "WindowManager null"; return; }

                    // 1) Compact LSPD Badge (tap: control pad, long-press: hide/show smart bar)
                    badgeRoot = new LinearLayout(ctx);
                    badgeRoot.setOrientation(LinearLayout.VERTICAL);
                    badgeRoot.setGravity(Gravity.CENTER);

                    TextView shield = new TextView(ctx);
                    shield.setText("★");
                    shield.setTextColor(0xFFFFFFFF);
                    shield.setTextSize(TypedValue.COMPLEX_UNIT_SP, 17);
                    shield.setIncludeFontPadding(false);
                    shield.setGravity(Gravity.CENTER);
                    shield.setBackground(pill(0xCC0A1324, 0xCC38BDF8, 1.0f, 19, ctx));
                    badgeRoot.addView(shield, new LinearLayout.LayoutParams(dp(ctx, 38), dp(ctx, 38)));

                    badgeCodeTv = new TextView(ctx);
                    badgeCodeTv.setText("10-7");
                    badgeCodeTv.setTextColor(0xFFFFFFFF);
                    badgeCodeTv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 9.5f);
                    badgeCodeTv.setTypeface(Typeface.DEFAULT_BOLD);
                    badgeCodeTv.setIncludeFontPadding(false);
                    badgeCodeTv.setGravity(Gravity.CENTER);
                    badgeRoot.addView(badgeCodeTv);

                    badgeRoot.setOnClickListener(new View.OnClickListener() {
                        @Override public void onClick(View v) { togglePanel(); }
                    });
                    badgeRoot.setOnLongClickListener(new View.OnLongClickListener() {
                        @Override public boolean onLongClick(View v) {
                            smartHidden = !smartHidden;
                            if (smartBar != null) {
                                smartBar.setVisibility(smartHidden ? View.GONE : View.VISIBLE);
                            }
                            return true;
                        }
                    });

                    badgeLp = new WindowManager.LayoutParams(
                        WindowManager.LayoutParams.WRAP_CONTENT,
                        WindowManager.LayoutParams.WRAP_CONTENT,
                        WindowManager.LayoutParams.TYPE_APPLICATION_OVERLAY,
                        WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE | WindowManager.LayoutParams.FLAG_LAYOUT_NO_LIMITS,
                        PixelFormat.TRANSLUCENT
                    );
                    badgeLp.gravity = Gravity.TOP | Gravity.START;
                    badgeLp.x = dp(ctx, 8);
                    badgeLp.y = dp(ctx, 60);
                    wm.addView(badgeRoot, applySrcWindow(badgeLp));

                    // 2) Ultra-Slim Glass Smart Action Bar (single-line, sits cleanly above Speed Radar)
                    smartBar = new LinearLayout(ctx);
                    smartBar.setOrientation(LinearLayout.HORIZONTAL);
                    smartBar.setGravity(Gravity.CENTER_VERTICAL);
                    smartBar.setPadding(dp(ctx, 4), dp(ctx, 3), dp(ctx, 4), dp(ctx, 3));
                    smartBar.setBackground(pill(0x9608101E, 0x4460A5FA, 0.8f, 15, ctx));

                    smartLp = new WindowManager.LayoutParams(
                        WindowManager.LayoutParams.WRAP_CONTENT,
                        WindowManager.LayoutParams.WRAP_CONTENT,
                        WindowManager.LayoutParams.TYPE_APPLICATION_OVERLAY,
                        WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE | WindowManager.LayoutParams.FLAG_LAYOUT_NO_LIMITS,
                        PixelFormat.TRANSLUCENT
                    );
                    smartLp.gravity = Gravity.BOTTOM | Gravity.CENTER_HORIZONTAL;
                    smartLp.x = 0;
                    smartLp.y = dp(ctx, 20);
                    wm.addView(smartBar, applySrcWindow(smartLp));

                    // 3) Compact Vietnamese Control Pad (right side)
                    panelRoot = new LinearLayout(ctx);
                    panelRoot.setOrientation(LinearLayout.VERTICAL);
                    panelRoot.setPadding(dp(ctx, 7), dp(ctx, 7), dp(ctx, 7), dp(ctx, 7));
                    panelRoot.setBackground(pill(0xCC07101E, 0x883B82F6, 1.0f, 14, ctx));
                    panelRoot.setVisibility(View.GONE);

                    TextView title = new TextView(ctx);
                    title.setText("LSPD · ĐIỀU KHIỂN");
                    title.setTextColor(0xFF60A5FA);
                    title.setTextSize(TypedValue.COMPLEX_UNIT_SP, 10.5f);
                    title.setTypeface(Typeface.DEFAULT_BOLD);
                    title.setGravity(Gravity.CENTER);
                    panelRoot.addView(title);

                    statusTv = new TextView(ctx);
                    statusTv.setText("Đang kết nối LSPDNX...");
                    statusTv.setTextColor(0xFFCBD5E1);
                    statusTv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 9f);
                    statusTv.setGravity(Gravity.CENTER);
                    statusTv.setPadding(0, dp(ctx, 2), 0, dp(ctx, 5));
                    panelRoot.addView(statusTv);

                    addRow(ctx,
                        makeBtn(ctx, "★ MENU LSPD", 0xDD1D4ED8, PoliceBridge.CMD_OPEN_MENU),
                        makeBtn(ctx, "🚔 CHI VIỆN", 0xDD7C3AED, PoliceBridge.CMD_BACKUP_MENU)
                    );
                    addRow(ctx,
                        makeBtn(ctx, "◀ TAB", 0xDD1E293B, PoliceBridge.CMD_LB),
                        makeBtn(ctx, "▲ LÊN", 0xDD334155, PoliceBridge.CMD_UP),
                        makeBtn(ctx, "TAB ▶", 0xDD1E293B, PoliceBridge.CMD_RB)
                    );
                    addRow(ctx,
                        makeBtn(ctx, "◀ TRÁI", 0xDD334155, PoliceBridge.CMD_LEFT),
                        makeBtn(ctx, "✓ CHỌN", 0xDD16A34A, PoliceBridge.CMD_ACCEPT),
                        makeBtn(ctx, "PHẢI ▶", 0xDD334155, PoliceBridge.CMD_RIGHT)
                    );
                    addRow(ctx,
                        makeBtn(ctx, "✕ LÙI", 0xDDDC2626, PoliceBridge.CMD_BACK),
                        makeBtn(ctx, "▼ XUỐNG", 0xDD334155, PoliceBridge.CMD_DOWN),
                        makeBtn(ctx, "ẨN BẢNG", 0xDD475569, -1)
                    );
                    addRow(ctx,
                        makeBtn(ctx, "🚨 DỪNG XE", 0xDDB91C1C, PoliceBridge.CMD_PULLOVER),
                        makeBtn(ctx, "✋ TƯƠNG TÁC", 0xDD0369A1, PoliceBridge.CMD_INTERACT)
                    );
                    addRow(ctx,
                        makeBtn(ctx, "🔦 ĐÈN / MENU", 0xDDD97706, PoliceBridge.CMD_SIREN),
                        makeBtn(ctx, "📢 CÒI / VỤ VIỆC", 0xDD4338CA, PoliceBridge.CMD_DISPATCH)
                    );
                    addRow(ctx,
                        makeBtn(ctx, "💻 MDT", 0xDD0F766E, PoliceBridge.CMD_MDT),
                        makeBtn(ctx, "👁 ẨN/HIỆN THANH", 0xDD334155, -6)
                    );

                    panelLp = new WindowManager.LayoutParams(
                        dp(ctx, 210),
                        WindowManager.LayoutParams.WRAP_CONTENT,
                        WindowManager.LayoutParams.TYPE_APPLICATION_OVERLAY,
                        WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE | WindowManager.LayoutParams.FLAG_LAYOUT_NO_LIMITS,
                        PixelFormat.TRANSLUCENT
                    );
                    panelLp.gravity = Gravity.CENTER_VERTICAL | Gravity.END;
                    panelLp.x = dp(ctx, 8);
                    panelLp.y = 0;
                    wm.addView(panelRoot, applySrcWindow(panelLp));

                    attached = true;
                    lastError = null;
                    rebuildSmartBar("OFF_FOOT");
                    startStatusLoop();
                } catch (Throwable t) {
                    lastError = t.getClass().getSimpleName() + ": " + t.getMessage();
                }
            }
        });
    }

    private static void addSmartChip(Context c, String label, int bg, final int cmd) {
        TextView b = new TextView(c);
        b.setText(label);
        b.setTextColor(Color.WHITE);
        b.setTextSize(TypedValue.COMPLEX_UNIT_SP, 9.5f);
        b.setTypeface(Typeface.DEFAULT_BOLD);
        b.setSingleLine(true);
        b.setMaxLines(1);
        b.setIncludeFontPadding(false);
        b.setGravity(Gravity.CENTER);
        b.setPadding(dp(c, 8), dp(c, 4), dp(c, 8), dp(c, 4));
        b.setBackground(pill(bg, 0x44FFFFFF, 0.6f, 11, c));
        b.setOnClickListener(new View.OnClickListener() {
            @Override public void onClick(View v) {
                if (cmd == -2) {
                    PoliceBridge.send(PoliceBridge.CMD_OPEN_MENU);
                    if (!panelOpen) togglePanel();
                } else if (cmd == -3) {
                    PoliceBridge.send(PoliceBridge.CMD_INTERACT);
                    if (!panelOpen) togglePanel();
                } else if (cmd == -4) {
                    PoliceBridge.send(PoliceBridge.CMD_BACKUP_MENU);
                    if (!panelOpen) togglePanel();
                } else if (cmd == -5) {
                    PoliceBridge.send(PoliceBridge.CMD_MDT);
                    if (!panelOpen) togglePanel();
                } else {
                    PoliceBridge.send(cmd);
                }
                lastStatusRaw = "";
                refreshStatusNow();
            }
        });
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        if (smartBar.getChildCount() > 0) lp.leftMargin = dp(c, 4);
        smartBar.addView(b, lp);
    }

    private static void rebuildSmartBar(String mode) {
        if (smartBar == null || appCtx == null || mode.equals(lastSmartMode)) return;
        lastSmartMode = mode;
        smartBar.removeAllViews();
        if ("LOCKER".equals(mode)) {
            addSmartChip(appCtx, "Tủ Đồ / Vào Ca", 0xDD16A34A, -3);
            addSmartChip(appCtx, "Menu", 0xDD1D4ED8, -2);
        } else if ("GARAGE".equals(mode)) {
            addSmartChip(appCtx, "Lấy Xe Tuần Tra", 0xDD16A34A, -3);
            addSmartChip(appCtx, "Menu", 0xDD1D4ED8, -2);
        } else if ("CALLOUT".equals(mode)) {
            addSmartChip(appCtx, "Nhận Vụ Việc", 0xDD16A34A, PoliceBridge.CMD_DISPATCH);
            addSmartChip(appCtx, "Chi Viện", 0xDD7C3AED, -4);
            addSmartChip(appCtx, "Menu", 0xDD1D4ED8, -2);
        } else if ("ON_CAR".equals(mode)) {
            addSmartChip(appCtx, "Dừng Xe", 0xDDB91C1C, PoliceBridge.CMD_PULLOVER);
            addSmartChip(appCtx, "Đèn", 0xDDD97706, PoliceBridge.CMD_SIREN);
            addSmartChip(appCtx, "Còi", 0xDD4338CA, PoliceBridge.CMD_DISPATCH);
            addSmartChip(appCtx, "MDT", 0xDD0F766E, -5);
            addSmartChip(appCtx, "Chi Viện", 0xDD7C3AED, -4);
        } else if ("ON_FOOT".equals(mode)) {
            addSmartChip(appCtx, "Tương Tác", 0xDD0369A1, -3);
            addSmartChip(appCtx, "Dừng Xe", 0xDDD97706, PoliceBridge.CMD_SIREN);
            addSmartChip(appCtx, "Chi Viện", 0xDD7C3AED, -4);
            addSmartChip(appCtx, "Menu", 0xDD1D4ED8, -2);
        } else {
            addSmartChip(appCtx, "Tương Tác", 0xDD0369A1, -3);
            addSmartChip(appCtx, "Menu LSPD", 0xDD1D4ED8, -2);
        }
        try {
            if (wm != null && smartLp != null) {
                smartLp.width = WindowManager.LayoutParams.WRAP_CONTENT;
                smartLp.height = WindowManager.LayoutParams.WRAP_CONTENT;
                wm.updateViewLayout(smartBar, smartLp);
            }
        } catch (Throwable ignored) {}
    }

    private static void addRow(Context c, View... views) {
        LinearLayout row = new LinearLayout(c);
        row.setOrientation(LinearLayout.HORIZONTAL);
        LinearLayout.LayoutParams rlp = new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        rlp.bottomMargin = dp(c, 3.5f);
        for (int i = 0; i < views.length; i++) {
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, dp(c, 29), 1f);
            if (i > 0) lp.leftMargin = dp(c, 3.5f);
            row.addView(views[i], lp);
        }
        panelRoot.addView(row, rlp);
    }

    private static TextView makeBtn(Context c, String label, int bg, final int cmd) {
        TextView b = new TextView(c);
        b.setText(label);
        b.setTextColor(Color.WHITE);
        b.setTextSize(TypedValue.COMPLEX_UNIT_SP, 9f);
        b.setTypeface(Typeface.DEFAULT_BOLD);
        b.setSingleLine(true);
        b.setMaxLines(1);
        b.setIncludeFontPadding(false);
        b.setGravity(Gravity.CENTER);
        b.setBackground(pill(bg, 0x44FFFFFF, 0.6f, 7, c));
        b.setOnClickListener(new View.OnClickListener() {
            @Override public void onClick(View v) {
                if (cmd == -1) togglePanel();
                else if (cmd == -6) {
                    smartHidden = !smartHidden;
                    if (smartBar != null) smartBar.setVisibility(smartHidden ? View.GONE : View.VISIBLE);
                } else {
                    PoliceBridge.send(cmd);
                    lastStatusRaw = "";
                    refreshStatusNow();
                }
            }
        });
        return b;
    }

    public static void toggleOrAttach(final Context ctx, final View anchor) {
        if (anchor != null) {
            try {
                ViewGroup.LayoutParams rlp = anchor.getRootView().getLayoutParams();
                if (rlp instanceof WindowManager.LayoutParams) {
                    savedSrcLp = (WindowManager.LayoutParams) rlp;
                }
            } catch (Throwable ignored) {}
        }
        toggleOrAttach(ctx);
    }

    public static void toggleOrAttach(final Context ctx) {
        if (!attached) attach(ctx);
        MAIN.postDelayed(new Runnable() {
            @Override public void run() { if (attached) togglePanel(); }
        }, 120);
    }

    private static void togglePanel() {
        if (panelRoot == null) return;
        panelOpen = !panelOpen;
        panelRoot.setVisibility(panelOpen ? View.VISIBLE : View.GONE);
        if (panelOpen) {
            lastStatusRaw = "";
            refreshStatusNow();
        }
    }

    private static void refreshStatusNow() {
        if (!attached) return;
        String st = PoliceBridge.status();
        if (st == null || st.equals(lastStatusRaw)) return;
        lastStatusRaw = st;

        boolean on = st.contains("Duty:ON");
        boolean inVeh = st.contains("Veh:1");
        String hint = "";
        int hi = st.indexOf("|H:");
        if (hi >= 0) hint = st.substring(hi + 3);

        if (badgeCodeTv != null) {
            badgeCodeTv.setText(on ? "10-8" : "10-7");
            badgeCodeTv.setTextColor(on ? 0xFF4ADE80 : 0xFFFFFFFF);
        }
        if (statusTv != null && panelOpen) {
            String line = (on ? "ĐANG TRỰC (10-8)" : "NGHỈ CA (10-7)") + (inVeh ? " · TRÊN XE" : " · ĐI BỘ");
            if (hint.length() > 0) line += "\n" + hint;
            statusTv.setText(line);
        }

        String mode;
        String hLow = hint.toLowerCase();
        if (hLow.contains("tu do") || hLow.contains("duty")) mode = "LOCKER";
        else if (hLow.contains("bai xe") || hLow.contains("garage")) mode = "GARAGE";
        else if (hLow.contains("callout") || hLow.contains("accept") || hLow.contains("nhiem vu") || hLow.contains("vu viec")) mode = "CALLOUT";
        else if (on && inVeh) mode = "ON_CAR";
        else if (on) mode = "ON_FOOT";
        else mode = "OFF_FOOT";
        rebuildSmartBar(mode);
    }

    private static void startStatusLoop() {
        MAIN.postDelayed(new Runnable() {
            @Override public void run() {
                if (!attached) return;
                refreshStatusNow();
                MAIN.postDelayed(this, 750);
            }
        }, 750);
    }

    public static void detach() {
        MAIN.post(new Runnable() {
            @Override public void run() {
                attached = false;
                try { if (wm != null && badgeRoot != null) wm.removeView(badgeRoot); } catch (Throwable ignored) {}
                try { if (wm != null && smartBar != null) wm.removeView(smartBar); } catch (Throwable ignored) {}
                try { if (wm != null && panelRoot != null) wm.removeView(panelRoot); } catch (Throwable ignored) {}
                badgeRoot = null;
                smartBar = null;
                panelRoot = null;
            }
        });
    }
}