#include "shaders.h"
#include <stdio.h>
#include <stdlib.h>

static const char *GLSL_PREAMBLE =
#ifdef __APPLE__
    "#version 120\n"
    "#define lowp\n"
    "#define mediump\n"
    "#define highp\n"
    "#define AG_HIGHP\n";
#else
    "#ifdef GL_FRAGMENT_PRECISION_HIGH\n"
    "#define AG_HIGHP highp\n"
    "#else\n"
    "#define AG_HIGHP mediump\n"
    "#endif\n"
    "precision mediump float;\n";
#endif

static const char *QUAD_VERT =
    "attribute AG_HIGHP vec2 aUnit;\n"
    "uniform AG_HIGHP vec4 uPosRect;\n"
    "uniform AG_HIGHP vec4 uUVRect;\n"
    "varying AG_HIGHP vec2 vUV;\n"
    "varying AG_HIGHP vec2 vScreen;\n"
    "varying vec2 vOrigUV;\n"
    "void main() {\n"
    "  AG_HIGHP vec2 pos = uPosRect.xy + aUnit * uPosRect.zw;\n"
    "  vUV = uUVRect.xy + aUnit * uUVRect.zw;\n"
    "  vOrigUV = aUnit;\n"
    "  vScreen = vec2((pos.x * 0.5 + 0.5) * 1920.0, (0.5 - pos.y * 0.5) * 1080.0);\n"
    "  gl_Position = vec4(pos, 0.0, 1.0);\n"
    "}\n";

/* Ultra-lean PowerVR TBDR 60fps living scene shader:
   - Non-dependent hardware-interpolated vUV (enables TSP coordinate pre-fetch)
   - mediump color ALU math (2x PowerVR BXE throughput), highp UV coordinates */
static const char *SCENE_FRAG =
    "uniform sampler2D uTexA;\n"
    "uniform sampler2D uTexB;\n"
    "uniform sampler2D uAura;\n"
    "uniform float uBlend;\n"
    "uniform float uTime;\n"
    "uniform float uZoom;\n"
    "uniform float uParallax;\n"
    "uniform float uType;\n"
    "uniform float uIntro;\n"
    "uniform float uVig;\n"
    "varying AG_HIGHP vec2 vUV;\n"
    "varying vec2 vOrigUV;\n"
    "\n"
    "void main() {\n"
    "  vec3 col = texture2D(uTexB, vUV).rgb;\n"
    "  if (uBlend < 0.999) {\n"
    "    vec3 colA = texture2D(uTexA, vUV).rgb;\n"
    "    col = mix(colA, col, uBlend);\n"
    "  }\n"
    "\n"
    "  /* Ultra-lightweight living atmospheric breath (no pow()) */\n"
    "  if (uType > 6.5) {\n"
    "    float sky = smoothstep(0.55, 0.06, vOrigUV.y);\n"
    "    float wave = 0.5 + 0.5 * sin(vOrigUV.x * 5.2 + uTime * 0.25 + vOrigUV.y * 2.2);\n"
    "    col += vec3(0.06, 0.52, 0.42) * sky * wave * 0.075;\n"
    "  } else if (uType > 2.5 && uType < 3.5) {\n"
    "    float dx = vOrigUV.x - 0.5;\n"
    "    float dy = (vOrigUV.y - 0.50 + dx * dx * 0.48) * 14.0;\n"
    "    float arc = exp(-(dy * dy));\n"
    "    col += vec3(0.10, 0.58, 1.0) * arc * (0.035 + 0.02 * sin(uTime * 0.55));\n"
    "  }\n"
    "\n"
    "  /* Soft bottom & top vignettes */\n"
    "  float botVig = smoothstep(0.68, 1.0, vOrigUV.y) * uVig;\n"
    "  col *= (1.0 - botVig * 0.52);\n"
    "  col *= (1.0 - smoothstep(0.20, 0.0, vOrigUV.y) * 0.16);\n"
    "\n"
    "  if (uIntro < 0.999) {\n"
    "    vec3 aura = texture2D(uAura, vOrigUV).rgb;\n"
    "    col = mix(aura, col, uIntro);\n"
    "  }\n"
    "\n"
    "  gl_FragColor = vec4(col, 1.0);\n"
    "}\n";

