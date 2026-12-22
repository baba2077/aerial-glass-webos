#ifndef AG_STATE_H
#define AG_STATE_H

#define AG_SCENE_COUNT 8
#define AG_CORE_COUNT 5
#define AG_CATALOG_COUNT 16
#define AG_MAX_VAULT 17

typedef struct {
    const char *bg;
    const char *fg;
    const char *title;
    float clock_top;
    float fg_top;
} AGScene;

typedef struct {
    const char *name;
    const char *sub;
    const char *icon_file;
    float glow_r, glow_g, glow_b;
    float base_icon_sz;
    const char *ids[2];
    int id_count;
} AGCoreApp;

typedef struct {
    const char *key;
    const char *name;
    const char *sub;
    const char *badge;
    float r, g, b;
    const char *ids[3];
    int id_count;
} AGCatalogApp;

typedef enum {
    AG_MODE_HOME = 0,
    AG_MODE_VAULT = 1,
    AG_MODE_MANAGE = 2
} AGMode;

typedef struct {
    float val;
    float vel;
    float target;
} AGSpring;

typedef struct {
    AGMode mode;
    int current_scene;
    int prev_scene;
    float scene_blend;       /* 0 -> 1 crossfade */
    int scene_transitioning;

    int focus_index;         /* 0..4 on dock */
    int vault_focus;         /* 0 = +Add/Edit, 1 = Close, 2..N = pinned apps */
    int manage_focus;        /* 0 = Done, 1..17 = catalog toggle */

    char vault_keys[AG_MAX_VAULT][24];
    int vault_count;

    float time;              /* monotonic animation clock */
    float auto_rotate_timer;
    int auto_rotate;

    /* Intro progress (0 -> 1) */
    float intro_time;
    int intro_active;

    /* Snappy springs */
    AGSpring glow_x;
    AGSpring glow_r;
    AGSpring glow_g;
    AGSpring glow_b;
    AGSpring parallax_x;
    AGSpring tile_scale[AG_CORE_COUNT];
    AGSpring tile_lift[AG_CORE_COUNT];
    AGSpring tile_glint[AG_CORE_COUNT];
    AGSpring label_alpha[AG_CORE_COUNT];
    AGSpring clock_top;
    AGSpring clock_alpha;
    AGSpring clock_depth_x;
    AGSpring dock_dim;
    float idle_timer;
    AGSpring vault_alpha;
    AGSpring manage_alpha;
    AGSpring scene_pill_alpha;
    float scene_pill_timer;

    /* Toast */
    char toast_text[128];
    float toast_timer;
    AGSpring toast_alpha;

    /* Clock cache + per-digit Swiss-watch morph */
    char time_str[16];
    char prev_time_str[16];
    float digit_morph[8];
    char date_str[64];
    int last_minute;
    int last_day;

    /* Launch handoff */
    int launching;
    float launch_time;
    int launch_app_idx;

    /* Press bounce */
    float press_bounce;
    int config_dirty;
    float save_timer;
    int quit;
} AGState;

extern const AGScene AG_SCENES[AG_SCENE_COUNT];
extern const AGCoreApp AG_CORE_APPS[AG_CORE_COUNT];
extern const AGCatalogApp AG_CATALOG[AG_CATALOG_COUNT];

/* Sleek v2.5.1-faithful dock geometry (1920x1080) */
#define AG_DOCK_W 808.0f
#define AG_DOCK_H 148.0f
#define AG_DOCK_X ((1920.0f - AG_DOCK_W) * 0.5f)
#define AG_DOCK_Y (1080.0f - 52.0f - AG_DOCK_H)
#define AG_TILE_W 104.0f
#define AG_TILE_GAP 44.0f
#define AG_TILE_START_X (AG_DOCK_X + (AG_DOCK_W - (AG_CORE_COUNT * AG_TILE_W + (AG_CORE_COUNT - 1) * AG_TILE_GAP)) * 0.5f)

void ag_state_init(AGState *st);
void ag_state_load(AGState *st);
void ag_state_save(const AGState *st);
void ag_state_update(AGState *st, float dt);
void ag_state_trigger_intro(AGState *st);
void ag_state_wake(AGState *st);
void ag_state_trigger_launch(AGState *st, int app_idx);
void ag_state_show_toast(AGState *st, const char *msg);
void ag_state_show_pill(AGState *st);
void ag_state_set_scene(AGState *st, int index, int show_pill);
void ag_state_set_focus(AGState *st, int index);
int ag_state_is_pinned(const AGState *st, const char *key);
void ag_state_toggle_pin(AGState *st, const char *key);
int ag_state_catalog_index_by_key(const char *key);
void ag_state_update_clock(AGState *st);

#endif /* AG_STATE_H */
