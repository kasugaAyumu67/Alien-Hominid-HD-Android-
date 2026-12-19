// The Vita SDK calls the engine makes, implemented on Android with pthreads, a JNI-fed
// pad state, open() and AAudio.
#include "compat/vita_compat.h"

#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#ifdef __ANDROID__
#include <android/log.h>
#include <aaudio/AAudio.h>
#define LOG_TAG "ahhd"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#else
#define LOGI(...) ((void)0)
#endif

// ---- pad state (written by JNI, read by the engine thread) --------------------------
static pthread_mutex_t g_pad_lock = PTHREAD_MUTEX_INITIALIZER;
static uint32_t g_buttons;
static int g_lx = 128, g_ly = 128;
static volatile int g_quit;

void vita_input_set(uint32_t buttons, int lx, int ly) {
    pthread_mutex_lock(&g_pad_lock);
    g_buttons = buttons;
    g_lx = lx < 0 ? 0 : lx > 255 ? 255 : lx;
    g_ly = ly < 0 ? 0 : ly > 255 ? 255 : ly;
    pthread_mutex_unlock(&g_pad_lock);
}

void vita_request_quit(void) { g_quit = 1; }
void vita_clear_quit(void) { g_quit = 0; }
int vita_quit_requested(void) { return g_quit; }

static void fill_pad(SceCtrlData *pad) {
    pthread_mutex_lock(&g_pad_lock);
    pad->buttons = g_buttons;
    pad->lx = (uint8_t)g_lx;
    pad->ly = (uint8_t)g_ly;
    pthread_mutex_unlock(&g_pad_lock);
    pad->rx = pad->ry = 128;
}

int sceCtrlSetSamplingMode(int mode) {
    (void)mode;
    return 0;
}

// Player 1 is the only controller slot here; the Bluetooth pads reach it through JNI.
int sceCtrlPeekBufferPositive(int port, SceCtrlData *pad, int count) {
    (void)count;
    if (port != 0) {
        memset(pad, 0, sizeof *pad);
        pad->lx = pad->ly = pad->rx = pad->ry = 128;
        return 1;
    }
    fill_pad(pad);
    return 1;
}

int sceCtrlPeekBufferPositiveExt2(int port, SceCtrlData *pad, int count) {
    (void)port;
    (void)pad;
    (void)count;
    return -1;   // no second player yet: the engine reads zeros for it
}

int sceCtrlGetControllerPortInfo(SceCtrlPortInfo *info) {
    memset(info, 0, sizeof *info);   // every port unpaired
    return 0;
}

// ---- power, clocks ------------------------------------------------------------------
int scePowerSetArmClockFrequency(int mhz) { (void)mhz; return 0; }
int scePowerSetBusClockFrequency(int mhz) { (void)mhz; return 0; }
int scePowerSetGpuClockFrequency(int mhz) { (void)mhz; return 0; }
int scePowerSetGpuXbarClockFrequency(int mhz) { (void)mhz; return 0; }

SceUInt64 sceKernelGetProcessTimeWide(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (SceUInt64)ts.tv_sec * 1000000u + (SceUInt64)ts.tv_nsec / 1000u;
}

int sceKernelDelayThread(uint32_t usec) {
    usleep(usec);
    return 0;
}

void sceKernelExitProcess(int code) {
    // Only the engine thread calls this, when the game ends: leave that thread.
    pthread_exit((void *)(intptr_t)code);
}

// ---- threads ------------------------------------------------------------------------
#define MAX_THREADS 16
typedef struct {
    pthread_t thread;
    SceKernelThreadEntry entry;
    int used;
} ThreadSlot;
static ThreadSlot g_threads[MAX_THREADS];
static pthread_mutex_t g_thread_table_lock = PTHREAD_MUTEX_INITIALIZER;

static void *thread_trampoline(void *arg) {
    ThreadSlot *slot = arg;
    int r = slot->entry(0, NULL);
    return (void *)(intptr_t)r;
}

SceUID sceKernelCreateThread(const char *name, SceKernelThreadEntry entry, int prio, int stack, uint32_t attr,
                             int cpu, void *opt) {
    (void)name; (void)prio; (void)stack; (void)attr; (void)cpu; (void)opt;
    pthread_mutex_lock(&g_thread_table_lock);
    for (int i = 0; i < MAX_THREADS; i++) {
        if (!g_threads[i].used) {
            g_threads[i].used = 1;
            g_threads[i].entry = entry;
            pthread_mutex_unlock(&g_thread_table_lock);
            return i;
        }
    }
    pthread_mutex_unlock(&g_thread_table_lock);
    return -1;
}

int sceKernelStartThread(SceUID thid, SceSize arglen, void *argp) {
    (void)arglen; (void)argp;
    if (thid < 0 || thid >= MAX_THREADS || !g_threads[thid].used) return -1;
    return pthread_create(&g_threads[thid].thread, NULL, thread_trampoline, &g_threads[thid]) == 0 ? 0 : -1;
}

