#ifndef AG_RENDERER_H
#define AG_RENDERER_H

#include "gl_common.h"
#include "shaders.h"
#include "state.h"
#include <pthread.h>

#define AG_MAX_GLYPHS 96

typedef struct {
    float x0, y0, x1, y1;  /* atlas UV */
    float xoff, yoff, w, h;
    float xadvance;
} AGGlyph;

typedef struct {
    GLuint tex;
    int atlas_w;
    int atlas_h;
    float size_px;
    float ascent;
    float descent;
    float norm_scale;      /* 0.5f for 2x supersampled 4K fonts */
    AGGlyph glyphs[AG_MAX_GLYPHS]; /* ASCII 32..127 */
} AGFont;

typedef struct {
    GLuint bg_tex;
    GLuint fg_tex;
    int loaded;
} AGSceneTex;

typedef struct {
    int win_w;
    int win_h;
    AGShaders shaders;

    GLint cur_pos_rect;
    GLint cur_uv_rect;
    GLuint quad_vbo;
    GLuint aura_tex;
    GLuint icon_tex[AG_CORE_COUNT];
    AGSceneTex scenes[AG_SCENE_COUNT];

    /* Tiny L1-cached Dual-Kawase blur FBOs (160x90 and 80x45 — zero 1080p FBO!) */
    GLuint blur_fbo_a, blur_tex_a;
    GLuint blur_fbo_b, blur_tex_b;
    int blur_w, blur_h;
    int blur_valid;
    int blur_scene;
    float blur_zoom;
    float blur_parallax;
    float blur_blend;
    float blur_intro;

    /* Font atlases */
    AGFont font_clock;
    AGFont font_date;
    AGFont font_lg;
    AGFont font_md;
    AGFont font_sm;

    /* Async scene preloader */
    pthread_t loader_thread;
    pthread_mutex_t loader_mtx;
    int loader_running;
    int loader_quit;
    int req_scene;
    int ready_scene;
    unsigned char *ready_bg;
    int ready_bg_w, ready_bg_h;
    unsigned char *ready_fg;
    int ready_fg_w, ready_fg_h;

    char base_dir[512];
} AGRenderer;

int ag_renderer_init(AGRenderer *r, int win_w, int win_h, const char *base_dir, int initial_scene);
void ag_renderer_resize(AGRenderer *r, int win_w, int win_h);
void ag_renderer_render(AGRenderer *r, AGState *st);
void ag_renderer_destroy(AGRenderer *r);
void ag_renderer_request_scene(AGRenderer *r, int scene_idx);
void ag_renderer_force_load_scene(AGRenderer *r, int scene_idx);
int ag_renderer_save_png(AGRenderer *r, const char *path);

int ag_renderer_hit_dock(float vx, float vy);
int ag_renderer_hit_vault(const AGState *st, float vx, float vy);
int ag_renderer_hit_manage(float vx, float vy);

#endif /* AG_RENDERER_H */