/* Dual-Kawase blur pass (downsample) */
static const char *BLUR_DOWN_FRAG =
    "uniform sampler2D uTex;\n"
    "uniform vec2 uHalfPixel;\n"
    "uniform float uOffset;\n"
    "varying AG_HIGHP vec2 vUV;\n"
    "void main() {\n"
    "  vec2 hp = uHalfPixel * uOffset;\n"
    "  vec4 sum = texture2D(uTex, vUV) * 4.0;\n"
    "  sum += texture2D(uTex, vUV - hp);\n"
    "  sum += texture2D(uTex, vUV + hp);\n"
    "  sum += texture2D(uTex, vUV + vec2(hp.x, -hp.y));\n"
    "  sum += texture2D(uTex, vUV - vec2(hp.x, -hp.y));\n"
    "  gl_FragColor = sum * 0.125;\n"
    "}\n";

/* Dual-Kawase blur pass (upsample) */
static const char *BLUR_UP_FRAG =
    "uniform sampler2D uTex;\n"
    "uniform vec2 uHalfPixel;\n"
    "uniform float uOffset;\n"
    "varying AG_HIGHP vec2 vUV;\n"
    "void main() {\n"
    "  vec2 hp = uHalfPixel * uOffset;\n"
    "  vec4 sum = texture2D(uTex, vUV + vec2(-hp.x * 2.0, 0.0));\n"
    "  sum += texture2D(uTex, vUV + vec2(-hp.x, hp.y)) * 2.0;\n"
    "  sum += texture2D(uTex, vUV + vec2(0.0, hp.y * 2.0));\n"
    "  sum += texture2D(uTex, vUV + vec2(hp.x, hp.y)) * 2.0;\n"
    "  sum += texture2D(uTex, vUV + vec2(hp.x * 2.0, 0.0));\n"
    "  sum += texture2D(uTex, vUV + vec2(hp.x, -hp.y)) * 2.0;\n"
    "  sum += texture2D(uTex, vUV + vec2(0.0, -hp.y * 2.0));\n"
    "  sum += texture2D(uTex, vUV + vec2(-hp.x, -hp.y)) * 2.0;\n"
    "  gl_FragColor = sum * 0.0833333;\n"
    "}\n";

/* Sleek, blazing-fast Analytical Liquid Glass SDF shader:
   - Exact 2-op analytical SDF normal (zero finite differences)
   - L1-cached 160x90 blurred backdrop + subtle curved-edge RGB dispersion
   - ZERO milky bubble: sleek gliding brand-colored ambient radial aura
     that softly illuminates both the glass interior and the crisp 1px specular rim */
