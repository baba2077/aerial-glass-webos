#include "state.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

const AGScene AG_SCENES[AG_SCENE_COUNT] = {
    { "assets/bg_iceland.jpg",   "assets/fg_iceland.png",   "Icelandic Cliffs", 145.0f, 165.0f },
    { "assets/bg_fuji.jpg",      "assets/fg_fuji.png",      "Fuji Reflection",  165.0f, 185.0f },
    { "assets/bg_tokyo.jpg",     "assets/fg_tokyo.png",     "Tokyo Twilight",   145.0f, 165.0f },
    { "assets/bg_earth.jpg",     "assets/fg_earth.png",     "Orbital Horizon",  318.0f, 338.0f },
    { "assets/bg_dolomites.jpg", "assets/fg_dolomites.png", "Dolomites Dusk",   125.0f, 145.0f },
    { "assets/bg_nyc.jpg",       "assets/fg_nyc.png",       "Manhattan Dusk",   175.0f, 195.0f },
    { "assets/bg_monument.jpg",  "assets/fg_monument.png",  "Monument Valley",  365.0f, 385.0f },
    { "assets/bg_aurora.jpg",    "assets/fg_aurora.png",    "Lofoten Aurora",   175.0f, 195.0f },
};

const AGCoreApp AG_CORE_APPS[AG_CORE_COUNT] = {
    { "YouTube",  "",       "assets/icon_youtube.png",  1.00f, 0.17f, 0.31f, 82.0f, { "youtube.leanback.v4", NULL }, 1 },
    { "Stremio",  "",       "assets/icon_stremio.png",  0.60f, 0.46f, 1.00f, 74.0f, { "tv.stremioorigin.app", NULL }, 1 },
    { "PS5",      "HDMI 1", "assets/icon_ps5.png",      0.43f, 0.69f, 1.00f, 82.0f, { "com.webos.app.hdmi1", NULL }, 1 },
    { "Netflix",  "",       "assets/icon_netflix.png",  0.92f, 0.06f, 0.10f, 74.0f, { "netflix", NULL }, 1 },
    { "Settings", "",       "assets/icon_settings.png", 0.88f, 0.93f, 1.00f, 74.0f, { "com.palm.app.settings", "com.webos.app.settings" }, 2 },
};

const AGCatalogApp AG_CATALOG[AG_CATALOG_COUNT] = {
    { "stremio_official", "Stremio",        "Official",   "ST",  0.48f, 0.34f, 0.96f, { "io.strem.tv", "com.stremio.app" }, 2 },
    { "better_stremio",   "Better Stremio", "Streaming",  "BS",  0.48f, 0.34f, 0.96f, { "io.github.betterstremio.origin" }, 1 },
    { "hdmi2",          "HDMI 2",         "Input",      "H2",  0.11f, 0.39f, 0.86f, { "com.webos.app.hdmi2" }, 1 },
    { "hdmi3",     "HDMI 3",         "Input",      "H3",  0.11f, 0.39f, 0.86f, { "com.webos.app.hdmi3" }, 1 },
    { "hdmi4",     "HDMI 4",         "Input",      "H4",  0.11f, 0.39f, 0.86f, { "com.webos.app.hdmi4" }, 1 },
    { "lg_store",  "LG Store",       "Apps",       "LG",  0.65f, 0.00f, 0.20f, { "com.webos.app.discovery" }, 1 },
    { "dev_mode",  "Developer Mode", "System",     "DEV", 0.24f, 0.31f, 0.41f, { "com.palmdts.devmode" }, 1 },
    { "media",     "Media Player",   "USB / DLNA", "MP",  0.18f, 0.49f, 0.43f, { "com.webos.app.photovideo", "com.webos.app.mediadiscovery" }, 2 },
    { "browser",   "Web Browser",    "Internet",   "WWW", 0.16f, 0.41f, 0.61f, { "com.webos.app.browser" }, 1 },
    { "prime",     "Prime Video",    "Streaming",  "PV",  0.00f, 0.45f, 0.69f, { "amazon" }, 1 },
    { "disney",    "Disney+",        "Streaming",  "D+",  0.07f, 0.24f, 0.81f, { "com.disney.disneyplus-prod" }, 1 },
    { "appletv",   "Apple TV",       "Streaming",  "TV",  0.18f, 0.20f, 0.24f, { "com.apple.appletv" }, 1 },
    { "plex",      "Plex",           "Media",      "PLX", 0.70f, 0.45f, 0.00f, { "cdp-30", "plex" }, 2 },
    { "jellyfin",  "Jellyfin",       "Media",      "JF",  0.37f, 0.26f, 0.66f, { "org.jellyfin.webos" }, 1 },
    { "twitch",    "Twitch",         "Live",       "TW",  0.39f, 0.25f, 0.65f, { "tv.twitch.tv.starshot.lg", "com.twitch.webos.app", "twitch" }, 3 },
    { "spotify",   "Spotify",        "Music",      "SP",  0.09f, 0.56f, 0.26f, { "spotify-beehive", "spotify" }, 2 },
    { "moonlight", "Moonlight",      "PC Stream",  "ML",  0.23f, 0.35f, 0.60f, { "com.limelight.webos", "org.moonlight-stream.webos" }, 2 },
    { "kodi",      "Kodi",           "Media",      "KD",  0.07f, 0.45f, 0.61f, { "org.xbmc.kodi" }, 1 },
};

