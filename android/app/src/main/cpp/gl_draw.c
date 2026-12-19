#include "gl_draw.h"
#include "engine/level.h"

#include <GLES2/gl2.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ---- shaders ------------------------------------------------------------------------
static const char *COL_VS =
    "attribute vec2 aPos;\n"
    "attribute vec4 aCol;\n"
    "uniform mat4 uProj;\n"
    "varying vec4 vCol;\n"
    "void main() {\n"
    "  gl_Position = uProj * vec4(aPos, 0.0, 1.0);\n"
    "  vCol = aCol;\n"
    "}\n";
static const char *COL_FS =
    "precision mediump float;\n"
    "varying vec4 vCol;\n"
    "void main() { gl_FragColor = vCol; }\n";

static const char *TEX_VS =
    "attribute vec2 aPos;\n"
    "attribute vec2 aUV;\n"
    "uniform mat4 uProj;\n"
    "varying vec2 vUV;\n"
    "void main() {\n"
    "  gl_Position = uProj * vec4(aPos, 0.0, 1.0);\n"
    "  vUV = aUV;\n"
    "}\n";
static const char *TEX_FS =
    "precision mediump float;\n"
    "varying vec2 vUV;\n"
    "uniform sampler2D uTex;\n"
    "uniform vec4 uTint;\n"
    "void main() { gl_FragColor = texture2D(uTex, vUV) * uTint; }\n";

static GLuint g_col_prog, g_tex_prog, g_vbo;
static GLint g_col_pos, g_col_col, g_col_proj;
static GLint g_tex_pos, g_tex_uv, g_tex_proj, g_tex_tint, g_tex_samp;

static GLuint build_shader(GLenum type, const char *src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, NULL);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512];
        glGetShaderInfoLog(s, sizeof log, NULL, log);
        fprintf(stderr, "shader: %s\n", log);
    }
    return s;
}

static GLuint build_program(const char *vs, const char *fs) {
    GLuint p = glCreateProgram();
    glAttachShader(p, build_shader(GL_VERTEX_SHADER, vs));
    glAttachShader(p, build_shader(GL_FRAGMENT_SHADER, fs));
    glBindAttribLocation(p, 0, "aPos");
    glLinkProgram(p);
    return p;
}

// ---- screen state -------------------------------------------------------------------
static volatile int g_surf_w = 1, g_surf_h = 1;
static volatile float g_aspect;   // 0: the screen's own shape
static int g_vp[4];          // the letterboxed viewport on the surface
static float g_offx;        // the stage's left margin in stage pixels (ultrawide adds to both sides)
static float g_proj[16];     // the projection for the current target
static float g_clear[4] = {0, 0, 0, 1};
static void (*g_swap)(void);

static void ortho(float *m, float l, float r, float b, float t) {
    memset(m, 0, sizeof(float) * 16);
    m[0] = 2.0f / (r - l);
    m[5] = 2.0f / (t - b);
    m[10] = -1.0f;
    m[12] = -(r + l) / (r - l);
    m[13] = -(t + b) / (t - b);
    m[15] = 1.0f;
}

// The stage is drawn at its own height and at a width for the chosen aspect, so nothing is
// stretched. The viewport is the largest rectangle of that aspect inside the surface.
static void compute_viewport(void) {
    float sw = (float)g_surf_w, sh = (float)g_surf_h;
    float aspect = g_aspect > 0 ? g_aspect : sw / sh;
    float logical_w = VITA_SCREEN_H * aspect;
    g_offx = (logical_w - VITA_SCREEN_W) / 2.0f;
    ah_view_margin = g_offx;   // the level's camera reads it: the view's edges reach the level's
    float scale = sw / logical_w < sh / VITA_SCREEN_H ? sw / logical_w : sh / VITA_SCREEN_H;
    int vw = (int)(logical_w * scale + 0.5f), vh = (int)(VITA_SCREEN_H * scale + 0.5f);
    g_vp[0] = ((int)sw - vw) / 2;
    g_vp[1] = ((int)sh - vh) / 2;
    g_vp[2] = vw;
    g_vp[3] = vh;
}

void gl_set_surface(int width, int height) {
    g_surf_w = width > 0 ? width : 1;
    g_surf_h = height > 0 ? height : 1;
}

void gl_set_aspect(float aspect) { g_aspect = aspect; }

void gl_set_swap(void (*swap)(void)) { g_swap = swap; }

static void use_screen(void) {
    compute_viewport();
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(g_vp[0], g_vp[1], g_vp[2], g_vp[3]);
    ortho(g_proj, -g_offx, VITA_SCREEN_W + g_offx, VITA_SCREEN_H, 0);
}

