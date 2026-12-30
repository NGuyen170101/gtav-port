package com.thegwchr.fuzzy.police;

import android.content.Context;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.widget.LinearLayout;
import android.widget.TextView;

public final class PoliceTrainerUi {
    public static void attach(final Context ctx, final LinearLayout page) {
        if (ctx == null || page == null) return;
        try {
            float d = ctx.getResources().getDisplayMetrics().density;
            final final TextView btn = new TextView(ctx);
            btn.setText("★ MỞ / ĐÓNG MENU CẢNH SÁT LOS SANTOS");
            btn.setTextColor(Color.WHITE);
            btn.setTypeface(Typeface.DEFAULT_BOLD);
            btn.setTextSize(TypedValue.COMPLEX_UNIT_SP, 10.5f);
            btn.setGravity(Gravity.CENTER);
            btn.setPadding(Math.round(8 * d), Math.round(7 * d), Math.round(8 * d), Math.round(7 * d));
            GradientDrawable bg = new GradientDrawable(
                GradientDrawable.Orientation.LEFT_RIGHT, new int[]{0xFF1D4ED8, 0xFF0284C7});
            bg.setCornerRadius(7 * d);
            btn.setBackground(bg);
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
            lp.bottomMargin = Math.round(6 * d);
            btn.setLayoutParams(lp);
            btn.setOnClickListener(new View.OnClickListener() {
                @Override public void onClick(View v) { PoliceOverlay.toggleOrAttach(ctx); if (PoliceOverlay.lastError != null) btn.setText("ERR: " + PoliceOverlay.lastError); }
            });
            page.addView(btn);
        } catch (Throwable ignored) {}
    }
}