int sceKernelWaitThreadEnd(SceUID thid, int *ret, uint32_t *timeout) {
    (void)timeout;
    if (thid < 0 || thid >= MAX_THREADS || !g_threads[thid].used) return -1;
    void *r = NULL;
    pthread_join(g_threads[thid].thread, &r);
    if (ret) *ret = (int)(intptr_t)r;
    return 0;
}

int sceKernelCreateLwMutex(SceKernelLwMutexWork *work, const char *name, uint32_t attr, int count, void *opt) {
    (void)name; (void)attr; (void)count; (void)opt;
    pthread_mutex_init(&work->mutex, NULL);
    work->ready = 1;
    return 0;
}

int sceKernelLockLwMutex(SceKernelLwMutexWork *work, int count, uint32_t *timeout) {
    (void)count; (void)timeout;
    return pthread_mutex_lock(&work->mutex) == 0 ? 0 : -1;
}

int sceKernelUnlockLwMutex(SceKernelLwMutexWork *work, int count) {
    (void)count;
    return pthread_mutex_unlock(&work->mutex) == 0 ? 0 : -1;
}

// Semaphores: a counter with a condition variable. Blocking waits have no timeout here.
#define MAX_SEMAS 8
typedef struct {
    pthread_mutex_t m;
    pthread_cond_t c;
    int count, used;
} Sema;
static Sema g_semas[MAX_SEMAS];

SceUID sceKernelCreateSema(const char *name, uint32_t attr, int init, int max, void *opt) {
    (void)name; (void)attr; (void)max; (void)opt;
    for (int i = 0; i < MAX_SEMAS; i++) {
        if (!g_semas[i].used) {
            pthread_mutex_init(&g_semas[i].m, NULL);
            pthread_cond_init(&g_semas[i].c, NULL);
            g_semas[i].count = init;
            g_semas[i].used = 1;
            return i;
        }
    }
    return -1;
}

int sceKernelWaitSema(SceUID semid, int need, uint32_t *timeout) {
    (void)timeout;
    if (semid < 0 || semid >= MAX_SEMAS || !g_semas[semid].used) return -1;
    Sema *s = &g_semas[semid];
    pthread_mutex_lock(&s->m);
    while (s->count < need) pthread_cond_wait(&s->c, &s->m);
    s->count -= need;
    pthread_mutex_unlock(&s->m);
    return 0;
}

int sceKernelSignalSema(SceUID semid, int count) {
    if (semid < 0 || semid >= MAX_SEMAS || !g_semas[semid].used) return -1;
    Sema *s = &g_semas[semid];
    pthread_mutex_lock(&s->m);
    s->count += count;
    pthread_cond_broadcast(&s->c);
    pthread_mutex_unlock(&s->m);
    return 0;
}

// ---- audio ---------------------------------------------------------------------------
#ifdef __ANDROID__
static AAudioStream *g_stream;
static int g_port_len;

int sceAudioOutOpenPort(int type, int len, int rate, int mode) {
    (void)type; (void)mode;
    AAudioStreamBuilder *b = NULL;
    if (AAudio_createStreamBuilder(&b) != AAUDIO_OK) return -1;
    AAudioStreamBuilder_setDirection(b, AAUDIO_DIRECTION_OUTPUT);
    AAudioStreamBuilder_setSampleRate(b, rate);
    AAudioStreamBuilder_setChannelCount(b, 2);
    AAudioStreamBuilder_setFormat(b, AAUDIO_FORMAT_PCM_I16);
    AAudioStreamBuilder_setPerformanceMode(b, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
    aaudio_result_t r = AAudioStreamBuilder_openStream(b, &g_stream);
    AAudioStreamBuilder_delete(b);
    if (r != AAUDIO_OK) {
        LOGI("AAudio open failed: %d", r);
        return -1;
    }
    AAudioStream_requestStart(g_stream);
    g_port_len = len;
    return 1;   // one port; the engine only opens the main one
}

int sceAudioOutOutput(int port, const void *buf) {
    (void)port;
    if (!g_stream) return -1;
    // Blocks until the device has room, as the Vita's output call does.
    int64_t wait = (int64_t)g_port_len * 1000000000LL / 48000 * 2;
    aaudio_result_t r = AAudioStream_write(g_stream, buf, g_port_len, wait);
    return r < 0 ? -1 : 0;
}

int sceAudioOutReleasePort(int port) {
    (void)port;
    if (g_stream) {
        AAudioStream_requestStop(g_stream);
        AAudioStream_close(g_stream);
        g_stream = NULL;
    }
    return 0;
}
#else
int sceAudioOutOpenPort(int type, int len, int rate, int mode) { (void)type; (void)len; (void)rate; (void)mode; return -1; }
int sceAudioOutOutput(int port, const void *buf) { (void)port; (void)buf; return -1; }
int sceAudioOutReleasePort(int port) { (void)port; return 0; }
#endif

// ---- files ---------------------------------------------------------------------------
SceUID sceIoOpen(const char *path, int flags, int mode) {
    (void)mode;
    return open(path, flags);
}

int sceIoClose(SceUID fd) { return close(fd); }

// ---- messages -------------------------------------------------------------------------
void vita_status(const char *line1, const char *line2) {
    LOGI("%s%s%s", line1 ? line1 : "", line2 ? " | " : "", line2 ? line2 : "");
}
