// OpenGL ES 2 drawing for the engine's draw lists, and the vita2d-style calls the engine makes.
#ifndef GL_DRAW_H
#define GL_DRAW_H

#include <stdint.h>

#include "compat/vita_compat.h"

// The game's stage, in its own pixels (the Vita's screen size).
#define VITA_SCREEN_W 960
#define VITA_SCREEN_H 544

typedef struct {
    float x, y;
    uint32_t colour;   // 0xAABBGGRR, as the engine's Vertex
} GlColVert;

typedef struct {
    float x, y, u, v;
} GlTexVert;

struct vita2d_texture {
    int w, h;
    uint8_t *data;       // RGBA rows from the top; freed after upload
    unsigned gl_tex;     // 0 until uploaded
    unsigned gl_fbo;     // 0 unless a render target
    int render_target;   // stored bottom-up by GL: sampled with flipped v
};

// Called on the engine thread once its EGL context is current.
void gl_init(void);
// Called with a function that swaps the EGL surface (vita2d_swap_buffers uses it).
void gl_set_swap(void (*swap)(void));
// The screen's size in pixels. Safe to call from any thread.
void gl_set_surface(int width, int height);
// The picture's shape (width / height); 0 means the screen's own shape.
void gl_set_aspect(float aspect);

// Stencil for masks: draw the items whose stencil == ref, then apply op to those pixels.
// op: 0 keep, 1 increment, 2 decrement (the engine's STENCIL_* values).
void gl_set_stencil(int ref, int op);
void gl_stencil_reset(void);

void gl_draw_colour(const GlColVert *v, int n);
void gl_draw_textured(const GlTexVert *v, int n, vita2d_texture *tex, const float tint[4], int smooth);

#endif
