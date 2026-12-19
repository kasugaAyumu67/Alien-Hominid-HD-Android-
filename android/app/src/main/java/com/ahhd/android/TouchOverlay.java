package com.ahhd.android;

import android.content.Context;
import android.content.SharedPreferences;
import android.graphics.Canvas;
import android.graphics.drawable.Drawable;
import android.util.AttributeSet;
import android.view.MotionEvent;
import android.view.View;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.BufferedReader;
import java.io.InputStreamReader;
import java.util.ArrayList;
import java.util.List;

// The on-screen controls. Positions come from assets/touch_layout.json (measured from the
// player's layout image). Opacity and size come from the settings.
public final class TouchOverlay extends View {
    private static final float REF_W = 2772f, REF_H = 1280f;

    private static final class Control {
        String id;
        boolean bottom, right, round;
        float x, y, w, h;   // in the reference layout
        int button;         // SCE bit, or 0 for the joystick
        Drawable art;
        boolean down;
        float rx, ry, rw, rh;   // on screen, set in layout()
        float cx, cy, radius;   // joystick centre and radius
        int pointer = -1;
    }

    private final List<Control> controls = new ArrayList<>();
    private Control joystick, joyBase;
    private final SharedPreferences prefs;
    private float opacity, sizeScale;
    private int lx = GameBridge.CENTRE, ly = GameBridge.CENTRE;
    private int lastBits = -1, lastLx = -1, lastLy = -1;

    public TouchOverlay(Context ctx, AttributeSet attrs) {
        super(ctx, attrs);
        prefs = ctx.getSharedPreferences(MainActivity.PREFS, Context.MODE_PRIVATE);
        loadLayout(ctx);
        reloadSettings();
    }

    public TouchOverlay(Context ctx) {
        this(ctx, null);
    }

    private void loadLayout(Context ctx) {
        try (BufferedReader r = new BufferedReader(new InputStreamReader(ctx.getAssets().open("touch_layout.json")))) {
            StringBuilder sb = new StringBuilder();
            String line;
            while ((line = r.readLine()) != null) sb.append(line).append('\n');
            JSONArray arr = new JSONObject(sb.toString()).getJSONArray("controls");
            for (int i = 0; i < arr.length(); i++) {
                JSONObject o = arr.getJSONObject(i);
                Control c = new Control();
                c.id = o.getString("id");
                String anchor = o.getString("anchor");
                c.bottom = anchor.indexOf('B') >= 0;
                c.right = anchor.indexOf('R') >= 0;
                c.x = (float) o.getDouble("x");
                c.y = (float) o.getDouble("y");
                c.w = (float) o.getDouble("w");
                c.h = (float) o.getDouble("h");
                c.round = o.optBoolean("round", false);
                c.button = bitFor(o.optString("button", ""));
                controls.add(c);
            }
        } catch (Exception e) {
            throw new RuntimeException("touch layout: " + e.getMessage(), e);
        }
        for (Control c : controls) {
            switch (c.id) {
                case "joystick_base": c.art = getResources().getDrawable(R.drawable.ctrl_joy_base, null); joyBase = c; break;
                case "joystick_knob": c.art = getResources().getDrawable(R.drawable.ctrl_joy_knob, null); joystick = c; break;
                case "roll_l": c.art = getResources().getDrawable(R.drawable.ctrl_roll_l, null); break;
                case "roll_r": c.art = getResources().getDrawable(R.drawable.ctrl_roll_r, null); break;
                case "square_disparar": c.art = getResources().getDrawable(R.drawable.ctrl_square, null); break;
                case "circle_granada": c.art = getResources().getDrawable(R.drawable.ctrl_circle, null); break;
                case "cross_saltar": c.art = getResources().getDrawable(R.drawable.ctrl_cross, null); break;
                case "triangle_cavar": c.art = getResources().getDrawable(R.drawable.ctrl_triangle, null); break;
                case "start_pausa": c.art = getResources().getDrawable(R.drawable.ctrl_pause, null); break;
                default: break;
            }
        }
    }

    private static int bitFor(String name) {
        switch (name) {
            case "CROSS": return GameBridge.CROSS;
            case "SQUARE": return GameBridge.SQUARE;
            case "CIRCLE": return GameBridge.CIRCLE;
            case "TRIANGLE": return GameBridge.TRIANGLE;
            case "START": return GameBridge.START;
            default: return 0;
        }
    }

    public void reloadSettings() {
        opacity = prefs.getInt("touch_opacity", 55) / 100f;
        sizeScale = prefs.getInt("touch_size", 100) / 100f;
        if (getWidth() > 0) layout(getWidth(), getHeight());
        invalidate();
    }

    @Override
    protected void onSizeChanged(int w, int h, int ow, int oh) {
        super.onSizeChanged(w, h, ow, oh);
        layout(w, h);
    }

