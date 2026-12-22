#ifndef AG_SHADERS_H
#define AG_SHADERS_H

#include "gl_common.h"

typedef struct {
    GLuint prog;
    GLint u_pos_rect;
    GLint u_uv_rect;
} AGProgBase;

typedef struct {
    GLuint scene_prog;
    GLint scene_pos_rect;
    GLint scene_uv_rect;
    GLint scene_tex_a;
    GLint scene_tex_b;
    GLint scene_aura;
    GLint scene_blend;
    GLint scene_time;
    GLint scene_zoom;
    GLint scene_parallax;
    GLint scene_type;
    GLint scene_intro;
    GLint scene_vig;

    GLuint blur_down_prog;
    GLint bdown_pos_rect;
    GLint bdown_uv_rect;
    GLint bdown_tex;
    GLint bdown_halfpixel;
    GLint bdown_offset;

    GLuint blur_up_prog;
    GLint bup_pos_rect;
    GLint bup_uv_rect;
    GLint bup_tex;
    GLint bup_halfpixel;
    GLint bup_offset;

    GLuint glass_prog;
    GLint glass_pos_rect;
    GLint glass_uv_rect;
    GLint glass_blur_tex;
    GLint glass_rect;       /* x, y, w, h in virtual 1920x1080 */
    GLint glass_radius;
    GLint glass_res;
    GLint glass_time;
    GLint glass_alpha;
    GLint glass_tint;       /* rgba */
    GLint glass_glow_pos;   /* x, y in 1920x1080 */
    GLint glass_glow_col;   /* rgb + strength */

    GLuint clock_prog;
    GLint clock_pos_rect;
    GLint clock_uv_rect;
    GLint clock_glyph_tex;
    GLint clock_blur_tex;
    GLint clock_res;
    GLint clock_time;
    GLint clock_alpha;
    GLint clock_texel;

    GLuint sprite_prog;
    GLint sprite_pos_rect;
    GLint sprite_uv_rect;
    GLint sprite_tex;
    GLint sprite_color;
    GLint sprite_mode;      /* 0=rgba tex, 1=alpha font, 2=rounded solid, 3=fg cutout, 4=icon glint */
    GLint sprite_glint;     /* x=amount, y=phase, z=zoom, w=parallax */
    GLint sprite_rect;      /* x, y, w, h for rounded rect */
    GLint sprite_radius;
} AGShaders;

int ag_shaders_init(AGShaders *s);
void ag_shaders_destroy(AGShaders *s);

#endif /* AG_SHADERS_H */
