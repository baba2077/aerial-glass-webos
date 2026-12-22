#include "renderer.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#include "../third_party/stb_image.h"

#define STB_TRUETYPE_IMPLEMENTATION
#include "../third_party/stb_truetype.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "../third_party/stb_image_write.h"

static void asset_path(const AGRenderer *r, const char *rel, char *out, size_t sz) {
    snprintf(out, sz, "%s/%s", r->base_dir, rel);
}

static int is_pow2(int v) {
    return v > 0 && (v & (v - 1)) == 0;
}

static GLuint upload_tex_rgba(const unsigned char *data, int w, int h, int channels, int gen_mipmap) {
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    int use_mip = (gen_mipmap && is_pow2(w) && is_pow2(h));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, use_mip ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    GLenum fmt = (channels == 4) ? GL_RGBA : (channels == 3 ? GL_RGB : GL_LUMINANCE);
    glTexImage2D(GL_TEXTURE_2D, 0, fmt, w, h, 0, fmt, GL_UNSIGNED_BYTE, data);
    if (use_mip) {
        glGenerateMipmap(GL_TEXTURE_2D);
    }
    return tex;
}

static GLuint load_image_tex(const AGRenderer *r, const char *rel, int req_channels, int gen_mipmap) {
    char path[768];
    asset_path(r, rel, path, sizeof(path));
    int w = 0, h = 0, ch = 0;
    unsigned char *data = stbi_load(path, &w, &h, &ch, req_channels);
    if (!data) {
        fprintf(stderr, "[renderer] Failed to load %s\n", path);
        return 0;
    }
    GLuint tex = upload_tex_rgba(data, w, h, req_channels, gen_mipmap);
    stbi_image_free(data);
    return tex;
}

static int make_fbo(GLuint *fbo, GLuint *tex, int w, int h) {
    glGenTextures(1, tex);
    glBindTexture(GL_TEXTURE_2D, *tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);

    glGenFramebuffers(1, fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, *fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, *tex, 0);
    GLenum st = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return (st == GL_FRAMEBUFFER_COMPLETE);
}

static int bake_font(AGFont *font, const char *ttf_path, float size_px, int atlas_w, int atlas_h, int digits_only, float norm_scale) {
    memset(font, 0, sizeof(*font));
    font->norm_scale = norm_scale;
    FILE *fp = fopen(ttf_path, "rb");
    if (!fp) {
        fprintf(stderr, "[font] Cannot open %s\n", ttf_path);
        return 0;
    }
    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    unsigned char *ttf_buf = (unsigned char *)malloc((size_t)sz);
    if (!ttf_buf || fread(ttf_buf, 1, (size_t)sz, fp) != (size_t)sz) {
        fclose(fp);
        free(ttf_buf);
        return 0;
    }
    fclose(fp);

    stbtt_fontinfo info;
    if (!stbtt_InitFont(&info, ttf_buf, 0)) {
        free(ttf_buf);
        return 0;
    }

    float scale = stbtt_ScaleForPixelHeight(&info, size_px);
    int asc = 0, desc = 0, line_gap = 0;
    stbtt_GetFontVMetrics(&info, &asc, &desc, &line_gap);
    font->size_px = size_px;
    font->ascent = asc * scale;
    font->descent = desc * scale;
    font->atlas_w = atlas_w;
    font->atlas_h = atlas_h;

    unsigned char *bitmap = (unsigned char *)calloc((size_t)atlas_w * atlas_h, 1);
    int pen_x = 6, pen_y = 6, row_h = 0;

    for (int i = 0; i < AG_MAX_GLYPHS; i++) {
        int cp = 32 + i;
        if (digits_only && !(cp == ' ' || cp == ':' || (cp >= '0' && cp <= '9'))) {
            continue;
        }
        int gw = 0, gh = 0, xoff = 0, yoff = 0;
        unsigned char *gb = stbtt_GetCodepointBitmap(&info, 0, scale, cp, &gw, &gh, &xoff, &yoff);
        int adv = 0, lsb = 0;
        stbtt_GetCodepointHMetrics(&info, cp, &adv, &lsb);

        if (pen_x + gw + 6 >= atlas_w) {
            pen_x = 6;
            pen_y += row_h + 6;
            row_h = 0;
        }
        if (gb && gw > 0 && gh > 0 && pen_y + gh + 6 < atlas_h) {
            for (int y = 0; y < gh; y++) {
                memcpy(bitmap + (pen_y + y) * atlas_w + pen_x, gb + y * gw, (size_t)gw);
            }
        }
        AGGlyph *g = &font->glyphs[i];
        g->x0 = (float)pen_x / (float)atlas_w;
        g->y0 = (float)pen_y / (float)atlas_h;
        g->x1 = (float)(pen_x + gw) / (float)atlas_w;
        g->y1 = (float)(pen_y + gh) / (float)atlas_h;
        g->xoff = (float)xoff;
        g->yoff = (float)yoff;
        g->w = (float)gw;
        g->h = (float)gh;
        g->xadvance = adv * scale;

        if (gb) stbtt_FreeBitmap(gb, NULL);
        pen_x += gw + 6;
        if (gh > row_h) row_h = gh;
    }

    font->tex = upload_tex_rgba(bitmap, atlas_w, atlas_h, 1, 1);
    free(bitmap);
    free(ttf_buf);
    return font->tex != 0;
}

