package com.thegwchr.fuzzy.police;

import android.content.Context;
import android.content.SharedPreferences;
import android.graphics.Color;
import android.graphics.PixelFormat;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.HapticFeedbackConstants;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewConfiguration;
import android.view.ViewGroup;
import android.view.WindowManager;
import android.widget.LinearLayout;
import android.widget.TextView;

public final class PoliceOverlay {
    public static volatile String lastError = null;
    private static final String PREFS = "lspd_overlay_prefs";
    private static final Handler MAIN = new Handler(Looper.getMainLooper());
    private static WindowManager wm;
    private static WindowManager.LayoutParams savedSrcLp;
    private static Context appCtx;

    private static LinearLayout badgeRoot;
    private static WindowManager.LayoutParams badgeLp;
    private static TextView badgeCodeTv;

    // Top-center Vietnamese Alert Banner (3.5s auto-dismiss, tap to accept callout)
    private static TextView alertBanner;
    private static WindowManager.LayoutParams alertLp;
    private static String lastBannerRaw = "";
    private static long lastBannerMs = 0L;
    private static boolean alertIsCallout = false;

    // Compact Mini D-Pad (replaces bulky 15-button panel)
    private static LinearLayout miniPad;
    private static WindowManager.LayoutParams miniPadLp;
    private static TextView miniStatusTv;

    // Ultra-slim Smart Context Bar (auto-fade + draggable)
    private static LinearLayout smartBar;
    private static LinearLayout smartChipWrap;
    private static WindowManager.LayoutParams smartLp;
    private static String lastSmartMode = "";
    private static String lastStatusRaw = "";
    private static boolean smartHidden = false;
    private static boolean miniPadOpen = false;
    private static boolean realPanelOpen = false;
    private static boolean lastInVeh = false;
    private static boolean attached = false;

    // 5) Remade Sleek Holo Vehicle HUD (#18 + #20)
    private static LinearLayout holoRoot;
    private static WindowManager.LayoutParams holoLp;
    private static TextView holoLeftTv, holoRightTv, holoSpeedTv, holoGearTv;
    private static TextView holoCcTv, holoEngTv, holoFuelPctTv, holoCamTv;
    private static View holoFuelFill;
    private static int holoTrackPx = 112;

    // 6) Compact Realism Suite Panel ("Thuc Te")
    private static LinearLayout realPanel;
    private static WindowManager.LayoutParams realPanelLp;
    private static TextView realHeaderTv;
    private static TextView btnRefuel, btnCamLock, btnCamAngle, btnBlackout;

    // News Flash dedup (#92)
    private static String lastNewsRaw = "";
    private static long lastNewsMs = 0L;

    private static long lastBadgeTapMs = 0L;
    private static Runnable pendingSingleTap;

    private static final Runnable FADE_TASK = new Runnable() {
        @Override public void run() {
            if (!attached || miniPadOpen || realPanelOpen) return;
            if (badgeRoot != null) badgeRoot.animate().alpha(0.38f).setDuration(300).start();
            if (smartBar != null && !smartHidden) smartBar.animate().alpha(0.38f).setDuration(300).start();
        }
    };

    private static final Runnable HIDE_BANNER_TASK = new Runnable() {
        @Override public void run() {
            if (alertBanner == null) return;
            alertBanner.animate().alpha(0f).setDuration(260).withEndAction(new Runnable() {
                @Override public void run() {
                    if (alertBanner != null) alertBanner.setVisibility(View.GONE);
                }
            }).start();
        }
    };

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

    private static SharedPreferences prefs() {
        return appCtx != null ? appCtx.getSharedPreferences(PREFS, Context.MODE_PRIVATE) : null;
    }

    private static void haptic(View v, boolean strong) {
        if (v == null) return;
        try {
            v.performHapticFeedback(
                strong ? HapticFeedbackConstants.LONG_PRESS : HapticFeedbackConstants.KEYBOARD_TAP,
                HapticFeedbackConstants.FLAG_IGNORE_GLOBAL_SETTING
            );
        } catch (Throwable ignored) {}
    }

    private static void wakeUi() {
        MAIN.removeCallbacks(FADE_TASK);
        if (badgeRoot != null) { badgeRoot.animate().cancel(); badgeRoot.setAlpha(1.0f); }
        if (smartBar != null) { smartBar.animate().cancel(); smartBar.setAlpha(1.0f); }
    }

    private static void scheduleFade() {
        MAIN.removeCallbacks(FADE_TASK);
        if (!miniPadOpen && !realPanelOpen) MAIN.postDelayed(FADE_TASK, 4500);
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
                    SharedPreferences sp = prefs();

                    // 1) Smart LSPD Badge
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
                    badgeRoot.addView(shield, new LinearLayout.LayoutParams(dp(ctx, 36), dp(ctx, 36)));

                    badgeCodeTv = new TextView(ctx);
                    badgeCodeTv.setText("10-7");
                    badgeCodeTv.setTextColor(0xFFFFFFFF);
                    badgeCodeTv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 9f);
                    badgeCodeTv.setTypeface(Typeface.DEFAULT_BOLD);
                    badgeCodeTv.setIncludeFontPadding(false);
                    badgeCodeTv.setGravity(Gravity.CENTER);
                    badgeRoot.addView(badgeCodeTv);

                    badgeLp = new WindowManager.LayoutParams(
                        WindowManager.LayoutParams.WRAP_CONTENT,
                        WindowManager.LayoutParams.WRAP_CONTENT,
                        WindowManager.LayoutParams.TYPE_APPLICATION_OVERLAY,
                        WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE | WindowManager.LayoutParams.FLAG_LAYOUT_NO_LIMITS,
                        PixelFormat.TRANSLUCENT
                    );
                    badgeLp.gravity = Gravity.TOP | Gravity.START;
                    badgeLp.x = sp != null ? sp.getInt("badge_x", dp(ctx, 8)) : dp(ctx, 8);
                    badgeLp.y = sp != null ? sp.getInt("badge_y", dp(ctx, 60)) : dp(ctx, 60);
                    setupBadgeTouch(ctx);
                    wm.addView(badgeRoot, applySrcWindow(badgeLp));

                    // 2) Top-Center Vietnamese Alert Banner (below camera/pause buttons)
                    alertBanner = new TextView(ctx);
                    alertBanner.setTextColor(Color.WHITE);
                    alertBanner.setTextSize(TypedValue.COMPLEX_UNIT_SP, 10f);
                    alertBanner.setTypeface(Typeface.DEFAULT_BOLD);
                    alertBanner.setSingleLine(true);
                    alertBanner.setMaxLines(1);
                    alertBanner.setIncludeFontPadding(false);
                    alertBanner.setGravity(Gravity.CENTER);
                    alertBanner.setPadding(dp(ctx, 12), dp(ctx, 5), dp(ctx, 12), dp(ctx, 5));
                    alertBanner.setVisibility(View.GONE);
                    alertBanner.setOnClickListener(new View.OnClickListener() {
                        @Override public void onClick(View v) {
                            haptic(v, alertIsCallout);
                            if (alertIsCallout) {
                                PoliceBridge.send(PoliceBridge.CMD_DISPATCH);
                                alertIsCallout = false;
                            }
                            MAIN.removeCallbacks(HIDE_BANNER_TASK);
                            HIDE_BANNER_TASK.run();
                        }
                    });

                    alertLp = new WindowManager.LayoutParams(
                        WindowManager.LayoutParams.WRAP_CONTENT,
                        WindowManager.LayoutParams.WRAP_CONTENT,
                        WindowManager.LayoutParams.TYPE_APPLICATION_OVERLAY,
                        WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE | WindowManager.LayoutParams.FLAG_LAYOUT_NO_LIMITS,
                        PixelFormat.TRANSLUCENT
                    );
                    alertLp.gravity = Gravity.TOP | Gravity.CENTER_HORIZONTAL;
                    alertLp.x = 0;
                    alertLp.y = dp(ctx, 48);
                    wm.addView(alertBanner, applySrcWindow(alertLp));