static const char *GLASS_FRAG =
    "uniform sampler2D uBlurTex;\n"
    "uniform AG_HIGHP vec4 uRect;\n"
    "uniform AG_HIGHP float uRadius;\n"
    "uniform AG_HIGHP vec2 uRes;\n"
    "uniform float uTime;\n"
    "uniform float uAlpha;\n"
    "uniform vec4 uTint;\n"
    "uniform AG_HIGHP vec2 uGlowPos;\n"
    "uniform vec4 uGlowCol;\n"
    "varying AG_HIGHP vec2 vScreen;\n"
    "\n"
    "AG_HIGHP float sdRoundBox(AG_HIGHP vec2 p, AG_HIGHP vec2 b, AG_HIGHP float r) {\n"
    "  AG_HIGHP vec2 q = abs(p) - b + r;\n"
    "  return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - r;\n"
    "}\n"
    "\n"
    "void main() {\n"
    "  AG_HIGHP vec2 halfSize = uRect.zw * 0.5;\n"
    "  AG_HIGHP vec2 center = uRect.xy + halfSize;\n"
    "  AG_HIGHP vec2 p = vScreen - center;\n"
    "  AG_HIGHP float d = sdRoundBox(p, halfSize, uRadius);\n"
    "\n"
    "  /* Soft drop shadow outside the glass */\n"
    "  AG_HIGHP float dSh = sdRoundBox(p - vec2(0.0, 20.0), halfSize, uRadius);\n"
    "  float mask = 1.0 - smoothstep(-0.85, 0.85, d);\n"
    "  float shA = smoothstep(38.0, -2.0, dSh) * 0.48;\n"
    "  if (mask <= 0.002 && shA <= 0.002) { gl_FragColor = vec4(0.0); return; }\n"
    "\n"
    "  /* Analytical rounded-box outward normal (2 ALU ops!) */\n"
    "  vec2 q = abs(p) - halfSize + uRadius;\n"
    "  vec2 nrm;\n"
    "  if (q.x > 0.0 || q.y > 0.0) {\n"
    "    nrm = normalize(sign(p) * max(q, 0.0) + vec2(0.0001));\n"
    "  } else {\n"
    "    nrm = (q.x > q.y) ? vec2(sign(p.x), 0.0) : vec2(0.0, sign(p.y));\n"
    "  }\n"
    "\n"
    "  vec2 baseUV = vec2(vScreen.x / uRes.x, 1.0 - vScreen.y / uRes.y);\n"
    "  float bevel = smoothstep(24.0, 0.0, -d);\n"
    "  vec2 refr = -nrm * (bevel * bevel) * vec2(0.014, 0.022);\n"
    "  vec2 disp = -nrm * bevel * vec2(0.0022, 0.0035);\n"
    "\n"
    "  /* Sample L1-cached 160x90 blurred scene with subtle rim dispersion */\n"
    "  vec3 glassCol;\n"
    "  if (bevel > 0.05) {\n"
    "    glassCol.r = texture2D(uBlurTex, clamp(baseUV + refr + disp, 0.004, 0.996)).r;\n"
    "    glassCol.g = texture2D(uBlurTex, clamp(baseUV + refr,        0.004, 0.996)).g;\n"
    "    glassCol.b = texture2D(uBlurTex, clamp(baseUV + refr - disp, 0.004, 0.996)).b;\n"
    "  } else {\n"
    "    glassCol = texture2D(uBlurTex, clamp(baseUV, 0.004, 0.996)).rgb;\n"
    "  }\n"
    "\n"
    "  /* Smoked Liquid Glass vibrance & tint */\n"
    "  float lum = dot(glassCol, vec3(0.299, 0.587, 0.114));\n"
    "  glassCol = mix(vec3(lum), glassCol, 1.24);\n"
    "  glassCol = mix(glassCol, uTint.rgb, uTint.a);\n"
    "\n"
    "  /* Sleek gliding brand-colored ambient radial aura (NO milky bubble!) */\n"
    "  float focusRimBoost = 0.0;\n"
    "  if (uGlowCol.a > 0.01) {\n"
    "    vec2 gp = (vScreen - uGlowPos) / vec2(96.0, 74.0);\n"
    "    float gdist2 = dot(gp, gp);\n"
    "    float aura = exp(-gdist2 * 1.45) * uGlowCol.a;\n"
    "    glassCol += uGlowCol.rgb * aura * 0.42;\n"
    "    /* Pure-hue edge catchlight directly aligned with focused icon */\n"
    "    float gx = (vScreen.x - uGlowPos.x) / 76.0;\n"
    "    float xAlign = exp(-(gx * gx));\n"
    "    focusRimBoost = xAlign * uGlowCol.a;\n"
    "  }\n"
    "\n"
    "  /* Subtle top inner glass reflection */\n"
    "  float topGrad = clamp(1.0 - (vScreen.y - uRect.y) / max(uRect.w, 1.0), 0.0, 1.0);\n"
    "  glassCol += vec3(1.0) * (topGrad * topGrad * topGrad) * 0.06;\n"
    "\n"
    "  /* Nyquist-safe smooth flat-topped inner rim band — zero beading on curved ends */\n"
    "  float rimInner = smoothstep(-3.0, -1.65, d);\n"
    "  float rimOuter = 1.0 - smoothstep(-0.85, 0.45, d);\n"
    "  float rimLine = rimInner * rimOuter;\n"
    "  float topLight = clamp(-nrm.y * 0.65 + 0.35, 0.0, 1.0);\n"
    "  float botBounce = clamp(nrm.y * 0.50 - 0.15, 0.0, 1.0) * 0.25;\n"
    "  vec3 baseRim = vec3(0.94, 0.96, 1.0) * (0.12 + 0.22 * topLight + botBounce * 0.12) * (1.0 - focusRimBoost * 0.80);\n"
    "  vec3 hueRim = uGlowCol.rgb * (0.78 * focusRimBoost);\n"
    "  glassCol += (baseRim + hueRim) * rimLine;\n"
    "\n"
    "  /* Exact Porter-Duff premultiplied glass OVER shadow (zero mask^2 dark fringe!) */\n"
    "  float outA = (mask + shA * (1.0 - mask)) * uAlpha;\n"
    "  gl_FragColor = vec4(glassCol * mask * uAlpha, outA);\n"
    "}\n";