static int bake_font_sdf(AGFont *font, const char *ttf_path, float size_px, int atlas_w, int atlas_h, float norm_scale) {
    memset(font, 0, sizeof(*font));
    font->norm_scale = norm_scale;
    FILE *fp = fopen(ttf_path, "rb");
    if (!fp) {
        fprintf(stderr, "[font-sdf] Cannot open %s\n", ttf_path);
        return 0;
    }
    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    unsigned char *ttf_buf = (unsigned char *)malloc((size_t)sz);
    if (!ttf_buf || fread(ttf_buf, 1, (size_t)sz, fp) != (size_t)sz) {
        fclose(fp);
        free(ttf_buf);
        return 0;
    }
    fclose(fp);

    stbtt_fontinfo info;
    if (!stbtt_InitFont(&info, ttf_buf, 0)) {
        free(ttf_buf);
        return 0;
    }

    float scale = stbtt_ScaleForPixelHeight(&info, size_px);
    int asc = 0, desc = 0, line_gap = 0;
    stbtt_GetFontVMetrics(&info, &asc, &desc, &line_gap);
    font->size_px = size_px;
    font->ascent = asc * scale;
    font->descent = desc * scale;
    font->atlas_w = atlas_w;
    font->atlas_h = atlas_h;

    unsigned char *bitmap = (unsigned char *)calloc((size_t)atlas_w * atlas_h, 1);
    int pen_x = 10, pen_y = 10, row_h = 0;
    const int padding = 12;
    const unsigned char onedge_value = 128;
    const float pixel_dist_scale = 10.0f;

    for (int i = 0; i < AG_MAX_GLYPHS; i++) {
        int cp = 32 + i;
        if (!(cp == ' ' || cp == ':' || (cp >= '0' && cp <= '9'))) {
            continue;
        }
        int gw = 0, gh = 0, xoff = 0, yoff = 0;
        unsigned char *gb = stbtt_GetCodepointSDF(&info, scale, cp, padding, onedge_value, pixel_dist_scale, &gw, &gh, &xoff, &yoff);
        int adv = 0, lsb = 0;
        stbtt_GetCodepointHMetrics(&info, cp, &adv, &lsb);

        if (pen_x + gw + 10 >= atlas_w) {
            pen_x = 10;
            pen_y += row_h + 10;
            row_h = 0;
        }
        if (gb && gw > 0 && gh > 0 && pen_y + gh + 10 < atlas_h) {
            for (int y = 0; y < gh; y++) {
                memcpy(bitmap + (pen_y + y) * atlas_w + pen_x, gb + y * gw, (size_t)gw);
            }
        }
        AGGlyph *g = &font->glyphs[i];
        g->x0 = (float)pen_x / (float)atlas_w;
        g->y0 = (float)pen_y / (float)atlas_h;
        g->x1 = (float)(pen_x + gw) / (float)atlas_w;
        g->y1 = (float)(pen_y + gh) / (float)atlas_h;
        g->xoff = (float)xoff;
        g->yoff = (float)yoff;
        g->w = (float)gw;
        g->h = (float)gh;
        g->xadvance = adv * scale;

        if (gb) stbtt_FreeSDF(gb, NULL);
        pen_x += gw + 10;
        if (gh > row_h) row_h = gh;
    }

    /* Bilinear only (gen_mipmap=0) — exact SDF contour reconstruction */
    font->tex = upload_tex_rgba(bitmap, atlas_w, atlas_h, 1, 0);
    free(bitmap);
    free(ttf_buf);
    return font->tex != 0;
}

static float measure_text_tracked(const AGFont *font, const char *text, float scale, float tracking) {
    float s = scale * font->norm_scale;
    float w = 0.0f;
    int len = (int)strlen(text);
    for (int i = 0; i < len; i++) {
        int c = (unsigned char)text[i];
        if (c < 32 || c >= 128) continue;
        w += font->glyphs[c - 32].xadvance * s;
        if (i + 1 < len) w += tracking;
    }
    return w;
}

static float measure_text(const AGFont *font, const char *text, float scale) {
    return measure_text_tracked(font, text, scale, 0.0f);
}

static void use_prog(AGRenderer *r, GLuint prog, GLint pos_loc, GLint uv_loc) {
    glUseProgram(prog);
    r->cur_pos_rect = pos_loc;
    r->cur_uv_rect = uv_loc;
}

static void draw_quad_ndc(AGRenderer *r, float x0, float y0, float x1, float y1,
                          float u0, float v0, float u1, float v1) {
    glUniform4f(r->cur_pos_rect, x0, y0, x1 - x0, y1 - y0);
    glUniform4f(r->cur_uv_rect, u0, v0, u1 - u0, v1 - v0);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

static void draw_quad_px(AGRenderer *r, float x, float y, float w, float h,
                         float u0, float v0, float u1, float v1) {
    float x0 = (x / 1920.0f) * 2.0f - 1.0f;
    float x1 = ((x + w) / 1920.0f) * 2.0f - 1.0f;
    float y0 = 1.0f - (y / 1080.0f) * 2.0f;
    float y1 = 1.0f - ((y + h) / 1080.0f) * 2.0f;
    draw_quad_ndc(r, x0, y0, x1, y1, u0, v0, u1, v1);
}

static void draw_text(AGRenderer *r, const AGFont *font, const char *text,
                      float x, float y, float scale, float cr, float cg, float cb, float ca) {
    if (!text || !text[0] || ca <= 0.004f) return;
    float s = scale * font->norm_scale;
    use_prog(r, r->shaders.sprite_prog, r->shaders.sprite_pos_rect, r->shaders.sprite_uv_rect);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, font->tex);
    glUniform1i(r->shaders.sprite_tex, 0);
    glUniform1f(r->shaders.sprite_mode, 1.0f);
    glUniform4f(r->shaders.sprite_color, cr, cg, cb, ca);

    float pen_x = x;
    float baseline = y + font->ascent * s;
    for (const char *p = text; *p; p++) {
        int c = (unsigned char)*p;
        if (c < 32 || c >= 128) continue;
        const AGGlyph *g = &font->glyphs[c - 32];
        if (g->w > 0.0f && g->h > 0.0f) {
            draw_quad_px(r, pen_x + g->xoff * s, baseline + g->yoff * s,
                         g->w * s, g->h * s, g->x0, g->y0, g->x1, g->y1);
        }
        pen_x += g->xadvance * s;
    }
}

static void draw_text_centered(AGRenderer *r, const AGFont *font, const char *text,
                               float cx, float y, float scale, float cr, float cg, float cb, float ca) {
    float tw = measure_text(font, text, scale);
    draw_text(r, font, text, cx - tw * 0.5f, y, scale, cr, cg, cb, ca);
}

static void draw_text_mid(AGRenderer *r, const AGFont *font, const char *text,
                          float cx, float cy, float scale, float cr, float cg, float cb, float ca) {
    float s = scale * font->norm_scale;
    float tw = measure_text(font, text, scale);
    float cap_h = font->size_px * 0.70f * s;
    float y = cy + cap_h * 0.5f - font->ascent * s;
    draw_text(r, font, text, cx - tw * 0.5f, y, scale, cr, cg, cb, ca);
}

static void draw_round_box(AGRenderer *r, float x, float y, float w, float h, float radius,
                           float cr, float cg, float cb, float ca, float rim_amt) {
    use_prog(r, r->shaders.sprite_prog, r->shaders.sprite_pos_rect, r->shaders.sprite_uv_rect);
    glUniform1f(r->shaders.sprite_mode, 2.0f);
    glUniform4f(r->shaders.sprite_color, cr, cg, cb, ca);
    glUniform4f(r->shaders.sprite_rect, x, y, w, h);
    glUniform1f(r->shaders.sprite_radius, radius);
    glUniform4f(r->shaders.sprite_glint, rim_amt, 0.0f, 1.0f, 0.0f);
    draw_quad_px(r, x - 2.0f, y - 2.0f, w + 4.0f, h + 4.0f, 0.0f, 0.0f, 1.0f, 1.0f);
}

static void draw_glass_panel(AGRenderer *r, const AGState *st,
                             float x, float y, float w, float h, float radius,
                             float tr, float tg, float tb, float ta, float alpha,
                             float gx, float gy, float gr, float gg, float gb, float ga) {
    if (alpha <= 0.004f) return;
    use_prog(r, r->shaders.glass_prog, r->shaders.glass_pos_rect, r->shaders.glass_uv_rect);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, r->blur_tex_a);
    glUniform1i(r->shaders.glass_blur_tex, 0);
    glUniform4f(r->shaders.glass_rect, x, y, w, h);
    glUniform1f(r->shaders.glass_radius, radius);
    glUniform2f(r->shaders.glass_res, 1920.0f, 1080.0f);
    glUniform1f(r->shaders.glass_time, st->time);
    glUniform1f(r->shaders.glass_alpha, alpha);
    glUniform4f(r->shaders.glass_tint, tr, tg, tb, ta);
    glUniform2f(r->shaders.glass_glow_pos, gx, gy);
    glUniform4f(r->shaders.glass_glow_col, gr, gg, gb, ga);
    draw_quad_px(r, x - 44.0f, y - 30.0f, w + 88.0f, h + 92.0f, 0.0f, 0.0f, 1.0f, 1.0f);
}