static const char *DAYS[7] = {
    "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"
};
static const char *MONTHS[12] = {
    "January", "February", "March", "April", "May", "June",
    "July", "August", "September", "October", "November", "December"
};

static void spring_step(AGSpring *s, float omega, float dt) {
    if (!isfinite(s->val) || !isfinite(s->vel)) {
        s->val = s->target;
        s->vel = 0.0f;
        return;
    }
    float x = s->val - s->target;
    float e = expf(-omega * dt);
    float v_plus_wx = s->vel + omega * x;
    float new_x = (x + v_plus_wx * dt) * e;
    s->vel = (s->vel - omega * v_plus_wx * dt) * e;
    s->val = s->target + new_x;
    if (fabsf(s->target - s->val) < 0.0005f && fabsf(s->vel) < 0.001f) {
        s->val = s->target;
        s->vel = 0.0f;
    }
}

static void spring_init(AGSpring *s, float v) {
    s->val = v;
    s->target = v;
    s->vel = 0.0f;
}

static void config_path(char *out, size_t sz) {
    const char *home = getenv("HOME");
    if (home && home[0]) {
        snprintf(out, sz, "%s/.aerialglass_c.cfg", home);
    } else {
        snprintf(out, sz, "/tmp/.aerialglass_c.cfg");
    }
}

void ag_state_update_clock(AGState *st) {
    time_t now = time(NULL);
    struct tm *t = localtime(&now);
    if (!t) return;
    if (t->tm_min != st->last_minute) {
        int h = t->tm_hour % 12;
        if (h == 0) h = 12;
        char next_str[16];
        snprintf(next_str, sizeof(next_str), "%d:%02d", h, t->tm_min);
        if (st->last_minute == -1) {
            snprintf(st->time_str, sizeof(st->time_str), "%s", next_str);
            snprintf(st->prev_time_str, sizeof(st->prev_time_str), "%s", next_str);
            for (int i = 0; i < 8; i++) st->digit_morph[i] = 1.0f;
        } else {
            int plen = (int)strlen(st->time_str);
            int nlen = (int)strlen(next_str);
            int max_len = (plen > nlen) ? plen : nlen;
            if (max_len > 7) max_len = 7;
            char pbuf[16], nbuf[16];
            for (int i = 0; i < max_len; i++) {
                int pi = i - (max_len - plen);
                int ni = i - (max_len - nlen);
                pbuf[i] = (pi >= 0) ? st->time_str[pi] : ' ';
                nbuf[i] = (ni >= 0) ? next_str[ni] : ' ';
                st->digit_morph[i] = (pbuf[i] != nbuf[i]) ? 0.0f : 1.0f;
            }
            pbuf[max_len] = '\0';
            nbuf[max_len] = '\0';
            for (int i = max_len; i < 8; i++) st->digit_morph[i] = 1.0f;
            memcpy(st->prev_time_str, pbuf, (size_t)max_len + 1);
            memcpy(st->time_str, nbuf, (size_t)max_len + 1);
        }
        st->last_minute = t->tm_min;
    }
    if (t->tm_yday != st->last_day) {
        snprintf(st->date_str, sizeof(st->date_str), "%s, %s %d",
                 DAYS[t->tm_wday % 7], MONTHS[t->tm_mon % 12], t->tm_mday);
        st->last_day = t->tm_yday;
    }
}

