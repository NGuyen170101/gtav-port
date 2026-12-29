package com.thegwchr.fuzzy.police;

import android.app.Activity;
import android.content.Context;
import android.graphics.Color;
import android.graphics.PixelFormat;
import android.graphics.drawable.GradientDrawable;
import android.os.Handler;
import android.os.Looper;
import android.provider.Settings;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowManager;
import android.widget.LinearLayout;
import android.widget.TextView;
import android.widget.Toast;

public final class PoliceHud {
    private static View overlayRoot;

    public static void attach(final Activity activity) {
        if (activity == null) return;
        PoliceBridge.ensureLoaded();

        final Handler handler = new Handler(Looper.getMainLooper());
        handler.postDelayed(new Runnable() {
            @Override
            public void run() {
                if (activity.isFinishing() || activity.isDestroyed()) return;
                if (overlayRoot != null) return;

                final float dp = activity.getResources().getDisplayMetrics().density;
                final WindowManager wm = (WindowManager) activity.getSystemService(Context.WINDOW_SERVICE);
                if (wm == null) return;

                boolean canOverlay = Settings.canDrawOverlays(activity);
                View decor = activity.getWindow() != null ? activity.getWindow().getDecorView() : null;
                if (!canOverlay && (decor == null || decor.getWindowToken() == null)) {
                    handler.postDelayed(this, 1000);
                    return;
                }

                LinearLayout root = new LinearLayout(activity);
                root.setOrientation(LinearLayout.VERTICAL);
                root.setGravity(Gravity.END);

                final LinearLayout panel = new LinearLayout(activity);
                panel.setOrientation(LinearLayout.VERTICAL);
                panel.setVisibility(View.GONE);
                int pad = (int) (6 * dp);
                panel.setPadding(pad, pad, pad, pad);

                GradientDrawable panelBg = new GradientDrawable();
                panelBg.setColor(0xDD0D1B2A);
                panelBg.setCornerRadius(12 * dp);
                panelBg.setStroke((int) (1 * dp), 0xFF3B82F6);
                panel.setBackground(panelBg);

                final TextView statusView = new TextView(activity);
                statusView.setTextColor(0xFF93C5FD);
                statusView.setTextSize(10f);
                statusView.setPadding(pad, 2, pad, pad);
                statusView.setText("LSPD Ready");
                panel.addView(statusView);

                addBtn(activity, panel, dp, "Vao / Ra Ca Truc", 0xFF1D4ED8, PoliceBridge.CMD_TOGGLE_DUTY, statusView);
                addBtn(activity, panel, dp, "Nhan Callout", 0xFFB91C1C, PoliceBridge.CMD_DISPATCH_CALLOUT, statusView);
                addBtn(activity, panel, dp, "Chan Xe", 0xFFD97706, PoliceBridge.CMD_TRAFFIC_STOP, statusView);
                addBtn(activity, panel, dp, "Cong Tay", 0xFF047857, PoliceBridge.CMD_ARREST_CUFF, statusView);
                addBtn(activity, panel, dp, "Dua Len Xe", 0xFF0F766E, PoliceBridge.CMD_ESCORT_VEHICLE, statusView);
                addBtn(activity, panel, dp, "Goi Chi Vien", 0xFF4338CA, PoliceBridge.CMD_CALL_BACKUP, statusView);
                addBtn(activity, panel, dp, "Xoa Su Co", 0xFF475569, PoliceBridge.CMD_CLEAR_CALLOUT, statusView);

                TextView toggle = new TextView(activity);
                toggle.setText("LSPD");
                toggle.setTextColor(Color.WHITE);
                toggle.setTextSize(12f);
                toggle.setGravity(Gravity.CENTER);
                int hp = (int) (14 * dp);
                int vp = (int) (7 * dp);
                toggle.setPadding(hp, vp, hp, vp);

                GradientDrawable badgeBg = new GradientDrawable();
                badgeBg.setColor(0xEE1E3A8A);
                badgeBg.setCornerRadius(16 * dp);
                badgeBg.setStroke((int) (1.5f * dp), 0xFF60A5FA);
                toggle.setBackground(badgeBg);

                toggle.setOnClickListener(new View.OnClickListener() {
                    @Override
                    public void onClick(View v) {
                        if (panel.getVisibility() == View.VISIBLE) {
                            panel.setVisibility(View.GONE);
                        } else {
                            statusView.setText(PoliceBridge.status());
                            panel.setVisibility(View.VISIBLE);
                        }
                    }
                });

                root.addView(toggle);
                LinearLayout.LayoutParams panelLp = new LinearLayout.LayoutParams(
                    ViewGroup.LayoutParams.WRAP_CONTENT,
                    ViewGroup.LayoutParams.WRAP_CONTENT
                );
                panelLp.topMargin = (int) (6 * dp);
                root.addView(panel, panelLp);

                int type = canOverlay
                    ? WindowManager.LayoutParams.TYPE_APPLICATION_OVERLAY
                    : WindowManager.LayoutParams.TYPE_APPLICATION_PANEL;

                WindowManager.LayoutParams lp = new WindowManager.LayoutParams(
                    WindowManager.LayoutParams.WRAP_CONTENT,
                    WindowManager.LayoutParams.WRAP_CONTENT,
                    type,
                    WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE
                        | WindowManager.LayoutParams.FLAG_LAYOUT_IN_SCREEN
                        | WindowManager.LayoutParams.FLAG_NOT_TOUCH_MODAL,
                    PixelFormat.TRANSLUCENT
                );
                lp.gravity = Gravity.TOP | Gravity.END;
                lp.x = (int) (14 * dp);
                lp.y = (int) (14 * dp);
                if (!canOverlay && decor != null) {
                    lp.token = decor.getWindowToken();
                }

                try {
                    wm.addView(root, lp);
                    overlayRoot = root;
                } catch (Throwable t) {
                    Toast.makeText(activity, "Hay bat quyen Hien thi tren ung dung khac cho GTA V!", Toast.LENGTH_LONG).show();
                }
            }
        }, 2000);
    }

    private static void addBtn(Activity act, LinearLayout parent, float dp,
                               String label, int color, final int cmd,
                               final TextView statusView) {
        TextView btn = new TextView(act);
        btn.setText(label);
        btn.setTextColor(Color.WHITE);
        btn.setTextSize(11f);
        btn.setGravity(Gravity.CENTER);
        int hp = (int) (10 * dp);
        int vp = (int) (6 * dp);
        btn.setPadding(hp, vp, hp, vp);

        GradientDrawable bg = new GradientDrawable();
        bg.setColor(color);
        bg.setCornerRadius(8 * dp);
        btn.setBackground(bg);

        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT,
            ViewGroup.LayoutParams.WRAP_CONTENT
        );
        lp.bottomMargin = (int) (5 * dp);

        btn.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                PoliceBridge.send(cmd);
                statusView.setText(PoliceBridge.status());
            }
        });

        parent.addView(btn, lp);
    }
}