/* --- Background async scene loader --- */
static void *loader_main(void *arg) {
    AGRenderer *r = (AGRenderer *)arg;
    for (;;) {
        pthread_mutex_lock(&r->loader_mtx);
        if (r->loader_quit) {
            pthread_mutex_unlock(&r->loader_mtx);
            break;
        }
        int target = r->req_scene;
        if (target >= 0 && target != r->ready_scene) {
            r->req_scene = -1;
            pthread_mutex_unlock(&r->loader_mtx);

            char bg_path[768], fg_path[768];
            asset_path(r, AG_SCENES[target].bg, bg_path, sizeof(bg_path));
            asset_path(r, AG_SCENES[target].fg, fg_path, sizeof(fg_path));

            int bw = 0, bh = 0, bch = 0, fw = 0, fh = 0, fch = 0;
            unsigned char *bg_data = stbi_load(bg_path, &bw, &bh, &bch, 4);
            unsigned char *fg_data = stbi_load(fg_path, &fw, &fh, &fch, 4);

            pthread_mutex_lock(&r->loader_mtx);
            if (r->ready_bg) stbi_image_free(r->ready_bg);
            if (r->ready_fg) stbi_image_free(r->ready_fg);
            r->ready_bg = bg_data;
            r->ready_bg_w = bw;
            r->ready_bg_h = bh;
            r->ready_fg = fg_data;
            r->ready_fg_w = fw;
            r->ready_fg_h = fh;
            r->ready_scene = target;
            pthread_mutex_unlock(&r->loader_mtx);
        } else {
            pthread_mutex_unlock(&r->loader_mtx);
            usleep(16000);
        }
    }
    return NULL;
}

void ag_renderer_request_scene(AGRenderer *r, int scene_idx) {
    if (scene_idx < 0 || scene_idx >= AG_SCENE_COUNT) return;
    if (r->scenes[scene_idx].loaded) return;
    pthread_mutex_lock(&r->loader_mtx);
    r->req_scene = scene_idx;
    pthread_mutex_unlock(&r->loader_mtx);
}

void ag_renderer_force_load_scene(AGRenderer *r, int scene_idx) {
    if (scene_idx < 0 || scene_idx >= AG_SCENE_COUNT) return;
    if (r->scenes[scene_idx].loaded) return;
    r->scenes[scene_idx].bg_tex = load_image_tex(r, AG_SCENES[scene_idx].bg, 4, 0);
    r->scenes[scene_idx].fg_tex = load_image_tex(r, AG_SCENES[scene_idx].fg, 4, 0);
    r->scenes[scene_idx].loaded = (r->scenes[scene_idx].bg_tex != 0);
}

static void pump_loaded_scene(AGRenderer *r) {
    pthread_mutex_lock(&r->loader_mtx);
    if (r->ready_scene >= 0) {
        int idx = r->ready_scene;
        unsigned char *bg = r->ready_bg;
        int bw = r->ready_bg_w, bh = r->ready_bg_h;
        unsigned char *fg = r->ready_fg;
        int fw = r->ready_fg_w, fh = r->ready_fg_h;
        r->ready_scene = -1;
        r->ready_bg = NULL;
        r->ready_fg = NULL;
        pthread_mutex_unlock(&r->loader_mtx);

        if (!r->scenes[idx].loaded) {
            if (bg) r->scenes[idx].bg_tex = upload_tex_rgba(bg, bw, bh, 4, 0);
            if (fg) r->scenes[idx].fg_tex = upload_tex_rgba(fg, fw, fh, 4, 0);
            r->scenes[idx].loaded = (r->scenes[idx].bg_tex != 0);
        }
        if (bg) stbi_image_free(bg);
        if (fg) stbi_image_free(fg);
    } else {
        pthread_mutex_unlock(&r->loader_mtx);
    }
}

static float ease_out_cubic(float t) {
    if (t <= 0.0f) return 0.0f;
    if (t >= 1.0f) return 1.0f;
    float inv = 1.0f - t;
    return 1.0f - inv * inv * inv;
}

static float ease_in_out_cubic(float t) {
    if (t <= 0.0f) return 0.0f;
    if (t >= 1.0f) return 1.0f;
    if (t < 0.5f) return 4.0f * t * t * t;
    float f = -2.0f * t + 2.0f;
    return 1.0f - (f * f * f) * 0.5f;
}

static float clamp01(float v) {
    if (v < 0.0f) return 0.0f;
    if (v > 1.0f) return 1.0f;
    return v;
}

int ag_renderer_init(AGRenderer *r, int win_w, int win_h, const char *base_dir, int initial_scene) {
    memset(r, 0, sizeof(*r));
    r->win_w = win_w;
    r->win_h = win_h;
    snprintf(r->base_dir, sizeof(r->base_dir), "%s", base_dir);
    r->req_scene = -1;
    r->ready_scene = -1;

    if (!ag_shaders_init(&r->shaders)) return 0;

    static const float unit_quad[8] = { 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f };
    glGenBuffers(1, &r->quad_vbo);
    glBindBuffer(GL_ARRAY_BUFFER, r->quad_vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(unit_quad), unit_quad, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (void *)0);
    glEnableVertexAttribArray(0);

    /* Tiny L1-cached blur FBOs (160x90 -> 80x45 -> 160x90) */
    r->blur_w = 160;
    r->blur_h = 90;

    if (!make_fbo(&r->blur_fbo_a, &r->blur_tex_a, r->blur_w, r->blur_h) ||
        !make_fbo(&r->blur_fbo_b, &r->blur_tex_b, r->blur_w / 2, r->blur_h / 2)) {
        fprintf(stderr, "[renderer] Failed to create blur FBOs\n");
        return 0;
    }

    r->aura_tex = load_image_tex(r, "assets/ambient_splash.png", 3, 0);
    for (int i = 0; i < AG_CORE_COUNT; i++) {
        /* 512x512 POT icons with full trilinear mipmap chain for razor-smooth edges */
        r->icon_tex[i] = load_image_tex(r, AG_CORE_APPS[i].icon_file, 4, 1);
    }

    char fbold[768], fsemi[768], freg[768];
    asset_path(r, "assets/font_bold.ttf", fbold, sizeof(fbold));
    asset_path(r, "assets/font_semibold.ttf", fsemi, sizeof(fsemi));
    asset_path(r, "assets/font_regular.ttf", freg, sizeof(freg));

    /* True analytical SDF clock atlas (140 * 1.913 = 267.8px virtual height) + 2x supersampled UI fonts */
    bake_font_sdf(&r->font_clock, fbold, 140.0f, 1024, 512, 1.913f);
    bake_font(&r->font_date, fsemi, 60.0f, 1024, 512, 0, 0.5f);
    bake_font(&r->font_lg, fbold, 56.0f, 1024, 512, 0, 0.5f);
    bake_font(&r->font_md, fsemi, 42.0f, 1024, 512, 0, 0.5f);
    bake_font(&r->font_sm, freg, 34.0f, 1024, 512, 0, 0.5f);

    ag_renderer_force_load_scene(r, initial_scene);

    pthread_mutex_init(&r->loader_mtx, NULL);
    r->loader_running = 1;
    pthread_create(&r->loader_thread, NULL, loader_main, r);
    ag_renderer_request_scene(r, (initial_scene + 1) % AG_SCENE_COUNT);

    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    return 1;
}