void ag_state_init(AGState *st) {
    memset(st, 0, sizeof(*st));
    st->mode = AG_MODE_HOME;
    st->current_scene = 0;
    st->prev_scene = 0;
    st->scene_blend = 1.0f;
    st->focus_index = 0;
    st->auto_rotate = 1;
    st->last_minute = -1;
    st->last_day = -1;

    strcpy(st->vault_keys[0], "lg_store");
    strcpy(st->vault_keys[1], "dev_mode");
    strcpy(st->vault_keys[2], "hdmi2");
    st->vault_count = 3;

    ag_state_load(st);
    ag_state_update_clock(st);

    float cx = AG_TILE_START_X + st->focus_index * (AG_TILE_W + AG_TILE_GAP) + AG_TILE_W * 0.5f;
    spring_init(&st->glow_x, cx);
    spring_init(&st->glow_r, AG_CORE_APPS[st->focus_index].glow_r);
    spring_init(&st->glow_g, AG_CORE_APPS[st->focus_index].glow_g);
    spring_init(&st->glow_b, AG_CORE_APPS[st->focus_index].glow_b);
    spring_init(&st->parallax_x, ((float)st->focus_index - ((float)(AG_CORE_COUNT - 1) * 0.5f)) * -0.0045f);
    for (int i = 0; i < AG_CORE_COUNT; i++) {
        int f = (i == st->focus_index);
        spring_init(&st->tile_scale[i], f ? 1.16f : 1.0f);
        spring_init(&st->tile_lift[i], f ? -6.0f : 0.0f);
        spring_init(&st->tile_glint[i], f ? 2.4f : 0.0f);
        spring_init(&st->label_alpha[i], f ? 1.0f : 0.0f);
    }
    spring_init(&st->clock_top, AG_SCENES[st->current_scene].clock_top);
    spring_init(&st->clock_alpha, 1.0f);
    spring_init(&st->clock_depth_x, ((float)st->focus_index - ((float)(AG_CORE_COUNT - 1) * 0.5f)) * 10.0f);
    spring_init(&st->dock_dim, 1.0f);
    st->idle_timer = 0.0f;
    st->launching = 0;
    st->launch_time = 0.0f;
    st->launch_app_idx = st->focus_index;
    spring_init(&st->vault_alpha, 0.0f);
    spring_init(&st->manage_alpha, 0.0f);
    spring_init(&st->scene_pill_alpha, 0.0f);
    spring_init(&st->toast_alpha, 0.0f);

    ag_state_trigger_intro(st);
}

void ag_state_load(AGState *st) {
    char path[256];
    config_path(path, sizeof(path));
    FILE *f = fopen(path, "r");
    if (!f) return;
    char line[256];
    while (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = '\0';
        if (strncmp(line, "scene=", 6) == 0) {
            int s = atoi(line + 6);
            if (s >= 0 && s < AG_SCENE_COUNT) {
                st->current_scene = s;
                st->prev_scene = s;
            }
        } else if (strncmp(line, "focus=", 6) == 0) {
            int fi = atoi(line + 6);
            if (fi >= 0 && fi < AG_CORE_COUNT) st->focus_index = fi;
        } else if (strncmp(line, "vault=", 6) == 0) {
            st->vault_count = 0;
            char *tok = strtok(line + 6, ",");
            while (tok && st->vault_count < AG_MAX_VAULT) {
                if (tok[0] && ag_state_catalog_index_by_key(tok) >= 0) {
                    strncpy(st->vault_keys[st->vault_count], tok, 23);
                    st->vault_keys[st->vault_count][23] = '\0';
                    st->vault_count++;
                }
                tok = strtok(NULL, ",");
            }
        }
    }
    fclose(f);
}

void ag_state_save(const AGState *st) {
    char path[256];
    config_path(path, sizeof(path));
    FILE *f = fopen(path, "w");
    if (!f) return;
    fprintf(f, "scene=%d\n", st->current_scene);
    fprintf(f, "focus=%d\n", st->focus_index);
    fprintf(f, "vault=");
    for (int i = 0; i < st->vault_count; i++) {
        fprintf(f, "%s%s", i > 0 ? "," : "", st->vault_keys[i]);
    }
    fprintf(f, "\n");
    fclose(f);
}