    // Anchored to the screen's corners and scaled by height, so nothing is stretched.
    private void layout(int w, int h) {
        float k = h / REF_H * sizeScale;   // screen pixels per reference pixel
        for (Control c : controls) {
            c.rw = c.w * k;
            c.rh = c.h * k;
            c.rx = c.right ? w - (REF_W - c.x) * k : c.x * k;
            c.ry = c.bottom ? h - (REF_H - c.y) * k : c.y * k;
            c.cx = c.rx + c.rw / 2f;
            c.cy = c.ry + c.rh / 2f;
            c.radius = c.rw / 2f;
        }
    }

    @Override
    protected void onDraw(Canvas canvas) {
        if (hiddenByGamepad()) return;
        int alpha = (int) (opacity * 255);
        for (Control c : controls) {
            if (c.art == null) continue;
            c.art.setAlpha(alpha);
            if (c == joystick && joyBase != null) {
                // the knob rests at the base's centre and travels to the ring's edge
                float travel = joyBase.radius - joystick.rw / 2f;
                float kx = joyBase.cx + (lx - GameBridge.CENTRE) / 127f * travel;
                float ky = joyBase.cy + (ly - GameBridge.CENTRE) / 127f * travel;
                c.art.setBounds((int) (kx - c.rw / 2f), (int) (ky - c.rh / 2f),
                        (int) (kx + c.rw / 2f), (int) (ky + c.rh / 2f));
            } else {
                c.art.setBounds((int) c.rx, (int) c.ry, (int) (c.rx + c.rw), (int) (c.ry + c.rh));
            }
            c.art.draw(canvas);
        }
    }

    private boolean hiddenByGamepad() {
        return prefs.getBoolean("hide_touch_with_gamepad", true)
                && System.currentTimeMillis() - GameBridge.lastGamepadMs < 5000;
    }

    @Override
    public boolean onTouchEvent(MotionEvent e) {
        int action = e.getActionMasked();
        if (action == MotionEvent.ACTION_DOWN || action == MotionEvent.ACTION_POINTER_DOWN) {
            int i = e.getActionIndex();
            track(e.getPointerId(i), e.getX(i), e.getY(i));
        } else if (action == MotionEvent.ACTION_MOVE) {
            for (int i = 0; i < e.getPointerCount(); i++) move(e.getPointerId(i), e.getX(i), e.getY(i));
        } else if (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_POINTER_UP
                || action == MotionEvent.ACTION_CANCEL) {
            int i = e.getActionIndex();
            release(e.getPointerId(i));
            if (action == MotionEvent.ACTION_CANCEL) {
                for (Control c : controls) if (c.pointer >= 0) release(c.pointer);
            }
        }
        publish();
        return true;
    }

    private void track(int id, float x, float y) {
        if (joyBase != null && joystick != null && joystick.pointer < 0) {
            float dx = x - joyBase.cx, dy = y - joyBase.cy;
            if (dx * dx + dy * dy <= joyBase.radius * joyBase.radius * 1.4f) {
                joystick.pointer = id;
                joystickAt(x, y);
                return;
            }
        }
        for (Control c : controls) {
            if (c.button == 0 || c.pointer >= 0) continue;
            if (x >= c.rx && x <= c.rx + c.rw && y >= c.ry && y <= c.ry + c.rh) {
                c.pointer = id;
                c.down = true;
                return;
            }
        }
    }

    private void move(int id, float x, float y) {
        if (joystick != null && joystick.pointer == id) joystickAt(x, y);
    }

    private void release(int id) {
        for (Control c : controls) {
            if (c.pointer == id) {
                c.pointer = -1;
                c.down = false;
                if (c == joystick) { lx = GameBridge.CENTRE; ly = GameBridge.CENTRE; }
            }
        }
    }

    private void joystickAt(float x, float y) {
        float dx = x - joyBase.cx, dy = y - joyBase.cy;
        float r = joyBase.radius;
        float d = (float) Math.sqrt(dx * dx + dy * dy);
        if (d > r) { dx = dx / d * r; dy = dy / d * r; }
        lx = clamp(GameBridge.CENTRE + Math.round(dx / r * 127f));
        ly = clamp(GameBridge.CENTRE + Math.round(dy / r * 127f));
    }

    private static int clamp(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }

    // Buttons and sticks together as the engine's pad state
    private void publish() {
        int bits = 0;
        for (Control c : controls) if (c.button != 0 && c.pointer >= 0) bits |= c.button;
        // The wedges are the shoulder buttons: roll left and right
        for (Control c : controls) {
            if (c.pointer < 0) continue;
            if (c.id.equals("roll_l")) bits |= GameBridge.L1 | GameBridge.LTRIGGER;
            if (c.id.equals("roll_r")) bits |= GameBridge.R1 | GameBridge.RTRIGGER;
        }
        int ax = joystick != null && joystick.pointer >= 0 ? lx : GameBridge.CENTRE;
        int ay = joystick != null && joystick.pointer >= 0 ? ly : GameBridge.CENTRE;
        if (bits != lastBits || ax != lastLx || ay != lastLy) {
            lastBits = bits;
            lastLx = ax;
            lastLy = ay;
            GameBridge.setTouch(bits, ax, ay);
        }
        invalidate();
    }
}