void ag_renderer_resize(AGRenderer *r, int win_w, int win_h) {
    r->win_w = win_w;
    r->win_h = win_h;
}

void ag_renderer_destroy(AGRenderer *r) {
    if (r->loader_running) {
        pthread_mutex_lock(&r->loader_mtx);
        r->loader_quit = 1;
        pthread_mutex_unlock(&r->loader_mtx);
        pthread_join(r->loader_thread, NULL);
        pthread_mutex_destroy(&r->loader_mtx);
        r->loader_running = 0;
    }
    for (int i = 0; i < AG_SCENE_COUNT; i++) {
        if (r->scenes[i].bg_tex) glDeleteTextures(1, &r->scenes[i].bg_tex);
        if (r->scenes[i].fg_tex) glDeleteTextures(1, &r->scenes[i].fg_tex);
    }
    for (int i = 0; i < AG_CORE_COUNT; i++) {
        if (r->icon_tex[i]) glDeleteTextures(1, &r->icon_tex[i]);
    }
    if (r->aura_tex) glDeleteTextures(1, &r->aura_tex);
    if (r->font_clock.tex) glDeleteTextures(1, &r->font_clock.tex);
    if (r->font_date.tex) glDeleteTextures(1, &r->font_date.tex);
    if (r->font_lg.tex) glDeleteTextures(1, &r->font_lg.tex);
    if (r->font_md.tex) glDeleteTextures(1, &r->font_md.tex);
    if (r->font_sm.tex) glDeleteTextures(1, &r->font_sm.tex);
    if (r->blur_fbo_a) glDeleteFramebuffers(1, &r->blur_fbo_a);
    if (r->blur_tex_a) glDeleteTextures(1, &r->blur_tex_a);
    if (r->blur_fbo_b) glDeleteFramebuffers(1, &r->blur_fbo_b);
    if (r->blur_tex_b) glDeleteTextures(1, &r->blur_tex_b);
    if (r->quad_vbo) glDeleteBuffers(1, &r->quad_vbo);
    ag_shaders_destroy(&r->shaders);
}

static void draw_living_scene(AGRenderer *r, const AGState *st, float zoom, float parallax, float intro_bg, float blend_eased) {
    GLuint tex_a = r->scenes[st->prev_scene].loaded ? r->scenes[st->prev_scene].bg_tex : r->scenes[st->current_scene].bg_tex;
    GLuint tex_b = r->scenes[st->current_scene].loaded ? r->scenes[st->current_scene].bg_tex : tex_a;

    use_prog(r, r->shaders.scene_prog, r->shaders.scene_pos_rect, r->shaders.scene_uv_rect);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, tex_a);
    glUniform1i(r->shaders.scene_tex_a, 0);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, tex_b);
    glUniform1i(r->shaders.scene_tex_b, 1);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, r->aura_tex);
    glUniform1i(r->shaders.scene_aura, 2);

    glUniform1f(r->shaders.scene_blend, blend_eased);
    glUniform1f(r->shaders.scene_time, st->time);
    glUniform1f(r->shaders.scene_zoom, zoom);
    glUniform1f(r->shaders.scene_parallax, parallax);
    glUniform1f(r->shaders.scene_type, (float)st->current_scene);
    glUniform1f(r->shaders.scene_intro, intro_bg);
    glUniform1f(r->shaders.scene_vig, 1.0f);

    /* Compute zoomed/parallaxed UVs on CPU -> zero dependent texture fetch on PowerVR! */
    float inv_z = 1.0f / (zoom > 0.01f ? zoom : 1.0f);
    float u0 = -0.5f * inv_z + 0.5f + parallax;
    float u1 =  0.5f * inv_z + 0.5f + parallax;
    float v0 = -0.5f * inv_z + 0.5f;
    float v1 =  0.5f * inv_z + 0.5f;
    if (u0 < 0.002f) { float s = 0.002f - u0; u0 += s; u1 += s; }
    if (u1 > 0.998f) { float s = u1 - 0.998f; u0 -= s; u1 -= s; }

    draw_quad_ndc(r, -1.0f, 1.0f, 1.0f, -1.0f, u0, v0, u1, v1);
}

/* Tiny 160x90 -> 80x45 -> 160x90 dirty-cached Dual-Kawase blur (PowerVR TBDR friendly!) */
static void update_tiny_blur(AGRenderer *r, const AGState *st, float zoom, float parallax, float intro_bg, float blend_eased) {
    if (r->blur_valid &&
        st->current_scene == r->blur_scene &&
        !st->scene_transitioning &&
        !st->intro_active &&
        fabsf(zoom - r->blur_zoom) < 0.004f &&
        fabsf(parallax - r->blur_parallax) < 0.0015f &&
        fabsf(blend_eased - r->blur_blend) < 0.01f &&
        fabsf(intro_bg - r->blur_intro) < 0.01f) {
        return;
    }

    glDisable(GL_BLEND);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);

    /* Seed 160x90 FBO directly from scene shader */
    glBindFramebuffer(GL_FRAMEBUFFER, r->blur_fbo_a);
    glViewport(0, 0, r->blur_w, r->blur_h);
    glClear(GL_COLOR_BUFFER_BIT);
    draw_living_scene(r, st, zoom, parallax, intro_bg, blend_eased);

    /* Downsample 160x90 -> 80x45 */
    glBindFramebuffer(GL_FRAMEBUFFER, r->blur_fbo_b);
    glViewport(0, 0, r->blur_w / 2, r->blur_h / 2);
    glClear(GL_COLOR_BUFFER_BIT);
    use_prog(r, r->shaders.blur_down_prog, r->shaders.bdown_pos_rect, r->shaders.bdown_uv_rect);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, r->blur_tex_a);
    glUniform1i(r->shaders.bdown_tex, 0);
    glUniform2f(r->shaders.bdown_halfpixel, 0.5f / (float)r->blur_w, 0.5f / (float)r->blur_h);
    glUniform1f(r->shaders.bdown_offset, 1.6f);
    draw_quad_ndc(r, -1.0f, 1.0f, 1.0f, -1.0f, 0.0f, 1.0f, 1.0f, 0.0f);

    /* Upsample 80x45 -> 160x90 */
    glBindFramebuffer(GL_FRAMEBUFFER, r->blur_fbo_a);
    glViewport(0, 0, r->blur_w, r->blur_h);
    glClear(GL_COLOR_BUFFER_BIT);
    use_prog(r, r->shaders.blur_up_prog, r->shaders.bup_pos_rect, r->shaders.bup_uv_rect);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, r->blur_tex_b);
    glUniform1i(r->shaders.bup_tex, 0);
    glUniform2f(r->shaders.bup_halfpixel, 0.5f / (float)(r->blur_w / 2), 0.5f / (float)(r->blur_h / 2));
    glUniform1f(r->shaders.bup_offset, 1.5f);
    draw_quad_ndc(r, -1.0f, 1.0f, 1.0f, -1.0f, 0.0f, 1.0f, 1.0f, 0.0f);

    r->blur_valid = 1;
    r->blur_scene = st->current_scene;
    r->blur_zoom = zoom;
    r->blur_parallax = parallax;
    r->blur_blend = blend_eased;
    r->blur_intro = intro_bg;
}