void ag_state_wake(AGState *st) {
    st->idle_timer = 0.0f;
    st->dock_dim.target = 1.0f;
}

void ag_state_trigger_launch(AGState *st, int app_idx) {
    ag_state_wake(st);
    st->launching = 1;
    st->launch_time = 0.0f;
    st->launch_app_idx = (app_idx >= 0 && app_idx < AG_CORE_COUNT) ? app_idx : st->focus_index;
    st->press_bounce = 1.0f;
}

void ag_state_trigger_intro(AGState *st) {
    st->intro_time = 0.0f;
    st->intro_active = 1;
    st->launching = 0;
    st->launch_time = 0.0f;
    ag_state_wake(st);
}

void ag_state_show_toast(AGState *st, const char *msg) {
    strncpy(st->toast_text, msg, sizeof(st->toast_text) - 1);
    st->toast_text[sizeof(st->toast_text) - 1] = '\0';
    st->toast_timer = 2.6f;
    st->toast_alpha.target = 1.0f;
}

void ag_state_show_pill(AGState *st) {
    st->scene_pill_timer = 3.2f;
    st->scene_pill_alpha.target = 1.0f;
}

void ag_state_set_scene(AGState *st, int index, int show_pill) {
    int next = ((index % AG_SCENE_COUNT) + AG_SCENE_COUNT) % AG_SCENE_COUNT;
    if (next == st->current_scene) {
        if (show_pill) ag_state_show_pill(st);
        return;
    }
    st->prev_scene = st->current_scene;
    st->current_scene = next;
    st->scene_blend = 0.0f;
    st->scene_transitioning = 1;
    st->clock_top.target = AG_SCENES[next].clock_top;
    st->auto_rotate_timer = 0.0f;
    if (show_pill) {
        ag_state_wake(st);
        ag_state_show_pill(st);
    }
    st->config_dirty = 1;
    st->save_timer = 1.5f;
}

void ag_state_set_focus(AGState *st, int index) {
    ag_state_wake(st);
    int next = ((index % AG_CORE_COUNT) + AG_CORE_COUNT) % AG_CORE_COUNT;
    st->focus_index = next;
    st->glow_x.target = AG_TILE_START_X + next * (AG_TILE_W + AG_TILE_GAP) + AG_TILE_W * 0.5f;
    st->glow_r.target = AG_CORE_APPS[next].glow_r;
    st->glow_g.target = AG_CORE_APPS[next].glow_g;
    st->glow_b.target = AG_CORE_APPS[next].glow_b;
    st->parallax_x.target = ((float)next - ((float)(AG_CORE_COUNT - 1) * 0.5f)) * -0.0050f;
    st->clock_depth_x.target = ((float)next - ((float)(AG_CORE_COUNT - 1) * 0.5f)) * 10.0f;
    for (int i = 0; i < AG_CORE_COUNT; i++) {
        int f = (i == next);
        st->tile_scale[i].target = f ? 1.16f : 1.0f;
        st->tile_lift[i].target = f ? -6.0f : 0.0f;
        st->label_alpha[i].target = f ? 1.0f : 0.0f;
        if (f) {
            st->tile_glint[i].val = -0.5f;
            st->tile_glint[i].target = 2.4f;
            st->tile_glint[i].vel = 0.0f;
        } else {
            st->tile_glint[i].target = 0.0f;
        }
    }
    st->config_dirty = 1;
    st->save_timer = 1.5f;
}

int ag_state_catalog_index_by_key(const char *key) {
    for (int i = 0; i < AG_CATALOG_COUNT; i++) {
        if (strcmp(AG_CATALOG[i].key, key) == 0) return i;
    }
    return -1;
}

int ag_state_is_pinned(const AGState *st, const char *key) {
    for (int i = 0; i < st->vault_count; i++) {
        if (strcmp(st->vault_keys[i], key) == 0) return 1;
    }
    return 0;
}

void ag_state_toggle_pin(AGState *st, const char *key) {
    for (int i = 0; i < st->vault_count; i++) {
        if (strcmp(st->vault_keys[i], key) == 0) {
            for (int j = i; j < st->vault_count - 1; j++) {
                strcpy(st->vault_keys[j], st->vault_keys[j + 1]);
            }
            st->vault_count--;
            st->config_dirty = 1;
            st->save_timer = 1.5f;
            return;
        }
    }
    if (st->vault_count < AG_MAX_VAULT && ag_state_catalog_index_by_key(key) >= 0) {
        strncpy(st->vault_keys[st->vault_count], key, 23);
        st->vault_keys[st->vault_count][23] = '\0';
        st->vault_count++;
        st->config_dirty = 1;
        st->save_timer = 1.5f;
    }
}

