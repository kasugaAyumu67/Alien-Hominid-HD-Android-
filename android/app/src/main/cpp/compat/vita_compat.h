// Minimal stand-in for the PS Vita SDK calls the engine makes, so the same C code
// builds for Android. Bit values and names follow the Vita headers.
#ifndef VITA_COMPAT_H
#define VITA_COMPAT_H

#include <stddef.h>
#include <stdint.h>
#include <pthread.h>

typedef int SceUID;
typedef uint64_t SceUInt64;
typedef size_t SceSize;
typedef int (*SceKernelThreadEntry)(SceSize args, void *argp);

// ---- controller (bit values as on the Vita) ----
#define SCE_CTRL_SELECT 0x00000001
#define SCE_CTRL_START 0x00000008
#define SCE_CTRL_UP 0x00000010
#define SCE_CTRL_RIGHT 0x00000020
#define SCE_CTRL_DOWN 0x00000040
#define SCE_CTRL_LEFT 0x00000080
#define SCE_CTRL_LTRIGGER 0x00000100
#define SCE_CTRL_RTRIGGER 0x00000200
#define SCE_CTRL_L1 0x00000400
#define SCE_CTRL_R1 0x00000800
#define SCE_CTRL_TRIANGLE 0x00001000
#define SCE_CTRL_CIRCLE 0x00002000
#define SCE_CTRL_CROSS 0x00004000
#define SCE_CTRL_SQUARE 0x00008000
#define SCE_CTRL_MODE_ANALOG 1
#define SCE_CTRL_TYPE_UNPAIRED 0
#define SCE_CTRL_TYPE_DS3 1

typedef struct {
    uint32_t buttons;
    uint8_t lx, ly, rx, ry;
} SceCtrlData;

typedef struct {
    int port[5];
} SceCtrlPortInfo;

int sceCtrlSetSamplingMode(int mode);
int sceCtrlPeekBufferPositive(int port, SceCtrlData *pad, int count);
int sceCtrlPeekBufferPositiveExt2(int port, SceCtrlData *pad, int count);
int sceCtrlGetControllerPortInfo(SceCtrlPortInfo *info);

// Called from JNI: the buttons (SCE_CTRL_* bits) and the left stick (0..255, 128 centre).
void vita_input_set(uint32_t buttons, int lx, int ly);
// Called from JNI: the engine should leave its loop and return.
void vita_request_quit(void);
void vita_clear_quit(void);
int vita_quit_requested(void);

// ---- power, clocks, threads ----
int scePowerSetArmClockFrequency(int mhz);
int scePowerSetBusClockFrequency(int mhz);
int scePowerSetGpuClockFrequency(int mhz);
int scePowerSetGpuXbarClockFrequency(int mhz);

SceUInt64 sceKernelGetProcessTimeWide(void);
int sceKernelDelayThread(uint32_t usec);
void sceKernelExitProcess(int code);

SceUID sceKernelCreateThread(const char *name, SceKernelThreadEntry entry, int prio, int stack, uint32_t attr,
                             int cpu, void *opt);
int sceKernelStartThread(SceUID thid, SceSize arglen, void *argp);
int sceKernelWaitThreadEnd(SceUID thid, int *ret, uint32_t *timeout);

typedef struct {
    pthread_mutex_t mutex;
    int ready;
} SceKernelLwMutexWork;
int sceKernelCreateLwMutex(SceKernelLwMutexWork *work, const char *name, uint32_t attr, int count, void *opt);
int sceKernelLockLwMutex(SceKernelLwMutexWork *work, int count, uint32_t *timeout);
int sceKernelUnlockLwMutex(SceKernelLwMutexWork *work, int count);

SceUID sceKernelCreateSema(const char *name, uint32_t attr, int init, int max, void *opt);
int sceKernelWaitSema(SceUID semid, int need, uint32_t *timeout);
int sceKernelSignalSema(SceUID semid, int count);

// ---- audio output (played through AAudio on Android) ----
#define SCE_AUDIO_OUT_PORT_TYPE_MAIN 0
#define SCE_AUDIO_OUT_MODE_STEREO 1
int sceAudioOutOpenPort(int type, int len, int rate, int mode);
int sceAudioOutOutput(int port, const void *buf);
int sceAudioOutReleasePort(int port);

// ---- files ----
#define SCE_O_RDONLY 0
SceUID sceIoOpen(const char *path, int flags, int mode);
int sceIoClose(SceUID fd);

// ---- the vita2d calls the engine makes (drawn with GLES in gl_draw.c) ----
typedef struct vita2d_texture vita2d_texture;
typedef struct vita2d_pgf vita2d_pgf;

#define RGBA8(r, g, b, a) ((((a) & 0xFF) << 24) | (((b) & 0xFF) << 16) | (((g) & 0xFF) << 8) | ((r) & 0xFF))
#define SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ABGR 0u
#define SCE_GXM_TEXTURE_FORMAT_A8B8G8R8 0u
#define SCE_GXM_MULTISAMPLE_4X 0

void vita2d_init_advanced_with_msaa(uint32_t tmp_pool_size, int msaa);
void vita2d_fini(void);
void vita2d_set_vblank_wait(int enable);
vita2d_pgf *vita2d_load_default_pgf(void);
void vita2d_free_pgf(vita2d_pgf *font);
int vita2d_pgf_draw_text(vita2d_pgf *font, int x, int y, uint32_t colour, float scale, const char *text);
int vita2d_pgf_draw_textf(vita2d_pgf *font, int x, int y, uint32_t colour, float scale, const char *text, ...);

void vita2d_start_drawing(void);
void vita2d_start_drawing_advanced(vita2d_texture *target, unsigned flags);
void vita2d_end_drawing(void);
void vita2d_clear_screen(void);
void vita2d_set_clear_color(uint32_t colour);
void vita2d_swap_buffers(void);
void vita2d_wait_rendering_done(void);
void vita2d_draw_texture_part(vita2d_texture *tex, float x, float y, float tx, float ty, float w, float h);
void vita2d_draw_rectangle(float x, float y, float w, float h, uint32_t colour);

vita2d_texture *vita2d_create_empty_texture_format(int w, int h, uint32_t format);
vita2d_texture *vita2d_create_empty_texture_rendertarget(int w, int h, uint32_t format);
void vita2d_free_texture(vita2d_texture *tex);
void *vita2d_texture_get_datap(const vita2d_texture *tex);
unsigned vita2d_texture_get_stride(const vita2d_texture *tex);

// Set by the Android layer: the engine's messages (the loading screen's text) go to logcat.
void vita_status(const char *line1, const char *line2);

#endif