#define VAULT_W 1120.0f
#define VAULT_H 540.0f
#define VAULT_X ((1920.0f - VAULT_W) * 0.5f)
#define VAULT_Y ((1080.0f - VAULT_H) * 0.5f)

#define MANAGE_W 1400.0f
#define MANAGE_H 740.0f
#define MANAGE_X ((1920.0f - MANAGE_W) * 0.5f)
#define MANAGE_Y ((1080.0f - MANAGE_H) * 0.5f)

int ag_renderer_hit_dock(float vx, float vy) {
    if (vy < AG_DOCK_Y - 20.0f || vy > AG_DOCK_Y + AG_DOCK_H + 14.0f) return -1;
    for (int i = 0; i < AG_CORE_COUNT; i++) {
        float tx = AG_TILE_START_X + i * (AG_TILE_W + AG_TILE_GAP);
        if (vx >= tx - 14.0f && vx <= tx + AG_TILE_W + 14.0f) return i;
    }
    return -1;
}

int ag_renderer_hit_vault(const AGState *st, float vx, float vy) {
    if (vx >= VAULT_X + VAULT_W - 368.0f && vx <= VAULT_X + VAULT_W - 196.0f &&
        vy >= VAULT_Y + 32.0f && vy <= VAULT_Y + 78.0f) return 0;
    if (vx >= VAULT_X + VAULT_W - 182.0f && vx <= VAULT_X + VAULT_W - 44.0f &&
        vy >= VAULT_Y + 32.0f && vy <= VAULT_Y + 78.0f) return 1;
    float start_x = VAULT_X + 48.0f;
    float start_y = VAULT_Y + 124.0f;
    float cw = 242.0f, ch = 112.0f, gap = 18.0f;
    for (int i = 0; i < st->vault_count; i++) {
        int col = i % 4, row = i / 4;
        float cx = start_x + col * (cw + gap);
        float cy = start_y + row * (ch + gap);
        if (vx >= cx && vx <= cx + cw && vy >= cy && vy <= cy + ch) return 2 + i;
    }
    return -1;
}

int ag_renderer_hit_manage(float vx, float vy) {
    if (vx >= MANAGE_X + MANAGE_W - 158.0f && vx <= MANAGE_X + MANAGE_W - 44.0f &&
        vy >= MANAGE_Y + 32.0f && vy <= MANAGE_Y + 78.0f) return 0;
    float start_x = MANAGE_X + 44.0f;
    float start_y = MANAGE_Y + 120.0f;
    float cw = 314.0f, ch = 92.0f, gx = 18.0f, gy = 16.0f;
    for (int i = 0; i < AG_CATALOG_COUNT; i++) {
        int col = i % 4, row = i / 4;
        float cx = start_x + col * (cw + gx);
        float cy = start_y + row * (ch + gy);
        if (vx >= cx && vx <= cx + cw && vy >= cy && vy <= cy + ch) return 1 + i;
    }
    return -1;
}

static void render_vault_modal(AGRenderer *r, const AGState *st, float alpha) {
    if (alpha <= 0.004f) return;
    draw_round_box(r, 0.0f, 0.0f, 1920.0f, 1080.0f, 0.0f, 0.02f, 0.03f, 0.05f, 0.44f * alpha, 0.0f);

    float y_off = (1.0f - ease_out_cubic(alpha)) * 32.0f;
    float vy = VAULT_Y + y_off;
    draw_glass_panel(r, st, VAULT_X, vy, VAULT_W, VAULT_H, 22.0f,
                     0.06f, 0.09f, 0.14f, 0.56f, alpha, 0, 0, 0, 0, 0, 0);

    draw_text(r, &r->font_lg, "More Apps", VAULT_X + 48.0f, vy + 32.0f, 1.0f, 1, 1, 1, alpha);
    draw_text(r, &r->font_sm, "Hidden from home screen  |  Press Back to close",
              VAULT_X + 48.0f, vy + 68.0f, 1.0f, 0.76f, 0.82f, 0.92f, 0.80f * alpha);

    int f_add = (st->vault_focus == 0);
    int f_cls = (st->vault_focus == 1);
    draw_round_box(r, VAULT_X + VAULT_W - 368.0f, vy + 34.0f, 172.0f, 44.0f, 12.0f,
                   f_add ? 0.22f : 0.13f, f_add ? 0.42f : 0.17f, f_add ? 0.76f : 0.25f,
                   (f_add ? 0.92f : 0.62f) * alpha, f_add ? 1.0f : 0.30f);
    draw_text_mid(r, &r->font_sm, "+ Add / Edit", VAULT_X + VAULT_W - 282.0f, vy + 56.0f, 1.0f, 1, 1, 1, alpha);

    draw_round_box(r, VAULT_X + VAULT_W - 182.0f, vy + 34.0f, 138.0f, 44.0f, 12.0f,
                   f_cls ? 0.22f : 0.12f, f_cls ? 0.40f : 0.15f, f_cls ? 0.70f : 0.22f,
                   (f_cls ? 0.90f : 0.52f) * alpha, f_cls ? 1.0f : 0.25f);
    draw_text_mid(r, &r->font_sm, "Close", VAULT_X + VAULT_W - 113.0f, vy + 56.0f, 1.0f, 1, 1, 1, alpha);

    if (st->vault_count == 0) {
        draw_text_centered(r, &r->font_md, "No extra apps pinned yet. Select + Add / Edit above.",
                           VAULT_X + VAULT_W * 0.5f, vy + VAULT_H * 0.5f, 1.0f, 0.85f, 0.9f, 1.0f, 0.75f * alpha);
        return;
    }

    float start_x = VAULT_X + 48.0f;
    float start_y = vy + 124.0f;
    float cw = 242.0f, ch = 112.0f, gap = 18.0f;
    for (int i = 0; i < st->vault_count; i++) {
        int ci = ag_state_catalog_index_by_key(st->vault_keys[i]);
        if (ci < 0) continue;
        const AGCatalogApp *app = &AG_CATALOG[ci];
        int col = i % 4, row = i / 4;
        float cx = start_x + col * (cw + gap);
        float cy = start_y + row * (ch + gap);
        int focused = (st->vault_focus == 2 + i);
        draw_round_box(r, cx, cy, cw, ch, 14.0f,
                       focused ? 0.20f : 0.10f, focused ? 0.26f : 0.13f, focused ? 0.38f : 0.20f,
                       (focused ? 0.88f : 0.48f) * alpha, focused ? 1.0f : 0.22f);
        draw_round_box(r, cx + 16.0f, cy + 28.0f, 56.0f, 56.0f, 12.0f,
                       app->r, app->g, app->b, 0.92f * alpha, 0.5f);
        draw_text_mid(r, &r->font_sm, app->badge, cx + 44.0f, cy + 56.0f, 0.96f, 1, 1, 1, alpha);
        draw_text(r, &r->font_md, app->name, cx + 86.0f, cy + 32.0f, 0.94f, 1, 1, 1, alpha);
        draw_text(r, &r->font_sm, app->sub, cx + 86.0f, cy + 62.0f, 0.92f, 0.76f, 0.83f, 0.94f, 0.78f * alpha);
    }
}

