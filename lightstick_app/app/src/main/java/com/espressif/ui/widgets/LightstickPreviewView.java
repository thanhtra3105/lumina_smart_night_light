package com.espressif.ui.widgets;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.RadialGradient;
import android.graphics.RectF;
import android.graphics.Shader;
import android.util.AttributeSet;
import android.view.View;

public class LightstickPreviewView extends View {
    private final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
    private int rgb = 0xFF27B9D5;
    private boolean power = true;

    public LightstickPreviewView(Context c) { super(c); }
    public LightstickPreviewView(Context c, AttributeSet a) { super(c, a); }
    public LightstickPreviewView(Context c, AttributeSet a, int d) { super(c, a, d); }

    public void setPreview(int color, boolean on) {
        rgb = color;
        power = on;
        invalidate();
    }

    @Override
    protected void onDraw(Canvas canvas) {
        super.onDraw(canvas);
        canvas.save();
        canvas.scale(getWidth() / 110f, getHeight() / 180f);
        int lit = power ? rgb : 0xFFCFD7DE;
        int haze = Color.argb(power ? 78 : 12, Color.red(lit), Color.green(lit), Color.blue(lit));
        p.setShader(new RadialGradient(55, 57, 47, new int[]{haze, Color.TRANSPARENT}, null, Shader.TileMode.CLAMP));
        p.setStyle(Paint.Style.FILL);
        canvas.drawCircle(55, 57, 47, p);
        p.setShader(new LinearGradient(42, 99, 71, 99, new int[]{0xFF1F2933, 0xFF5E6570, 0xFF151E29}, null, Shader.TileMode.CLAMP));
        canvas.drawRoundRect(new RectF(43, 95, 67, 171), 6, 6, p);
        p.setShader(null);
        p.setColor(0xFF151D25);
        canvas.drawRoundRect(new RectF(39, 89, 71, 102), 5, 5, p);
        p.setShader(new RadialGradient(47, 37, 42,
                new int[]{Color.WHITE, power ? blend(lit, Color.WHITE, .76f) : 0xFFF0F2F4,
                        power ? blend(lit, Color.WHITE, .35f) : 0xFFD7DDE0},
                new float[]{0f, .62f, 1f}, Shader.TileMode.CLAMP));
        canvas.drawCircle(55, 57, 34, p);
        p.setShader(null);
        p.setColor(0xFFB8DDE8);
        p.setStrokeWidth(1.5f);
        p.setStyle(Paint.Style.STROKE);
        canvas.drawCircle(55, 57, 34, p);
        p.setStyle(Paint.Style.FILL);
        p.setColor(power ? lit : 0xFF96A6B0);
        canvas.drawRect(51, 45, 54, 67, p);
        canvas.drawRect(57, 45, 60, 67, p);
        p.setColor(0xFF8799A4);
        canvas.drawRoundRect(new RectF(51, 119, 59, 137), 4, 4, p);
        p.setColor(0xFF393F46);
        canvas.drawRoundRect(new RectF(52, 123, 58, 132), 3, 3, p);
        p.setColor(0xFF292E35);
        canvas.drawRoundRect(new RectF(44, 169, 66, 174), 3, 3, p);
        canvas.restore();
    }

    private static int blend(int a, int b, float ratio) {
        float inv = 1f - ratio;
        return Color.rgb(
                (int) (Color.red(a) * inv + Color.red(b) * ratio),
                (int) (Color.green(a) * inv + Color.green(b) * ratio),
                (int) (Color.blue(a) * inv + Color.blue(b) * ratio)
        );
    }
}