void ag_state_update(AGState *st, float dt) {
    if (dt > 0.05f) dt = 0.05f;
    if (dt < 0.001f) dt = 0.001f;

    st->time += dt;
    ag_state_update_clock(st);

    if (st->intro_active) {
        st->intro_time += dt;
        if (st->intro_time >= 1.85f) {
            st->intro_active = 0;
            ag_state_show_pill(st);
        }
    }

    if (st->scene_transitioning) {
        st->scene_blend += dt * 0.95f;
        if (st->scene_blend >= 1.0f) {
            st->scene_blend = 1.0f;
            st->scene_transitioning = 0;
        }
    }

    if (st->auto_rotate && st->mode == AG_MODE_HOME) {
        st->auto_rotate_timer += dt;
        if (st->auto_rotate_timer >= 45.0f) {
            ag_state_set_scene(st, st->current_scene + 1, 0);
        }
    }

    if (st->scene_pill_timer > 0.0f) {
        st->scene_pill_timer -= dt;
        if (st->scene_pill_timer <= 0.0f) st->scene_pill_alpha.target = 0.0f;
    }

    if (st->toast_timer > 0.0f) {
        st->toast_timer -= dt;
        if (st->toast_timer <= 0.0f) st->toast_alpha.target = 0.0f;
    }

    st->vault_alpha.target = (st->mode == AG_MODE_VAULT) ? 1.0f : 0.0f;
    st->manage_alpha.target = (st->mode == AG_MODE_MANAGE) ? 1.0f : 0.0f;

    if (st->press_bounce > 0.0f) {
        st->press_bounce -= dt * 6.0f;
        if (st->press_bounce < 0.0f) st->press_bounce = 0.0f;
    }

    for (int i = 0; i < 8; i++) {
        if (st->digit_morph[i] < 1.0f) {
            st->digit_morph[i] += dt * 2.85f;
            if (st->digit_morph[i] > 1.0f) st->digit_morph[i] = 1.0f;
        }
    }

    if (st->launching) {
        st->launch_time += dt;
        if (st->launch_time >= 1.50f) {
            st->launching = 0;
            st->launch_time = 0.0f;
        }
    }

    if (st->mode == AG_MODE_HOME && !st->intro_active && !st->launching) {
        st->idle_timer += dt;
        if (st->idle_timer >= 15.0f) {
            st->dock_dim.target = 0.62f;
        }
    } else {
        st->idle_timer = 0.0f;
        st->dock_dim.target = 1.0f;
    }

    if (st->config_dirty) {
        st->save_timer -= dt;
        if (st->save_timer <= 0.0f) {
            ag_state_save(st);
            st->config_dirty = 0;
            st->save_timer = 0.0f;
        }
    }

    /* Unconditionally stable exact critically-damped Apple TV springs */
    spring_step(&st->glow_x, 20.0f, dt);
    spring_step(&st->glow_r, 18.0f, dt);
    spring_step(&st->glow_g, 18.0f, dt);
    spring_step(&st->glow_b, 18.0f, dt);
    spring_step(&st->parallax_x, 8.0f, dt);
    float glint_k = 1.0f - expf(-2.6f * dt);
    for (int i = 0; i < AG_CORE_COUNT; i++) {
        spring_step(&st->tile_scale[i], 20.0f, dt);
        spring_step(&st->tile_lift[i], 20.0f, dt);
        spring_step(&st->label_alpha[i], 20.0f, dt);
        st->tile_glint[i].val += (st->tile_glint[i].target - st->tile_glint[i].val) * glint_k;
    }
    spring_step(&st->clock_top, 12.0f, dt);
    spring_step(&st->clock_alpha, 12.0f, dt);
    spring_step(&st->clock_depth_x, 9.0f, dt);
    spring_step(&st->dock_dim, 6.0f, dt);
    spring_step(&st->vault_alpha, 16.0f, dt);
    spring_step(&st->manage_alpha, 16.0f, dt);
    spring_step(&st->scene_pill_alpha, 14.0f, dt);
    spring_step(&st->toast_alpha, 14.0f, dt);
}
