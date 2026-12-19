package com.ahhd.android;

import android.view.Surface;

// Holds the pad state from touch and from gamepads, and passes it to the engine.
public final class GameBridge {
    static {
        System.loadLibrary("ahhd");
    }

    // Button bits, the same values as the Vita's controller
    public static final int SELECT = 0x0001;
    public static final int START = 0x0008;
    public static final int UP = 0x0010;
    public static final int RIGHT = 0x0020;
    public static final int DOWN = 0x0040;
    public static final int LEFT = 0x0080;
    public static final int LTRIGGER = 0x0100;
    public static final int RTRIGGER = 0x0200;
    public static final int L1 = 0x0400;
    public static final int R1 = 0x0800;
    public static final int TRIANGLE = 0x1000;
    public static final int CIRCLE = 0x2000;
    public static final int CROSS = 0x4000;
    public static final int SQUARE = 0x8000;

    public static final int CENTRE = 128;

    private static int touchBits, gamepadBits;
    private static int touchLx = CENTRE, touchLy = CENTRE, gamepadLx = CENTRE, gamepadLy = CENTRE;
    // When a gamepad last sent anything: the touch controls hide while one is in use
    public static volatile long lastGamepadMs;

    private GameBridge() {}

    public static native void nativeStart(Surface surface, String dataDir);
    public static native void nativeStop();
    public static native void nativeSetSurface(int width, int height);
    public static native void nativeSetPad(int buttons, int lx, int ly);
    // The settings page's requests since the last call: bit 1 edit the touch layout, bit 2
    // flip hide-touch. hideNow is the current setting (the page's text shows it).
    public static native int nativeTakeMenuRequests(int hideNow);
    // The file the engine writes its log lines to (-1 for none)
    public static native void nativeSetLogFd(int fd);

    public static synchronized void setTouch(int bits, int lx, int ly) {
        touchBits = bits;
        touchLx = lx;
        touchLy = ly;
        push();
    }

    public static synchronized void setGamepadButtons(int bits) {
        gamepadBits = bits;
        lastGamepadMs = System.currentTimeMillis();
        push();
    }

    public static synchronized void setGamepadAxes(int lx, int ly) {
        gamepadLx = lx;
        gamepadLy = ly;
        lastGamepadMs = System.currentTimeMillis();
        push();
    }

    // The stick that is further from centre wins, so a touch joystick and a gamepad stick
    // don't cancel each other.
    private static void push() {
        int lx = Math.abs(touchLx - CENTRE) >= Math.abs(gamepadLx - CENTRE) ? touchLx : gamepadLx;
        int ly = Math.abs(touchLy - CENTRE) >= Math.abs(gamepadLy - CENTRE) ? touchLy : gamepadLy;
        nativeSetPad(touchBits | gamepadBits, lx, ly);
    }
}
