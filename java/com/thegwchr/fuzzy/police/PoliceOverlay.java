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
    private static LinearLayout badgeRoot;
    private static WindowManager.LayoutParams badgeLp;
    private static TextView badgeCodeTv;
    private static LinearLayout panelRoot;
    private static WindowManager.LayoutParams panelLp;
    private static TextView statusTv;
    private static boolean panelOpen = false;
    private static boolean attached = false;

    private static int dp(Context c, float v) {
        return (int) TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, v, c.getResources().getDisplayMetrics());
    }

    private static GradientDrawable pill(int fill, int stroke, float radDp, Context c) {
        GradientDrawable d = new GradientDrawable();
        d.setColor(fill);
        d.setCornerRadius(dp(c, radDp));
        if (stroke != 0) d.setStroke(dp(c, 1.2f), stroke);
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
                    wm = (WindowManager) ctx.getSystemService(Context.WINDOW_SERVICE);
                    if (wm == null) { lastError = "WindowManager null"; return; }

                    // 1) Floating LSPD Badge (under V icon)
                    badgeRoot = new LinearLayout(ctx);
                    badgeRoot.setOrientation(LinearLayout.VERTICAL);
                    badgeRoot.setGravity(Gravity.CENTER);

                    TextView shield = new TextView(ctx);
                    shield.setText("★");
                    shield.setTextColor(0xFFFFFFFF);
                    shield.setTextSize(TypedValue.COMPLEX_UNIT_SP, 20);
                    shield.setGravity(Gravity.CENTER);
                    shield.setBackground(pill(0xDD0B172A, 0xFF38BDF8, 22, ctx));
                    badgeRoot.addView(shield, new LinearLayout.LayoutParams(dp(ctx, 44), dp(ctx, 44)));

                    badgeCodeTv = new TextView(ctx);
                    badgeCodeTv.setText("10-7");
                    badgeCodeTv.setTextColor(0xFFFFFFFF);
                    badgeCodeTv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 10);
                    badgeCodeTv.setTypeface(Typeface.DEFAULT_BOLD);
                    badgeCodeTv.setGravity(Gravity.CENTER);
                    badgeRoot.addView(badgeCodeTv);

                    badgeRoot.setOnClickListener(new View.OnClickListener() {
                        @Override public void onClick(View v) { togglePanel(); }
                    });

                    badgeLp = new WindowManager.LayoutParams(
                        WindowManager.LayoutParams.WRAP_CONTENT,
                        WindowManager.LayoutParams.WRAP_CONTENT,
                        WindowManager.LayoutParams.TYPE_APPLICATION_OVERLAY,
                        WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE | WindowManager.LayoutParams.FLAG_LAYOUT_NO_LIMITS,
                        PixelFormat.TRANSLUCENT
                    );
                    badgeLp.gravity = Gravity.TOP | Gravity.START;
                    badgeLp.x = dp(ctx, 10);
                    badgeLp.y = dp(ctx, 64);
                    wm.addView(badgeRoot, applySrcWindow(badgeLp));

                    // 2) Right-side Compact LSPDNX Touch Pad (leaves left side clear for real LSPDNX menu!)
                    panelRoot = new LinearLayout(ctx);
                    panelRoot.setOrientation(LinearLayout.VERTICAL);
                    panelRoot.setPadding(dp(ctx, 8), dp(ctx, 8), dp(ctx, 8), dp(ctx, 8));
                    panelRoot.setBackground(pill(0xD9071222, 0xFF2563EB, 14, ctx));
                    panelRoot.setVisibility(View.GONE);

                    TextView title = new TextView(ctx);
                    title.setText("LSPDNX 0.9.6 · ĐIỀU KHIỂN");
                    title.setTextColor(0xFF60A5FA);
                    title.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11);
                    title.setTypeface(Typeface.DEFAULT_BOLD);
                    title.setGravity(Gravity.CENTER);
                    panelRoot.addView(title);

                    statusTv = new TextView(ctx);
                    statusTv.setText("Đang nạp LSPDNX...");
                    statusTv.setTextColor(0xFFCBD5E1);
                    statusTv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 9.5f);
                    statusTv.setGravity(Gravity.CENTER);
                    statusTv.setPadding(0, dp(ctx, 2), 0, dp(ctx, 6));
                    panelRoot.addView(statusTv);

                    // Top action row
                    addRow(ctx,
                        makeBtn(ctx, "★ MENU LSPDNX", 0xFF1D4ED8, PoliceBridge.CMD_OPEN_MENU),
                        makeBtn(ctx, "⚡ VÀO/NGHỈ CA", 0xFF0F766E, PoliceBridge.CMD_TOGGLE_DUTY)
                    );
                    // Tabs LB / RB
                    addRow(ctx,
                        makeBtn(ctx, "◀ LB", 0xFF1E293B, PoliceBridge.CMD_LB),
                        makeBtn(ctx, "▲ LÊN", 0xFF334155, PoliceBridge.CMD_UP),
                        makeBtn(ctx, "RB ▶", 0xFF1E293B, PoliceBridge.CMD_RB)
                    );
                    // D-Pad middle
                    addRow(ctx,
                        makeBtn(ctx, "◀ TRÁI", 0xFF334155, PoliceBridge.CMD_LEFT),
                        makeBtn(ctx, "✓ CHỌN (A)", 0xFF16A34A, PoliceBridge.CMD_ACCEPT),
                        makeBtn(ctx, "PHẢI ▶", 0xFF334155, PoliceBridge.CMD_RIGHT)
                    );
                    // D-Pad bottom
                    addRow(ctx,
                        makeBtn(ctx, "✕ LÙI (B)", 0xFFDC2626, PoliceBridge.CMD_BACK),
                        makeBtn(ctx, "▼ XUỐNG", 0xFF334155, PoliceBridge.CMD_DOWN),
                        makeBtn(ctx, "ẨN BẢNG", 0xFF475569, -1)
                    );
                    // Quick Patrol Controls
                    addRow(ctx,
                        makeBtn(ctx, "🚨 DỪNG XE", 0xFFB91C1C, PoliceBridge.CMD_PULLOVER),
                        makeBtn(ctx, "✋ TƯƠNG TÁC", 0xFF0369A1, PoliceBridge.CMD_INTERACT)
                    );
                    addRow(ctx,
                        makeBtn(ctx, "🔊 CÒI / ĐÈN", 0xFFD97706, PoliceBridge.CMD_SIREN),
                        makeBtn(ctx, "📻 TIN BÁO", 0xFF4338CA, PoliceBridge.CMD_DISPATCH)
                    );

                    panelLp = new WindowManager.LayoutParams(
                        dp(ctx, 224),
                        WindowManager.LayoutParams.WRAP_CONTENT,
                        WindowManager.LayoutParams.TYPE_APPLICATION_OVERLAY,
                        WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE | WindowManager.LayoutParams.FLAG_LAYOUT_NO_LIMITS,
                        PixelFormat.TRANSLUCENT
                    );
                    panelLp.gravity = Gravity.CENTER_VERTICAL | Gravity.END;
                    panelLp.x = dp(ctx, 10);
                    panelLp.y = 0;
                    wm.addView(panelRoot, applySrcWindow(panelLp));

                    attached = true;
                    lastError = null;
                    startStatusLoop();
                } catch (Throwable t) {
                    lastError = t.getClass().getSimpleName() + ": " + t.getMessage();
                }
            }
        });
    }

    private static void addRow(Context c, View... views) {
        LinearLayout row = new LinearLayout(c);
        row.setOrientation(LinearLayout.HORIZONTAL);
        LinearLayout.LayoutParams rlp = new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        rlp.bottomMargin = dp(c, 4);
        for (int i = 0; i < views.length; i++) {
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, dp(c, 34), 1f);
            if (i > 0) lp.leftMargin = dp(c, 4);
            row.addView(views[i], lp);
        }
        panelRoot.addView(row, rlp);
    }

    private static TextView makeBtn(Context c, String label, int bg, final int cmd) {
        TextView b = new TextView(c);
        b.setText(label);
        b.setTextColor(Color.WHITE);
        b.setTextSize(TypedValue.COMPLEX_UNIT_SP, 10);
        b.setTypeface(Typeface.DEFAULT_BOLD);
        b.setGravity(Gravity.CENTER);
        b.setBackground(pill(bg, 0x55FFFFFF, 7, c));
        b.setOnClickListener(new View.OnClickListener() {
            @Override public void onClick(View v) {
                if (cmd == -1) togglePanel();
                else {
                    PoliceBridge.send(cmd);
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
        if (panelOpen) refreshStatusNow();
    }

    private static void refreshStatusNow() {
        if (!attached) return;
        String st = PoliceBridge.status();
        if (statusTv != null) statusTv.setText(st);
        if (badgeCodeTv != null) {
            boolean on = st != null && st.contains("Duty:ON");
            badgeCodeTv.setText(on ? "10-8" : "10-7");
            badgeCodeTv.setTextColor(on ? 0xFF4ADE80 : 0xFFFFFFFF);
        }
    }

    private static void startStatusLoop() {
        MAIN.postDelayed(new Runnable() {
            @Override public void run() {
                if (!attached) return;
                refreshStatusNow();
                MAIN.postDelayed(this, 1200);
            }
        }, 800);
    }

    public static void detach() {
        MAIN.post(new Runnable() {
            @Override public void run() {
                attached = false;
                try { if (wm != null && badgeRoot != null) wm.removeView(badgeRoot); } catch (Throwable ignored) {}
                try { if (wm != null && panelRoot != null) wm.removeView(panelRoot); } catch (Throwable ignored) {}
                badgeRoot = null;
                panelRoot = null;
            }
        });
    }
}