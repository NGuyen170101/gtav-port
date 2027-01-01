package com.thegwchr.fuzzy.police;

import android.content.Context;
import android.content.SharedPreferences;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.PixelFormat;
import android.graphics.RectF;
import android.graphics.Shader;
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

    // 5) Hardware-Accelerated Frameless Vector Holo HUD (#18 + #20)
    private static HoloView holoView;
    private static WindowManager.LayoutParams holoLp;

    // 6) Compact Realism Suite Panel ("Thuc Te")
    private static LinearLayout realPanel;
    private static WindowManager.LayoutParams realPanelLp;
    private static TextView realHeaderTv;
    private static int cachedHonor = -999, cachedCamLock = -1, cachedCamDeg = -999;
    private static int cachedNearGas = -1, cachedBlackout = -1, cachedInjured = -1;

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
            addSmartChip(appCtx, "◀", 0xCC1E293B, PoliceBridge.CMD_REAL_IND_L, 0, false);
            addSmartChip(appCtx, "⚠", 0xCCB45309, PoliceBridge.CMD_REAL_HAZARD, 0, false);
            addSmartChip(appCtx, "▶", 0xCC1E293B, PoliceBridge.CMD_REAL_IND_R, 0, false);
            addSmartChip(appCtx, "Dừng Xe", 0xDDB91C1C, PoliceBridge.CMD_PULLOVER, 0, false);
            addSmartChip(appCtx, "Đèn·Còi", 0xDDD97706, PoliceBridge.CMD_SIREN, PoliceBridge.CMD_DISPATCH, false);
            addSmartChip(appCtx, "MDT", 0xDD0F766E, PoliceBridge.CMD_MDT, 0, true);
        } else if ("OFF_CAR".equals(mode)) {
            addSmartChip(appCtx, "◀", 0xCC1E293B, PoliceBridge.CMD_REAL_IND_L, 0, false);
            addSmartChip(appCtx, "⚠", 0xCCB45309, PoliceBridge.CMD_REAL_HAZARD, 0, false);
            addSmartChip(appCtx, "▶", 0xCC1E293B, PoliceBridge.CMD_REAL_IND_R, 0, false);
            addSmartChip(appCtx, "CC", 0xCC0E7490, PoliceBridge.CMD_REAL_CRUISE, 0, false);
            addSmartChip(appCtx, "Menu", 0xCC1D4ED8, PoliceBridge.CMD_OPEN_MENU, 0, true);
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

    // Hardware-accelerated Compact Frameless Vector Holo HUD (ZERO software blur -> zero thermal/FPS drop!)
    private static final class HoloView extends View {
        private final Paint rpmGlowPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint rpmPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint rpmBgPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint speedStrokePaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint speedPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint unitPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint gearBgPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint gearEdgePaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint gearTxtPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint arrowPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint fuelTrackPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint fuelFillPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint fuelTxtPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint tagPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Path segPath = new Path();
        private final Path arrowPath = new Path();
        private final RectF rect = new RectF();
        private final float d;

        int spd = 0, gear = -1, fuel = 100, ind = 0, cc = 0, eng = 0, rpm = 15, camLock = 0, camDeg = -8, refuel = 0;
        float dispRpm = 15f;
        float offsetX = 0f, offsetY = 0f;
        boolean blinkOn = true;

        HoloView(Context c) {
            super(c);
            d = c.getResources().getDisplayMetrics().density;
            // Pure GPU hardware layer (no LAYER_TYPE_SOFTWARE!) for constant 60fps without thermal drop

            rpmBgPaint.setColor(0x550B1628);
            rpmBgPaint.setStyle(Paint.Style.FILL);

            rpmGlowPaint.setStyle(Paint.Style.STROKE);
            rpmGlowPaint.setStrokeWidth(2.4f * d);
            rpmPaint.setStyle(Paint.Style.FILL);

            Typeface spdTf = Typeface.create(Typeface.SANS_SERIF, Typeface.BOLD_ITALIC);
            speedStrokePaint.setColor(0xAA0284C7);
            speedStrokePaint.setTextSize(26.5f * d);
            speedStrokePaint.setTypeface(spdTf);
            speedStrokePaint.setTextAlign(Paint.Align.CENTER);
            speedStrokePaint.setStyle(Paint.Style.STROKE);
            speedStrokePaint.setStrokeWidth(2.6f * d);

            speedPaint.setColor(0xFFF8FAFC);
            speedPaint.setTextSize(26.5f * d);
            speedPaint.setTypeface(spdTf);
            speedPaint.setTextAlign(Paint.Align.CENTER);

            unitPaint.setColor(0xFF7DD3FC);
            unitPaint.setTextSize(7.2f * d);
            unitPaint.setTypeface(Typeface.create(Typeface.SANS_SERIF, Typeface.BOLD));
            unitPaint.setTextAlign(Paint.Align.LEFT);

            gearBgPaint.setColor(0x880C4A6E);
            gearBgPaint.setStyle(Paint.Style.FILL);
            gearEdgePaint.setColor(0xEE67E8F9);
            gearEdgePaint.setStyle(Paint.Style.STROKE);
            gearEdgePaint.setStrokeWidth(1.0f * d);

            gearTxtPaint.setColor(0xFFE0F2FE);
            gearTxtPaint.setTextSize(11f * d);
            gearTxtPaint.setTypeface(Typeface.create(Typeface.SANS_SERIF, Typeface.BOLD));
            gearTxtPaint.setTextAlign(Paint.Align.CENTER);

            arrowPaint.setStyle(Paint.Style.STROKE);
            arrowPaint.setStrokeWidth(2.1f * d);
            arrowPaint.setStrokeCap(Paint.Cap.ROUND);
            arrowPaint.setStrokeJoin(Paint.Join.ROUND);

            fuelTrackPaint.setColor(0x880F172A);
            fuelTrackPaint.setStyle(Paint.Style.FILL);
            fuelFillPaint.setStyle(Paint.Style.FILL);

            fuelTxtPaint.setColor(0xFFE2E8F0);
            fuelTxtPaint.setTextSize(8f * d);
            fuelTxtPaint.setTypeface(Typeface.MONOSPACE);
            fuelTxtPaint.setTextAlign(Paint.Align.LEFT);

            tagPaint.setTextSize(7.5f * d);
            tagPaint.setTypeface(Typeface.DEFAULT_BOLD);
            tagPaint.setTextAlign(Paint.Align.CENTER);
        }

        void updateData(int s, int g, int f, int iMask, int cOn, int eOn, int rPct, int cLock, int cDeg, int rf, int hx, int hy, boolean blk) {
            spd = s; gear = g; fuel = f; ind = iMask; cc = cOn; eng = eOn;
            rpm = rPct; camLock = cLock; camDeg = cDeg; refuel = rf; blinkOn = blk;
            dispRpm += (rPct - dispRpm) * 0.48f;
            // Tighter car-hugging relative parallax (±42dp X, ±32dp Y)
            float tx = ((hx - 680) / 100f) * 34f * d;
            float ty = ((hy - 680) / 100f) * 28f * d;
            offsetX += (tx - offsetX) * 0.35f;
            offsetY += (ty - offsetY) * 0.35f;
            setTranslationX(offsetX);
            setTranslationY(offsetY);
            invalidate();
        }

        @Override protected void onDraw(Canvas cv) {
            float w = getWidth();
            float padX = 8f * d;
            float topY = 8f * d;

            // 1) Compact Sweeping Curved 14-Segment Neon RPM Bar
            int segs = 14;
            float active = (dispRpm / 100f) * segs;
            float totalW = w - padX * 2f;
            float step = totalW / segs;
            float gap = 1.8f * d;

            for (int i = 0; i < segs; i++) {
                float t = i / (float)(segs - 1);
                float x0 = padX + i * step;
                float x1 = x0 + step - gap;
                float yCurve0 = (t < 0.36f) ? ((0.36f - t) * (0.36f - t) * 88f * d) : (-(t - 0.36f) * 4.5f * d);
                float tNext = Math.min(1f, (i + 1) / (float)(segs - 1));
                float yCurve1 = (tNext < 0.36f) ? ((0.36f - tNext) * (0.36f - tNext) * 88f * d) : (-(tNext - 0.36f) * 4.5f * d);
                float barH = (5.8f + t * 3.4f) * d;
                float skew = 2.8f * d;

                segPath.reset();
                segPath.moveTo(x0 + skew, topY + yCurve0);
                segPath.lineTo(x1 + skew, topY + yCurve1);
                segPath.lineTo(x1, topY + yCurve1 + barH);
                segPath.lineTo(x0, topY + yCurve0 + barH);
                segPath.close();

                boolean lit = (i + 0.3f) <= active;
                if (lit) {
                    int col;
                    if (i < 6) col = 0xFF22D3EE;
                    else if (i < 9) col = 0xFF3B82F6;
                    else if (i < 12) col = 0xFFFBBF24;
                    else col = (dispRpm > 90f && !blinkOn) ? 0xAAEF4444 : 0xFFEF4444;
                    rpmGlowPaint.setColor((col & 0x00FFFFFF) | 0x44000000);
                    cv.drawPath(segPath, rpmGlowPaint);
                    rpmPaint.setColor(col);
                    cv.drawPath(segPath, rpmPaint);
                } else {
                    cv.drawPath(segPath, rpmBgPaint);
                }
            }

            // 2) Turn signal neon amber chevrons '<' '>'
            float midY = 39f * d;
            if (((ind & 1) != 0) && blinkOn) {
                arrowPaint.setColor(0xFFFBBF24);
                arrowPath.reset();
                arrowPath.moveTo(20f * d, midY - 5.5f * d);
                arrowPath.lineTo(13.5f * d, midY);
                arrowPath.lineTo(20f * d, midY + 5.5f * d);
                cv.drawPath(arrowPath, arrowPaint);
            }
            if (((ind & 2) != 0) && blinkOn) {
                arrowPaint.setColor(0xFFFBBF24);
                arrowPath.reset();
                arrowPath.moveTo(w - 17f * d, midY - 5.5f * d);
                arrowPath.lineTo(w - 10.5f * d, midY);
                arrowPath.lineTo(w - 17f * d, midY + 5.5f * d);
                cv.drawPath(arrowPath, arrowPaint);
            }

            // 3) Crisp Speed + KM/H
            float spdX = w * 0.43f;
            float spdBaseY = 49f * d;
            String spdStr = String.valueOf(spd);
            cv.drawText(spdStr, spdX, spdBaseY, speedStrokePaint);
            cv.drawText(spdStr, spdX, spdBaseY, speedPaint);
            cv.drawText("KM/H", spdX + 28f * d, spdBaseY - 0.5f * d, unitPaint);

            // 4) Real Gear Badge (P / R / D1..D6)
            String gTxt = (gear < 0) ? "P" : (gear == 0 ? "R" : ("D" + gear));
            float gx = spdX + 29f * d;
            float gy = 23f * d;
            float gw = 22f * d, gh = 17f * d;
            rect.set(gx, gy, gx + gw, gy + gh);
            cv.drawRoundRect(rect, 4f * d, 4f * d, gearBgPaint);
            cv.drawRoundRect(rect, 4f * d, 4f * d, gearEdgePaint);
            cv.drawText(gTxt, gx + gw * 0.5f, gy + 12.2f * d, gearTxtPaint);

            // 5) Slim Neon Fuel Bar + %
            float fy = 57f * d;
            float fx = 24f * d;
            float fw = w - 66f * d;
            float fh = 4.5f * d;
            rect.set(fx, fy, fx + fw, fy + fh);
            cv.drawRoundRect(rect, 2.5f * d, 2.5f * d, fuelTrackPaint);

            int fClamped = Math.max(0, Math.min(100, fuel));
            float fillW = Math.max(2.5f * d, fw * (fClamped / 100f));
            int fCol = (refuel != 0) ? 0xFF4ADE80
                     : (fClamped <= 15) ? (blinkOn ? 0xFFEF4444 : 0xFF7F1D1D)
                     : (fClamped <= 30) ? 0xFFFBBF24 : 0xFF38BDF8;
            fuelFillPaint.setColor(fCol);
            rect.set(fx, fy, fx + fillW, fy + fh);
            cv.drawRoundRect(rect, 2.5f * d, 2.5f * d, fuelFillPaint);

            fuelTxtPaint.setColor(refuel != 0 ? 0xFF4ADE80 : (fClamped <= 15 ? 0xFFFCA5A5 : 0xFFE2E8F0));
            cv.drawText(fClamped + "%", fx + fw + 5f * d, fy + 5f * d, fuelTxtPaint);

            // 6) Live Auto-Refueling or CC / ENG / CAM tags
            if (refuel != 0) {
                tagPaint.setColor(0xFF4ADE80);
                cv.drawText("⛽ ĐANG BƠM XĂNG...", w * 0.5f, fy + 14.5f * d, tagPaint);
            } else {
                StringBuilder sb = new StringBuilder();
                if (cc != 0) sb.append("CC  ");
                if (eng != 0) sb.append("ENG  ");
                if (camLock != 0) sb.append("CAM ").append(camDeg).append("°");
                if (sb.length() > 0) {
                    tagPaint.setColor(eng != 0 ? 0xFFF87171 : 0xFF67E8F9);
                    cv.drawText(sb.toString().trim(), w * 0.5f, fy + 14f * d, tagPaint);
                }
            }
        }
    }

    private static void buildHoloHud(Context ctx, SharedPreferences sp) {
        holoView = new HoloView(ctx);
        holoView.setVisibility(View.GONE);
        holoLp = new WindowManager.LayoutParams(
            dp(ctx, 156),
            dp(ctx, 78),
            WindowManager.LayoutParams.TYPE_APPLICATION_OVERLAY,
            WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE | WindowManager.LayoutParams.FLAG_LAYOUT_NO_LIMITS,
            PixelFormat.TRANSLUCENT
        );
        holoLp.gravity = Gravity.BOTTOM | Gravity.END;
        holoLp.x = sp != null ? sp.getInt("holo_v4_x", dp(ctx, 152)) : dp(ctx, 152);
        holoLp.y = sp != null ? sp.getInt("holo_v4_y", dp(ctx, 64)) : dp(ctx, 64);
        setupHoloDrag(holoView);
        wm.addView(holoView, applySrcWindow(holoLp));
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
                        holoLp.x = startX - Math.round(dx);
                        holoLp.y = startY - Math.round(dy);
                        try { wm.updateViewLayout(holoView, holoLp); } catch (Throwable ignored) {}
                    }
                    return true;
                } else if (act == MotionEvent.ACTION_UP || act == MotionEvent.ACTION_CANCEL) {
                    if (dragging) {
                        SharedPreferences sp = prefs();
                        if (sp != null) sp.edit().putInt("holo_v4_x", holoLp.x).putInt("holo_v4_y", holoLp.y).apply();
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

    private static int activeRealTab = 0;
    private static LinearLayout realTabBar, realContentWrap;
    private static TextView[] realTabBtns = new TextView[4];
    private static TextView trCamStateTv, trCamDegTv, trGasRowTv, trBlkStateTv;

    private static TextView makeTrainerRow(Context c, String title, String badge, final int cmd, final TextView[] badgeOut) {
        LinearLayout row = new LinearLayout(c);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setGravity(Gravity.CENTER_VERTICAL);
        row.setPadding(dp(c, 9), dp(c, 6.5f), dp(c, 9), dp(c, 6.5f));
        row.setBackground(pill(0x88111B2E, 0x3360A5FA, 0.6f, 8, c));

        TextView tv = new TextView(c);
        tv.setText(title);
        tv.setTextColor(0xFFF1F5F9);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 9.6f);
        tv.setTypeface(Typeface.DEFAULT_BOLD);
        tv.setSingleLine(true);
        row.addView(tv, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));

        TextView bv = null;
        if (badge != null) {
            bv = new TextView(c);
            bv.setText(badge);
            bv.setTextColor(0xFF7DD3FC);
            bv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 8.6f);
            bv.setTypeface(Typeface.DEFAULT_BOLD);
            bv.setPadding(dp(c, 6), dp(c, 1.5f), dp(c, 6), dp(c, 1.5f));
            bv.setBackground(pill(0x660F172A, 0x5538BDF8, 0.6f, 6, c));
            row.addView(bv);
            if (badgeOut != null && badgeOut.length > 0) badgeOut[0] = bv;
        }

        row.setOnClickListener(new View.OnClickListener() {
            @Override public void onClick(View v) {
                wakeUi();
                haptic(v, false);
                PoliceBridge.send(cmd);
                lastStatusRaw = "";
                refreshStatusNow();
            }
        });

        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        lp.bottomMargin = dp(c, 4);
        realContentWrap.addView(row, lp);
        return tv;
    }

    private static void addCamStepperRow(Context c) {
        LinearLayout row = new LinearLayout(c);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setGravity(Gravity.CENTER_VERTICAL);
        row.setPadding(dp(c, 9), dp(c, 5), dp(c, 6), dp(c, 5));
        row.setBackground(pill(0x88111B2E, 0x3360A5FA, 0.6f, 8, c));

        trCamDegTv = new TextView(c);
        trCamDegTv.setText("Góc khóa: " + (cachedCamDeg == -999 ? -8 : cachedCamDeg) + "°");
        trCamDegTv.setTextColor(0xFFE2E8F0);
        trCamDegTv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 9.5f);
        trCamDegTv.setTypeface(Typeface.DEFAULT_BOLD);
        row.addView(trCamDegTv, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));

        TextView minus = new TextView(c);
        minus.setText(" −2° ");
        minus.setTextColor(Color.WHITE);
        minus.setTextSize(TypedValue.COMPLEX_UNIT_SP, 9.5f);
        minus.setTypeface(Typeface.DEFAULT_BOLD);
        minus.setPadding(dp(c, 6), dp(c, 3), dp(c, 6), dp(c, 3));
        minus.setBackground(pill(0xCC1E293B, 0x5538BDF8, 0.6f, 6, c));
        minus.setOnClickListener(new View.OnClickListener() {
            @Override public void onClick(View v) { wakeUi(); haptic(v, false); PoliceBridge.send(PoliceBridge.CMD_REAL_CAM_ANGLE); }
        });
        row.addView(minus);

        TextView plus = new TextView(c);
        plus.setText(" +2° ");
        plus.setTextColor(Color.WHITE);
        plus.setTextSize(TypedValue.COMPLEX_UNIT_SP, 9.5f);
        plus.setTypeface(Typeface.DEFAULT_BOLD);
        plus.setPadding(dp(c, 6), dp(c, 3), dp(c, 6), dp(c, 3));
        plus.setBackground(pill(0xCC1E293B, 0x5538BDF8, 0.6f, 6, c));
        LinearLayout.LayoutParams plp = new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        plp.leftMargin = dp(c, 4);
        plus.setOnClickListener(new View.OnClickListener() {
            @Override public void onClick(View v) { wakeUi(); haptic(v, false); PoliceBridge.send(PoliceBridge.CMD_REAL_CAM_PLUS); }
        });
        row.addView(plus, plp);

        LinearLayout.LayoutParams rlp = new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        rlp.bottomMargin = dp(c, 4);
        realContentWrap.addView(row, rlp);
    }

    private static void switchRealTab(Context c, int tab) {
        activeRealTab = tab;
        for (int i = 0; i < 4; i++) {
            if (realTabBtns[i] == null) continue;
            boolean sel = (i == tab);
            realTabBtns[i].setTextColor(sel ? 0xFFFFFFFF : 0xFF94A3B8);
            realTabBtns[i].setBackground(pill(sel ? 0xDD0284C7 : 0x550F172A, sel ? 0xAA7DD3FC : 0x33475569, 0.7f, 7, c));
        }
        realContentWrap.removeAllViews();
        trCamStateTv = null; trCamDegTv = null; trGasRowTv = null; trBlkStateTv = null;

        if (tab == 0) { // Xe
            trGasRowTv = makeTrainerRow(c, cachedNearGas == 1 ? "⛽ Đổ đầy bình xăng" : "⛽ GPS Trạm xăng gần nhất", "TỰ BƠM", PoliceBridge.CMD_REAL_REFUEL, null);
            makeTrainerRow(c, "🚗 Ga tự động (Cruise)", "CC", PoliceBridge.CMD_REAL_CRUISE, null);
            makeTrainerRow(c, "🚿 Rửa sạch xe", "-$30", PoliceBridge.CMD_REAL_WASH, null);
            makeTrainerRow(c, "⛽ Cứu hộ châm xăng", "+40%", PoliceBridge.CMD_REAL_RESCUE_GAS, null);
            makeTrainerRow(c, "🔧 Cứu hộ sửa máy", "-$250", PoliceBridge.CMD_REAL_RESCUE_FIX, null);
        } else if (tab == 1) { // Cam
            TextView[] out = new TextView[1];
            makeTrainerRow(c, "🎥 Khóa trục dọc (Góc đang nhìn)", cachedCamLock == 1 ? "BẬT" : "TẮT", PoliceBridge.CMD_REAL_CAM_LOCK, out);
            trCamStateTv = out[0];
            addCamStepperRow(c);
        } else if (tab == 2) { // Việc
            makeTrainerRow(c, "🚕 Chạy Grab (Đón khách)", "+$$$", PoliceBridge.CMD_REAL_JOB_GRAB, null);
            makeTrainerRow(c, "📦 Giao hàng nhanh", "+$$", PoliceBridge.CMD_REAL_JOB_DELIV, null);
            makeTrainerRow(c, "🎯 Săn tiền thưởng (Truy nã)", "+$650", PoliceBridge.CMD_REAL_JOB_BOUNTY, null);
            makeTrainerRow(c, "✕ Hủy công việc hiện tại", "HỦY", PoliceBridge.CMD_REAL_JOB_CANCEL, null);
        } else { // Thế giới
            makeTrainerRow(c, "🚑 Gọi 115 Cấp cứu", "115", PoliceBridge.CMD_REAL_CALL_115, null);
            makeTrainerRow(c, "🚒 Gọi 114 Cứu hỏa", "114", PoliceBridge.CMD_REAL_CALL_114, null);
            TextView[] out = new TextView[1];
            makeTrainerRow(c, "💡 Cúp điện thành phố", cachedBlackout == 1 ? "BẬT" : "TẮT", PoliceBridge.CMD_REAL_BLACKOUT, out);
            trBlkStateTv = out[0];
            makeTrainerRow(c, "👁 Nhân chứng gọi 911", "BẬT/TẮT", PoliceBridge.CMD_REAL_WITNESS, null);
            makeTrainerRow(c, "⛽ Hệ thống tiêu hao xăng", "BẬT/TẮT", PoliceBridge.CMD_REAL_FUEL_TOG, null);
            makeTrainerRow(c, "⚙ Hỏng máy & NPC va chạm", "BẬT/TẮT", PoliceBridge.CMD_REAL_CRASH_TOG, null);
        }
    }

    private static void buildRealismPanel(final Context ctx, SharedPreferences sp) {
        realPanel = new LinearLayout(ctx);
        realPanel.setOrientation(LinearLayout.VERTICAL);
        realPanel.setPadding(dp(ctx, 8), dp(ctx, 7), dp(ctx, 8), dp(ctx, 5));
        realPanel.setBackground(pill(0xDC060D1A, 0x9938BDF8, 1.0f, 13, ctx));
        realPanel.setVisibility(View.GONE);

        // Trainer Header
        LinearLayout hdr = new LinearLayout(ctx);
        hdr.setOrientation(LinearLayout.HORIZONTAL);
        hdr.setGravity(Gravity.CENTER_VERTICAL);
        realHeaderTv = new TextView(ctx);
        realHeaderTv.setText("★ THỰC TẾ · Uy tín: +10");
        realHeaderTv.setTextColor(0xFF7DD3FC);
        realHeaderTv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 9.8f);
        realHeaderTv.setTypeface(Typeface.DEFAULT_BOLD);
        realHeaderTv.setSingleLine(true);
        hdr.addView(realHeaderTv, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));

        TextView closeBtn = new TextView(ctx);
        closeBtn.setText("✕");
        closeBtn.setTextColor(0xFFCBD5E1);
        closeBtn.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11.5f);
        closeBtn.setPadding(dp(ctx, 8), dp(ctx, 1), dp(ctx, 2), dp(ctx, 1));
        closeBtn.setOnClickListener(new View.OnClickListener() {
            @Override public void onClick(View v) { haptic(v, false); setRealPanelVisible(false); }
        });
        hdr.addView(closeBtn);
        LinearLayout.LayoutParams hlp = new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        hlp.bottomMargin = dp(ctx, 6);
        realPanel.addView(hdr, hlp);

        // 4 Clean Category Tabs (Xe | Cam | Việc | Thế giới)
        realTabBar = new LinearLayout(ctx);
        realTabBar.setOrientation(LinearLayout.HORIZONTAL);
        String[] tabNames = new String[]{ "🚗 Xe", "🎥 Cam", "💼 Việc", "🌍 Đời" };
        for (int i = 0; i < 4; i++) {
            final int idx = i;
            TextView tb = new TextView(ctx);
            tb.setText(tabNames[i]);
            tb.setTextSize(TypedValue.COMPLEX_UNIT_SP, 8.8f);
            tb.setTypeface(Typeface.DEFAULT_BOLD);
            tb.setGravity(Gravity.CENTER);
            tb.setSingleLine(true);
            tb.setPadding(dp(ctx, 4), dp(ctx, 4.5f), dp(ctx, 4), dp(ctx, 4.5f));
            tb.setOnClickListener(new View.OnClickListener() {
                @Override public void onClick(View v) { wakeUi(); haptic(v, false); switchRealTab(ctx, idx); }
            });
            LinearLayout.LayoutParams tlp = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
            if (i > 0) tlp.leftMargin = dp(ctx, 3.5f);
            realTabBar.addView(tb, tlp);
            realTabBtns[i] = tb;
        }
        LinearLayout.LayoutParams tblp = new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        tblp.bottomMargin = dp(ctx, 6);
        realPanel.addView(realTabBar, tblp);

        realContentWrap = new LinearLayout(ctx);
        realContentWrap.setOrientation(LinearLayout.VERTICAL);
        realPanel.addView(realContentWrap, new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        switchRealTab(ctx, 0);

        realPanelLp = new WindowManager.LayoutParams(
            dp(ctx, 238),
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
        if (holoView != null) {
            int vis = inVeh ? View.VISIBLE : View.GONE;
            if (holoView.getVisibility() != vis) holoView.setVisibility(vis);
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
            int rpm = (p.length > 13) ? Integer.parseInt(p[13]) : 15;
            int hx  = (p.length > 14) ? Integer.parseInt(p[14]) : 700;
            int hy  = (p.length > 15) ? Integer.parseInt(p[15]) : 700;
            int rf  = (p.length > 16) ? Integer.parseInt(p[16]) : 0;

            boolean blinkOn = ((SystemClock.uptimeMillis() / 340L) & 1L) == 0L;

            if (inVeh && holoView != null) {
                holoView.updateData(spd, gear, fuel, ind, cc, eng, rpm, camLock, camDeg, rf, hx, hy, blinkOn);
            }

            if (realPanelOpen && appCtx != null) {
                if (honor != cachedHonor || injured != cachedInjured || camDeg != cachedCamDeg) {
                    cachedHonor = honor; cachedInjured = injured; cachedCamDeg = camDeg;
                    if (realHeaderTv != null) {
                        String hSign = honor >= 0 ? ("+" + honor) : String.valueOf(honor);
                        realHeaderTv.setText("★ THỰC TẾ · Uy tín: " + hSign + (injured != 0 ? " 🩹" : ""));
                        realHeaderTv.setTextColor(honor >= 20 ? 0xFF4ADE80 : (honor < 0 ? 0xFFFCA5A5 : 0xFF7DD3FC));
                    }
                    if (trCamDegTv != null) trCamDegTv.setText("Góc khóa: " + camDeg + "°");
                }
                if (nearGas != cachedNearGas) {
                    cachedNearGas = nearGas;
                    if (trGasRowTv != null) trGasRowTv.setText(nearGas != 0 ? "⛽ Đổ đầy bình xăng" : "⛽ GPS Trạm xăng gần nhất");
                }
                if (camLock != cachedCamLock) {
                    cachedCamLock = camLock;
                    if (trCamStateTv != null) {
                        trCamStateTv.setText(camLock != 0 ? "BẬT" : "TẮT");
                        trCamStateTv.setTextColor(camLock != 0 ? 0xFF4ADE80 : 0xFF94A3B8);
                    }
                }
                if (blk != cachedBlackout) {
                    cachedBlackout = blk;
                    if (trBlkStateTv != null) {
                        trBlkStateTv.setText(blk != 0 ? "BẬT" : "TẮT");
                        trBlkStateTv.setTextColor(blk != 0 ? 0xFFFBBF24 : 0xFF94A3B8);
                    }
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
        else if (inVeh) mode = "OFF_CAR";
        else if (on) mode = "ON_FOOT";
        else mode = "OFF_FOOT";
        rebuildSmartBar(mode);
    }

    private static void startStatusLoop() {
        MAIN.postDelayed(new Runnable() {
            @Override public void run() {
                if (!attached) return;
                refreshStatusNow();
                MAIN.postDelayed(this, lastInVeh ? 135 : 600);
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
                try { if (wm != null && holoView != null) wm.removeView(holoView); } catch (Throwable ignored) {}
                try { if (wm != null && realPanel != null) wm.removeView(realPanel); } catch (Throwable ignored) {}
                badgeRoot = null;
                alertBanner = null;
                smartBar = null;
                miniPad = null;
                holoView = null;
                realPanel = null;
            }
        });
    }
}