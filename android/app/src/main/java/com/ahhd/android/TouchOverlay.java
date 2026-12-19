package com.ahhd.android;

import android.content.Context;
import android.content.SharedPreferences;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.RectF;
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
// player's layout image), moved by the player's own edits (EDIT TOUCH LAYOUT in the game's
// settings). Opacity and size come from the settings too.
public final class TouchOverlay extends View {
    private static final float REF_W = 2772f, REF_H = 1280f;
    private static final int SIZE_MIN = 50, SIZE_MAX = 150, SIZE_STEP = 10;
    private static final int OPACITY_MIN = 10, OPACITY_MAX = 100, OPACITY_STEP = 5;
    private static final String[] EDIT_LABELS = {"SIZE -", "SIZE +", "OPACITY -", "OPACITY +", "RESET", "DONE"};
    private static final int EDIT_SIZE_DOWN = 0, EDIT_SIZE_UP = 1, EDIT_OPACITY_DOWN = 2, EDIT_OPACITY_UP = 3,
            EDIT_RESET = 4, EDIT_DONE = 5;

    private static final class Control {
        String id;
        boolean bottom, right, round;
        float x, y, w, h;   // in the reference layout
        float dx, dy;       // the player's move, in the reference layout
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

    // EDIT TOUCH LAYOUT: the controls can be dragged, and the buttons at the top change them
    private boolean editing;
    private Control dragging;
    private float dragX, dragY, dragDx, dragDy, scaleK = 1f;
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final RectF[] editRects = new RectF[EDIT_LABELS.length];

    public TouchOverlay(Context ctx, AttributeSet attrs) {
        super(ctx, attrs);
        prefs = ctx.getSharedPreferences(MainActivity.PREFS, Context.MODE_PRIVATE);
        for (int i = 0; i < editRects.length; i++) editRects[i] = new RectF();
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
        for (Control c : controls) {
            c.dx = prefs.getFloat("dx_" + c.id, 0f);
            c.dy = prefs.getFloat("dy_" + c.id, 0f);
        }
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
        scaleK = k;
        for (Control c : controls) {
            float x = c.x + c.dx, y = c.y + c.dy;
            c.rw = c.w * k;
            c.rh = c.h * k;
            c.rx = c.right ? w - (REF_W - x) * k : x * k;
            c.ry = c.bottom ? h - (REF_H - y) * k : y * k;
            c.cx = c.rx + c.rw / 2f;
            c.cy = c.ry + c.rh / 2f;
            c.radius = c.rw / 2f;
        }
    }

    // ---- EDIT TOUCH LAYOUT --------------------------------------------------------------

    // Called on the UI thread when the game's settings page picks EDIT TOUCH LAYOUT.
    public void startEditing() {
        editing = true;
        dragging = null;
        for (Control c : controls) {
            c.pointer = -1;
            c.down = false;
        }
        lx = ly = GameBridge.CENTRE;
        GameBridge.setTouch(0, GameBridge.CENTRE, GameBridge.CENTRE);   // no button stays held
        invalidate();
    }

    private void stopEditing() {
        editing = false;
        dragging = null;
        invalidate();
    }

    private RectF editRect(int i) {
        float d = getResources().getDisplayMetrics().density;
        float bw = 150 * d, bh = 56 * d, gap = 10 * d;
        int col = i % 3, row = i / 3;
        RectF r = editRects[i];
        r.set(gap + col * (bw + gap), gap + row * (bh + gap), gap + col * (bw + gap) + bw, gap + row * (bh + gap) + bh);
        return r;
    }