void gl_init(void) {
    g_col_prog = build_program(COL_VS, COL_FS);
    g_tex_prog = build_program(TEX_VS, TEX_FS);
    g_col_pos = glGetAttribLocation(g_col_prog, "aPos");
    g_col_col = glGetAttribLocation(g_col_prog, "aCol");
    g_col_proj = glGetUniformLocation(g_col_prog, "uProj");
    g_tex_pos = glGetAttribLocation(g_tex_prog, "aPos");
    g_tex_uv = glGetAttribLocation(g_tex_prog, "aUV");
    g_tex_proj = glGetUniformLocation(g_tex_prog, "uProj");
    g_tex_tint = glGetUniformLocation(g_tex_prog, "uTint");
    g_tex_samp = glGetUniformLocation(g_tex_prog, "uTex");
    glGenBuffers(1, &g_vbo);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_STENCIL_TEST);
    glStencilMask(0xFF);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glClearColor(0, 0, 0, 1);
}

// ---- stencil ------------------------------------------------------------------------
void gl_set_stencil(int ref, int op) {
    GLenum gl_op = op == 1 ? GL_INCR : op == 2 ? GL_DECR : GL_KEEP;
    glStencilFunc(GL_EQUAL, ref, 0xFF);
    glStencilOp(GL_KEEP, GL_KEEP, gl_op);
}

void gl_stencil_reset(void) {
    glStencilFunc(GL_ALWAYS, 1, 0xFF);
    glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
}

// ---- drawing ------------------------------------------------------------------------
void gl_draw_colour(const GlColVert *v, int n) {
    if (n < 3) return;
    glUseProgram(g_col_prog);
    glUniformMatrix4fv(g_col_proj, 1, GL_FALSE, g_proj);
    glBindBuffer(GL_ARRAY_BUFFER, g_vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(n * sizeof(GlColVert)), v, GL_STREAM_DRAW);
    glEnableVertexAttribArray(g_col_pos);
    glVertexAttribPointer(g_col_pos, 2, GL_FLOAT, GL_FALSE, sizeof(GlColVert), (void *)0);
    glEnableVertexAttribArray(g_col_col);
    glVertexAttribPointer(g_col_col, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(GlColVert), (void *)8);
    glDrawArrays(GL_TRIANGLES, 0, n - n % 3);
}

static void upload_if_needed(vita2d_texture *tex, int smooth) {
    if (!tex->gl_tex) {
        glGenTextures(1, &tex->gl_tex);
        glBindTexture(GL_TEXTURE_2D, tex->gl_tex);
        // Clamp everywhere: GLES 2 can't repeat non-power-of-two textures.
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        if (tex->data) {
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, tex->w, tex->h, 0, GL_RGBA, GL_UNSIGNED_BYTE, tex->data);
            free(tex->data);
            tex->data = NULL;
        }
    }
    glBindTexture(GL_TEXTURE_2D, tex->gl_tex);
    GLint f = smooth ? GL_LINEAR : GL_NEAREST;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, f);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, f);
}

void gl_draw_textured(const GlTexVert *v, int n, vita2d_texture *tex, const float tint[4], int smooth) {
    if (!tex || n < 3) return;
    upload_if_needed(tex, smooth);
    glUseProgram(g_tex_prog);
    glActiveTexture(GL_TEXTURE0);
    glUniform1i(g_tex_samp, 0);
    glUniform4f(g_tex_tint, tint[0], tint[1], tint[2], tint[3]);
    glUniformMatrix4fv(g_tex_proj, 1, GL_FALSE, g_proj);
    glBindBuffer(GL_ARRAY_BUFFER, g_vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(n * sizeof(GlTexVert)), v, GL_STREAM_DRAW);
    glEnableVertexAttribArray(g_tex_pos);
    glVertexAttribPointer(g_tex_pos, 2, GL_FLOAT, GL_FALSE, sizeof(GlTexVert), (void *)0);
    glEnableVertexAttribArray(g_tex_uv);
    glVertexAttribPointer(g_tex_uv, 2, GL_FLOAT, GL_FALSE, sizeof(GlTexVert), (void *)8);
    glDrawArrays(GL_TRIANGLES, 0, n - n % 3);
}

// ---- vita2d-style calls -------------------------------------------------------------
void vita2d_init_advanced_with_msaa(uint32_t tmp_pool_size, int msaa) { (void)tmp_pool_size; (void)msaa; }
void vita2d_fini(void) {}
void vita2d_set_vblank_wait(int enable) { (void)enable; }

