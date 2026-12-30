package com.thegwchr.fuzzy.police;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.PixelFormat;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.os.Handler;
import android.os.Looper;
import android.text.SpannableString;
import android.text.Spanned;
import android.text.TextUtils;
import android.text.style.ForegroundColorSpan;
import android.util.DisplayMetrics;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.View;
import android.view.WindowManager;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

public final class PoliceOverlay {
    private static WindowManager.LayoutParams applySrcWindow(WindowManager.LayoutParams lp) {
        if (savedSrcLp != null) {
            lp.type = savedSrcLp.type;
            if (savedSrcLp.token != null) lp.token = savedSrcLp.token;
        }
        return lp;
    }
    public static void toggleOrAttach(final Context ctx, final View anchor) {
        if (anchor != null) {
            try {
                android.view.ViewGroup.LayoutParams rlp = anchor.getRootView().getLayoutParams();
                if (rlp instanceof WindowManager.LayoutParams) {
                    savedSrcLp = (WindowManager.LayoutParams) rlp;
                }
            } catch (Throwable ignored) {}
        }
        toggleOrAttach(ctx);
    }
    private static final Handler MAIN = new Handler(Looper.getMainLooper());
    private static WindowManager wm;
    private static LinearLayout badgeRoot;
    private static WindowManager.LayoutParams badgeLp;
    private static TextView badgeCodeTv;
    private static LinearLayout panelRoot;
    private static WindowManager.LayoutParams panelLp;
    private static TextView headerSubTv;
    private static TextView footerMsgTv;
    private static LinearLayout listBody;
    private static TextView[] tabViews = new TextView[5];
    private static Context appCtx;
    private static int activeTab = 0;
    private static boolean panelOpen = false;
    private static boolean badgeOnRight = false;
    public static volatile String lastError = null;

    private static WindowManager.LayoutParams savedSrcLp = null;

    public static void attach(final Context ctx) { attach(ctx, null); }

    public static void attach(final Context ctx, final WindowManager.LayoutParams srcLp) {
        if (ctx == null) return;
        appCtx = ctx;
        if (srcLp != null) savedSrcLp = srcLp;
        MAIN.post(new Runnable() {
            @Override public void run() {
                try {
                    if (badgeRoot != null) return;
                    wm = (WindowManager) ctx.getSystemService(Context.WINDOW_SERVICE);
                    if (wm == null) return;
                    lastError = null;
                    buildBadge(ctx);
                    buildPanel(ctx);
                    refreshStatusViews();
                } catch (Throwable t) {
                    lastError = t.getClass().getSimpleName() + ": " + t.getMessage();
                    badgeRoot = null;
                    panelRoot = null;
                }
            }
        });
    }

    public static void detach() {
        MAIN.post(new Runnable() {
            @Override public void run() {
                try {
                    if (wm != null && badgeRoot != null) wm.removeView(badgeRoot);
                } catch (Throwable t) { lastError = t.getClass().getSimpleName() + ": " + t.getMessage(); }
                try {
                    if (wm != null && panelRoot != null) wm.removeView(panelRoot);
                } catch (Throwable t) { lastError = t.getClass().getSimpleName() + ": " + t.getMessage(); }
                badgeRoot = null;
                panelRoot = null;
                panelOpen = false;
            }
        });
    }

    public static void toggleOrAttach(final Context ctx) { if (panelRoot == null && ctx != null) { attach(ctx); MAIN.postDelayed(new Runnable() { @Override public void run() { togglePanel(); } }, 150); } else { togglePanel(); } }

    public static void togglePanel() {
        MAIN.post(new Runnable() {
            @Override public void run() {
                if (panelRoot == null) return;
                panelOpen = !panelOpen;
                panelRoot.setVisibility(panelOpen ? View.VISIBLE : View.GONE);
                if (panelOpen) {
                    renderCurrentTab();
                    refreshStatusViews();
                }
            }
        });
    }

    private static int dp(Context c, float v) {
        return Math.round(v * c.getResources().getDisplayMetrics().density);
    }

