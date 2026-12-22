#include "gl_common.h"
#include "luna.h"
#include "renderer.h"
#include "state.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static void activate_vault_item(AGState *st, int idx) {
    if (idx == 0) {
        st->mode = AG_MODE_MANAGE;
        st->manage_focus = 0;
    } else if (idx == 1) {
        st->mode = AG_MODE_HOME;
    } else {
        int vi = idx - 2;
        if (vi >= 0 && vi < st->vault_count) {
            int ci = ag_state_catalog_index_by_key(st->vault_keys[vi]);
            if (ci >= 0) {
                const AGCatalogApp *app = &AG_CATALOG[ci];
                ag_luna_launch_app(st, app->name, app->ids, app->id_count);
            }
        }
    }
}

static void activate_manage_item(AGState *st, int idx) {
    if (idx == 0) {
        st->mode = AG_MODE_VAULT;
        st->vault_focus = 0;
    } else {
        int ci = idx - 1;
        if (ci >= 0 && ci < AG_CATALOG_COUNT) {
            ag_state_toggle_pin(st, AG_CATALOG[ci].key);
        }
    }
}

static void handle_keydown(AGState *st, SDL_Keycode sym, SDL_Scancode sc) {
    /* webOS Back / Escape */
    int is_back = (sym == SDLK_ESCAPE || sym == SDLK_AC_BACK || (int)sym == 461 || (int)sc == 461);
    int is_yellow = ((int)sym == 405 || sym == SDLK_y);
    int is_ch_up = ((int)sym == 427 || sym == SDLK_PAGEUP);
    int is_ch_dn = ((int)sym == 428 || sym == SDLK_PAGEDOWN);

    if (st->mode == AG_MODE_MANAGE) {
        int total = 1 + AG_CATALOG_COUNT;
        if (is_back) {
            st->mode = AG_MODE_VAULT;
            st->vault_focus = 0;
        } else if (sym == SDLK_RIGHT) {
            st->manage_focus = (st->manage_focus + 1) % total;
        } else if (sym == SDLK_LEFT) {
            st->manage_focus = (st->manage_focus - 1 + total) % total;
        } else if (sym == SDLK_DOWN) {
            if (st->manage_focus == 0) st->manage_focus = 1;
            else if (st->manage_focus + 4 < total) st->manage_focus += 4;
        } else if (sym == SDLK_UP) {
            if (st->manage_focus <= 4) st->manage_focus = 0;
            else st->manage_focus -= 4;
        } else if (sym == SDLK_RETURN || sym == SDLK_KP_ENTER || sym == SDLK_SPACE) {
            activate_manage_item(st, st->manage_focus);
        }
        return;
    }

    if (st->mode == AG_MODE_VAULT) {
        int total = 2 + st->vault_count;
        if (is_back || is_yellow) {
            st->mode = AG_MODE_HOME;
        } else if (sym == SDLK_RIGHT) {
            st->vault_focus = (st->vault_focus + 1) % total;
        } else if (sym == SDLK_LEFT) {
            st->vault_focus = (st->vault_focus - 1 + total) % total;
        } else if (sym == SDLK_DOWN) {
            if (st->vault_focus < 2 && st->vault_count > 0) st->vault_focus = 2;
            else if (st->vault_focus >= 2 && st->vault_focus + 4 < total) st->vault_focus += 4;
        } else if (sym == SDLK_UP) {
            if (st->vault_focus >= 6) st->vault_focus -= 4;
            else st->vault_focus = 0;
        } else if (sym == SDLK_RETURN || sym == SDLK_KP_ENTER || sym == SDLK_SPACE) {
            activate_vault_item(st, st->vault_focus);
        }
        return;
    }

    /* Home mode */
    if (sym == SDLK_RIGHT) {
        ag_state_set_focus(st, st->focus_index + 1);
    } else if (sym == SDLK_LEFT) {
        ag_state_set_focus(st, st->focus_index - 1);
    } else if (sym == SDLK_UP || is_ch_up) {
        ag_state_set_scene(st, st->current_scene + 1, 1);
    } else if (is_ch_dn) {
        ag_state_set_scene(st, st->current_scene - 1, 1);
    } else if (sym == SDLK_DOWN || is_yellow) {
        st->mode = AG_MODE_VAULT;
        st->vault_focus = (st->vault_count > 0) ? 2 : 0;
    } else if (sym == SDLK_RETURN || sym == SDLK_KP_ENTER || sym == SDLK_SPACE) {
        ag_state_trigger_launch(st, st->focus_index);
        const AGCoreApp *app = &AG_CORE_APPS[st->focus_index];
        ag_luna_launch_app(st, app->name, app->ids, app->id_count);
    } else if (is_back) {
        st->quit = 1;
    }
}