// Text on the Vita came from the system's PGF fonts; here the loading messages go to logcat.
vita2d_pgf *vita2d_load_default_pgf(void) { return NULL; }
void vita2d_free_pgf(vita2d_pgf *font) { (void)font; }
int vita2d_pgf_draw_text(vita2d_pgf *font, int x, int y, uint32_t colour, float scale, const char *text) {
    (void)font; (void)x; (void)y; (void)colour; (void)scale; (void)text;
    return 0;
}
int vita2d_pgf_draw_textf(vita2d_pgf *font, int x, int y, uint32_t colour, float scale, const char *text, ...) {
    (void)font; (void)x; (void)y; (void)colour; (void)scale; (void)text;
    return 0;
}

void vita2d_start_drawing(void) { use_screen(); }

static void use_target(vita2d_texture *t) {
    if (!t->gl_fbo) {
        if (!t->gl_tex) {
            glGenTextures(1, &t->gl_tex);
            glBindTexture(GL_TEXTURE_2D, t->gl_tex);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, t->w, t->h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        }
        glGenFramebuffers(1, &t->gl_fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, t->gl_fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t->gl_tex, 0);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, t->gl_fbo);
    glViewport(0, 0, t->w, t->h);
    ortho(g_proj, 0, (float)t->w, (float)t->h, 0);
}

void vita2d_start_drawing_advanced(vita2d_texture *target, unsigned flags) {
    (void)flags;
    if (target) use_target(target);
}

void vita2d_end_drawing(void) {
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void vita2d_clear_screen(void) {
    glClearStencil(0);
    glStencilMask(0xFF);
    glClear(GL_COLOR_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    gl_stencil_reset();
}

void vita2d_set_clear_color(uint32_t colour) {
    g_clear[0] = (colour & 0xFF) / 255.0f;
    g_clear[1] = ((colour >> 8) & 0xFF) / 255.0f;
    g_clear[2] = ((colour >> 16) & 0xFF) / 255.0f;
    g_clear[3] = ((colour >> 24) & 0xFF) / 255.0f;
    glClearColor(g_clear[0], g_clear[1], g_clear[2], g_clear[3]);
}

void vita2d_swap_buffers(void) {
    if (g_swap) g_swap();
}

void vita2d_wait_rendering_done(void) { glFinish(); }

// A rectangle of a texture: (tx, ty, w, h) in its pixels, drawn at (x, y) with the tint white.
// Render targets are stored bottom-up, so their rows are flipped when sampled.
void vita2d_draw_texture_part(vita2d_texture *tex, float x, float y, float tx, float ty, float w, float h) {
    if (!tex) return;
    float u0 = tx / tex->w, u1 = (tx + w) / tex->w;
    float v0 = ty / tex->h, v1 = (ty + h) / tex->h;
    if (tex->gl_fbo) { v0 = 1.0f - v0; v1 = 1.0f - v1; }
    GlTexVert q[6] = {
        {x, y, u0, v0}, {x + w, y, u1, v0}, {x, y + h, u0, v1},
        {x + w, y, u1, v0}, {x + w, y + h, u1, v1}, {x, y + h, u0, v1},
    };
    static const float white[4] = {1, 1, 1, 1};
    gl_draw_textured(q, 6, tex, white, 1);
}

void vita2d_draw_rectangle(float x, float y, float w, float h, uint32_t colour) {
    GlColVert q[6] = {
        {x, y, colour}, {x + w, y, colour}, {x, y + h, colour},
        {x + w, y, colour}, {x + w, y + h, colour}, {x, y + h, colour},
    };
    gl_draw_colour(q, 6);
}

vita2d_texture *vita2d_create_empty_texture_format(int w, int h, uint32_t format) {
    (void)format;
    vita2d_texture *t = calloc(1, sizeof *t);
    if (!t) return NULL;
    t->w = w;
    t->h = h;
    t->data = calloc((size_t)w * h, 4);
    if (!t->data) { free(t); return NULL; }
    return t;
}

vita2d_texture *vita2d_create_empty_texture_rendertarget(int w, int h, uint32_t format) {
    (void)format;
    vita2d_texture *t = calloc(1, sizeof *t);
    if (!t) return NULL;
    t->w = w;
    t->h = h;
    t->render_target = 1;
    return t;
}

void vita2d_free_texture(vita2d_texture *tex) {
    if (!tex) return;
    if (tex->gl_fbo) glDeleteFramebuffers(1, &tex->gl_fbo);
    if (tex->gl_tex) glDeleteTextures(1, &tex->gl_tex);
    free(tex->data);
    free(tex);
}

void *vita2d_texture_get_datap(const vita2d_texture *tex) { return tex->data; }
unsigned vita2d_texture_get_stride(const vita2d_texture *tex) { return (unsigned)tex->w * 4u; }