    private static void buildBadge(final Context ctx) {
        badgeRoot = new LinearLayout(ctx);
        badgeRoot.setOrientation(LinearLayout.VERTICAL);
        badgeRoot.setGravity(Gravity.CENTER_HORIZONTAL);

        int sz = dp(ctx, 48);
        LinearLayout circle = new LinearLayout(ctx);
        circle.setGravity(Gravity.CENTER);
        GradientDrawable cbg = new GradientDrawable();
        cbg.setShape(GradientDrawable.OVAL);
        cbg.setColor(0xE60A1628);
        cbg.setStroke(dp(ctx, 2), 0xFF7DD3FC);
        circle.setBackground(cbg);
        circle.setLayoutParams(new LinearLayout.LayoutParams(sz, sz));

        ShieldView shield = new ShieldView(ctx);
        int isz = dp(ctx, 26);
        shield.setLayoutParams(new LinearLayout.LayoutParams(isz, isz));
        circle.addView(shield);

        badgeCodeTv = new TextView(ctx);
        badgeCodeTv.setText("10-7");
        badgeCodeTv.setTextColor(Color.WHITE);
        badgeCodeTv.setTypeface(Typeface.DEFAULT_BOLD);
        badgeCodeTv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 10f);
        badgeCodeTv.setShadowLayer(4f, 0f, 1f, 0xFF000000);
        badgeCodeTv.setGravity(Gravity.CENTER);

        badgeRoot.addView(circle);
        badgeRoot.addView(badgeCodeTv);

        badgeLp = new WindowManager.LayoutParams(
            WindowManager.LayoutParams.WRAP_CONTENT,
            WindowManager.LayoutParams.WRAP_CONTENT,
            (savedSrcLp != null ? savedSrcLp.type : WindowManager.LayoutParams.TYPE_APPLICATION_PANEL),
            WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE
                | WindowManager.LayoutParams.FLAG_NOT_TOUCH_MODAL
                | WindowManager.LayoutParams.FLAG_LAYOUT_IN_SCREEN,
            PixelFormat.TRANSLUCENT
        );
        if (savedSrcLp != null) badgeLp.token = savedSrcLp.token;
        badgeLp.gravity = Gravity.TOP | Gravity.START;
        badgeLp.x = dp(ctx, 10);
        badgeLp.y = dp(ctx, 68);

        badgeRoot.setOnTouchListener(new View.OnTouchListener() {
            private int startX, startY;
            private float downX, downY;
            private boolean moved;
            @Override public boolean onTouch(View v, MotionEvent e) {
                switch (e.getAction()) {
                    case MotionEvent.ACTION_DOWN:
                        startX = badgeLp.x; startY = badgeLp.y;
                        downX = e.getRawX(); downY = e.getRawY();
                        moved = false;
                        return true;
                    case MotionEvent.ACTION_MOVE:
                        int dx = Math.round(e.getRawX() - downX);
                        int dy = Math.round(e.getRawY() - downY);
                        if (Math.abs(dx) > 10 || Math.abs(dy) > 10) moved = true;
                        if (moved) {
                            badgeLp.x = startX + (badgeOnRight ? -dx : dx);
                            badgeLp.y = startY + dy;
                            try { wm.updateViewLayout(badgeRoot, badgeLp); } catch (Throwable t) { lastError = t.getClass().getSimpleName() + ": " + t.getMessage(); }
                        }
                        return true;
                    case MotionEvent.ACTION_UP:
                        if (!moved) togglePanel();
                        return true;
                }
                return false;
            }
        });

