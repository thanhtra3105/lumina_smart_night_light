package com.espressif.ui.widgets;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.Shader;
import android.util.AttributeSet;
import android.view.MotionEvent;
import android.view.View;

public class HuePickerView extends View {
    public interface HueChangedListener {
        void onChange(int hue);
        void onCommit(int hue);
    }

    private final Paint line = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint knob = new Paint(Paint.ANTI_ALIAS_FLAG);
    private int hue = 190;
    private HueChangedListener listener;

    public HuePickerView(Context context) { super(context); }
    public HuePickerView(Context context, AttributeSet attrs) { super(context, attrs); }
    public HuePickerView(Context context, AttributeSet attrs, int defStyle) { super(context, attrs, defStyle); }

    public void setHue(int value) {
        hue = Math.max(0, Math.min(360, value));
        invalidate();
    }

    public void setOnHueChanged(HueChangedListener callback) {
        listener = callback;
    }

    private float dp(float v) {
        return getResources().getDisplayMetrics().density * v;
    }

    @Override
    protected void onDraw(Canvas canvas) {
        super.onDraw(canvas);
        float pad = dp(11);
        float left = pad, right = getWidth() - pad;
        float y = getHeight() / 2f;
        int[] rainbow = {Color.RED, Color.YELLOW, Color.GREEN, Color.CYAN, Color.BLUE, Color.MAGENTA, Color.RED};
        line.setShader(new LinearGradient(left, y, right, y, rainbow, null, Shader.TileMode.CLAMP));
        line.setStrokeWidth(dp(6));
        line.setStrokeCap(Paint.Cap.ROUND);
        canvas.drawLine(left, y, right, y, line);
        float x = left + (right - left) * hue / 360f;
        knob.setShader(null);
        knob.setColor(Color.WHITE);
        canvas.drawCircle(x, y, dp(11), knob);
        knob.setColor(Color.HSVToColor(new float[]{hue, 1f, 1f}));
        canvas.drawCircle(x, y, dp(8.2f), knob);
    }

    @Override
    public boolean onTouchEvent(MotionEvent e) {
        int action = e.getAction();
        if (action == MotionEvent.ACTION_DOWN || action == MotionEvent.ACTION_MOVE || action == MotionEvent.ACTION_UP) {
            if (getParent() != null) getParent().requestDisallowInterceptTouchEvent(true);
            float pad = dp(11);
            float fraction = (e.getX() - pad) / Math.max(1f, getWidth() - 2f * pad);
            setHue(Math.round(Math.max(0f, Math.min(1f, fraction)) * 360));
            if (listener != null) {
                listener.onChange(hue);
                if (action == MotionEvent.ACTION_UP) {
                    listener.onCommit(hue);
                }
            }
            return true;
        }
        return super.onTouchEvent(e);
    }
}