static void render_manage_modal(AGRenderer *r, const AGState *st, float alpha) {
    if (alpha <= 0.004f) return;
    draw_round_box(r, 0.0f, 0.0f, 1920.0f, 1080.0f, 0.0f, 0.02f, 0.03f, 0.05f, 0.50f * alpha, 0.0f);

    float y_off = (1.0f - ease_out_cubic(alpha)) * 32.0f;
    float my = MANAGE_Y + y_off;
    draw_glass_panel(r, st, MANAGE_X, my, MANAGE_W, MANAGE_H, 22.0f,
                     0.06f, 0.09f, 0.14f, 0.60f, alpha, 0, 0, 0, 0, 0, 0);

    draw_text(r, &r->font_lg, "Add or Edit Hidden Apps", MANAGE_X + 44.0f, my + 30.0f, 1.0f, 1, 1, 1, alpha);
    draw_text(r, &r->font_sm, "Press OK on any app to pin or unpin it inside More Apps",
              MANAGE_X + 44.0f, my + 66.0f, 1.0f, 0.76f, 0.82f, 0.92f, 0.80f * alpha);

    int f_done = (st->manage_focus == 0);
    draw_round_box(r, MANAGE_X + MANAGE_W - 158.0f, my + 32.0f, 114.0f, 44.0f, 12.0f,
                   f_done ? 0.22f : 0.13f, f_done ? 0.42f : 0.19f, f_done ? 0.76f : 0.30f,
                   (f_done ? 0.92f : 0.65f) * alpha, f_done ? 1.0f : 0.30f);
    draw_text_mid(r, &r->font_sm, "Done", MANAGE_X + MANAGE_W - 101.0f, my + 54.0f, 1.0f, 1, 1, 1, alpha);

    float start_x = MANAGE_X + 44.0f;
    float start_y = my + 120.0f;
    float cw = 314.0f, ch = 92.0f, gx = 18.0f, gy = 16.0f;
    for (int i = 0; i < AG_CATALOG_COUNT; i++) {
        const AGCatalogApp *app = &AG_CATALOG[i];
        int col = i % 4, row = i / 4;
        float cx = start_x + col * (cw + gx);
        float cy = start_y + row * (ch + gy);
        int focused = (st->manage_focus == 1 + i);
        int pinned = ag_state_is_pinned(st, app->key);
        draw_round_box(r, cx, cy, cw, ch, 14.0f,
                       focused ? 0.20f : (pinned ? 0.11f : 0.08f),
                       focused ? 0.27f : (pinned ? 0.22f : 0.11f),
                       focused ? 0.42f : (pinned ? 0.34f : 0.16f),
                       (focused ? 0.90f : (pinned ? 0.68f : 0.44f)) * alpha,
                       focused ? 1.0f : (pinned ? 0.55f : 0.18f));
        draw_round_box(r, cx + 14.0f, cy + 20.0f, 52.0f, 52.0f, 12.0f,
                       app->r, app->g, app->b, 0.92f * alpha, 0.45f);
        draw_text_mid(r, &r->font_sm, app->badge, cx + 40.0f, cy + 46.0f, 0.94f, 1, 1, 1, alpha);
        draw_text(r, &r->font_md, app->name, cx + 80.0f, cy + 20.0f, 0.92f, 1, 1, 1, alpha);
        draw_text(r, &r->font_sm, pinned ? "Pinned" : app->sub, cx + 80.0f, cy + 50.0f, 0.88f,
                  pinned ? 0.42f : 0.74f, pinned ? 0.94f : 0.81f, pinned ? 0.68f : 0.90f, 0.90f * alpha);
    }
}

static void evict_unused_scenes(AGRenderer *r, const AGState *st) {
    int keep_a = st->current_scene;
    int keep_b = st->scene_transitioning ? st->prev_scene : -1;
    int keep_c = (st->current_scene + 1) % AG_SCENE_COUNT;
    for (int i = 0; i < AG_SCENE_COUNT; i++) {
        if (!r->scenes[i].loaded) continue;
        if (i == keep_a || i == keep_b || i == keep_c) continue;
        if (r->scenes[i].bg_tex) { glDeleteTextures(1, &r->scenes[i].bg_tex); r->scenes[i].bg_tex = 0; }
        if (r->scenes[i].fg_tex) { glDeleteTextures(1, &r->scenes[i].fg_tex); r->scenes[i].fg_tex = 0; }
        r->scenes[i].loaded = 0;
    }
}