/* Sleek iPhone/tvOS Liquid Glass Depth Clock shader (pure analytical SDF):
   - Mathematically smooth sub-pixel contour on all curves, diagonals & straight edges
   - Uniform, ultra-restrained frosted inner edge sheen (zero jagged/random white border!) */
static const char *CLOCK_FRAG =
    "uniform sampler2D uGlyphTex;\n"
    "uniform sampler2D uBlurTex;\n"
    "uniform AG_HIGHP vec2 uRes;\n"
    "uniform float uTime;\n"
    "uniform float uAlpha;\n"
    "uniform AG_HIGHP vec2 uTexel;\n"
    "varying AG_HIGHP vec2 vUV;\n"
    "varying AG_HIGHP vec2 vScreen;\n"
    "\n"
    "void main() {\n"
    "  /* Convert normalized SDF (onedge=128/255, scale=10/255 per atlas px) to 1080p screen px */\n"
    "  AG_HIGHP float dist = (texture2D(uGlyphTex, vUV).r - 0.50196) * 48.7815;\n"
    "  AG_HIGHP float distSh = (texture2D(uGlyphTex, vUV - vec2(0.0, uTexel.y * 4.5)).r - 0.50196) * 48.7815;\n"
    "  if (dist < -1.5 && distSh < -13.0) { gl_FragColor = vec4(0.0); return; }\n"
    "\n"
    "  float a = smoothstep(-0.75, 0.75, dist);\n"
    "  float bevel = smoothstep(3.2, 0.3, dist) * smoothstep(-0.3, 1.0, dist);\n"
    "\n"
    "  vec2 baseUV = vec2(vScreen.x / uRes.x, 1.0 - vScreen.y / uRes.y);\n"
    "  vec3 bg = texture2D(uBlurTex, clamp(baseUV, 0.004, 0.996)).rgb;\n"
    "\n"
    "  float v = clamp((vScreen.y - 110.0) / 280.0, 0.0, 1.0);\n"
    "  vec3 glassFill = mix(vec3(0.98, 0.99, 1.0), vec3(0.84, 0.90, 0.99), smoothstep(0.0, 0.55, v));\n"
    "  float fillOp = mix(0.74, 0.36, sin(v * 3.14159) * 0.85);\n"
    "  vec3 col = mix(bg * 1.28 + 0.12, glassFill, fillOp);\n"
    "\n"
    "  float sweep = smoothstep(0.65, 1.0, sin((vScreen.x * 0.0038 + vScreen.y * 0.005) - uTime * 0.38));\n"
    "  col += vec3(0.95, 0.98, 1.0) * sweep * 0.10;\n"
    "  col += vec3(0.95, 0.98, 1.0) * bevel * 0.16;\n"
    "\n"
    "  float sh = smoothstep(-12.0, 2.0, distSh);\n"
    "  float shA = sh * 0.28 * (1.0 - a);\n"
    "  float gA = a * (0.76 + 0.12 * bevel);\n"
    "  float outA = (shA + gA) * uAlpha;\n"
    "  gl_FragColor = vec4((col * gA) * uAlpha, outA);\n"
    "}\n";

