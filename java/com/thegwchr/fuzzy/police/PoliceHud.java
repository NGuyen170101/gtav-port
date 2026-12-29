package com.thegwchr.fuzzy.police;

import android.app.Activity;
import android.content.Context;
import android.content.Intent;
import android.graphics.Color;
import android.graphics.PixelFormat;
import android.graphics.drawable.GradientDrawable;
import android.net.Uri;
import android.os.Handler;
import android.os.Looper;
import android.provider.Settings;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowManager;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.TextView;
import java.io.File;
import java.io.FileWriter;

public final class PoliceHud {
    private static View overlayRoot;

    private static void log(Context ctx, String msg) {
        try {
            File dir = ctx.getExternalFilesDir(null);
            if (dir != null) {
                File f = new File(dir, "lspd_debug.txt");
                FileWriter fw = new FileWriter(f, true);
                fw.write(System.currentTimeMillis() + ": " + msg + "\n");
                fw.close();
            }
        } catch (Throwable ignored) {}
    }

    public static void attach(final Activity activity) {
        if (activity == null) return;
        final Context appCtx = activity.getApplicationContext();
        log(appCtx, "attach() called");

        PoliceBridge.ensureLoaded();
        log(appCtx, "bridge status=" + PoliceBridge.status());

        if (!Settings.canDrawOverlays(appCtx)) {
            log(appCtx, "canDrawOverlays=false -> opening settings");
            try {
                Intent i = new Intent(Settings.ACTION_MANAGE_OVERLAY_PERMISSION,
                    Uri.parse("package:" + appCtx.getPackageName()));
                i.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
                appCtx.startActivity(i);
            } catch (Throwable t) {
                log(appCtx, "open settings err=" + t);
            }
        }

        final Handler handler = new Handler(Looper.getMainLooper());
        handler.postDelayed(new Runnable() {
            @Override
            public void run() {
                if (overlayRoot != null && overlayRoot.isAttachedToWindow()) return;
                overlayRoot = null;

                boolean canOverlay = Settings.canDrawOverlays(appCtx);
                log(appCtx, "delayed run canOverlay=" + canOverlay);
                if (!canOverlay) {
                    handler.postDelayed(this, 2000);
                    return;
                }

                final WindowManager wm = (WindowManager) appCtx.getSystemService(Context.WINDOW_SERVICE);
                if (wm == null) {
                    log(appCtx, "wm is null");
                    return;
                }

                final float dp = appCtx.getResources().getDisplayMetrics().density;

                FrameLayout root = new FrameLayout(appCtx);
                LinearLayout box = new LinearLayout(appCtx);
                box.setOrientation(LinearLayout.VERTICAL);
                box.setGravity(Gravity.CENTER_HORIZONTAL);

                final LinearLayout panel = new LinearLayout(appCtx);
                panel.setOrientation(LinearLayout.VERTICAL);
                panel.setVisibility(View.GONE);
                int pad = (int) (6 * dp);
                panel.setPadding(pad, pad, pad, pad);

                GradientDrawable panelBg = new GradientDrawable();
                panelBg.setColor(0xEE0D1B2A);
                panelBg.setCornerRadius(12 * dp);
                panelBg.setStroke((int) (1.5f * dp), 0xFF3B82F6);
                panel.setBackground(panelBg);

                final TextView statusView = new TextView(appCtx);
                statusView.setTextColor(0xFF93C5FD);
                statusView.setTextSize(10f);
                statusView.setPadding(pad, 2, pad, pad);
                statusView.setText(PoliceBridge.status());
                panel.addView(statusView);

                addBtn(appCtx, panel, dp, "Vao / Ra Ca Truc", 0xFF1D4ED8, PoliceBridge.CMD_TOGGLE_DUTY, statusView);
                addBtn(appCtx, panel, dp, "Nhan Callout", 0xFFB91C1C, PoliceBridge.CMD_DISPATCH_CALLOUT, statusView);
                addBtn(appCtx, panel, dp, "Chan Xe", 0xFFD97706, PoliceBridge.CMD_TRAFFIC_STOP, statusView);
                addBtn(appCtx, panel, dp, "Cong Tay", 0xFF047857, PoliceBridge.CMD_ARREST_CUFF, statusView);
                addBtn(appCtx, panel, dp, "Dua Len Xe", 0xFF0F766E, PoliceBridge.CMD_ESCORT_VEHICLE, statusView);
                addBtn(appCtx, panel, dp, "Goi Chi Vien", 0xFF4338CA, PoliceBridge.CMD_CALL_BACKUP, statusView);
                addBtn(appCtx, panel, dp, "Xoa Su Co", 0xFF475569, PoliceBridge.CMD_CLEAR_CALLOUT, statusView);

                TextView toggle = new TextView(appCtx);
                toggle.setText("LSPD");
                toggle.setTextColor(Color.WHITE);
                toggle.setTextSize(13f);
                toggle.setGravity(Gravity.CENTER);
                int hp = (int) (14 * dp);
                int vp = (int) (7 * dp);
                toggle.setPadding(hp, vp, hp, vp);

                GradientDrawable badgeBg = new GradientDrawable();
                badgeBg.setColor(0xFF1E3A8A);
                badgeBg.setCornerRadius(16 * dp);
                badgeBg.setStroke((int) (2 * dp), 0xFF60A5FA);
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

                box.addView(toggle);
                LinearLayout.LayoutParams panelLp = new LinearLayout.LayoutParams(
                    ViewGroup.LayoutParams.WRAP_CONTENT,
                    ViewGroup.LayoutParams.WRAP_CONTENT
                );
                panelLp.topMargin = (int) (6 * dp);
                box.addView(panel, panelLp);
                root.addView(box);

                WindowManager.LayoutParams lp = new WindowManager.LayoutParams(
                    WindowManager.LayoutParams.WRAP_CONTENT,
                    WindowManager.LayoutParams.WRAP_CONTENT,
                    WindowManager.LayoutParams.TYPE_APPLICATION_OVERLAY,
                    WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE
                        | WindowManager.LayoutParams.FLAG_LAYOUT_IN_SCREEN
                        | WindowManager.LayoutParams.FLAG_NOT_TOUCH_MODAL,
                    PixelFormat.TRANSLUCENT
                );
                lp.gravity = Gravity.TOP | Gravity.START;
                lp.x = (int) (160 * dp);
                lp.y = (int) (14 * dp);
                lp.layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;

                try {
                    wm.addView(root, lp);
                    overlayRoot = root;
                    log(appCtx, "wm.addView OK!");
                } catch (Throwable t) {
                    log(appCtx, "wm.addView ERR: " + t);
                }
            }
        }, 2000);
    }

    private static void addBtn(Context ctx, LinearLayout parent, float dp,
                               String label, int color, final int cmd,
                               final TextView statusView) {
        TextView btn = new TextView(ctx);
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