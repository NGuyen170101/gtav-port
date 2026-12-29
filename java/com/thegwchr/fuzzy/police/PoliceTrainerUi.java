package com.thegwchr.fuzzy.police;

import android.content.Context;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.os.Handler;
import android.os.Looper;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.widget.LinearLayout;
import android.widget.TextView;

public final class PoliceTrainerUi {
    private static final Handler MAIN = new Handler(Looper.getMainLooper());

    public static void attach(final Context ctx, final LinearLayout page) {
        if (ctx == null || page == null) return;
        try {
            final float d = ctx.getResources().getDisplayMetrics().density;
            final int p4 = Math.round(4 * d);
            final int p6 = Math.round(6 * d);

            LinearLayout card = new LinearLayout(ctx);
            card.setOrientation(LinearLayout.VERTICAL);
            card.setPadding(p6, p6, p6, p6);
            GradientDrawable bg = new GradientDrawable();
            bg.setColor(0xD90F172A);
            bg.setCornerRadius(8 * d);
            bg.setStroke(Math.max(1, Math.round(d)), 0xFF3B82F6);
            card.setBackground(bg);

            LinearLayout.LayoutParams cardLp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
            cardLp.bottomMargin = p6;
            card.setLayoutParams(cardLp);

            TextView title = new TextView(ctx);
            title.setText("LSPD POLICE MODE v2.0");
            title.setTextColor(0xFF60A5FA);
            title.setTypeface(Typeface.DEFAULT_BOLD);
            title.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11f);
            card.addView(title);

            final TextView statusTv = new TextView(ctx);
            statusTv.setText(PoliceBridge.status());
            statusTv.setTextColor(0xFFE2E8F0);
            statusTv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 9.5f);
            statusTv.setPadding(0, Math.round(2 * d), 0, p4);
            card.addView(statusTv);

            addRow(ctx, card, statusTv, d,
                new String[]{"ON/OFF DUTY", "AUTO DISPATCH", "CALLOUT"},
                new int[]{PoliceBridge.CMD_TOGGLE_DUTY, PoliceBridge.CMD_TOGGLE_AUTO, PoliceBridge.CMD_DISPATCH_CALLOUT},
                new int[]{0xFF1D4ED8, 0xFF0F766E, 0xFFB45309});
            addRow(ctx, card, statusTv, d,
                new String[]{"PULL OVER", "RADAR / ALPR", "ID / FRISK"},
                new int[]{PoliceBridge.CMD_TRAFFIC_STOP, PoliceBridge.CMD_RADAR_ALPR, PoliceBridge.CMD_ID_FRISK},
                new int[]{0xFF1E293B, 0xFF1E293B, 0xFF1E293B});
            addRow(ctx, card, statusTv, d,
                new String[]{"ARREST", "ESCORT", "TRANSPORT"},
                new int[]{PoliceBridge.CMD_ARREST_CUFF, PoliceBridge.CMD_ESCORT_VEHICLE, PoliceBridge.CMD_TRANSPORT},
                new int[]{0xFF1E293B, 0xFF1E293B, 0xFF1E293B});
            addRow(ctx, card, statusTv, d,
                new String[]{"SPIKE STRIP", "BACKUP", "SWAT"},
                new int[]{PoliceBridge.CMD_SPIKE_STRIP, PoliceBridge.CMD_CALL_BACKUP, PoliceBridge.CMD_CALL_SWAT},
                new int[]{0xFF4C1D95, 0xFF1E293B, 0xFF1E3A8A});
            addRow(ctx, card, statusTv, d,
                new String[]{"PATROL CAR", "UNIFORM", "TICKET/CLEAR"},
                new int[]{PoliceBridge.CMD_CYCLE_CAR, PoliceBridge.CMD_CYCLE_UNIFORM, PoliceBridge.CMD_CLEAR_OR_TICKET},
                new int[]{0xFF334155, 0xFF334155, 0xFF7F1D1D});

            page.addView(card);
        } catch (Throwable ignored) {}
    }

    private static void addRow(final Context ctx, LinearLayout parent, final TextView statusTv,
                               float d, String[] labels, int[] cmds, int[] colors) {
        LinearLayout row = new LinearLayout(ctx);
        row.setOrientation(LinearLayout.HORIZONTAL);
        LinearLayout.LayoutParams rlp = new LinearLayout.LayoutParams(
            LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        rlp.topMargin = Math.round(3 * d);
        row.setLayoutParams(rlp);

        int m2 = Math.round(2 * d);
        int pv = Math.round(5 * d);

        for (int i = 0; i < labels.length; i++) {
            final int cmd = cmds[i];
            TextView btn = new TextView(ctx);
            btn.setText(labels[i]);
            btn.setTextColor(Color.WHITE);
            btn.setTypeface(Typeface.DEFAULT_BOLD);
            btn.setTextSize(TypedValue.COMPLEX_UNIT_SP, 9.5f);
            btn.setGravity(Gravity.CENTER);
            btn.setPadding(m2, pv, m2, pv);

            GradientDrawable bbg = new GradientDrawable();
            bbg.setColor(colors[i]);
            bbg.setCornerRadius(6 * d);
            btn.setBackground(bbg);

            LinearLayout.LayoutParams blp = new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f);
            blp.leftMargin = m2;
            blp.rightMargin = m2;
            btn.setLayoutParams(blp);

            btn.setOnClickListener(new View.OnClickListener() {
                @Override
                public void onClick(View v) {
                    if (cmd > 0) PoliceBridge.send(cmd);
                    statusTv.setText(PoliceBridge.status());
                    MAIN.postDelayed(new Runnable() {
                        @Override public void run() { statusTv.setText(PoliceBridge.status()); }
                    }, 450);
                }
            });
            row.addView(btn);
        }
        parent.addView(row);
    }
}