/* Versatile sprite/text/fg/icon shader */
static const char *SPRITE_FRAG =
    "uniform sampler2D uTex;\n"
    "uniform vec4 uColor;\n"
    "uniform float uMode;\n"
    "uniform vec4 uGlint;\n"
    "uniform AG_HIGHP vec4 uRect;\n"
    "uniform AG_HIGHP float uRadius;\n"
    "varying AG_HIGHP vec2 vUV;\n"
    "varying AG_HIGHP vec2 vScreen;\n"
    "\n"
    "AG_HIGHP float sdRoundBox(AG_HIGHP vec2 p, AG_HIGHP vec2 b, AG_HIGHP float r) {\n"
    "  AG_HIGHP vec2 q = abs(p) - b + r;\n"
    "  return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - r;\n"
    "}\n"
    "\n"
    "void main() {\n"
    "  if (uMode < 0.5) {\n"
    "    vec4 t = texture2D(uTex, vUV);\n"
    "    float a = t.a * uColor.a;\n"
    "    gl_FragColor = vec4(t.rgb * uColor.rgb * a, a);\n"
    "  } else if (uMode < 1.5) {\n"
    "    float a = texture2D(uTex, vUV).r * uColor.a;\n"
    "    gl_FragColor = vec4(uColor.rgb * a, a);\n"
    "  } else if (uMode < 2.5) {\n"
    "    AG_HIGHP vec2 halfS = uRect.zw * 0.5;\n"
    "    AG_HIGHP float d = sdRoundBox(vScreen - (uRect.xy + halfS), halfS, uRadius);\n"
    "    float m = 1.0 - smoothstep(-0.9, 0.9, d);\n"
    "    float rim = smoothstep(-2.8, -1.5, d) * (1.0 - smoothstep(-0.8, 0.4, d)) * uGlint.x;\n"
    "    vec3 col = uColor.rgb + vec3(1.0) * rim * 0.45;\n"
    "    float a = m * uColor.a;\n"
    "    gl_FragColor = vec4(col * a, a);\n"
    "  } else if (uMode < 3.5) {\n"
    "    vec4 t = texture2D(uTex, vUV);\n"
    "    float a = t.a * uColor.a;\n"
    "    gl_FragColor = vec4(t.rgb * a, a);\n"
    "  } else {\n"
    "    vec4 t = texture2D(uTex, vUV);\n"
    "    float a = t.a * uColor.a;\n"
    "    if (a < 0.004) { gl_FragColor = vec4(0.0); return; }\n"
    "    float diag = vUV.x + vUV.y;\n"
    "    float gd = (diag - uGlint.y) * 5.0;\n"
    "    float band = exp(-(gd * gd)) * uGlint.x;\n"
    "    vec3 col = t.rgb * uColor.rgb + vec3(0.95, 0.98, 1.0) * band * 0.36;\n"
    "    gl_FragColor = vec4(col * a, a);\n"
    "  }\n"
    "}\n";

static GLuint compile_shader(GLenum type, const char *src) {
    const char *sources[2] = { GLSL_PREAMBLE, src };
    GLuint sh = glCreateShader(type);
    glShaderSource(sh, 2, sources, NULL);
    glCompileShader(sh);
    GLint ok = 0;
    glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024];
        glGetShaderInfoLog(sh, sizeof(log), NULL, log);
        fprintf(stderr, "[shaders] Compile error (%s): %s\n",
                type == GL_VERTEX_SHADER ? "VERT" : "FRAG", log);
        glDeleteShader(sh);
        return 0;
    }
    return sh;
}

static GLuint link_program(const char *vert_src, const char *frag_src) {
    GLuint vs = compile_shader(GL_VERTEX_SHADER, vert_src);
    if (!vs) return 0;
    GLuint fs = compile_shader(GL_FRAGMENT_SHADER, frag_src);
    if (!fs) { glDeleteShader(vs); return 0; }
    GLuint prog = glCreateProgram();
    glAttachShader(prog, vs);
    glAttachShader(prog, fs);
    glBindAttribLocation(prog, 0, "aUnit");
    glLinkProgram(prog);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint ok = 0;
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[1024];
        glGetProgramInfoLog(prog, sizeof(log), NULL, log);
        fprintf(stderr, "[shaders] Link error: %s\n", log);
        glDeleteProgram(prog);
        return 0;
    }
    return prog;
}