                    // 3) Ultra-Slim Draggable Smart Bar
                    smartBar = new LinearLayout(ctx);
                    smartBar.setOrientation(LinearLayout.HORIZONTAL);
                    smartBar.setGravity(Gravity.CENTER_VERTICAL);
                    smartBar.setPadding(dp(ctx, 3), dp(ctx, 3), dp(ctx, 4), dp(ctx, 3));
                    smartBar.setBackground(pill(0x9608101E, 0x4460A5FA, 0.8f, 15, ctx));

                    TextView dragHandle = new TextView(ctx);
                    dragHandle.setText("⋮");
                    dragHandle.setTextColor(0xAA94A3B8);
                    dragHandle.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12f);
                    dragHandle.setGravity(Gravity.CENTER);
                    dragHandle.setPadding(dp(ctx, 4), dp(ctx, 2), dp(ctx, 4), dp(ctx, 2));
                    setupSmartDrag(dragHandle);
                    smartBar.addView(dragHandle, new LinearLayout.LayoutParams(
                        ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT));

                    smartChipWrap = new LinearLayout(ctx);
                    smartChipWrap.setOrientation(LinearLayout.HORIZONTAL);
                    smartChipWrap.setGravity(Gravity.CENTER_VERTICAL);
                    smartBar.addView(smartChipWrap, new LinearLayout.LayoutParams(
                        ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT));

                    smartLp = new WindowManager.LayoutParams(
                        WindowManager.LayoutParams.WRAP_CONTENT,
                        WindowManager.LayoutParams.WRAP_CONTENT,
                        WindowManager.LayoutParams.TYPE_APPLICATION_OVERLAY,
                        WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE | WindowManager.LayoutParams.FLAG_LAYOUT_NO_LIMITS,
                        PixelFormat.TRANSLUCENT
                    );
                    smartLp.gravity = Gravity.BOTTOM | Gravity.CENTER_HORIZONTAL;
                    smartLp.x = sp != null ? sp.getInt("smart_x", 0) : 0;
                    smartLp.y = sp != null ? sp.getInt("smart_y", dp(ctx, 10)) : dp(ctx, 10);
                    wm.addView(smartBar, applySrcWindow(smartLp));

                    // 4) Compact Transparent Mini D-Pad
                    miniPad = new LinearLayout(ctx);
                    miniPad.setOrientation(LinearLayout.VERTICAL);
                    miniPad.setPadding(dp(ctx, 6), dp(ctx, 5), dp(ctx, 6), dp(ctx, 6));
                    miniPad.setBackground(pill(0xB807101E, 0x663B82F6, 0.9f, 13, ctx));
                    miniPad.setVisibility(View.GONE);

                    LinearLayout hdr = new LinearLayout(ctx);
                    hdr.setOrientation(LinearLayout.HORIZONTAL);
                    hdr.setGravity(Gravity.CENTER_VERTICAL);
                    miniStatusTv = new TextView(ctx);
                    miniStatusTv.setText("LSPD · D-PAD");
                    miniStatusTv.setTextColor(0xFF93C5FD);
                    miniStatusTv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 9f);
                    miniStatusTv.setTypeface(Typeface.DEFAULT_BOLD);
                    miniStatusTv.setSingleLine(true);
                    hdr.addView(miniStatusTv, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));

                    TextView closeBtn = new TextView(ctx);
                    closeBtn.setText("✕");
                    closeBtn.setTextColor(0xFFCBD5E1);
                    closeBtn.setTextSize(TypedValue.COMPLEX_UNIT_SP, 10f);
                    closeBtn.setPadding(dp(ctx, 6), dp(ctx, 1), dp(ctx, 2), dp(ctx, 1));
                    closeBtn.setOnClickListener(new View.OnClickListener() {
                        @Override public void onClick(View v) { haptic(v, false); setMiniPadVisible(false); }
                    });
                    hdr.addView(closeBtn);
                    LinearLayout.LayoutParams hlp = new LinearLayout.LayoutParams(
                        ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
                    hlp.bottomMargin = dp(ctx, 4);
                    miniPad.addView(hdr, hlp);

                    addMiniRow(ctx,
                        makePadBtn(ctx, "◀ TAB", 0xCC1E293B, PoliceBridge.CMD_LB, false, false),
                        makePadBtn(ctx, "▲", 0xCC334155, PoliceBridge.CMD_UP, true, false),
                        makePadBtn(ctx, "TAB ▶", 0xCC1E293B, PoliceBridge.CMD_RB, false, false)
                    );
                    addMiniRow(ctx,
                        makePadBtn(ctx, "◀", 0xCC334155, PoliceBridge.CMD_LEFT, false, false),
                        makePadBtn(ctx, "✓", 0xCC16A34A, PoliceBridge.CMD_ACCEPT, false, false),
                        makePadBtn(ctx, "▶", 0xCC334155, PoliceBridge.CMD_RIGHT, false, false)
                    );
                    addMiniRow(ctx,
                        makePadBtn(ctx, "↩ Lùi", 0xCCDC2626, PoliceBridge.CMD_BACK, false, true),
                        makePadBtn(ctx, "▼", 0xCC334155, PoliceBridge.CMD_DOWN, true, false),
                        makePadBtn(ctx, "Ẩn", 0xCC475569, -1, false, false)
                    );

                    miniPadLp = new WindowManager.LayoutParams(
                        dp(ctx, 158),
                        WindowManager.LayoutParams.WRAP_CONTENT,
                        WindowManager.LayoutParams.TYPE_APPLICATION_OVERLAY,
                        WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE | WindowManager.LayoutParams.FLAG_LAYOUT_NO_LIMITS,
                        PixelFormat.TRANSLUCENT
                    );
                    miniPadLp.gravity = Gravity.CENTER_VERTICAL | Gravity.END;
                    miniPadLp.x = sp != null ? sp.getInt("pad_x", dp(ctx, 8)) : dp(ctx, 8);
                    miniPadLp.y = sp != null ? sp.getInt("pad_y", dp(ctx, 10)) : dp(ctx, 10);
                    setupMiniPadDrag(hdr);
                    wm.addView(miniPad, applySrcWindow(miniPadLp));

                    // 5) Remade Sleek Holo Vehicle HUD (#18 + #20)
                    buildHoloHud(ctx, sp);

                    // 6) Compact Realism Suite Panel
                    buildRealismPanel(ctx, sp);

                    attached = true;
                    lastError = null;
                    rebuildSmartBar("OFF_FOOT");
                    startStatusLoop();
                    scheduleFade();
                } catch (Throwable t) {
                    lastError = t.getClass().getSimpleName() + ": " + t.getMessage();
                }
            }
        });
    }

    private static void maybeShowAlertBanner(String rawHint) {
        if (alertBanner == null || appCtx == null || rawHint == null || rawHint.length() < 4) return;
        String clean = rawHint.replaceAll("~[a-zA-Z]~", "").trim();
        if (clean.length() < 4) return;
        String low = clean.toLowerCase();

        // Ignore routine static station / control prompts
        if (low.contains("tu do") || low.contains("bai xe") || low.contains("duty") ||
            low.contains("garage") || low.contains("len/xuong") || low.contains("d-pad")) return;

        long now = SystemClock.uptimeMillis();
        if (clean.equals(lastBannerRaw) && (now - lastBannerMs < 4000L)) return;

        boolean isCall = low.contains("vu viec:") || low.contains("call:") || low.contains("tin bao:");
        boolean isDanger = low.contains("khan cap") || low.contains("mat cap") || low.contains("stolen") ||
                           low.contains("truy na") || low.contains("wanted") || low.contains("bo chay") ||
                           low.contains("no sung") || low.contains("bao dong") || low.contains("bi ban") ||
                           low.contains("bi thuong") || low.contains("duong tinh");
        boolean isWarn = low.contains("alpr") || low.contains("het han") || low.contains("expired") ||
                         low.contains("dinh chi") || low.contains("thu hoi") || low.contains("khong bang") ||
                         low.contains("canh bao");
        boolean isGood = low.contains("thanh cong") || low.contains("dau hang") || low.contains("da bat") ||
                         low.contains("cuu song");

        if (!isCall && !isDanger && !isWarn && !isGood) return;

        lastBannerRaw = clean;
        lastBannerMs = now;
        alertIsCallout = isCall;

        String display = beautifyVietnamese(clean);
        if (display.length() > 54) display = display.substring(0, 53) + "…";
        if (isCall) display = "📻 " + display + " (Chạm để nhận)";
        else if (isDanger) display = "🚨 " + display;
        else if (isWarn) display = "⚠️ " + display;
        else display = "✅ " + display;

        int bg = isDanger ? 0xD8991B1B : (isWarn ? 0xD8B45309 : (isGood ? 0xD8166534 : 0xD81E3A8A));
        int st = isDanger ? 0xFFEF4444 : (isWarn ? 0xFFF59E0B : (isGood ? 0xFF4ADE80 : 0xFF60A5FA));

        alertBanner.setText(display);
        alertBanner.setBackground(pill(bg, st, 0.9f, 14, appCtx));
        alertBanner.animate().cancel();
        alertBanner.setAlpha(0f);
        alertBanner.setVisibility(View.VISIBLE);
        try { wm.updateViewLayout(alertBanner, alertLp); } catch (Throwable ignored) {}
        alertBanner.animate().alpha(1f).setDuration(180).start();
        if (isCall || isDanger) haptic(alertBanner, true);

        MAIN.removeCallbacks(HIDE_BANNER_TASK);
        MAIN.postDelayed(HIDE_BANNER_TASK, isCall ? 4500 : 3400);
    }

    private static String beautifyVietnamese(String s) {
        String r = s;
        r = r.replace("CANH BAO ALPR:", "ALPR:");
        r = r.replace("Vu viec:", "Vụ việc:");
        r = r.replace("Tin bao:", "Tin báo:");
        r = r.replace("KHAN CAP:", "KHẨN CẤP:");
        r = r.replace("Cuop xe", "Cướp xe");
        r = r.replace("Cuop ngan hang", "Cướp ngân hàng");
        r = r.replace("Cuop tiem trang suc", "Cướp tiệm trang sức");
        r = r.replace("Bat coc con tin", "Bắt cóc con tin");
        r = r.replace("Bat coc", "Bắt cóc");
        r = r.replace("Giao dich ma tuy", "Giao dịch ma túy");
        r = r.replace("Bang dang dau sung", "Băng đảng đấu súng");
        r = r.replace("Dot nhap nha dan", "Đột nhập nhà dân");
        r = r.replace("Chay nha dan", "Cháy nhà dân");
        r = r.replace("Vuot nguc", "Vượt ngục");
        r = r.replace("MAT CAP", "MẤT CẮP");
        r = r.replace("Xe bi bao mat cap", "Xe bị báo mất cắp");
        r = r.replace("TRUY NA", "TRUY NÃ");
        r = r.replace("Bang lai het han", "Bằng lái hết hạn");
        r = r.replace("Dang kiem het han", "Đăng kiểm hết hạn");
        r = r.replace("Bao hiem het han", "Bảo hiểm hết hạn");
        r = r.replace("bi dinh chi", "bị đình chỉ");
        r = r.replace("bi thu hoi", "bị thu hồi");
        r = r.replace("khong co bang lai", "không có bằng lái");
        r = r.replace("bo chay", "bỏ chạy");
        r = r.replace("no sung", "nổ súng");
        r = r.replace("dau hang", "đầu hàng");
        r = r.replace("DUONG TINH", "DƯƠNG TÍNH");
        return r;
    }

    private static void setupBadgeTouch(final Context ctx) {
        final int slopSq = ViewConfiguration.get(ctx).getScaledTouchSlop() * ViewConfiguration.get(ctx).getScaledTouchSlop();
        badgeRoot.setOnTouchListener(new View.OnTouchListener() {
            float downX, downY;
            int startX, startY;
            boolean dragging, longFired;
            final Runnable longTask = new Runnable() {
                @Override public void run() {
                    if (dragging) return;
                    longFired = true;
                    haptic(badgeRoot, true);
                    smartHidden = !smartHidden;
                    if (smartBar != null) smartBar.setVisibility(smartHidden ? View.GONE : View.VISIBLE);
                }
            };

            @Override public boolean onTouch(View v, MotionEvent e) {
                int act = e.getActionMasked();
                if (act == MotionEvent.ACTION_DOWN) {
                    wakeUi();
                    downX = e.getRawX(); downY = e.getRawY();
                    startX = badgeLp.x; startY = badgeLp.y;
                    dragging = false; longFired = false;
                    MAIN.postDelayed(longTask, 480);
                    return true;
                } else if (act == MotionEvent.ACTION_MOVE) {
                    float dx = e.getRawX() - downX, dy = e.getRawY() - downY;
                    if (!dragging && (dx * dx + dy * dy > slopSq)) {
                        dragging = true;
                        MAIN.removeCallbacks(longTask);
                        if (pendingSingleTap != null) MAIN.removeCallbacks(pendingSingleTap);
                    }
                    if (dragging) {
                        badgeLp.x = startX + Math.round(dx);
                        badgeLp.y = startY + Math.round(dy);
                        try { wm.updateViewLayout(badgeRoot, badgeLp); } catch (Throwable ignored) {}
                    }
                    return true;
                } else if (act == MotionEvent.ACTION_UP || act == MotionEvent.ACTION_CANCEL) {
                    MAIN.removeCallbacks(longTask);
                    if (dragging) {
                        SharedPreferences sp = prefs();
                        if (sp != null) sp.edit().putInt("badge_x", badgeLp.x).putInt("badge_y", badgeLp.y).apply();
                        scheduleFade();
                        return true;
                    }
                    if (longFired) { scheduleFade(); return true; }
                    long now = SystemClock.uptimeMillis();
                    if (now - lastBadgeTapMs < 270) {
                        if (pendingSingleTap != null) MAIN.removeCallbacks(pendingSingleTap);
                        lastBadgeTapMs = 0L;
                        haptic(v, true);
                        PoliceBridge.send(PoliceBridge.CMD_BACKUP_MENU);
                        setMiniPadVisible(true);
                    } else {
                        lastBadgeTapMs = now;
                        pendingSingleTap = new Runnable() {
                            @Override public void run() {
                                haptic(badgeRoot, false);
                                if (miniPadOpen) {
                                    setMiniPadVisible(false);
                                } else {
                                    PoliceBridge.send(PoliceBridge.CMD_OPEN_MENU);
                                    setMiniPadVisible(true);
                                }
                            }
                        };
                        MAIN.postDelayed(pendingSingleTap, 270);
                    }
                    scheduleFade();
                    return true;
                }
                return false;
            }
        });
    }

    private static void setupSmartDrag(View handle) {
        handle.setOnTouchListener(new View.OnTouchListener() {
            float downX, downY;
            int startX, startY;
            @Override public boolean onTouch(View v, MotionEvent e) {
                int act = e.getActionMasked();
                if (act == MotionEvent.ACTION_DOWN) {
                    wakeUi();
                    haptic(v, false);
                    downX = e.getRawX(); downY = e.getRawY();
                    startX = smartLp.x; startY = smartLp.y;
                    return true;
                } else if (act == MotionEvent.ACTION_MOVE) {
                    smartLp.x = startX + Math.round(e.getRawX() - downX);
                    smartLp.y = startY - Math.round(e.getRawY() - downY);
                    try { wm.updateViewLayout(smartBar, smartLp); } catch (Throwable ignored) {}
                    return true;
                } else if (act == MotionEvent.ACTION_UP || act == MotionEvent.ACTION_CANCEL) {
                    SharedPreferences sp = prefs();
                    if (sp != null) sp.edit().putInt("smart_x", smartLp.x).putInt("smart_y", smartLp.y).apply();
                    scheduleFade();
                    return true;
                }
                return false;
            }
        });
    }

    private static void setupMiniPadDrag(View hdr) {
        hdr.setOnTouchListener(new View.OnTouchListener() {
            float downX, downY;
            int startX, startY;
            @Override public boolean onTouch(View v, MotionEvent e) {
                int act = e.getActionMasked();
                if (act == MotionEvent.ACTION_DOWN) {
                    downX = e.getRawX(); downY = e.getRawY();
                    startX = miniPadLp.x; startY = miniPadLp.y;
                    return true;
                } else if (act == MotionEvent.ACTION_MOVE) {
                    miniPadLp.x = startX - Math.round(e.getRawX() - downX);
                    miniPadLp.y = startY + Math.round(e.getRawY() - downY);
                    try { wm.updateViewLayout(miniPad, miniPadLp); } catch (Throwable ignored) {}
                    return true;
                } else if (act == MotionEvent.ACTION_UP || act == MotionEvent.ACTION_CANCEL) {
                    SharedPreferences sp = prefs();
                    if (sp != null) sp.edit().putInt("pad_x", miniPadLp.x).putInt("pad_y", miniPadLp.y).apply();
                    return true;
                }
                return false;
            }
        });
    }

    private static void addSmartChip(Context c, String label, int bg, final int tapCmd, final int longCmd, final boolean openPad) {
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
                wakeUi();
                haptic(v, false);
                PoliceBridge.send(tapCmd);
                if (openPad) setMiniPadVisible(true);
                lastStatusRaw = "";
                refreshStatusNow();
                scheduleFade();
            }
        });
        if (longCmd > 0) {
            b.setOnLongClickListener(new View.OnLongClickListener() {
                @Override public boolean onLongClick(View v) {
                    wakeUi();
                    haptic(v, true);
                    PoliceBridge.send(longCmd);
                    lastStatusRaw = "";
                    refreshStatusNow();
                    scheduleFade();
                    return true;
                }
            });
        }
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        if (smartChipWrap.getChildCount() > 0) lp.leftMargin = dp(c, 4);
        smartChipWrap.addView(b, lp);
    }

    private static void rebuildSmartBar(String mode) {
        if (smartChipWrap == null || appCtx == null || mode.equals(lastSmartMode)) return;
        lastSmartMode = mode;
        smartChipWrap.removeAllViews();
        if ("LOCKER".equals(mode)) {
            addSmartChip(appCtx, "Tủ Đồ / Vào Ca", 0xDD16A34A, PoliceBridge.CMD_INTERACT, 0, true);
            addSmartChip(appCtx, "Menu", 0xDD1D4ED8, PoliceBridge.CMD_OPEN_MENU, 0, true);
        } else if ("GARAGE".equals(mode)) {
            addSmartChip(appCtx, "Lấy Xe Tuần Tra", 0xDD16A34A, PoliceBridge.CMD_INTERACT, 0, true);
            addSmartChip(appCtx, "Menu", 0xDD1D4ED8, PoliceBridge.CMD_OPEN_MENU, 0, true);
        } else if ("CALLOUT".equals(mode)) {
            addSmartChip(appCtx, "✓ Nhận Vụ", 0xDD16A34A, PoliceBridge.CMD_DISPATCH, 0, false);
            addSmartChip(appCtx, "✕ Bỏ Qua", 0xDDDC2626, PoliceBridge.CMD_BACK, 0, false);
            addSmartChip(appCtx, "Chi Viện", 0xDD7C3AED, PoliceBridge.CMD_BACKUP_MENU, 0, true);
        } else if ("STOP_WINDOW".equals(mode)) {
            addSmartChip(appCtx, "Giấy Tờ / Phạt", 0xDDD97706, PoliceBridge.CMD_SIREN, 0, true);
            addSmartChip(appCtx, "Tương Tác / Bắt", 0xDD0369A1, PoliceBridge.CMD_INTERACT, 0, true);
            addSmartChip(appCtx, "Chi Viện", 0xDD7C3AED, PoliceBridge.CMD_BACKUP_MENU, 0, true);
        } else if ("ON_CAR".equals(mode)) {
            addSmartChip(appCtx, "Dừng Xe", 0xDDB91C1C, PoliceBridge.CMD_PULLOVER, 0, false);
            addSmartChip(appCtx, "Đèn · Còi", 0xDDD97706, PoliceBridge.CMD_SIREN, PoliceBridge.CMD_DISPATCH, false);
            addSmartChip(appCtx, "MDT", 0xDD0F766E, PoliceBridge.CMD_MDT, 0, true);
            addSmartChip(appCtx, "Chi Viện", 0xDD7C3AED, PoliceBridge.CMD_BACKUP_MENU, 0, true);
        } else if ("ON_FOOT".equals(mode)) {
            addSmartChip(appCtx, "Tương Tác", 0xDD0369A1, PoliceBridge.CMD_INTERACT, 0, true);
            addSmartChip(appCtx, "Dừng Xe", 0xDDD97706, PoliceBridge.CMD_SIREN, 0, true);
            addSmartChip(appCtx, "Chi Viện", 0xDD7C3AED, PoliceBridge.CMD_BACKUP_MENU, 0, true);
        } else {
            addSmartChip(appCtx, "Tương Tác", 0xDD0369A1, PoliceBridge.CMD_INTERACT, 0, true);
            addSmartChip(appCtx, "Menu LSPD", 0xDD1D4ED8, PoliceBridge.CMD_OPEN_MENU, 0, true);
        }
        addRealismToggleChip(appCtx);
        try {
            if (wm != null && smartLp != null) {
                smartLp.width = WindowManager.LayoutParams.WRAP_CONTENT;
                smartLp.height = WindowManager.LayoutParams.WRAP_CONTENT;
                wm.updateViewLayout(smartBar, smartLp);
            }
        } catch (Throwable ignored) {}
    }

    private static void addMiniRow(Context c, View... views) {
        LinearLayout row = new LinearLayout(c);
        row.setOrientation(LinearLayout.HORIZONTAL);
        LinearLayout.LayoutParams rlp = new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        rlp.bottomMargin = dp(c, 3.5f);
        for (int i = 0; i < views.length; i++) {
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, dp(c, 30), 1f);
            if (i > 0) lp.leftMargin = dp(c, 3.5f);
            row.addView(views[i], lp);
        }
        miniPad.addView(row, rlp);
    }

    private static TextView makePadBtn(Context c, String label, int bg, final int cmd, final boolean autoRepeat, final boolean longHide) {
        final TextView b = new TextView(c);
        b.setText(label);
        b.setTextColor(Color.WHITE);
        b.setTextSize(TypedValue.COMPLEX_UNIT_SP, 9.5f);
        b.setTypeface(Typeface.DEFAULT_BOLD);
        b.setSingleLine(true);
        b.setMaxLines(1);
        b.setIncludeFontPadding(false);
        b.setGravity(Gravity.CENTER);
        b.setBackground(pill(bg, 0x44FFFFFF, 0.6f, 7, c));

        if (autoRepeat) {
            b.setOnTouchListener(new View.OnTouchListener() {
                final Runnable rep = new Runnable() {
                    @Override public void run() {
                        haptic(b, false);
                        PoliceBridge.send(cmd);
                        MAIN.postDelayed(this, 165);
                    }
                };
                @Override public boolean onTouch(View v, MotionEvent e) {
                    int a = e.getActionMasked();
                    if (a == MotionEvent.ACTION_DOWN) {
                        wakeUi();
                        haptic(v, false);
                        PoliceBridge.send(cmd);
                        MAIN.postDelayed(rep, 330);
                        return true;
                    } else if (a == MotionEvent.ACTION_UP || a == MotionEvent.ACTION_CANCEL) {
                        MAIN.removeCallbacks(rep);
                        return true;
                    }
                    return false;
                }
            });
        } else {
            b.setOnClickListener(new View.OnClickListener() {
                @Override public void onClick(View v) {
                    wakeUi();
                    haptic(v, false);
                    if (cmd == -1) setMiniPadVisible(false);
                    else {
                        PoliceBridge.send(cmd);
                        lastStatusRaw = "";
                        refreshStatusNow();
                    }
                }
            });
            if (longHide) {
                b.setOnLongClickListener(new View.OnLongClickListener() {
                    @Override public boolean onLongClick(View v) {
                        haptic(v, true);
                        PoliceBridge.send(cmd);
                        setMiniPadVisible(false);
                        return true;
                    }
                });
            }
        }
        return b;
    }

    private static void setMiniPadVisible(boolean show) {
        if (miniPad == null) return;
        miniPadOpen = show;
        miniPad.setVisibility(show ? View.VISIBLE : View.GONE);
        if (show) {
            wakeUi();
            lastStatusRaw = "";
            refreshStatusNow();
        } else {
            scheduleFade();
        }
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
            @Override public void run() { if (attached) setMiniPadVisible(!miniPadOpen); }
        }, 120);
    }

    private static void addRealismToggleChip(Context c) {
        TextView b = new TextView(c);
        b.setText("⚙ Thực Tế");
        b.setTextColor(0xFFE0F2FE);
        b.setTextSize(TypedValue.COMPLEX_UNIT_SP, 9.5f);
        b.setTypeface(Typeface.DEFAULT_BOLD);
        b.setSingleLine(true);
        b.setMaxLines(1);
        b.setIncludeFontPadding(false);
        b.setGravity(Gravity.CENTER);
        b.setPadding(dp(c, 8), dp(c, 4), dp(c, 8), dp(c, 4));
        b.setBackground(pill(0xDD0E7490, 0x8838BDF8, 0.7f, 11, c));
        b.setOnClickListener(new View.OnClickListener() {
            @Override public void onClick(View v) {
                wakeUi();
                haptic(v, false);
                setRealPanelVisible(!realPanelOpen);
            }
        });
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        if (smartChipWrap.getChildCount() > 0) lp.leftMargin = dp(c, 4);
        smartChipWrap.addView(b, lp);
    }

    private static void setRealPanelVisible(boolean show) {
        if (realPanel == null) return;
        realPanelOpen = show;
        realPanel.setVisibility(show ? View.VISIBLE : View.GONE);
        if (show) {
            wakeUi();
            lastStatusRaw = "";
            refreshStatusNow();
        } else {
            scheduleFade();
        }
    }

    private static GradientDrawable gradPill(int c1, int c2, int stroke, float strokeDp, float radDp, Context c) {
        GradientDrawable d = new GradientDrawable(GradientDrawable.Orientation.TL_BR, new int[]{ c1, c2 });
        d.setCornerRadius(dp(c, radDp));
        if (stroke != 0 && strokeDp > 0f) d.setStroke(Math.max(1, dp(c, strokeDp)), stroke);
        return d;
    }

    private static void buildHoloHud(Context ctx, SharedPreferences sp) {
        holoTrackPx = dp(ctx, 132);
        holoRoot = new LinearLayout(ctx);
        holoRoot.setOrientation(LinearLayout.VERTICAL);
        holoRoot.setPadding(dp(ctx, 12), dp(ctx, 7), dp(ctx, 12), dp(ctx, 7));
        holoRoot.setBackground(gradPill(0xDD040B1A, 0xCC0A223D, 0xCC38BDF8, 1.15f, 18, ctx));
        holoRoot.setElevation(dp(ctx, 8));
        holoRoot.setVisibility(View.GONE);

        // Top Row: ◀ | 000 KM/H | [D1] | ▶ | CC | ENG
        LinearLayout top = new LinearLayout(ctx);
        top.setOrientation(LinearLayout.HORIZONTAL);
        top.setGravity(Gravity.CENTER_VERTICAL);

        holoLeftTv = new TextView(ctx);
        holoLeftTv.setText("◀");
        holoLeftTv.setTextColor(0x44475569);
        holoLeftTv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12f);
        holoLeftTv.setPadding(0, 0, dp(ctx, 7), 0);
        top.addView(holoLeftTv);

        holoSpeedTv = new TextView(ctx);
        holoSpeedTv.setText("0");
        holoSpeedTv.setTextColor(0xFFFFFFFF);
        holoSpeedTv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 23f);
        holoSpeedTv.setTypeface(Typeface.MONOSPACE, Typeface.BOLD);
        holoSpeedTv.setIncludeFontPadding(false);
        holoSpeedTv.setShadowLayer(8f, 0f, 0f, 0xAA38BDF8);
        top.addView(holoSpeedTv);

        TextView unitTv = new TextView(ctx);
        unitTv.setText("KM/H");
        unitTv.setTextColor(0xFF38BDF8);
        unitTv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 7.5f);
        unitTv.setTypeface(Typeface.DEFAULT_BOLD);
        unitTv.setPadding(dp(ctx, 3), dp(ctx, 7), dp(ctx, 7), 0);
        top.addView(unitTv);

        holoGearTv = new TextView(ctx);
        holoGearTv.setText("P");
        holoGearTv.setTextColor(0xFFE0F2FE);
        holoGearTv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 10f);
        holoGearTv.setTypeface(Typeface.MONOSPACE, Typeface.BOLD);
        holoGearTv.setPadding(dp(ctx, 6), dp(ctx, 1.5f), dp(ctx, 6), dp(ctx, 1.5f));
        holoGearTv.setBackground(gradPill(0xCC0369A1, 0xCC0284C7, 0xAA7DD3FC, 0.8f, 7, ctx));
        top.addView(holoGearTv);

        holoRightTv = new TextView(ctx);
        holoRightTv.setText("▶");
        holoRightTv.setTextColor(0x44475569);
        holoRightTv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12f);
        holoRightTv.setPadding(dp(ctx, 7), 0, dp(ctx, 3), 0);
        top.addView(holoRightTv);

        holoCcTv = new TextView(ctx);
        holoCcTv.setText("CC");
        holoCcTv.setTextColor(0xFFECFEFF);
        holoCcTv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 8.2f);
        holoCcTv.setTypeface(Typeface.DEFAULT_BOLD);
        holoCcTv.setPadding(dp(ctx, 5), dp(ctx, 1.5f), dp(ctx, 5), dp(ctx, 1.5f));
        holoCcTv.setBackground(pill(0xCC0891B2, 0xFF67E8F9, 0.8f, 6, ctx));
        holoCcTv.setVisibility(View.GONE);
        LinearLayout.LayoutParams cclp = new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        cclp.leftMargin = dp(ctx, 4);
        top.addView(holoCcTv, cclp);

        holoEngTv = new TextView(ctx);
        holoEngTv.setText("ENG");
        holoEngTv.setTextColor(0xFFFECACA);
        holoEngTv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 8.2f);
        holoEngTv.setTypeface(Typeface.DEFAULT_BOLD);
        holoEngTv.setPadding(dp(ctx, 5), dp(ctx, 1.5f), dp(ctx, 5), dp(ctx, 1.5f));
        holoEngTv.setBackground(pill(0xCC991B1B, 0xFFF87171, 0.8f, 6, ctx));
        holoEngTv.setVisibility(View.GONE);
        LinearLayout.LayoutParams englp = new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        englp.leftMargin = dp(ctx, 4);
        top.addView(holoEngTv, englp);

        holoRoot.addView(top);

        // Bottom Row: ⛽ + Neon Gradient Fuel Bar + % + Cam Lock pill
        LinearLayout bot = new LinearLayout(ctx);
        bot.setOrientation(LinearLayout.HORIZONTAL);
        bot.setGravity(Gravity.CENTER_VERTICAL);
        LinearLayout.LayoutParams botLp = new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        botLp.topMargin = dp(ctx, 5);

        TextView fuelIcon = new TextView(ctx);
        fuelIcon.setText("⛽");
        fuelIcon.setTextSize(TypedValue.COMPLEX_UNIT_SP, 8.5f);
        fuelIcon.setPadding(0, 0, dp(ctx, 4), 0);
        bot.addView(fuelIcon);

        LinearLayout track = new LinearLayout(ctx);
        track.setOrientation(LinearLayout.HORIZONTAL);
        track.setBackground(pill(0xAA0F172A, 0x5538BDF8, 0.6f, 4, ctx));
        holoFuelFill = new View(ctx);
        holoFuelFill.setBackground(gradPill(0xFF06B6D4, 0xFF22C55E, 0, 0f, 4, ctx));
        track.addView(holoFuelFill, new LinearLayout.LayoutParams(holoTrackPx, dp(ctx, 5.5f)));
        bot.addView(track, new LinearLayout.LayoutParams(holoTrackPx, dp(ctx, 5.5f)));

        holoFuelPctTv = new TextView(ctx);
        holoFuelPctTv.setText("100%");
        holoFuelPctTv.setTextColor(0xFFE2E8F0);
        holoFuelPctTv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 8.5f);
        holoFuelPctTv.setTypeface(Typeface.MONOSPACE, Typeface.BOLD);
        holoFuelPctTv.setPadding(dp(ctx, 5), 0, 0, 0);
        bot.addView(holoFuelPctTv);

        holoCamTv = new TextView(ctx);
        holoCamTv.setText("🎥-8°");
        holoCamTv.setTextColor(0xFF7DD3FC);
        holoCamTv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 8f);
        holoCamTv.setTypeface(Typeface.DEFAULT_BOLD);
        holoCamTv.setPadding(dp(ctx, 5), 0, 0, 0);
        holoCamTv.setVisibility(View.GONE);
        bot.addView(holoCamTv);

        holoRoot.addView(bot, botLp);

        holoLp = new WindowManager.LayoutParams(
            WindowManager.LayoutParams.WRAP_CONTENT,
            WindowManager.LayoutParams.WRAP_CONTENT,
            WindowManager.LayoutParams.TYPE_APPLICATION_OVERLAY,
            WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE | WindowManager.LayoutParams.FLAG_LAYOUT_NO_LIMITS,
            PixelFormat.TRANSLUCENT
        );
        holoLp.gravity = Gravity.BOTTOM | Gravity.CENTER_HORIZONTAL;
        holoLp.x = sp != null ? sp.getInt("holo_v2_x", 0) : 0;
        holoLp.y = sp != null ? sp.getInt("holo_v2_y", dp(ctx, 52)) : dp(ctx, 52);
        setupHoloDrag(holoRoot);
        wm.addView(holoRoot, applySrcWindow(holoLp));
    }

    private static void setupHoloDrag(View v) {
        final int slopSq = ViewConfiguration.get(v.getContext()).getScaledTouchSlop() * ViewConfiguration.get(v.getContext()).getScaledTouchSlop();
        v.setOnTouchListener(new View.OnTouchListener() {
            float downX, downY;
            int startX, startY;
            boolean dragging;
            @Override public boolean onTouch(View view, MotionEvent e) {
                int act = e.getActionMasked();
                if (act == MotionEvent.ACTION_DOWN) {
                    downX = e.getRawX(); downY = e.getRawY();
                    startX = holoLp.x; startY = holoLp.y;
                    dragging = false;
                    return true;
                } else if (act == MotionEvent.ACTION_MOVE) {
                    float dx = e.getRawX() - downX, dy = e.getRawY() - downY;
                    if (!dragging && (dx * dx + dy * dy > slopSq)) dragging = true;
                    if (dragging) {
                        holoLp.x = startX + Math.round(dx);
                        holoLp.y = startY - Math.round(dy);
                        try { wm.updateViewLayout(holoRoot, holoLp); } catch (Throwable ignored) {}
                    }
                    return true;
                } else if (act == MotionEvent.ACTION_UP || act == MotionEvent.ACTION_CANCEL) {
                    if (dragging) {
                        SharedPreferences sp = prefs();
                        if (sp != null) sp.edit().putInt("holo_v2_x", holoLp.x).putInt("holo_v2_y", holoLp.y).apply();
                    } else if (act == MotionEvent.ACTION_UP) {
                        haptic(view, false);
                        setRealPanelVisible(!realPanelOpen);
                    }
                    return true;
                }
                return false;
            }
        });
    }

    private static TextView makeRealBtn(Context c, String label, int bg, final int cmd) {
        TextView b = new TextView(c);
        b.setText(label);
        b.setTextColor(Color.WHITE);
        b.setTextSize(TypedValue.COMPLEX_UNIT_SP, 8.8f);
        b.setTypeface(Typeface.DEFAULT_BOLD);
        b.setSingleLine(true);
        b.setMaxLines(1);
        b.setIncludeFontPadding(false);
        b.setGravity(Gravity.CENTER);
        b.setBackground(pill(bg, 0x44FFFFFF, 0.6f, 7, c));
        b.setOnClickListener(new View.OnClickListener() {
            @Override public void onClick(View v) {
                wakeUi();
                haptic(v, false);
                PoliceBridge.send(cmd);
                lastStatusRaw = "";
                refreshStatusNow();
            }
        });
        return b;
    }

    private static void addRealRow(Context c, View... views) {
        LinearLayout row = new LinearLayout(c);
        row.setOrientation(LinearLayout.HORIZONTAL);
        LinearLayout.LayoutParams rlp = new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        rlp.bottomMargin = dp(c, 3.5f);
        for (int i = 0; i < views.length; i++) {
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, dp(c, 28), 1f);
            if (i > 0) lp.leftMargin = dp(c, 3.5f);
            row.addView(views[i], lp);
        }
        realPanel.addView(row, rlp);
    }

    private static void buildRealismPanel(Context ctx, SharedPreferences sp) {
        realPanel = new LinearLayout(ctx);
        realPanel.setOrientation(LinearLayout.VERTICAL);
        realPanel.setPadding(dp(ctx, 7), dp(ctx, 6), dp(ctx, 7), dp(ctx, 5));
        realPanel.setBackground(pill(0xCC07101E, 0x8838BDF8, 1.0f, 14, ctx));
        realPanel.setVisibility(View.GONE);

        LinearLayout hdr = new LinearLayout(ctx);
        hdr.setOrientation(LinearLayout.HORIZONTAL);
        hdr.setGravity(Gravity.CENTER_VERTICAL);
        realHeaderTv = new TextView(ctx);
        realHeaderTv.setText("★ THỰC TẾ · Uy tín: +10");
        realHeaderTv.setTextColor(0xFF7DD3FC);
        realHeaderTv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 9.5f);
        realHeaderTv.setTypeface(Typeface.DEFAULT_BOLD);
        realHeaderTv.setSingleLine(true);
        hdr.addView(realHeaderTv, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));

        TextView closeBtn = new TextView(ctx);
        closeBtn.setText("✕");
        closeBtn.setTextColor(0xFFCBD5E1);
        closeBtn.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11f);
        closeBtn.setPadding(dp(ctx, 8), dp(ctx, 1), dp(ctx, 2), dp(ctx, 1));
        closeBtn.setOnClickListener(new View.OnClickListener() {
            @Override public void onClick(View v) { haptic(v, false); setRealPanelVisible(false); }
        });
        hdr.addView(closeBtn);
        LinearLayout.LayoutParams hlp = new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        hlp.bottomMargin = dp(ctx, 4.5f);
        realPanel.addView(hdr, hlp);

        // Row 1: Driving signals & Cruise Control
        addRealRow(ctx,
            makeRealBtn(ctx, "◀ Trái", 0xCC1E293B, PoliceBridge.CMD_REAL_IND_L),
            makeRealBtn(ctx, "⚠ Hazard", 0xCCB45309, PoliceBridge.CMD_REAL_HAZARD),
            makeRealBtn(ctx, "Phải ▶", 0xCC1E293B, PoliceBridge.CMD_REAL_IND_R),
            makeRealBtn(ctx, "CC Ga", 0xCC0E7490, PoliceBridge.CMD_REAL_CRUISE)
        );
        // Row 2: Fuel, Wash & Camera Vertical Pitch Lock (#48)
        btnRefuel = makeRealBtn(ctx, "⛽ Đổ xăng", 0xCC1E293B, PoliceBridge.CMD_REAL_REFUEL);
        btnCamLock = makeRealBtn(ctx, "🎥 Khóa Cam", 0xCC1E293B, PoliceBridge.CMD_REAL_CAM_LOCK);
        btnCamAngle = makeRealBtn(ctx, "Góc -8°", 0xCC334155, PoliceBridge.CMD_REAL_CAM_ANGLE);
        addRealRow(ctx,
            btnRefuel,
            makeRealBtn(ctx, "🚿 Rửa xe", 0xCC0369A1, PoliceBridge.CMD_REAL_WASH),
            btnCamLock,
            btnCamAngle
        );
        // Row 3: Roadside Rescue (#11) & Citizen 115 / 114 (#82)
        addRealRow(ctx,
            makeRealBtn(ctx, "⛽ Cứu xăng", 0xCC0F766E, PoliceBridge.CMD_REAL_RESCUE_GAS),
            makeRealBtn(ctx, "🔧 Sửa máy", 0xCC0F766E, PoliceBridge.CMD_REAL_RESCUE_FIX),
            makeRealBtn(ctx, "🚑 Gọi 115", 0xCCDC2626, PoliceBridge.CMD_REAL_CALL_115),
            makeRealBtn(ctx, "🚒 Gọi 114", 0xCCB91C1C, PoliceBridge.CMD_REAL_CALL_114)
        );
        // Row 4: Off-Duty Jobs (#79) & Bounty Hunter (#84)
        addRealRow(ctx,
            makeRealBtn(ctx, "🚕 Grab", 0xCC15803D, PoliceBridge.CMD_REAL_JOB_GRAB),
            makeRealBtn(ctx, "📦 Giao hàng", 0xCC1D4ED8, PoliceBridge.CMD_REAL_JOB_DELIV),
            makeRealBtn(ctx, "🎯 Truy nã", 0xCC7C3AED, PoliceBridge.CMD_REAL_JOB_BOUNTY),
            makeRealBtn(ctx, "✕ Hủy việc", 0xCC475569, PoliceBridge.CMD_REAL_JOB_CANCEL)
        );
        // Row 5: World & Realism Toggles (#88, #72, #5, #8+#27)
        btnBlackout = makeRealBtn(ctx, "💡 Cúp điện", 0xCC334155, PoliceBridge.CMD_REAL_BLACKOUT);
        addRealRow(ctx,
            btnBlackout,
            makeRealBtn(ctx, "👁 Nhân chứng", 0xCC334155, PoliceBridge.CMD_REAL_WITNESS),
            makeRealBtn(ctx, "⛽ Hệ xăng", 0xCC334155, PoliceBridge.CMD_REAL_FUEL_TOG),
            makeRealBtn(ctx, "⚙ Va chạm", 0xCC334155, PoliceBridge.CMD_REAL_CRASH_TOG)
        );

        realPanelLp = new WindowManager.LayoutParams(
            dp(ctx, 272),
            WindowManager.LayoutParams.WRAP_CONTENT,
            WindowManager.LayoutParams.TYPE_APPLICATION_OVERLAY,
            WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE | WindowManager.LayoutParams.FLAG_LAYOUT_NO_LIMITS,
            PixelFormat.TRANSLUCENT
        );
        realPanelLp.gravity = Gravity.CENTER_VERTICAL | Gravity.START;
        realPanelLp.x = sp != null ? sp.getInt("real_x", dp(ctx, 12)) : dp(ctx, 12);
        realPanelLp.y = sp != null ? sp.getInt("real_y", 0) : 0;
        setupRealPanelDrag(hdr);
        wm.addView(realPanel, applySrcWindow(realPanelLp));
    }

    private static void setupRealPanelDrag(View hdr) {
        hdr.setOnTouchListener(new View.OnTouchListener() {
            float downX, downY;
            int startX, startY;
            @Override public boolean onTouch(View v, MotionEvent e) {
                int act = e.getActionMasked();
                if (act == MotionEvent.ACTION_DOWN) {
                    downX = e.getRawX(); downY = e.getRawY();
                    startX = realPanelLp.x; startY = realPanelLp.y;
                    return true;
                } else if (act == MotionEvent.ACTION_MOVE) {
                    realPanelLp.x = startX + Math.round(e.getRawX() - downX);
                    realPanelLp.y = startY + Math.round(e.getRawY() - downY);
                    try { wm.updateViewLayout(realPanel, realPanelLp); } catch (Throwable ignored) {}
                    return true;
                } else if (act == MotionEvent.ACTION_UP || act == MotionEvent.ACTION_CANCEL) {
                    SharedPreferences sp = prefs();
                    if (sp != null) sp.edit().putInt("real_x", realPanelLp.x).putInt("real_y", realPanelLp.y).apply();
                    return true;
                }
                return false;
            }
        });
    }

    private static void maybeShowNewsBanner(String news) {
        if (alertBanner == null || appCtx == null || news == null || news.length() < 4) return;
        long now = SystemClock.uptimeMillis();
        if (news.equals(lastNewsRaw) && (now - lastNewsMs < 4200L)) return;
        lastNewsRaw = news;
        lastNewsMs = now;
        alertIsCallout = false;

        String display = "📰 " + news;
        if (display.length() > 62) display = display.substring(0, 61) + "…";
        alertBanner.setText(display);
        alertBanner.setBackground(pill(0xE07F1D1D, 0xFFFACC15, 1.0f, 14, appCtx));
        alertBanner.animate().cancel();
        alertBanner.setAlpha(0f);
        alertBanner.setVisibility(View.VISIBLE);
        try { wm.updateViewLayout(alertBanner, alertLp); } catch (Throwable ignored) {}
        alertBanner.animate().alpha(1f).setDuration(180).start();
        haptic(alertBanner, true);
        MAIN.removeCallbacks(HIDE_BANNER_TASK);
        MAIN.postDelayed(HIDE_BANNER_TASK, 4200);
    }

    private static void updateHoloAndRealismUi(boolean inVeh, String realCsv) {
        // 3D Holo HUD is now drawn natively in world-space attached to the car (no duplicate 2D box)
        if (holoRoot != null && holoRoot.getVisibility() != View.GONE) {
            holoRoot.setVisibility(View.GONE);
        }
        if (realCsv == null || realCsv.isEmpty()) return;
        String[] p = realCsv.split(",");
        if (p.length < 13) return;
        try {
            int spd = Integer.parseInt(p[0]);
            int gear = Integer.parseInt(p[1]);
            int fuel = Integer.parseInt(p[2]);
            int ind = Integer.parseInt(p[3]);
            int cc = Integer.parseInt(p[4]);
            int eng = Integer.parseInt(p[5]);
            int honor = Integer.parseInt(p[6]);
            int camLock = Integer.parseInt(p[7]);
            int camDeg = Integer.parseInt(p[8]);
            int blk = Integer.parseInt(p[9]);
            int nearGas = Integer.parseInt(p[10]);
            int injured = Integer.parseInt(p[11]);

            boolean blinkOn = ((SystemClock.uptimeMillis() / 360L) & 1L) == 0L;

            if (inVeh && holoRoot != null && appCtx != null) {
                holoSpeedTv.setText(String.valueOf(spd));
                String gTxt = (spd == 0 && gear <= 1) ? "P" : (gear == 0 ? "R" : ("D" + gear));
                holoGearTv.setText(gTxt);
                holoLeftTv.setTextColor(((ind & 1) != 0 && blinkOn) ? 0xFFFACC15 : 0x3364748B);
                holoRightTv.setTextColor(((ind & 2) != 0 && blinkOn) ? 0xFFFACC15 : 0x3364748B);
                holoCcTv.setVisibility(cc != 0 ? View.VISIBLE : View.GONE);
                holoEngTv.setVisibility(eng != 0 ? View.VISIBLE : View.GONE);

                int fClamped = Math.max(0, Math.min(100, fuel));
                int w = Math.max(dp(appCtx, 3), (holoTrackPx * fClamped) / 100);
                ViewGroup.LayoutParams flp = holoFuelFill.getLayoutParams();
                if (flp.width != w) {
                    flp.width = w;
                    holoFuelFill.setLayoutParams(flp);
                }
                if (fClamped <= 15) {
                    holoFuelFill.setBackground(pill(blinkOn ? 0xFFEF4444 : 0xFF7F1D1D, 0, 0f, 4, appCtx));
                } else if (fClamped <= 30) {
                    holoFuelFill.setBackground(gradPill(0xFFF59E0B, 0xFFFACC15, 0, 0f, 4, appCtx));
                } else {
                    holoFuelFill.setBackground(gradPill(0xFF06B6D4, 0xFF22C55E, 0, 0f, 4, appCtx));
                }
                holoFuelPctTv.setText(fClamped + "%");
                holoFuelPctTv.setTextColor(fClamped <= 15 ? 0xFFFCA5A5 : 0xFFCBD5E1);

                if (camLock != 0) {
                    holoCamTv.setText("🎥" + camDeg + "°");
                    holoCamTv.setVisibility(View.VISIBLE);
                } else {
                    holoCamTv.setVisibility(View.GONE);
                }
            }

            if (realPanelOpen && appCtx != null) {
                if (realHeaderTv != null) {
                    String hSign = honor >= 0 ? ("+" + honor) : String.valueOf(honor);
                    realHeaderTv.setText("★ THỰC TẾ · Uy tín: " + hSign + (injured != 0 ? " 🩹" : ""));
                    realHeaderTv.setTextColor(honor >= 20 ? 0xFF4ADE80 : (honor < 0 ? 0xFFFCA5A5 : 0xFF7DD3FC));
                }
                if (btnRefuel != null) {
                    btnRefuel.setBackground(pill(nearGas != 0 ? 0xDD16A34A : 0xCC1E293B, 0x55FFFFFF, 0.6f, 7, appCtx));
                }
                if (btnCamLock != null) {
                    btnCamLock.setText(camLock != 0 ? "🎥 Cam: BẬT" : "🎥 Khóa Cam");
                    btnCamLock.setBackground(pill(camLock != 0 ? 0xDD0284C7 : 0xCC1E293B, 0x55FFFFFF, 0.6f, 7, appCtx));
                }
                if (btnCamAngle != null) {
                    btnCamAngle.setText("Góc " + camDeg + "°");
                }
                if (btnBlackout != null) {
                    btnBlackout.setBackground(pill(blk != 0 ? 0xDDD97706 : 0xCC334155, 0x55FFFFFF, 0.6f, 7, appCtx));
                }
            }
        } catch (Throwable ignored) {}
    }

    private static void refreshStatusNow() {
        if (!attached) return;
        String st = PoliceBridge.status();
        if (st == null) return;
        boolean inVeh = st.contains("Veh:1");
        lastInVeh = inVeh;

        // Parse |R:... and |N:... cleanly before checking hint
        String realCsv = "";
        String newsMsg = "";
        String baseSt = st;
        int ni = st.indexOf("|NEWS:");
        if (ni >= 0) {
            newsMsg = st.substring(ni + 6).trim();
            baseSt = st.substring(0, ni);
        }
        int ri = baseSt.indexOf("|R:");
        if (ri >= 0) {
            realCsv = baseSt.substring(ri + 3).trim();
            baseSt = baseSt.substring(0, ri);
        }

        // Always update Holo HUD blinking & telemetry when in vehicle or panel open
        updateHoloAndRealismUi(inVeh, realCsv);
        if (!newsMsg.isEmpty()) maybeShowNewsBanner(newsMsg);

        if (baseSt.equals(lastStatusRaw)) return;
        lastStatusRaw = baseSt;

        boolean on = baseSt.contains("Duty:ON");
        String hint = "";
        int hi = baseSt.indexOf("|H:");
        if (hi >= 0) hint = baseSt.substring(hi + 3);

        if (badgeCodeTv != null) {
            badgeCodeTv.setText(on ? "10-8" : "10-7");
            badgeCodeTv.setTextColor(on ? 0xFF4ADE80 : 0xFFFFFFFF);
        }
        if (miniStatusTv != null && miniPadOpen) {
            miniStatusTv.setText(on ? "10-8 · D-PAD" : "10-7 · D-PAD");
        }

        maybeShowAlertBanner(hint);

        String mode;
        String hLow = hint.toLowerCase();
        if (hLow.contains("tu do") || hLow.contains("duty")) mode = "LOCKER";
        else if (hLow.contains("bai xe") || hLow.contains("garage")) mode = "GARAGE";
        else if (hLow.contains("callout") || hLow.contains("accept") || hLow.contains("nhiem vu") || hLow.contains("vu viec:")) mode = "CALLOUT";
        else if (on && !inVeh && (hLow.contains("window") || hLow.contains("traffic stop") || hLow.contains("dung xe") || hLow.contains("tai xe"))) mode = "STOP_WINDOW";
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
                MAIN.postDelayed(this, lastInVeh ? 180 : 480);
            }
        }, 300);
    }

    public static void detach() {
        MAIN.post(new Runnable() {
            @Override public void run() {
                attached = false;
                MAIN.removeCallbacksAndMessages(null);
                try { if (wm != null && badgeRoot != null) wm.removeView(badgeRoot); } catch (Throwable ignored) {}
                try { if (wm != null && alertBanner != null) wm.removeView(alertBanner); } catch (Throwable ignored) {}
                try { if (wm != null && smartBar != null) wm.removeView(smartBar); } catch (Throwable ignored) {}
                try { if (wm != null && miniPad != null) wm.removeView(miniPad); } catch (Throwable ignored) {}
                try { if (wm != null && holoRoot != null) wm.removeView(holoRoot); } catch (Throwable ignored) {}
                try { if (wm != null && realPanel != null) wm.removeView(realPanel); } catch (Throwable ignored) {}
                badgeRoot = null;
                alertBanner = null;
                smartBar = null;
                miniPad = null;
                holoRoot = null;
                realPanel = null;
            }
        });
    }
}