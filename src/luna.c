#include "luna.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __APPLE__

int ag_luna_init(void) {
    return 1;
}

void ag_luna_shutdown(void) {}

void ag_luna_launch_app(AGState *st, const char *display_name, const char *const *ids, int id_count) {
    if (id_count <= 0 || !ids || !ids[0]) return;
    printf("[luna-mac] Would launch %s (%s)\n", display_name, ids[0]);
    fflush(stdout);
    char msg[128];
    snprintf(msg, sizeof(msg), "Opening %s", display_name);
    ag_state_show_toast(st, msg);
}

#else

#include <dlfcn.h>
#include <sys/wait.h>
#include <unistd.h>

typedef struct LSError {
    int error_code;
    char *message;
    const char *file;
    int line;
    const char *func;
    void *padding;
} LSError;

typedef struct LSHandle LSHandle;
typedef struct LSMessage LSMessage;
typedef struct GMainLoop GMainLoop;
typedef struct GMainContext GMainContext;
typedef int (*LSFilterFunc)(LSHandle *sh, LSMessage *msg, void *ctx);

static void *g_ls_lib = NULL;
static void *g_glib_lib = NULL;
static LSHandle *g_handle = NULL;
static GMainContext *g_ctx = NULL;

static int (*fn_LSRegister)(const char *name, LSHandle **sh, LSError *err) = NULL;
static int (*fn_LSCallOneReply)(LSHandle *sh, const char *uri, const char *payload,
                                LSFilterFunc cb, void *ctx, unsigned long *token, LSError *err) = NULL;
static int (*fn_LSGmainContextAttach)(LSHandle *sh, GMainContext *ctx, LSError *err) = NULL;
static void (*fn_LSErrorInit)(LSError *err) = NULL;
static void (*fn_LSErrorFree)(LSError *err) = NULL;
static const char *(*fn_LSMessageGetPayload)(LSMessage *msg) = NULL;

static GMainContext *(*fn_g_main_context_new)(void) = NULL;
static int (*fn_g_main_context_iteration)(GMainContext *ctx, int may_block) = NULL;

static int g_reply_ok = 0;

static int on_launch_reply(LSHandle *sh, LSMessage *msg, void *ctx) {
    (void)sh; (void)ctx;
    if (fn_LSMessageGetPayload && msg) {
        const char *p = fn_LSMessageGetPayload(msg);
        if (p && strstr(p, "\"returnValue\":true")) {
            g_reply_ok = 1;
        }
    }
    return 1;
}

static int launch_via_cli(const char *app_id) {
    char payload[256];
    snprintf(payload, sizeof(payload),
             "{\"id\":\"%s\",\"subscribe\":false,\"params\":{}}", app_id);
    pid_t pid = fork();
    if (pid == 0) {
        int devnull = 0;
        (void)devnull;
        execl("/usr/bin/luna-send-pub", "luna-send-pub", "-n", "1",
              "luna://com.webos.applicationManager/launch", payload, (char *)NULL);
        _exit(127);
    }
    if (pid > 0) {
        int status = 0;
        waitpid(pid, &status, 0);
        return (WIFEXITED(status) && WEXITSTATUS(status) == 0);
    }
    return 0;
}

int ag_luna_init(void) {
    g_ls_lib = dlopen("libluna-service2.so.3", RTLD_LAZY);
    if (!g_ls_lib) g_ls_lib = dlopen("libluna-service2.so", RTLD_LAZY);
    g_glib_lib = dlopen("libglib-2.0.so.0", RTLD_LAZY);

    if (!g_ls_lib || !g_glib_lib) {
        fprintf(stderr, "[luna] dlopen unavailable; will use luna-send-pub fallback\n");
        return 0;
    }

    fn_LSRegister = dlsym(g_ls_lib, "LSRegister");
    fn_LSCallOneReply = dlsym(g_ls_lib, "LSCallOneReply");
    fn_LSGmainContextAttach = dlsym(g_ls_lib, "LSGmainContextAttach");
    fn_LSErrorInit = dlsym(g_ls_lib, "LSErrorInit");
    fn_LSErrorFree = dlsym(g_ls_lib, "LSErrorFree");
    fn_LSMessageGetPayload = dlsym(g_ls_lib, "LSMessageGetPayload");
    fn_g_main_context_new = dlsym(g_glib_lib, "g_main_context_new");
    fn_g_main_context_iteration = dlsym(g_glib_lib, "g_main_context_iteration");

    if (!fn_LSRegister || !fn_LSCallOneReply || !fn_LSErrorInit ||
        !fn_LSErrorFree || !fn_g_main_context_new || !fn_LSGmainContextAttach) {
        fprintf(stderr, "[luna] Missing LS2 symbols; using CLI fallback\n");
        return 0;
    }

    LSError err;
    fn_LSErrorInit(&err);
    if (!fn_LSRegister("com.aerialglass.home", &g_handle, &err)) {
        fprintf(stderr, "[luna] LSRegister failed: %s\n", err.message ? err.message : "unknown");
        fn_LSErrorFree(&err);
        g_handle = NULL;
        return 0;
    }
    g_ctx = fn_g_main_context_new();
    if (!fn_LSGmainContextAttach(g_handle, g_ctx, &err)) {
        fprintf(stderr, "[luna] Attach failed: %s\n", err.message ? err.message : "unknown");
        fn_LSErrorFree(&err);
        g_handle = NULL;
        return 0;
    }
    fprintf(stderr, "[luna] Registered LS2 handle for com.aerialglass.home\n");
    return 1;
}

void ag_luna_shutdown(void) {
    /* Process exit cleans up handle cleanly */
}

void ag_luna_launch_app(AGState *st, const char *display_name, const char *const *ids, int id_count) {
    if (id_count <= 0 || !ids || !ids[0]) return;

    char msg[128];
    snprintf(msg, sizeof(msg), "Opening %s", display_name);
    ag_state_show_toast(st, msg);

    for (int i = 0; i < id_count; i++) {
        const char *app_id = ids[i];
        if (!app_id || !app_id[0]) continue;

        if (g_handle && fn_LSCallOneReply && fn_LSErrorInit) {
            char payload[256];
            snprintf(payload, sizeof(payload),
                     "{\"id\":\"%s\",\"subscribe\":false,\"params\":{}}", app_id);
            LSError err;
            fn_LSErrorInit(&err);
            unsigned long token = 0;
            g_reply_ok = 0;
            if (fn_LSCallOneReply(g_handle,
                                  "luna://com.webos.applicationManager/launch",
                                  payload, on_launch_reply, NULL, &token, &err)) {
                /* Pump briefly for quick returnValue confirmation */
                if (fn_g_main_context_iteration && g_ctx) {
                    for (int k = 0; k < 20 && !g_reply_ok; k++) {
                        fn_g_main_context_iteration(g_ctx, 0);
                        usleep(5000);
                    }
                }
                if (g_reply_ok) return;
                if (i == id_count - 1) return;
            } else {
                fn_LSErrorFree(&err);
            }
        }

        if (launch_via_cli(app_id)) {
            return;
        }
    }
}

#endif