        wm.addView(badgeRoot, applySrcWindow(badgeLp));
    }

    private static void buildPanel(final Context ctx) {
        DisplayMetrics dm = ctx.getResources().getDisplayMetrics();
        int scrW = Math.max(dm.widthPixels, dm.heightPixels); int scrH = Math.min(dm.widthPixels, dm.heightPixels); int panelW = Math.min(dp(ctx, 330), Math.round(scrW * 0.44f));
        int panelH = Math.round(scrH * 0.90f);

        panelRoot = new LinearLayout(ctx);
        panelRoot.setOrientation(LinearLayout.VERTICAL);
        panelRoot.setPadding(dp(ctx, 10), dp(ctx, 10), dp(ctx, 10), dp(ctx, 8));
        GradientDrawable outerBg = new GradientDrawable(
            GradientDrawable.Orientation.TOP_BOTTOM,
            new int[]{0xF008172E, 0xF0050E1E}
        );
        outerBg.setCornerRadius(dp(ctx, 18));
        outerBg.setStroke(dp(ctx, 1.5f), 0xFF38BDF8);
        panelRoot.setBackground(outerBg);
        panelRoot.setVisibility(View.GONE);

        // Header card
        LinearLayout header = new LinearLayout(ctx);
        header.setOrientation(LinearLayout.HORIZONTAL);
        header.setGravity(Gravity.CENTER_VERTICAL);
        header.setPadding(dp(ctx, 10), dp(ctx, 8), dp(ctx, 10), dp(ctx, 8));
        GradientDrawable hbg = new GradientDrawable(
            GradientDrawable.Orientation.LEFT_RIGHT,
            new int[]{0xB00C2342, 0xB0091B36}
        );
        hbg.setCornerRadius(dp(ctx, 14));
        hbg.setStroke(dp(ctx, 1), 0x8038BDF8);
        header.setBackground(hbg);

        LinearLayout miniCircle = new LinearLayout(ctx);
        miniCircle.setGravity(Gravity.CENTER);
        GradientDrawable mc = new GradientDrawable();
        mc.setShape(GradientDrawable.OVAL);
        mc.setColor(0xFF0A1628);
        mc.setStroke(dp(ctx, 1.5f), 0xFF7DD3FC);
        miniCircle.setBackground(mc);
        int msz = dp(ctx, 32);
        LinearLayout.LayoutParams mlp = new LinearLayout.LayoutParams(msz, msz);
        mlp.rightMargin = dp(ctx, 8);
        miniCircle.setLayoutParams(mlp);
        ShieldView miniShield = new ShieldView(ctx);
        miniShield.setLayoutParams(new LinearLayout.LayoutParams(dp(ctx, 18), dp(ctx, 18)));
        miniCircle.addView(miniShield);
        header.addView(miniCircle);

        LinearLayout titleBox = new LinearLayout(ctx);
        titleBox.setOrientation(LinearLayout.VERTICAL);
        titleBox.setLayoutParams(new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));

        TextView titleTv = new TextView(ctx);
        SpannableString ss = new SpannableString("CẢNH SÁT LOS SANTOS");
        ss.setSpan(new ForegroundColorSpan(Color.WHITE), 0, 9, Spanned.SPAN_EXCLUSIVE_EXCLUSIVE);
        ss.setSpan(new ForegroundColorSpan(0xFF38BDF8), 9, ss.length(), Spanned.SPAN_EXCLUSIVE_EXCLUSIVE);
        titleTv.setText(ss);
        titleTv.setTypeface(Typeface.DEFAULT_BOLD);
        titleTv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13.5f);

        headerSubTv = new TextView(ctx);
        headerSubTv.setText("UNIT 813 · Cadet · 10-7 NGHỈ");
        headerSubTv.setTextColor(0xFFCBD5E1);
        headerSubTv.setTypeface(Typeface.DEFAULT_BOLD);
        headerSubTv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 10f);

        titleBox.addView(titleTv);
        titleBox.addView(headerSubTv);
        header.addView(titleBox);

        SkylineView sky = new SkylineView(ctx);
        LinearLayout.LayoutParams skLp = new LinearLayout.LayoutParams(dp(ctx, 44), dp(ctx, 28));
        skLp.rightMargin = dp(ctx, 6);
        sky.setLayoutParams(skLp);
        header.addView(sky);

        TextView closeBtn = new TextView(ctx);
        closeBtn.setText("✕");
        closeBtn.setTextColor(0xFF94A3B8);
        closeBtn.setTypeface(Typeface.DEFAULT_BOLD);
        closeBtn.setTextSize(TypedValue.COMPLEX_UNIT_SP, 14f);
        closeBtn.setPadding(dp(ctx, 4), dp(ctx, 2), dp(ctx, 2), dp(ctx, 2));
        closeBtn.setOnClickListener(new View.OnClickListener() {
            @Override public void onClick(View v) { togglePanel(); }
        });
        header.addView(closeBtn);
        panelRoot.addView(header);

        // 5 Icon Tabs row
        LinearLayout tabRow = new LinearLayout(ctx);
        tabRow.setOrientation(LinearLayout.HORIZONTAL);
        LinearLayout.LayoutParams trLp = new LinearLayout.LayoutParams(
            LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        trLp.topMargin = dp(ctx, 7);
        trLp.bottomMargin = dp(ctx, 6);
        tabRow.setLayoutParams(trLp);

        String[] tabs = new String[]{"★\nCa trực", "⚡\nTin báo", "🛡\nHỗ trợ", "🎖\nSự nghiệp", "⚙\nTùy chọn"};
        for (int i = 0; i < 5; i++) {
            final int idx = i;
            TextView tv = new TextView(ctx);
            tv.setText(tabs[i]);
            tv.setTextColor(Color.WHITE);
            tv.setTypeface(Typeface.DEFAULT_BOLD);
            tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 9.5f);
            tv.setGravity(Gravity.CENTER);
            tv.setPadding(dp(ctx, 2), dp(ctx, 6), dp(ctx, 2), dp(ctx, 6));
            LinearLayout.LayoutParams tlp = new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f);
            tlp.leftMargin = dp(ctx, 2);
            tlp.rightMargin = dp(ctx, 2);
            tv.setLayoutParams(tlp);
            tv.setOnClickListener(new View.OnClickListener() {
                @Override public void onClick(View v) {
                    activeTab = idx;
                    renderCurrentTab();
                }
            });
            tabViews[i] = tv;
            tabRow.addView(tv);
        }
        panelRoot.addView(tabRow);

        // Scrollable card list
        ScrollView sv = new ScrollView(ctx);
        sv.setVerticalScrollBarEnabled(false);
        sv.setLayoutParams(new LinearLayout.LayoutParams(
            LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f));
        listBody = new LinearLayout(ctx);
        listBody.setOrientation(LinearLayout.VERTICAL);
        sv.addView(listBody);
        panelRoot.addView(sv);

        // Footer
        LinearLayout footer = new LinearLayout(ctx);
        footer.setOrientation(LinearLayout.HORIZONTAL);
        footer.setGravity(Gravity.CENTER_VERTICAL);
        LinearLayout.LayoutParams fLp = new LinearLayout.LayoutParams(
            LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        fLp.topMargin = dp(ctx, 6);
        footer.setLayoutParams(fLp);

        footerMsgTv = new TextView(ctx);
        footerMsgTv.setText("ⓘ Chạm để chọn");
        footerMsgTv.setTextColor(0xFF94A3B8);
        footerMsgTv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 9.5f);
        footerMsgTv.setSingleLine(true);
        footerMsgTv.setEllipsize(TextUtils.TruncateAt.END);
        footerMsgTv.setLayoutParams(new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));

        TextView brandTv = new TextView(ctx);
        brandTv.setText("LOS SANTOS POLICE ///");
        brandTv.setTextColor(0xFF38BDF8);
        brandTv.setTypeface(Typeface.DEFAULT, Typeface.BOLD_ITALIC);
        brandTv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 9.5f);

        footer.addView(footerMsgTv);
        footer.addView(brandTv);
        panelRoot.addView(footer);

        renderCurrentTab();

        panelLp = new WindowManager.LayoutParams(
            panelW, panelH,
            (savedSrcLp != null ? savedSrcLp.type : WindowManager.LayoutParams.TYPE_APPLICATION_PANEL),
            WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE
                | WindowManager.LayoutParams.FLAG_NOT_TOUCH_MODAL
                | WindowManager.LayoutParams.FLAG_LAYOUT_IN_SCREEN,
            PixelFormat.TRANSLUCENT
        );
        if (savedSrcLp != null) panelLp.token = savedSrcLp.token;
        panelLp.gravity = Gravity.TOP | Gravity.END;
        panelLp.x = dp(ctx, 10);
        panelLp.y = dp(ctx, 12);

        wm.addView(panelRoot, applySrcWindow(panelLp));
    }

    private static void renderCurrentTab() {
        if (appCtx == null || listBody == null) return;
        for (int i = 0; i < 5; i++) {
            GradientDrawable tb = new GradientDrawable(
                GradientDrawable.Orientation.TOP_BOTTOM,
                i == activeTab ? new int[]{0xFF38BDF8, 0xFF1D4ED8} : new int[]{0x00000000, 0x00000000}
            );
            tb.setCornerRadius(dp(appCtx, 11));
            if (i == activeTab) tb.setStroke(dp(appCtx, 1), 0xFF93C5FD);
            tabViews[i].setBackground(tb);
            tabViews[i].setTextColor(i == activeTab ? Color.WHITE : 0xFF94A3B8);
        }

        listBody.removeAllViews();
        if (activeTab == 0) {
            addSectionHeader("› VÀO CA · CHỌN ĐỒNG PHỤC");
            addCardItem("👮", 0xFF1D4ED8, "LSPD · Cảnh sát nam", "Đồng phục tiêu chuẩn + Xe tuần tra", PoliceBridge.CMD_SET_DUTY_LSPD_M);
            addCardItem("👮", 0xFF2563EB, "LSPD · Cảnh sát nữ", "Nữ sĩ quan LSPD + Vũ khí tiêu chuẩn", PoliceBridge.CMD_SET_DUTY_LSPD_F);
            addCardItem("🤠", 0xFF92400E, "Cảnh trưởng · Nam", "Blaine County Sheriff · Nam", PoliceBridge.CMD_SET_DUTY_SHER_M);
            addCardItem("🤠", 0xFFB45309, "Cảnh trưởng · Nữ", "Blaine County Sheriff · Nữ", PoliceBridge.CMD_SET_DUTY_SHER_F);
            addCardItem("🏍", 0xFF0F766E, "Tuần tra Cao tốc", "Highway Patrol Officer", PoliceBridge.CMD_SET_DUTY_HWAY);
            addCardItem("🛡", 0xFF1E3A8A, "Đặc nhiệm SWAT", "NOOSE Tactical Gear + Giáp 100%", PoliceBridge.CMD_SET_DUTY_SWAT);
            addCardItem("⏹", 0xFF7F1D1D, "Kết thúc ca trực (10-7)", "Trở về trạng thái dân thường", PoliceBridge.CMD_OFF_DUTY);
        } else if (activeTab == 1) {
            addSectionHeader("› ĐIỀU PHỐI & BẮT GIỮ");
            addCardItem("🚨", 0xFFB45309, "Nhận tin báo mới (Callout)", "9 kịch bản: Truy đuổi, Con tin, Cướp xe tiền...", PoliceBridge.CMD_DISPATCH_CALLOUT);
            addCardItem("⏱", 0xFF0F766E, "Tự động phát tin (90 giây)", "Bật/tắt chế độ tự báo 1 vụ mỗi 90s", PoliceBridge.CMD_TOGGLE_AUTO);
            addCardItem("🛑", 0xFF1D4ED8, "Chặn xe kiểm tra (Pull Over)", "Áp dụng với mọi xe dân & xe nghi phạm", PoliceBridge.CMD_TRAFFIC_STOP);
            addCardItem("📡", 0xFF0369A1, "Radar tốc độ & Quét biển số", "Đo km/h + đọc biển số xe phía trước", PoliceBridge.CMD_RADAR_ALPR);
            addCardItem("📋", 0xFF334155, "Kiểm tra ID & Khám người", "Tra cứu truy nã, bằng lái & tang vật", PoliceBridge.CMD_ID_FRISK);
            addCardItem("⛓", 0xFF4C1D95, "Còng tay & Dẫn giải (Arrest)", "Tước vũ khí, còng tay, đi theo sau lưng", PoliceBridge.CMD_ARREST_CUFF);
            addCardItem("🚓", 0xFF1E40AF, "Đưa lên xe & Ghim GPS đồn", "Tự tìm đồn gần nhất (Mission Row, Vinewood...)", PoliceBridge.CMD_ESCORT_VEHICLE);
            addCardItem("🚐", 0xFF065F46, "Gọi xe áp giải tự động", "Xe cảnh sát tới đón nghi phạm về đồn", PoliceBridge.CMD_TRANSPORT);
            addCardItem("✔", 0xFF7F1D1D, "Phạt nguội / Đóng vụ án", "Lập biên bản +$300 hoặc kết thúc vụ hiện tại", PoliceBridge.CMD_CLEAR_OR_TICKET);
        } else if (activeTab == 2) {
            addSectionHeader("› ĐƠN VỊ HỖ TRỢ & CHIẾN THUẬT");
            addCardItem("🐕", 0xFF0F766E, "Chó nghiệp vụ K9", "Gọi / cho về trạm chó Rottweiler đi theo", PoliceBridge.CMD_K9_TOGGLE);
            addCardItem("⚡", 0xFF991B1B, "K9 Tấn công nghi phạm", "Thả chó K9 truy đuổi khống chế đối tượng", PoliceBridge.CMD_K9_ATTACK);
            addCardItem("🔍", 0xFF1E3A8A, "K9 Đánh hơi ma túy", "Kiểm tra hàng cấm trên xe đang dừng", PoliceBridge.CMD_K9_SNIFF);
            addCardItem("🚁", 0xFF1D4ED8, "Trực thăng Air-1", "Bám đuổi trên không, rọi đèn pha & yểm trợ", PoliceBridge.CMD_AIR1_HELI);
            addCardItem("🚧", 0xFF4C1D95, "Lập chốt chặn (Roadblock)", "2 xe cảnh sát + 2 sĩ quan + dải đinh phía trước", PoliceBridge.CMD_ROADBLOCK);
            addCardItem("📌", 0xFF6D28D9, "Rải dải đinh chông (Spike)", "Nổ 4 lốp xe nghi phạm khi cán qua", PoliceBridge.CMD_SPIKE_STRIP);
            addCardItem("🚔", 0xFF1E40AF, "Chi viện LSPD (2 cảnh sát)", "Gọi xe tuần tra tới hỗ trợ đấu súng", PoliceBridge.CMD_CALL_BACKUP);
            addCardItem("🎖", 0xFF1E3A8A, "Đội đặc nhiệm SWAT (4 người)", "Xe bọc thép FBI2 + 4 đặc nhiệm Carbine", PoliceBridge.CMD_CALL_SWAT);
            addCardItem("🚑", 0xFF065F46, "Cứu thương EMS / Xe kéo Tow", "Cẩu xe vi phạm hoặc gọi bác sĩ tới hiện trường", PoliceBridge.CMD_EMS_TOW);
        } else if (activeTab == 3) {
            addSectionHeader("› SỰ NGHIỆP & PHƯƠNG TIỆN");
            addCardItem("🚓", 0xFF1D4ED8, "Đổi xe tuần tra", "Xoay vòng: Police3 · Mô tô · FBI · Riot · Sheriff2", PoliceBridge.CMD_CYCLE_CAR);
        addCardItem("🚨", 0xFFDC2626, "Đổi nhịp còi ELS (5 chế độ)", "Tắt · Code 2 · Wail · Yelp · Priority", PoliceBridge.CMD_CODE2_SIREN);
        addCardItem("📯", 0xFFD97706, "Bấm còi hơi (Airhorn)", "Phát còi hơi cảnh sát mở đường / dừng xe", PoliceBridge.CMD_AIRHORN);
            addCardItem("🔧", 0xFF0F766E, "Sửa xe & Nạp giáp 100%", "Sửa nguyên trạng xe đang lái & đầy giáp", PoliceBridge.CMD_FIX_CAR);
            addCardItem("🔄", 0xFF334155, "Làm mới hồ sơ sự nghiệp", "Cập nhật cấp bậc, số vụ bắt & biên bản", 0);
        } else {
            addSectionHeader("› TÙY CHỌN & BỐ CỤC");
            addCustomItem("↔", 0xFF1D4ED8, "Đổi góc nút huy hiệu LSPD", "Chuyển nút tròn sang Trái / Phải màn hình", new Runnable() {
                @Override public void run() {
                    badgeOnRight = !badgeOnRight;
                    badgeLp.gravity = Gravity.TOP | (badgeOnRight ? Gravity.END : Gravity.START);
                    badgeLp.x = dp(appCtx, 10);
                    try { wm.updateViewLayout(badgeRoot, badgeLp); } catch (Throwable t) { lastError = t.getClass().getSimpleName() + ": " + t.getMessage(); }
                }
            });
            addCardItem("🧹", 0xFF7F1D1D, "Dọn sạch hiện trường", "Xóa chốt chặn, trực thăng, đinh chông & xe cũ", PoliceBridge.CMD_CLEAN_SCENE);
            addCustomItem("✕", 0xFF334155, "Thu gọn bảng điều khiển", "Đóng menu về lại nút huy hiệu tròn", new Runnable() {
                @Override public void run() { togglePanel(); }
            });
        }
    }

    private static void addSectionHeader(String text) {
        TextView sh = new TextView(appCtx);
        sh.setText(text);
        sh.setTextColor(0xFF60A5FA);
        sh.setTypeface(Typeface.DEFAULT, Typeface.BOLD_ITALIC);
        sh.setTextSize(TypedValue.COMPLEX_UNIT_SP, 10.5f);
        sh.setPadding(dp(appCtx, 2), dp(appCtx, 2), 0, dp(appCtx, 6));
        listBody.addView(sh);
    }

    private static void addCardItem(String icon, int iconColor, String title, String sub, final int cmd) {
        addCustomItem(icon, iconColor, title, sub, new Runnable() {
            @Override public void run() {
                if (cmd > 0) PoliceBridge.send(cmd);
                refreshStatusViews();
                MAIN.postDelayed(new Runnable() {
                    @Override public void run() { refreshStatusViews(); }
                }, 450);
            }
        });
    }

    private static void addCustomItem(String icon, int iconColor, String title, String sub, final Runnable action) {
        final LinearLayout card = new LinearLayout(appCtx);
        card.setOrientation(LinearLayout.HORIZONTAL);
        card.setGravity(Gravity.CENTER_VERTICAL);
        card.setPadding(dp(appCtx, 10), dp(appCtx, 9), dp(appCtx, 10), dp(appCtx, 9));

        final GradientDrawable normalBg = new GradientDrawable();
        normalBg.setColor(0xA60E223D);
        normalBg.setCornerRadius(dp(appCtx, 12));
        normalBg.setStroke(dp(appCtx, 1), 0x4560A5FA);
        card.setBackground(normalBg);

        LinearLayout.LayoutParams clp = new LinearLayout.LayoutParams(
            LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        clp.bottomMargin = dp(appCtx, 7);
        card.setLayoutParams(clp);

        TextView iconTv = new TextView(appCtx);
        iconTv.setText(icon);
        iconTv.setTextColor(Color.WHITE);
        iconTv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13f);
        iconTv.setGravity(Gravity.CENTER);
        GradientDrawable ibg = new GradientDrawable();
        ibg.setShape(GradientDrawable.OVAL);
        ibg.setColor(iconColor);
        iconTv.setBackground(ibg);
        int isz = dp(appCtx, 30);
        LinearLayout.LayoutParams ilp = new LinearLayout.LayoutParams(isz, isz);
        ilp.rightMargin = dp(appCtx, 10);
        iconTv.setLayoutParams(ilp);

        LinearLayout txtCol = new LinearLayout(appCtx);
        txtCol.setOrientation(LinearLayout.VERTICAL);
        txtCol.setLayoutParams(new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));

        TextView tTv = new TextView(appCtx);
        tTv.setText(title);
        tTv.setTextColor(Color.WHITE);
        tTv.setTypeface(Typeface.DEFAULT_BOLD);
        tTv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12f);

        TextView sTv = new TextView(appCtx);
        sTv.setText(sub);
        sTv.setTextColor(0xFF94A3B8);
        sTv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 9.5f);

        txtCol.addView(tTv);
        txtCol.addView(sTv);

        TextView arrow = new TextView(appCtx);
        arrow.setText("›");
        arrow.setTextColor(0xFFE2E8F0);
        arrow.setTypeface(Typeface.DEFAULT_BOLD);
        arrow.setTextSize(TypedValue.COMPLEX_UNIT_SP, 18f);
        arrow.setPadding(dp(appCtx, 6), 0, 0, 0);

        card.addView(iconTv);
        card.addView(txtCol);
        card.addView(arrow);

        card.setOnClickListener(new View.OnClickListener() {
            @Override public void onClick(View v) {
                GradientDrawable hi = new GradientDrawable();
                hi.setColor(0xCC1D4ED8);
                hi.setCornerRadius(dp(appCtx, 12));
                hi.setStroke(dp(appCtx, 1), 0xFF7DD3FC);
                card.setBackground(hi);
                MAIN.postDelayed(new Runnable() {
                    @Override public void run() { card.setBackground(normalBg); }
                }, 180);
                action.run();
            }
        });

        listBody.addView(card);
    }

    private static void refreshStatusViews() {
        String raw = PoliceBridge.status();
        String[] lines = raw.split("\n", 2);
        String line1 = lines.length > 0 ? lines[0] : "";
        String line2 = lines.length > 1 ? lines[1] : "Chạm để chọn";

        boolean onDuty = line1.contains("Duty:ON");
        String rank = "Cadet";
        int lb = line1.indexOf('[');
        int rb = line1.indexOf(']');
        if (lb >= 0 && rb > lb) rank = line1.substring(lb + 1, rb);

        if (badgeCodeTv != null) {
            badgeCodeTv.setText(onDuty ? "10-8" : "10-7");
            badgeCodeTv.setTextColor(onDuty ? 0xFF4ADE80 : Color.WHITE);
        }
        if (headerSubTv != null) {
            headerSubTv.setText("UNIT 813 · " + rank + " · " + (onDuty ? "10-8 TRỰC" : "10-7 NGHỈ"));
            headerSubTv.setTextColor(onDuty ? 0xFF4ADE80 : 0xFFCBD5E1);
        }
        if (footerMsgTv != null) {
            footerMsgTv.setText("ⓘ " + line2);
        }
    }

    // Vector shield badge icon (sharp at any resolution)
    private static final class ShieldView extends View {
        private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint cut  = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Path p = new Path();
        ShieldView(Context c) {
            super(c);
            fill.setColor(Color.WHITE);
            fill.setStyle(Paint.Style.FILL);
            cut.setColor(0xFF0A1628);
            cut.setStyle(Paint.Style.FILL);
        }
        @Override protected void onDraw(Canvas canvas) {
            float w = getWidth(), h = getHeight();
            p.reset();
            p.moveTo(w * 0.50f, h * 0.06f);
            p.lineTo(w * 0.88f, h * 0.22f);
            p.lineTo(w * 0.82f, h * 0.64f);
            p.lineTo(w * 0.50f, h * 0.94f);
            p.lineTo(w * 0.18f, h * 0.64f);
            p.lineTo(w * 0.12f, h * 0.22f);
            p.close();
            canvas.drawPath(p, fill);
            canvas.drawCircle(w * 0.50f, h * 0.48f, w * 0.16f, cut);
            canvas.drawCircle(w * 0.50f, h * 0.48f, w * 0.07f, fill);
        }
    }

    // Subtle blue skyline bars on header right
    private static final class SkylineView extends View {
        private final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final float[] heights = {0.35f, 0.72f, 0.50f, 0.95f, 0.62f, 0.80f, 0.42f};
        SkylineView(Context c) { super(c); p.setColor(0x4538BDF8); }
        @Override protected void onDraw(Canvas canvas) {
            float w = getWidth(), h = getHeight();
            float bw = w / (heights.length * 1.4f);
            for (int i = 0; i < heights.length; i++) {
                float x = i * (bw * 1.4f);
                canvas.drawRect(x, h * (1f - heights[i]), x + bw, h, p);
            }
        }
    }
}