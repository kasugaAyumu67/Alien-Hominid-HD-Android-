// JNI entry points: the engine runs on its own thread with an EGL context on the
// SurfaceView's window. Java feeds it the pad state (touch and gamepad) and the surface size.
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <android/log.h>
#include <android/native_window.h>
#include <android/native_window_jni.h>
#include <jni.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "compat/vita_compat.h"
#include "gl_draw.h"

#define LOG_TAG "ahhd"
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

// the engine's log lines (ah_log) go to logcat as "ahhd"
static int log_fd = -1;   // the session's log file (Downloads), set by the Android side

static void engine_log(const char *line) {
    __android_log_print(ANDROID_LOG_INFO, LOG_TAG, "%s", line);
    if (log_fd >= 0) {
        size_t n = strlen(line);
        if (write(log_fd, line, n) >= 0) (void)!write(log_fd, "\n", 1);
    }
}

int ah_run(void);   // engine/ah_main.c
int ah_take_menu_requests(int hide_now);   // engine/ah_host.c: the settings page's two rows
extern int ah_native_w, ah_native_h;
extern void (*ah_set_aspect)(float aspect);
extern void (*ah_log)(const char *line);

static ANativeWindow *g_window;
static EGLDisplay g_dpy = EGL_NO_DISPLAY;
static EGLSurface g_surf = EGL_NO_SURFACE;
static EGLContext g_ctx = EGL_NO_CONTEXT;
static pthread_t g_thread;
static int g_thread_running;
static char g_dir[512];

static void swap_buffers(void) { eglSwapBuffers(g_dpy, g_surf); }
static void set_aspect(float aspect) { gl_set_aspect(aspect); }

static int egl_setup(void) {
    g_dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (g_dpy == EGL_NO_DISPLAY || !eglInitialize(g_dpy, NULL, NULL)) return 0;
    const EGLint cfg_attr[] = {
        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
        EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
        EGL_DEPTH_SIZE, 0, EGL_STENCIL_SIZE, 8, EGL_NONE,
    };
    EGLConfig cfg;
    EGLint n = 0;
    if (!eglChooseConfig(g_dpy, cfg_attr, &cfg, 1, &n) || n < 1) return 0;
    g_surf = eglCreateWindowSurface(g_dpy, cfg, g_window, NULL);
    if (g_surf == EGL_NO_SURFACE) return 0;
    const EGLint ctx_attr[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
    g_ctx = eglCreateContext(g_dpy, cfg, EGL_NO_CONTEXT, ctx_attr);
    if (g_ctx == EGL_NO_CONTEXT) return 0;
    if (!eglMakeCurrent(g_dpy, g_surf, g_surf, g_ctx)) return 0;
    eglSwapInterval(g_dpy, 1);
    EGLint w = 1, h = 1;
    eglQuerySurface(g_dpy, g_surf, EGL_WIDTH, &w);
    eglQuerySurface(g_dpy, g_surf, EGL_HEIGHT, &h);
    gl_set_surface(w, h);
    // the game's resolution list starts with the screen's own shape, at 1080 high
    ah_native_w = h > 0 ? (int)(1080.0f * w / h + 0.5f) : 1920;
    ah_native_h = 1080;
    return 1;
}

static void egl_teardown(void) {
    if (g_dpy == EGL_NO_DISPLAY) return;
    eglMakeCurrent(g_dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    if (g_ctx != EGL_NO_CONTEXT) eglDestroyContext(g_dpy, g_ctx);
    if (g_surf != EGL_NO_SURFACE) eglDestroySurface(g_dpy, g_surf);
    eglTerminate(g_dpy);
    g_ctx = EGL_NO_CONTEXT;
    g_surf = EGL_NO_SURFACE;
    g_dpy = EGL_NO_DISPLAY;
}

static void *engine_thread(void *arg) {
    (void)arg;
    if (egl_setup()) {
        gl_set_swap(swap_buffers);
        ah_set_aspect = set_aspect;
        ah_log = engine_log;
        gl_init();
        if (chdir(g_dir) != 0) LOGE("can't enter %s", g_dir);
        ah_run();   // returns when the game quits (or the Android side asks it to)
    } else {
        LOGE("EGL setup failed");
    }
    egl_teardown();
    return NULL;
}

JNIEXPORT void JNICALL
Java_com_ahhd_android_GameBridge_nativeStart(JNIEnv *env, jclass cls, jobject surface, jstring dir) {
    (void)cls;
    if (g_thread_running) return;
    g_window = ANativeWindow_fromSurface(env, surface);
    const char *d = (*env)->GetStringUTFChars(env, dir, NULL);
    snprintf(g_dir, sizeof g_dir, "%s", d);
    (*env)->ReleaseStringUTFChars(env, dir, d);
    vita_clear_quit();
    if (pthread_create(&g_thread, NULL, engine_thread, NULL) == 0) g_thread_running = 1;
}

JNIEXPORT void JNICALL
Java_com_ahhd_android_GameBridge_nativeStop(JNIEnv *env, jclass cls) {
    (void)env;
    (void)cls;
    if (!g_thread_running) return;
    vita_request_quit();
    pthread_join(g_thread, NULL);
    g_thread_running = 0;
    if (g_window) {
        ANativeWindow_release(g_window);
        g_window = NULL;
    }
}

JNIEXPORT void JNICALL
Java_com_ahhd_android_GameBridge_nativeSetSurface(JNIEnv *env, jclass cls, jint w, jint h) {
    (void)env;
    (void)cls;
    gl_set_surface(w, h);
}

JNIEXPORT void JNICALL
Java_com_ahhd_android_GameBridge_nativeSetPad(JNIEnv *env, jclass cls, jint buttons, jint lx, jint ly) {
    (void)env;
    (void)cls;
    vita_input_set((uint32_t)buttons, lx, ly);
}

JNIEXPORT jint JNICALL
Java_com_ahhd_android_GameBridge_nativeTakeMenuRequests(JNIEnv *env, jclass cls, jint hideNow) {
    (void)env;
    (void)cls;
    return ah_take_menu_requests(hideNow);
}

JNIEXPORT void JNICALL
Java_com_ahhd_android_GameBridge_nativeSetLogFd(JNIEnv *env, jclass cls, jint fd) {
    (void)env;
    (void)cls;
    log_fd = fd;
}
