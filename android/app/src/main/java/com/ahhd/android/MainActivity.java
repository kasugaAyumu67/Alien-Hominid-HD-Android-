package com.ahhd.android;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.content.SharedPreferences;
import android.net.Uri;
import android.os.Bundle;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.view.Window;
import android.widget.Button;
import android.widget.CheckBox;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.RadioButton;
import android.widget.RadioGroup;
import android.widget.SeekBar;
import android.widget.TextView;
import android.widget.Toast;

public final class MainActivity extends Activity implements SurfaceHolder.Callback {
    public static final String PREFS = "ahhd";
    private static final int REQ_PICK_ZIP = 7;

    private SharedPreferences prefs;
    private SurfaceView surface;
    private TouchOverlay overlay;
    private int mode;
    private boolean running;

    // Gamepad mapping: Android key codes to the engine's pad bits. Remapping will read these
    // from the settings; for now this is the default.
    private static int gamepadBit(int keyCode) {
        switch (keyCode) {
            case KeyEvent.KEYCODE_BUTTON_A: return GameBridge.CROSS;       // jump
            case KeyEvent.KEYCODE_BUTTON_B: return GameBridge.CIRCLE;      // grenade
            case KeyEvent.KEYCODE_BUTTON_X: return GameBridge.SQUARE;      // shoot
            case KeyEvent.KEYCODE_BUTTON_Y: return GameBridge.TRIANGLE;    // dig, enter vehicles
            case KeyEvent.KEYCODE_BUTTON_L1: return GameBridge.L1 | GameBridge.LTRIGGER;
            case KeyEvent.KEYCODE_BUTTON_R1: return GameBridge.R1 | GameBridge.RTRIGGER;
            case KeyEvent.KEYCODE_BUTTON_L2: return GameBridge.LTRIGGER;
            case KeyEvent.KEYCODE_BUTTON_R2: return GameBridge.RTRIGGER;
            case KeyEvent.KEYCODE_BUTTON_START: return GameBridge.START;
            case KeyEvent.KEYCODE_BUTTON_SELECT: return GameBridge.SELECT;
            case KeyEvent.KEYCODE_DPAD_UP: return GameBridge.UP;
            case KeyEvent.KEYCODE_DPAD_DOWN: return GameBridge.DOWN;
            case KeyEvent.KEYCODE_DPAD_LEFT: return GameBridge.LEFT;
            case KeyEvent.KEYCODE_DPAD_RIGHT: return GameBridge.RIGHT;
            default: return 0;
        }
    }