static void run_screenshot_suite(AGRenderer *r, AGState *st, SDL_Window *win, const char *out_dir) {
    mkdir(out_dir, 0755);
    int frames = 0;
    Uint64 freq = SDL_GetPerformanceFrequency();
    Uint64 t_total = 0;

    /* Disable vsync during automated benchmark to measure true GPU+CPU frame time */
    SDL_GL_SetSwapInterval(0);

    /* Helper lambda via macro */
    #define STEP_N(count, dt_val) do { \
        for (int _i = 0; _i < (count); _i++) { \
            ag_state_update(st, (dt_val)); \
            Uint64 _t0 = SDL_GetPerformanceCounter(); \
            ag_renderer_render(r, st); \
            glFinish(); \
            t_total += SDL_GetPerformanceCounter() - _t0; \
            SDL_GL_SwapWindow(win); \
            frames++; \
        } \
    } while (0)

    char path[768];

    /* Shot 1: Icelandic Cliffs (after intro finishes) */
    st->mode = AG_MODE_HOME;
    st->current_scene = 0;
    st->prev_scene = 0;
    st->scene_blend = 1.0f;
    st->scene_transitioning = 0;
    st->clock_top.val = st->clock_top.target = AG_SCENES[0].clock_top;
    ag_renderer_force_load_scene(r, 0);
    ag_state_set_focus(st, 0);
    st->intro_active = 0;
    st->idle_timer = 0.0f;
    st->dock_dim.val = st->dock_dim.target = 1.0f;
    ag_state_show_pill(st);
    STEP_N(45, 0.016f);
    snprintf(path, sizeof(path), "%s/shot_01_iceland.png", out_dir);
    ag_renderer_save_png(r, path);

    /* Shot 2: Lofoten Aurora + Stremio focused */
    ag_renderer_force_load_scene(r, 7);
    ag_state_set_scene(st, 7, 1);
    st->scene_blend = 1.0f;
    st->scene_transitioning = 0;
    st->clock_top.val = st->clock_top.target = AG_SCENES[7].clock_top;
    ag_state_set_focus(st, 1);
    STEP_N(40, 0.016f);
    snprintf(path, sizeof(path), "%s/shot_02_aurora_stremio.png", out_dir);
    ag_renderer_save_png(r, path);

    /* Shot 3: Orbital Horizon (Earth depth clock!) + Netflix focused */
    ag_renderer_force_load_scene(r, 3);
    ag_state_set_scene(st, 3, 1);
    st->scene_blend = 1.0f;
    st->scene_transitioning = 0;
    st->clock_top.val = st->clock_top.target = AG_SCENES[3].clock_top;
    ag_state_set_focus(st, 3);
    STEP_N(40, 0.016f);
    snprintf(path, sizeof(path), "%s/shot_03_earth_netflix.png", out_dir);
    ag_renderer_save_png(r, path);

    /* Shot 4: More Apps Vault Glass Drawer */
    st->mode = AG_MODE_VAULT;
    st->vault_focus = 2;
    STEP_N(35, 0.016f);
    snprintf(path, sizeof(path), "%s/shot_04_vault.png", out_dir);
    ag_renderer_save_png(r, path);

    /* Shot 5: + Add / Edit Catalog Glass Modal */
    st->mode = AG_MODE_MANAGE;
    st->manage_focus = 4;
    STEP_N(35, 0.016f);
    snprintf(path, sizeof(path), "%s/shot_05_manage.png", out_dir);
    ag_renderer_save_png(r, path);

    #undef STEP_N

    double avg_ms = ((double)t_total / (double)freq) * 1000.0 / (double)frames;
    printf("[bench] Rendered %d frames (unthrottled + glFinish) | avg GPU+CPU: %.2f ms/frame (%.1f FPS)\n",
           frames, avg_ms, avg_ms > 0.001 ? 1000.0 / avg_ms : 0.0);

    /* Low-FPS spring stability stress test */
    {
        AGState sst;
        ag_state_init(&sst);
        static const float dts[5] = { 0.016f, 0.05f, 0.10f, 0.25f, 1.0f };
        for (int s = 0; s < 50; s++) {
            ag_state_set_focus(&sst, s % AG_CORE_COUNT);
            float dt = dts[s % 5];
            for (int k = 0; k < 5; k++) {
                ag_state_update(&sst, dt);
                if (!isfinite(sst.glow_x.val) || !isfinite(sst.glow_x.vel) ||
                    sst.glow_x.val < AG_DOCK_X || sst.glow_x.val > AG_DOCK_X + AG_DOCK_W) {
                    fprintf(stderr, "[stress] FAIL: glow_x=%.4f vel=%.4f at s=%d dt=%.3f\n",
                            sst.glow_x.val, sst.glow_x.vel, s, dt);
                    exit(2);
                }
                for (int i = 0; i < AG_CORE_COUNT; i++) {
                    if (!isfinite(sst.tile_scale[i].val) || !isfinite(sst.tile_scale[i].vel) ||
                        sst.tile_scale[i].val < 0.95f || sst.tile_scale[i].val > 1.20f) {
                        fprintf(stderr, "[stress] FAIL: tile_scale[%d]=%.4f vel=%.4f at s=%d dt=%.3f\n",
                                i, sst.tile_scale[i].val, sst.tile_scale[i].vel, s, dt);
                        exit(2);
                    }
                    if (!isfinite(sst.tile_lift[i].val) || !isfinite(sst.tile_lift[i].vel)) {
                        fprintf(stderr, "[stress] FAIL: tile_lift[%d] non-finite at s=%d dt=%.3f\n",
                                i, s, dt);
                        exit(2);
                    }
                }
                if (!isfinite(sst.clock_depth_x.val) || !isfinite(sst.clock_depth_x.vel) ||
                    sst.clock_depth_x.val < -30.0f || sst.clock_depth_x.val > 30.0f) {
                    fprintf(stderr, "[stress] FAIL: clock_depth_x=%.4f at s=%d dt=%.3f\n",
                            sst.clock_depth_x.val, s, dt);
                    exit(2);
                }
                if (!isfinite(sst.dock_dim.val) || sst.dock_dim.val < 0.0f || sst.dock_dim.val > 1.05f) {
                    fprintf(stderr, "[stress] FAIL: dock_dim=%.4f at s=%d dt=%.3f\n",
                            sst.dock_dim.val, s, dt);
                    exit(2);
                }
            }
        }
        printf("[stress] PASS: 50 focus switches x 5 steps across dt={0.016,0.05,0.10,0.25,1.0}\n");
    }
}