void ag_renderer_render(AGRenderer *r, AGState *st) {
    pump_loaded_scene(r);
    evict_unused_scenes(r, st);

    if (!r->scenes[st->current_scene].loaded) {
        ag_renderer_force_load_scene(r, st->current_scene);
    }
    int next_sc = (st->current_scene + 1) % AG_SCENE_COUNT;
    if (!r->scenes[next_sc].loaded) {
        ag_renderer_request_scene(r, next_sc);
    }

    float intro_bg = 1.0f, intro_clock_a = 1.0f, intro_clock_y = 0.0f;
    float intro_dock_a = 1.0f, intro_dock_y = 0.0f, intro_zoom_add = 0.0f;
    if (st->intro_active) {
        float t = st->intro_time;
        intro_bg = ease_out_cubic(clamp01(t / 1.15f));
        intro_zoom_add = (1.0f - intro_bg) * 0.055f;
        float tc = ease_out_cubic(clamp01((t - 0.18f) / 0.90f));
        intro_clock_a = tc;
        intro_clock_y = (1.0f - tc) * 44.0f;
        float td = ease_out_cubic(clamp01((t - 0.36f) / 0.80f));
        intro_dock_a = td;
        intro_dock_y = (1.0f - td) * 84.0f;
    }

    float launch_p = 0.0f;
    if (st->launching) {
        float lt = st->launch_time;
        if (lt < 0.42f) {
            launch_p = ease_out_cubic(clamp01(lt / 0.42f));
        } else if (lt < 1.10f) {
            launch_p = 1.0f;
        } else {
            launch_p = 1.0f - ease_out_cubic(clamp01((lt - 1.10f) / 0.40f));
        }
    }

    float blend_eased = ease_in_out_cubic(st->scene_blend);
    float scene_settle_zoom = st->scene_transitioning ? 0.016f * (1.0f - ease_out_cubic(st->scene_blend)) : 0.0f;
    float launch_zoom_add = 0.022f * launch_p;

    float ken_burns = 1.032f + 0.016f * sinf(st->time * 0.14f);
    float zoom = ken_burns + intro_zoom_add + scene_settle_zoom + launch_zoom_add;
    float parallax = st->parallax_x.val;

    /* Pass 1: Tiny 160x90 -> 80x45 -> 160x90 blur FBO (32k pixels total, <0.1ms!) */
    update_tiny_blur(r, st, zoom, parallax, intro_bg, blend_eased);

    /* Pass 2: Render living scene DIRECTLY to screen FBO 0 (glClear skips PowerVR DRAM reload!) */
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, r->win_w, r->win_h);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glDisable(GL_BLEND);
    draw_living_scene(r, st, zoom, parallax, intro_bg, blend_eased);

    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

    /* Layer 2: Date + Crisp 2x-Supersampled InterDisplay Liquid Glass Depth Clock */
    float clock_a = st->clock_alpha.val * intro_clock_a * (1.0f - 0.72f * launch_p);
    float clock_y = st->clock_top.val + intro_clock_y;
    float clock_dx = st->clock_depth_x.val;
    if (clock_dx < -30.0f) clock_dx = -30.0f;
    if (clock_dx > 30.0f) clock_dx = 30.0f;
    if (clock_a > 0.004f) {
        draw_text_centered(r, &r->font_date, st->date_str, 960.0f + clock_dx, clock_y - 24.0f,
                           1.0f, 0.95f, 0.97f, 1.0f, 0.90f * clock_a);

        float cscale = r->font_clock.norm_scale; /* 520 * 0.515 = 267.8px virtual height (535px native at 4K!) */
        float tracking = -7.0f;
        float tw = measure_text_tracked(&r->font_clock, st->time_str, 1.0f, tracking);
        float pen_x = 960.0f + clock_dx - tw * 0.5f;
        float baseline = clock_y + r->font_clock.ascent * cscale;
        use_prog(r, r->shaders.clock_prog, r->shaders.clock_pos_rect, r->shaders.clock_uv_rect);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, r->font_clock.tex);
        glUniform1i(r->shaders.clock_glyph_tex, 0);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, r->blur_tex_a);
        glUniform1i(r->shaders.clock_blur_tex, 1);
        glUniform2f(r->shaders.clock_res, 1920.0f, 1080.0f);
        glUniform1f(r->shaders.clock_time, st->time);
        glUniform1f(r->shaders.clock_alpha, clock_a);
        glUniform2f(r->shaders.clock_texel,
                    1.0f / (float)r->font_clock.atlas_w,
                    1.0f / (float)r->font_clock.atlas_h);

        int len = (int)strlen(st->time_str);
        int plen = (int)strlen(st->prev_time_str);
        for (int i = 0; i < len; i++) {
            int c = (unsigned char)st->time_str[i];
            if (c < 32 || c >= 128) continue;
            const AGGlyph *g = &r->font_clock.glyphs[c - 32];
            float mp = (i < 8) ? st->digit_morph[i] : 1.0f;
            if (mp < 0.999f && i < plen) {
                float e = ease_out_cubic(clamp01(mp));
                int pc = (unsigned char)st->prev_time_str[i];
                if (pc >= 32 && pc < 128 && pc != ' ') {
                    const AGGlyph *pg = &r->font_clock.glyphs[pc - 32];
                    if (pg->w > 0.0f && pg->h > 0.0f) {
                        float dx_old = (g->xadvance - pg->xadvance) * 0.5f * cscale;
                        glUniform1f(r->shaders.clock_alpha, clock_a * (1.0f - e));
                        draw_quad_px(r, pen_x + dx_old + pg->xoff * cscale,
                                     baseline + pg->yoff * cscale - 28.0f * e,
                                     pg->w * cscale, pg->h * cscale, pg->x0, pg->y0, pg->x1, pg->y1);
                    }
                }
                if (g->w > 0.0f && g->h > 0.0f && c != ' ') {
                    glUniform1f(r->shaders.clock_alpha, clock_a * e);
                    draw_quad_px(r, pen_x + g->xoff * cscale,
                                 baseline + g->yoff * cscale + 28.0f * (1.0f - e),
                                 g->w * cscale, g->h * cscale, g->x0, g->y0, g->x1, g->y1);
                }
                glUniform1f(r->shaders.clock_alpha, clock_a);
            } else if (g->w > 0.0f && g->h > 0.0f) {
                draw_quad_px(r, pen_x + g->xoff * cscale, baseline + g->yoff * cscale,
                             g->w * cscale, g->h * cscale, g->x0, g->y0, g->x1, g->y1);
            }
            pen_x += g->xadvance * cscale + tracking;
        }
    }

    /* Layer 3: Pixel-locked Foreground Depth Cutout */
    int sc_indices[2] = { st->prev_scene, st->current_scene };
    float sc_alphas[2] = { (1.0f - blend_eased) * intro_bg, blend_eased * intro_bg };
    int count = st->scene_transitioning ? 2 : 1;
    int start_k = st->scene_transitioning ? 0 : 1;
    use_prog(r, r->shaders.sprite_prog, r->shaders.sprite_pos_rect, r->shaders.sprite_uv_rect);
    glUniform1f(r->shaders.sprite_mode, 3.0f);
    for (int k = start_k; k < start_k + count; k++) {
        int idx = sc_indices[k];
        float fa = sc_alphas[k];
        if (fa <= 0.004f || !r->scenes[idx].loaded || !r->scenes[idx].fg_tex) continue;
        float fx = 480.0f, fy = AG_SCENES[idx].fg_top, fw = 960.0f, fh = 330.0f;
        float sx0 = (fx - 960.0f) * zoom + 960.0f - parallax * 1920.0f * zoom;
        float sy0 = (fy - 540.0f) * zoom + 540.0f;
        float sx1 = ((fx + fw) - 960.0f) * zoom + 960.0f - parallax * 1920.0f * zoom;
        float sy1 = ((fy + fh) - 540.0f) * zoom + 540.0f;
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, r->scenes[idx].fg_tex);
        glUniform1i(r->shaders.sprite_tex, 0);
        glUniform4f(r->shaders.sprite_color, 1.0f, 1.0f, 1.0f, fa);
        draw_quad_px(r, sx0, sy0, sx1 - sx0, sy1 - sy0, 0.0f, 0.0f, 1.0f, 1.0f);
    }

    /* Layer 4: Sleek Smoked Liquid Glass Dock + Pure-Hue Bezel Glint + Gallery Dim */
    float dock_vis = clamp01(st->dock_dim.val) * (1.0f - 0.32f * launch_p);
    float dock_a = intro_dock_a * dock_vis;
    float dy = AG_DOCK_Y + intro_dock_y;
    float glow_x = st->glow_x.val;
    if (glow_x < AG_DOCK_X) glow_x = AG_DOCK_X;
    if (glow_x > AG_DOCK_X + AG_DOCK_W) glow_x = AG_DOCK_X + AG_DOCK_W;
    draw_glass_panel(r, st,
                     AG_DOCK_X, dy, AG_DOCK_W, AG_DOCK_H, AG_DOCK_H * 0.5f,
                     0.07f, 0.10f, 0.16f, 0.34f, dock_a,
                     glow_x, dy + 62.0f,
                     st->glow_r.val, st->glow_g.val, st->glow_b.val, 1.0f);

    /* Layer 5: Crisp Brand Icons + Focused-Only Rising Label */
    for (int i = 0; i < AG_CORE_COUNT; i++) {
        float stagger = 1.0f;
        float stagger_y = 0.0f;
        if (st->intro_active) {
            float ti = ease_out_cubic(clamp01((st->intro_time - (0.42f + i * 0.05f)) / 0.55f));
            stagger = ti;
            stagger_y = (1.0f - ti) * 20.0f;
        }
        float ia = dock_a * stagger;
        if (ia <= 0.004f) continue;

        float tx = AG_TILE_START_X + i * (AG_TILE_W + AG_TILE_GAP);
        float cx = tx + AG_TILE_W * 0.5f;
        int focused = (i == st->focus_index);
        int is_launched = (st->launching && i == st->launch_app_idx);
        float press = (focused ? (1.0f - st->press_bounce * 0.09f) : 1.0f);
        float launch_sc = (is_launched ? (1.0f + 0.12f * launch_p) : 1.0f);
        float launch_lift = (is_launched ? (-6.0f * launch_p) : 0.0f);
        float launch_alpha = (st->launching && !is_launched) ? (1.0f - 0.55f * launch_p) : 1.0f;
        float sc = st->tile_scale[i].val * press * launch_sc;
        if (sc < 0.5f) sc = 0.5f;
        if (sc > 1.4f) sc = 1.4f;
        float raw_lift = st->tile_lift[i].val;
        if (raw_lift < -24.0f) raw_lift = -24.0f;
        if (raw_lift > 24.0f) raw_lift = 24.0f;
        float lift = raw_lift + stagger_y + launch_lift;

        float base_sz = AG_CORE_APPS[i].base_icon_sz;
        float icon_sz = base_sz * sc;
        float ix = cx - icon_sz * 0.5f;
        float iy = dy + 24.0f + (82.0f - icon_sz) * 0.5f + lift;

        use_prog(r, r->shaders.sprite_prog, r->shaders.sprite_pos_rect, r->shaders.sprite_uv_rect);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, r->icon_tex[i]);
        glUniform1i(r->shaders.sprite_tex, 0);
        glUniform1f(r->shaders.sprite_mode, 4.0f);
        glUniform4f(r->shaders.sprite_color, 1.0f, 1.0f, 1.0f, (focused ? 1.0f : 0.78f) * ia * launch_alpha);
        glUniform4f(r->shaders.sprite_glint, focused ? 0.85f : 0.0f, st->tile_glint[i].val, 1.0f, 0.0f);
        draw_quad_px(r, ix, iy, icon_sz, icon_sz, 0.0f, 0.0f, 1.0f, 1.0f);

        /* Sleek focused-only label (clean & uncluttered dock!) */
        float la = clamp01(st->label_alpha[i].val) * ia * launch_alpha;
        if (la > 0.02f) {
            float ly = dy + 123.0f + (1.0f - la) * 5.0f;
            if (AG_CORE_APPS[i].sub[0]) {
                char full[48];
                snprintf(full, sizeof(full), "%s  %s", AG_CORE_APPS[i].name, AG_CORE_APPS[i].sub);
                draw_text_mid(r, &r->font_sm, full, cx, ly, 1.0f, 1.0f, 1.0f, 1.0f, 0.96f * la);
            } else {
                draw_text_mid(r, &r->font_sm, AG_CORE_APPS[i].name, cx, ly, 1.0f, 1.0f, 1.0f, 1.0f, 0.96f * la);
            }
        }
    }

    /* Layer 6: Sleek Top-Left Scene Pill (appears briefly on scene change) */
    if (st->scene_pill_alpha.val > 0.01f) {
        char pill[128];
        snprintf(pill, sizeof(pill), "%s   |   %d / %d",
                 AG_SCENES[st->current_scene].title, st->current_scene + 1, AG_SCENE_COUNT);
        float pw = measure_text(&r->font_sm, pill, 1.0f) + 46.0f;
        float ph = 42.0f;
        float px = 64.0f;
        float py = 46.0f - (1.0f - st->scene_pill_alpha.val) * 10.0f;
        draw_glass_panel(r, st, px, py, pw, ph, ph * 0.5f,
                         0.06f, 0.09f, 0.15f, 0.44f, st->scene_pill_alpha.val,
                         0, 0, 0, 0, 0, 0);
        draw_text_mid(r, &r->font_sm, pill, px + pw * 0.5f, py + ph * 0.5f,
                      1.0f, 0.96f, 0.98f, 1.0f, st->scene_pill_alpha.val);
    }

    /* Layer 7: Toast Pill */
    if (st->toast_alpha.val > 0.01f && st->toast_text[0]) {
        float tw = measure_text(&r->font_sm, st->toast_text, 1.0f) + 50.0f;
        float th = 42.0f;
        float tx = (1920.0f - tw) * 0.5f;
        float ty = AG_DOCK_Y - 68.0f + (1.0f - st->toast_alpha.val) * 10.0f;
        draw_glass_panel(r, st, tx, ty, tw, th, th * 0.5f,
                         0.06f, 0.09f, 0.16f, 0.50f, st->toast_alpha.val,
                         0, 0, 0, 0, 0, 0);
        draw_text_mid(r, &r->font_sm, st->toast_text, tx + tw * 0.5f, ty + th * 0.5f,
                      1.0f, 1.0f, 1.0f, 1.0f, st->toast_alpha.val);
    }

    /* Layer 8: Sleek Architectural Glass Modals */
    render_vault_modal(r, st, st->vault_alpha.val);
    render_manage_modal(r, st, st->manage_alpha.val);
}

int ag_renderer_save_png(AGRenderer *r, const char *path) {
    int w = r->win_w, h = r->win_h;
    unsigned char *raw = (unsigned char *)malloc((size_t)w * h * 4);
    unsigned char *flipped = (unsigned char *)malloc((size_t)w * h * 4);
    if (!raw || !flipped) { free(raw); free(flipped); return 0; }
    glFinish();
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, raw);
    for (int y = 0; y < h; y++) {
        memcpy(flipped + y * w * 4, raw + (h - 1 - y) * w * 4, (size_t)w * 4);
    }
    int ok = stbi_write_png(path, w, h, 4, flipped, w * 4);
    free(raw);
    free(flipped);
    return ok;
}