int ag_shaders_init(AGShaders *s) {
    s->scene_prog = link_program(QUAD_VERT, SCENE_FRAG);
    s->blur_down_prog = link_program(QUAD_VERT, BLUR_DOWN_FRAG);
    s->blur_up_prog = link_program(QUAD_VERT, BLUR_UP_FRAG);
    s->glass_prog = link_program(QUAD_VERT, GLASS_FRAG);
    s->clock_prog = link_program(QUAD_VERT, CLOCK_FRAG);
    s->sprite_prog = link_program(QUAD_VERT, SPRITE_FRAG);

    if (!s->scene_prog || !s->blur_down_prog || !s->blur_up_prog ||
        !s->glass_prog || !s->clock_prog || !s->sprite_prog) {
        return 0;
    }

    s->scene_pos_rect = glGetUniformLocation(s->scene_prog, "uPosRect");
    s->scene_uv_rect = glGetUniformLocation(s->scene_prog, "uUVRect");
    s->scene_tex_a = glGetUniformLocation(s->scene_prog, "uTexA");
    s->scene_tex_b = glGetUniformLocation(s->scene_prog, "uTexB");
    s->scene_aura = glGetUniformLocation(s->scene_prog, "uAura");
    s->scene_blend = glGetUniformLocation(s->scene_prog, "uBlend");
    s->scene_time = glGetUniformLocation(s->scene_prog, "uTime");
    s->scene_zoom = glGetUniformLocation(s->scene_prog, "uZoom");
    s->scene_parallax = glGetUniformLocation(s->scene_prog, "uParallax");
    s->scene_type = glGetUniformLocation(s->scene_prog, "uType");
    s->scene_intro = glGetUniformLocation(s->scene_prog, "uIntro");
    s->scene_vig = glGetUniformLocation(s->scene_prog, "uVig");

    s->bdown_pos_rect = glGetUniformLocation(s->blur_down_prog, "uPosRect");
    s->bdown_uv_rect = glGetUniformLocation(s->blur_down_prog, "uUVRect");
    s->bdown_tex = glGetUniformLocation(s->blur_down_prog, "uTex");
    s->bdown_halfpixel = glGetUniformLocation(s->blur_down_prog, "uHalfPixel");
    s->bdown_offset = glGetUniformLocation(s->blur_down_prog, "uOffset");

    s->bup_pos_rect = glGetUniformLocation(s->blur_up_prog, "uPosRect");
    s->bup_uv_rect = glGetUniformLocation(s->blur_up_prog, "uUVRect");
    s->bup_tex = glGetUniformLocation(s->blur_up_prog, "uTex");
    s->bup_halfpixel = glGetUniformLocation(s->blur_up_prog, "uHalfPixel");
    s->bup_offset = glGetUniformLocation(s->blur_up_prog, "uOffset");

    s->glass_pos_rect = glGetUniformLocation(s->glass_prog, "uPosRect");
    s->glass_uv_rect = glGetUniformLocation(s->glass_prog, "uUVRect");
    s->glass_blur_tex = glGetUniformLocation(s->glass_prog, "uBlurTex");
    s->glass_rect = glGetUniformLocation(s->glass_prog, "uRect");
    s->glass_radius = glGetUniformLocation(s->glass_prog, "uRadius");
    s->glass_res = glGetUniformLocation(s->glass_prog, "uRes");
    s->glass_time = glGetUniformLocation(s->glass_prog, "uTime");
    s->glass_alpha = glGetUniformLocation(s->glass_prog, "uAlpha");
    s->glass_tint = glGetUniformLocation(s->glass_prog, "uTint");
    s->glass_glow_pos = glGetUniformLocation(s->glass_prog, "uGlowPos");
    s->glass_glow_col = glGetUniformLocation(s->glass_prog, "uGlowCol");

    s->clock_pos_rect = glGetUniformLocation(s->clock_prog, "uPosRect");
    s->clock_uv_rect = glGetUniformLocation(s->clock_prog, "uUVRect");
    s->clock_glyph_tex = glGetUniformLocation(s->clock_prog, "uGlyphTex");
    s->clock_blur_tex = glGetUniformLocation(s->clock_prog, "uBlurTex");
    s->clock_res = glGetUniformLocation(s->clock_prog, "uRes");
    s->clock_time = glGetUniformLocation(s->clock_prog, "uTime");
    s->clock_alpha = glGetUniformLocation(s->clock_prog, "uAlpha");
    s->clock_texel = glGetUniformLocation(s->clock_prog, "uTexel");

    s->sprite_pos_rect = glGetUniformLocation(s->sprite_prog, "uPosRect");
    s->sprite_uv_rect = glGetUniformLocation(s->sprite_prog, "uUVRect");
    s->sprite_tex = glGetUniformLocation(s->sprite_prog, "uTex");
    s->sprite_color = glGetUniformLocation(s->sprite_prog, "uColor");
    s->sprite_mode = glGetUniformLocation(s->sprite_prog, "uMode");
    s->sprite_glint = glGetUniformLocation(s->sprite_prog, "uGlint");
    s->sprite_rect = glGetUniformLocation(s->sprite_prog, "uRect");
    s->sprite_radius = glGetUniformLocation(s->sprite_prog, "uRadius");

    return 1;
}

void ag_shaders_destroy(AGShaders *s) {
    if (s->scene_prog) glDeleteProgram(s->scene_prog);
    if (s->blur_down_prog) glDeleteProgram(s->blur_down_prog);
    if (s->blur_up_prog) glDeleteProgram(s->blur_up_prog);
    if (s->glass_prog) glDeleteProgram(s->glass_prog);
    if (s->clock_prog) glDeleteProgram(s->clock_prog);
    if (s->sprite_prog) glDeleteProgram(s->sprite_prog);
}