int main(int argc, char **argv) {
    const char *shot_dir = NULL;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--test-screenshots") == 0 && i + 1 < argc) {
            shot_dir = argv[++i];
        }
    }

#ifndef __APPLE__
    SDL_SetHint("SDL_WEBOS_ACCESS_POLICY_KEYS_BACK", "true");
    SDL_SetHint("SDL_WEBOS_ACCESS_POLICY_KEYS_EXIT", "true");
#endif

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER | SDL_INIT_EVENTS) != 0) {
        fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }

#ifdef __APPLE__
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
    int req_w = 1280, req_h = 720;
    Uint32 win_flags = SDL_WINDOW_OPENGL | SDL_WINDOW_ALLOW_HIGHDPI | (shot_dir ? SDL_WINDOW_SHOWN : SDL_WINDOW_RESIZABLE);
#else
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    int req_w = 1920, req_h = 1080;
    Uint32 win_flags = SDL_WINDOW_OPENGL | SDL_WINDOW_FULLSCREEN;
#endif
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 8);
    /* All UI edges use analytical SDF AA + trilinear mipmaps + 2x supersampled fonts,
       so skip 4x hardware MSAA (which wastes 4x 4K bandwidth with zero 2D quad benefit) */
    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 0);
    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, 0);

    SDL_Window *win = SDL_CreateWindow("Aerial Glass",
                                       SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                       req_w, req_h, win_flags);
    if (!win) {
        fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }

    SDL_GLContext ctx = SDL_GL_CreateContext(win);
    if (!ctx) {
        fprintf(stderr, "SDL_GL_CreateContext failed: %s\n", SDL_GetError());
        SDL_DestroyWindow(win);
        SDL_Quit();
        return 1;
    }
    SDL_GL_SetSwapInterval(1);

    int dw = 0, dh = 0;
    SDL_GL_GetDrawableSize(win, &dw, &dh);
    fprintf(stderr, "[aerialglass] Requested %dx%d, drawable %dx%d\n", req_w, req_h, dw, dh);

    char base_dir[512] = ".";
    char *bp = SDL_GetBasePath();
    if (bp) {
        snprintf(base_dir, sizeof(base_dir), "%s", bp);
        size_t blen = strlen(base_dir);
        if (blen > 0 && base_dir[blen - 1] == '/') base_dir[blen - 1] = '\0';
        SDL_free(bp);
    }