    private void drawEdit(Canvas canvas) {
        float d = getResources().getDisplayMetrics().density;
        for (Control c : controls) {
            paint.setStyle(Paint.Style.STROKE);
            paint.setStrokeWidth(2 * d);
            paint.setColor(Color.YELLOW);
            if (c == joyBase) canvas.drawCircle(c.cx, c.cy, c.radius, paint);
            else if (c != joystick) canvas.drawRect(c.rx, c.ry, c.rx + c.rw, c.ry + c.rh, paint);
        }
        paint.setStyle(Paint.Style.FILL);
        paint.setTextAlign(Paint.Align.CENTER);
        paint.setTextSize(16 * d);
        for (int i = 0; i < EDIT_LABELS.length; i++) {
            RectF r = editRect(i);
            paint.setColor(0xCC222222);
            canvas.drawRoundRect(r, 8 * d, 8 * d, paint);
            paint.setColor(Color.WHITE);
            String label = EDIT_LABELS[i];
            canvas.drawText(label, r.centerX(), r.centerY() + paint.getTextSize() / 3f, paint);
        }
        paint.setTextAlign(Paint.Align.LEFT);
        paint.setColor(Color.WHITE);
        RectF last = editRect(EDIT_LABELS.length - 1);
        canvas.drawText("SIZE " + Math.round(sizeScale * 100) + "%   OPACITY " + Math.round(opacity * 100)
                + "%   drag the controls to move them", last.right + 12 * d, last.centerY() + paint.getTextSize() / 3f, paint);
    }

    // Edit touches: buttons act, a control under the finger is dragged (not the joystick's knob)
    private void onEditTouch(MotionEvent e) {
        int action = e.getActionMasked();
        float x = e.getX(), y = e.getY();
        if (action == MotionEvent.ACTION_DOWN) {
            for (int i = 0; i < EDIT_LABELS.length; i++)
                if (editRect(i).contains(x, y)) {
                    editAction(i);
                    return;
                }
            for (Control c : controls) {
                if (c == joystick) continue;
                boolean hit = c == joyBase
                        ? (x - c.cx) * (x - c.cx) + (y - c.cy) * (y - c.cy) <= c.radius * c.radius
                        : x >= c.rx && x <= c.rx + c.rw && y >= c.ry && y <= c.ry + c.rh;
                if (hit) {
                    dragging = c;
                    dragX = x;
                    dragY = y;
                    dragDx = c.dx;
                    dragDy = c.dy;
                    return;
                }
            }
        } else if (action == MotionEvent.ACTION_MOVE && dragging != null) {
            dragging.dx = dragDx + (x - dragX) / scaleK;
            dragging.dy = dragDy + (y - dragY) / scaleK;
            layout(getWidth(), getHeight());
            invalidate();
        } else if (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_CANCEL) {
            if (dragging != null) {
                prefs.edit().putFloat("dx_" + dragging.id, dragging.dx).putFloat("dy_" + dragging.id, dragging.dy).apply();
                dragging = null;
            }
        }
        invalidate();
    }

    private void editAction(int i) {
        int size = prefs.getInt("touch_size", 100);
        int op = prefs.getInt("touch_opacity", 55);
        SharedPreferences.Editor ed = prefs.edit();
        switch (i) {
            case EDIT_SIZE_DOWN: ed.putInt("touch_size", Math.max(SIZE_MIN, size - SIZE_STEP)); break;
            case EDIT_SIZE_UP: ed.putInt("touch_size", Math.min(SIZE_MAX, size + SIZE_STEP)); break;
            case EDIT_OPACITY_DOWN: ed.putInt("touch_opacity", Math.max(OPACITY_MIN, op - OPACITY_STEP)); break;
            case EDIT_OPACITY_UP: ed.putInt("touch_opacity", Math.min(OPACITY_MAX, op + OPACITY_STEP)); break;
            case EDIT_RESET:
                ed.putInt("touch_size", 100).putInt("touch_opacity", 55);
                for (Control c : controls) ed.remove("dx_" + c.id).remove("dy_" + c.id);
                break;
            case EDIT_DONE:
                ed.apply();
                stopEditing();
                return;
            default: break;
        }
        ed.apply();
        reloadSettings();
    }

    // ---- drawing and play ---------------------------------------------------------------

    @Override
    protected void onDraw(Canvas canvas) {
        if (!editing && hiddenByGamepad()) return;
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
        if (editing) drawEdit(canvas);
    }

    private boolean hiddenByGamepad() {
        return prefs.getBoolean("hide_touch_with_gamepad", true)
                && System.currentTimeMillis() - GameBridge.lastGamepadMs < 5000;
    }

    @Override
    public boolean onTouchEvent(MotionEvent e) {
        if (editing) {
            onEditTouch(e);
            return true;
        }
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
