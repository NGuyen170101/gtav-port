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
    private static boolean attached = false;

    private static long lastBadgeTapMs = 0L;
    private static Runnable pendingSingleTap;

    private static final Runnable FADE_TASK = new Runnable() {
        @Override public void run() {
            if (!attached || miniPadOpen) return;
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
        if (!miniPadOpen) MAIN.postDelayed(FADE_TASK, 4500);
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
                    smartLp.y = sp != null ? sp.getInt("smart_y", dp(ctx, 20)) : dp(ctx, 20);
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
                MAIN.postDelayed(this, 500);
            }
        }, 500);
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
                badgeRoot = null;
                alertBanner = null;
                smartBar = null;
                miniPad = null;
            }
        });
    }
}