#ifdef __APPLE__
    /* Allow running build/aerialglass-mac directly from repo root */
    char test_asset[600];
    snprintf(test_asset, sizeof(test_asset), "%s/assets/bg_iceland.jpg", base_dir);
    FILE *tf = fopen(test_asset, "rb");
    if (!tf) {
        snprintf(base_dir, sizeof(base_dir), ".");
    } else {
        fclose(tf);
    }
#endif

    ag_luna_init();

    AGState st;
    ag_state_init(&st);

    AGRenderer renderer;
    if (!ag_renderer_init(&renderer, dw, dh, base_dir, st.current_scene)) {
        fprintf(stderr, "Renderer init failed\n");
        SDL_GL_DeleteContext(ctx);
        SDL_DestroyWindow(win);
        SDL_Quit();
        return 1;
    }

    if (shot_dir) {
        run_screenshot_suite(&renderer, &st, win, shot_dir);
        if (st.config_dirty) {
        ag_state_save(&st);
        st.config_dirty = 0;
    }
    ag_renderer_destroy(&renderer);
        ag_luna_shutdown();
        SDL_GL_DeleteContext(ctx);
        SDL_DestroyWindow(win);
        SDL_Quit();
        return 0;
    }

    Uint64 freq = SDL_GetPerformanceFrequency();
    Uint64 prev_t = SDL_GetPerformanceCounter();
    Uint32 inactive_at = 0;
    int win_w = req_w, win_h = req_h;

    /* Lightweight 1Hz live telemetry log (max 60 lines in /tmp tmpfs) */
    char perf_path[256];
    snprintf(perf_path, sizeof(perf_path), "/tmp/aerialglass_perf.log");
    FILE *pf = fopen(perf_path, "w");
    if (!pf) {
        const char *home = getenv("HOME");
        if (home && home[0]) {
            snprintf(perf_path, sizeof(perf_path), "%s/.aerialglass_perf.log", home);
            pf = fopen(perf_path, "w");
        }
    }
    if (pf) {
        const char *gv = (const char *)glGetString(GL_VENDOR);
        const char *gr = (const char *)glGetString(GL_RENDERER);
        const char *gver = (const char *)glGetString(GL_VERSION);
        int rr = 0;
#ifndef __APPLE__
        if (!SDL_webOSGetRefreshRate(&rr)) rr = 0;
#endif
        fprintf(pf, "[perf] init v3.4.5 req=%dx%d draw=%dx%d hz=%d vendor=%s renderer=%s gl=%s\n",
                req_w, req_h, dw, dh, rr,
                gv ? gv : "?", gr ? gr : "?", gver ? gver : "?");
        fclose(pf);
    }

    int p_frames = 0, p_lines = 0;
    double p_dt_sum = 0.0, p_render_sum = 0.0, p_min_dt = 9999.0, p_max_dt = 0.0;
    double p_elapsed = 0.0;

    while (!st.quit) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            switch (ev.type) {
                case SDL_QUIT:
                    st.quit = 1;
                    break;
                case SDL_APP_WILLENTERBACKGROUND:
                case SDL_WINDOWEVENT_HIDDEN:
                    if (st.config_dirty) {
                        ag_state_save(&st);
                        st.config_dirty = 0;
                    }
                    inactive_at = SDL_GetTicks();
                    break;
                case SDL_APP_WILLENTERFOREGROUND:
                    if (inactive_at && SDL_GetTicks() - inactive_at > 300) {
                        ag_state_trigger_intro(&st);
                    }
                    inactive_at = 0;
                    break;
                case SDL_WINDOWEVENT:
                    if (ev.window.event == SDL_WINDOWEVENT_RESIZED ||
                        ev.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
                        SDL_GetWindowSize(win, &win_w, &win_h);
                        SDL_GL_GetDrawableSize(win, &dw, &dh);
                        ag_renderer_resize(&renderer, dw, dh);
                    } else if (ev.window.event == SDL_WINDOWEVENT_FOCUS_LOST ||
                               ev.window.event == SDL_WINDOWEVENT_HIDDEN) {
                        if (!inactive_at) inactive_at = SDL_GetTicks();
                    } else if (ev.window.event == SDL_WINDOWEVENT_FOCUS_GAINED) {
                        if (inactive_at && SDL_GetTicks() - inactive_at > 300) {
                            ag_state_trigger_intro(&st);
                        }
                        inactive_at = 0;
                    }
                    break;
                case SDL_KEYDOWN:
                    ag_state_wake(&st);
                    handle_keydown(&st, ev.key.keysym.sym, ev.key.keysym.scancode);
                    break;
                case SDL_MOUSEMOTION: {
                    ag_state_wake(&st);
                    float vx = ((float)ev.motion.x / (float)(win_w > 0 ? win_w : 1)) * 1920.0f;
                    float vy = ((float)ev.motion.y / (float)(win_h > 0 ? win_h : 1)) * 1080.0f;
                    if (st.mode == AG_MODE_HOME) {
                        int h = ag_renderer_hit_dock(vx, vy);
                        if (h >= 0 && h != st.focus_index) ag_state_set_focus(&st, h);
                    } else if (st.mode == AG_MODE_VAULT) {
                        int h = ag_renderer_hit_vault(&st, vx, vy);
                        if (h >= 0) st.vault_focus = h;
                    } else if (st.mode == AG_MODE_MANAGE) {
                        int h = ag_renderer_hit_manage(vx, vy);
                        if (h >= 0) st.manage_focus = h;
                    }
                    break;
                }
                case SDL_MOUSEBUTTONDOWN:
                    if (ev.button.button == SDL_BUTTON_LEFT) {
                        ag_state_wake(&st);
                        float vx = ((float)ev.button.x / (float)(win_w > 0 ? win_w : 1)) * 1920.0f;
                        float vy = ((float)ev.button.y / (float)(win_h > 0 ? win_h : 1)) * 1080.0f;
                        if (st.mode == AG_MODE_HOME) {
                            int h = ag_renderer_hit_dock(vx, vy);
                            if (h >= 0) {
                                ag_state_set_focus(&st, h);
                                ag_state_trigger_launch(&st, h);
                                const AGCoreApp *app = &AG_CORE_APPS[h];
                                ag_luna_launch_app(&st, app->name, app->ids, app->id_count);
                            }
                        } else if (st.mode == AG_MODE_VAULT) {
                            int h = ag_renderer_hit_vault(&st, vx, vy);
                            if (h >= 0) activate_vault_item(&st, h);
                        } else if (st.mode == AG_MODE_MANAGE) {
                            int h = ag_renderer_hit_manage(vx, vy);
                            if (h >= 0) activate_manage_item(&st, h);
                        }
                    }
                    break;
                default:
                    break;
            }
        }

        Uint64 now_t = SDL_GetPerformanceCounter();
        double dt_d = (double)(now_t - prev_t) / (double)freq;
        float dt = (float)dt_d;
        prev_t = now_t;

        Uint64 t_r0 = SDL_GetPerformanceCounter();
        ag_state_update(&st, dt);
        ag_renderer_render(&renderer, &st);
        Uint64 t_r1 = SDL_GetPerformanceCounter();
        double render_ms = ((double)(t_r1 - t_r0) / (double)freq) * 1000.0;
        SDL_GL_SwapWindow(win);

        if (p_lines < 60 && dt_d > 0.0001 && dt_d < 5.0) {
            double dt_ms = dt_d * 1000.0;
            p_frames++;
            p_dt_sum += dt_d;
            p_render_sum += render_ms;
            if (dt_ms < p_min_dt) p_min_dt = dt_ms;
            if (dt_ms > p_max_dt) p_max_dt = dt_ms;
            if (p_dt_sum >= 1.0) {
                p_elapsed += p_dt_sum;
                double avg_ms = (p_dt_sum / (double)p_frames) * 1000.0;
                double fps = (double)p_frames / p_dt_sum;
                double avg_r = p_render_sum / (double)p_frames;
                FILE *apf = fopen(perf_path, "a");
                if (apf) {
                    fprintf(apf, "[perf] t=%.1fs fps=%.1f avg=%.2fms min=%.2fms max=%.2fms render=%.2fms scene=%d intro=%d\n",
                            p_elapsed, fps, avg_ms, p_min_dt, p_max_dt, avg_r, st.current_scene, st.intro_active);
                    fclose(apf);
                }
                p_lines++;
                p_frames = 0;
                p_dt_sum = 0.0;
                p_render_sum = 0.0;
                p_min_dt = 9999.0;
                p_max_dt = 0.0;
            }
        }
    }

    if (st.config_dirty) {
        ag_state_save(&st);
        st.config_dirty = 0;
    }
    ag_renderer_destroy(&renderer);
    ag_luna_shutdown();
    SDL_GL_DeleteContext(ctx);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}