    private int gamepadButtons;   // the pad's bits right now (buttons and d-pad)
    private int hatBits;          // d-pad reported as hat axes

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        prefs = getSharedPreferences(PREFS, MODE_PRIVATE);
        mode = prefs.getInt("mode", 0);
        hideSystemUi();
        if (DataImporter.isReady(this)) showGame();
        else showImport();
    }

    @Override
    protected void onResume() {
        super.onResume();
        hideSystemUi();
    }

    private void hideSystemUi() {
        Window w = getWindow();
        w.getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_FULLSCREEN
                | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                | View.SYSTEM_UI_FLAG_LAYOUT_STABLE | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION);
        w.addFlags(android.view.WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
    }

    // ---- first run: the player's data zip ------------------------------------------------
    private void showImport() {
        LinearLayout box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setGravity(Gravity.CENTER);
        box.setPadding(48, 48, 48, 48);

        TextView text = new TextView(this);
        text.setText("Elige el zip con los datos del juego (las carpetas game, levels, fonts, loc, sounds y music de tu copia de PC).");
        text.setTextSize(TypedValue.COMPLEX_UNIT_SP, 16);
        text.setGravity(Gravity.CENTER);

        Button pick = new Button(this);
        pick.setText("Elegir zip");
        pick.setOnClickListener(v -> {
            Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
            i.addCategory(Intent.CATEGORY_OPENABLE);
            i.setType("*/*");
            i.putExtra(Intent.EXTRA_MIME_TYPES, new String[] {"application/zip", "application/x-zip-compressed"});
            startActivityForResult(i, REQ_PICK_ZIP);
        });

        box.addView(text);
        box.addView(pick);
        setContentView(box);
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (requestCode != REQ_PICK_ZIP || resultCode != RESULT_OK || data == null || data.getData() == null) return;
        Uri uri = data.getData();
        try {
            DataImporter.importZip(this, uri);
            showGame();
        } catch (Exception e) {
            Toast.makeText(this, "No se pudo importar: " + e.getMessage(), Toast.LENGTH_LONG).show();
        }
    }

    // ---- the game ------------------------------------------------------------------------
    private void showGame() {
        FrameLayout root = new FrameLayout(this);
        surface = new SurfaceView(this);
        surface.getHolder().addCallback(this);
        root.addView(surface, new FrameLayout.LayoutParams(FrameLayout.LayoutParams.MATCH_PARENT,
                FrameLayout.LayoutParams.MATCH_PARENT));

        overlay = new TouchOverlay(this);
        root.addView(overlay, new FrameLayout.LayoutParams(FrameLayout.LayoutParams.MATCH_PARENT,
                FrameLayout.LayoutParams.MATCH_PARENT));

        Button settings = new Button(this);
        settings.setText("Ajustes");
        settings.setAlpha(0.6f);
        settings.setOnClickListener(v -> showSettings());
        FrameLayout.LayoutParams lp = new FrameLayout.LayoutParams(FrameLayout.LayoutParams.WRAP_CONTENT,
                FrameLayout.LayoutParams.WRAP_CONTENT, Gravity.TOP | Gravity.END);
        lp.setMargins(0, 16, 16, 0);
        root.addView(settings, lp);

        setContentView(root);
    }

    @Override
    public void surfaceCreated(SurfaceHolder holder) {
        if (running) return;
        running = true;
        GameBridge.nativeStart(holder.getSurface(), DataImporter.dir(this).getAbsolutePath(), mode);
    }

    @Override
    public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) {
        GameBridge.nativeSetSurface(width, height, mode);
    }

    @Override
    public void surfaceDestroyed(SurfaceHolder holder) {
        if (!running) return;
        running = false;
        GameBridge.nativeStop();
    }

    private void showSettings() {
        LinearLayout box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setPadding(48, 24, 48, 24);

        RadioGroup group = new RadioGroup(this);
        String[] names = {"Pantalla completa sin estirar (ultrawide)", "16:9", "4:3"};
        for (int i = 0; i < names.length; i++) {
            RadioButton rb = new RadioButton(this);
            rb.setId(i);
            rb.setText(names[i]);
            group.addView(rb);
        }
        group.check(mode);
        box.addView(group);

        TextView opLabel = new TextView(this);
        box.addView(opLabel);
        SeekBar op = new SeekBar(this);
        op.setMax(100);
        op.setProgress(prefs.getInt("touch_opacity", 55));
        box.addView(op);

        TextView szLabel = new TextView(this);
        box.addView(szLabel);
        SeekBar sz = new SeekBar(this);
        sz.setMax(150);
        sz.setProgress(Math.max(50, prefs.getInt("touch_size", 100)));
        box.addView(sz);

        CheckBox hide = new CheckBox(this);
        hide.setText("Ocultar los botones táctiles con mando");
        hide.setChecked(prefs.getBoolean("hide_touch_with_gamepad", true));
        box.addView(hide);

        new AlertDialog.Builder(this)
                .setTitle("Ajustes")
                .setView(box)
                .setPositiveButton("Listo", (d, w) -> {
                    mode = group.getCheckedRadioButtonId() < 0 ? 0 : group.getCheckedRadioButtonId();
                    prefs.edit()
                            .putInt("mode", mode)
                            .putInt("touch_opacity", op.getProgress())
                            .putInt("touch_size", Math.max(50, sz.getProgress()))
                            .putBoolean("hide_touch_with_gamepad", hide.isChecked())
                            .apply();
                    if (overlay != null) overlay.reloadSettings();
                    if (surface != null && surface.getWidth() > 0) {
                        GameBridge.nativeSetSurface(surface.getWidth(), surface.getHeight(), mode);
                    }
                })
                .show();

        opLabel.setText("Opacidad de los botones: " + op.getProgress() + "%");
        szLabel.setText("Tamaño de los botones: " + Math.max(50, sz.getProgress()) + "%");
        op.setOnSeekBarChangeListener(new SimpleSeek(v -> opLabel.setText("Opacidad de los botones: " + v + "%")));
        sz.setOnSeekBarChangeListener(new SimpleSeek(v -> szLabel.setText("Tamaño de los botones: " + Math.max(50, v) + "%")));
    }

    // Reports the progress of a SeekBar as it moves
    private static final class SimpleSeek implements SeekBar.OnSeekBarChangeListener {
        interface Progress { void changed(int value); }
        private final Progress progress;
        SimpleSeek(Progress progress) { this.progress = progress; }
        @Override public void onProgressChanged(SeekBar bar, int value, boolean fromUser) { progress.changed(value); }
        @Override public void onStartTrackingTouch(SeekBar bar) {}
        @Override public void onStopTrackingTouch(SeekBar bar) {}
    }

    // ---- gamepads -------------------------------------------------------------------------
    @Override
    public boolean dispatchKeyEvent(KeyEvent e) {
        int bit = gamepadBit(e.getKeyCode());
        if (bit == 0) return super.dispatchKeyEvent(e);
        if (e.getRepeatCount() > 0) return true;
        if (e.getAction() == KeyEvent.ACTION_DOWN) gamepadButtons |= bit;
        else if (e.getAction() == KeyEvent.ACTION_UP) gamepadButtons &= ~bit;
        GameBridge.setGamepadButtons(gamepadButtons | hatBits);
        return true;
    }

    @Override
    public boolean dispatchGenericMotionEvent(MotionEvent e) {
        if ((e.getSource() & InputDevice.SOURCE_JOYSTICK) != InputDevice.SOURCE_JOYSTICK
                || e.getActionMasked() != MotionEvent.ACTION_MOVE) {
            return super.dispatchGenericMotionEvent(e);
        }
        float x = e.getAxisValue(MotionEvent.AXIS_X), y = e.getAxisValue(MotionEvent.AXIS_Y);
        float hx = e.getAxisValue(MotionEvent.AXIS_HAT_X), hy = e.getAxisValue(MotionEvent.AXIS_HAT_Y);
        int lx = stick(x), ly = stick(y);
        GameBridge.setGamepadAxes(lx, ly);
        int hat = 0;
        if (hx < -0.5f) hat |= GameBridge.LEFT;
        if (hx > 0.5f) hat |= GameBridge.RIGHT;
        if (hy < -0.5f) hat |= GameBridge.UP;
        if (hy > 0.5f) hat |= GameBridge.DOWN;
        hatBits = hat;
        GameBridge.setGamepadButtons(gamepadButtons | hatBits);
        return true;
    }

    private static int stick(float v) {
        final float dead = 0.2f;
        if (Math.abs(v) < dead) return GameBridge.CENTRE;
        float n = (Math.abs(v) - dead) / (1f - dead) * Math.signum(v);
        int r = GameBridge.CENTRE + Math.round(n * 127f);
        return r < 0 ? 0 : r > 255 ? 255 : r;
    }

    @Override
    protected void onDestroy() {
        if (running) {
            running = false;
            GameBridge.nativeStop();
        }
        super.onDestroy();
    }
}
