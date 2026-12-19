// PC harness: runs the game's own scripts (menu, then the pause layer) without a device,
// frame by frame, and reports where the settings page's names live. Not part of the APK.
// usage: pcrun [frames]    (paths below point at the extracted .swf files)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "as.h"
#include "cc_host.h"
#include "ah_host.h"
#include "swf.h"
#include <stdint.h>

extern char ah_data_dir[256];
extern uint8_t cc_keys[256];

static const char *PAKS = "/home/claude/work/paks";

static void log_line(const char *line) {
    printf("log: %s\n", line);
}

static void warn(AsVm *vm, const char *msg) {
    (void)vm;
    printf("warn: %s\n", msg);
}

static Movie *loader(AsVm *vm, const char *url) {
    (void)vm;
    const char *base = strrchr(url, '/');
    base = base ? base + 1 : url;
    char path[256], err[256];
    if (!strcasecmp(base, "pause.pak")) snprintf(path, sizeof path, "%s/pause.swf", PAKS);
    else if (!strcasecmp(base, "menu.pak")) snprintf(path, sizeof path, "%s/menu.swf", PAKS);
    else return NULL;
    return swf_load(path, err, sizeof err);
}

static const char *where(AsVm *vm, AsObj *o, const char *name) {
    if (!o) return "-";
    return as_get(vm, as_objv(o), as_atom(vm, name)).t == V_OBJ ? "fn/obj" : "-";
}

static void report(AsVm *vm, int frame) {
    AsMc *ov = vm->overlay;
    AsVal ovm = ov ? as_get(vm, as_objv(&ov->obj), as_atom(vm, "main")) : as_undef();
    AsVal ovadd = ov ? as_get(vm, as_objv(&ov->obj), as_atom(vm, "f_AddGenericMenuItem")) : as_undef();
    AsVal gm = as_get(vm, as_objv(vm->global), as_atom(vm, "main"));
    AsVal ws = ov ? as_get(vm, as_objv(&ov->obj), as_atom(vm, "ws")) : as_undef();
    AsVal wsmain = ws.t == V_OBJ ? as_get(vm, ws, as_atom(vm, "main")) : as_undef();
    printf("  ws.main=%s\n", wsmain.t == V_OBJ ? "obj" : "-");
    AsVal st = ov ? as_get(vm, as_objv(&ov->obj), as_atom(vm, "state")) : as_undef();
    AsVal wsst = ws.t == V_OBJ ? as_get(vm, ws, as_atom(vm, "state")) : as_undef();
    printf("  state=%s ws.state=%s\n", st.t == V_NUM ? "num" : st.t == V_UNDEF ? "undef" : "other",
           wsst.t == V_NUM ? "num" : wsst.t == V_UNDEF ? "undef" : "other");
    if (wsst.t == V_NUM) printf("  ws.state=%g\n", wsst.n);
    printf("frame %d: overlay=%s paused=%d | overlay.main=%s global.main=%s overlay.ws=%s overlay.f_AddGenericMenuItem=%s\n",
           frame, ov ? "yes" : "no", ah_paused, ovm.t == V_OBJ ? "obj" : "-",
           gm.t == V_OBJ ? "obj" : "-", ws.t == V_OBJ ? "obj" : "-", ovadd.t == V_OBJ ? "fn" : "-");
}

int main(int argc, char **argv) {
    int frames = argc > 1 ? atoi(argv[1]) : 600;
    snprintf(ah_data_dir, sizeof ah_data_dir, "%s/", PAKS);
    AsVm *vm = as_new(loader);
    vm->rand_state = 12345;
    vm->warn = warn;
    cc_host_init(vm);
    ah_host_init(vm);
    ah_log = log_line;   // the engine's own log lines show here too
    if (!ah_start(vm, "menu.pak")) printf("ah_start failed\n");
    for (int f = 0; f < frames; f++) {
        // press the keys the game reads (START 49, accept 97) now and then, as a pad would
        memset(cc_keys, 0, sizeof cc_keys);
        if (f >= 150 && f < 1500 && (f / 8) % 3 == 0) { cc_keys[49] = 1; cc_keys[97] = 1; }
        ah_tick(vm);
        if (f % 20 == 0) report(vm, f);
    }
    // open the settings page as the game does: call its builder on the pause layer
    AsMc *ov = vm->overlay;
    if (ov) {
        AsVal self = as_objv(&ov->obj);
        AsVal ws = as_get(vm, self, as_atom(vm, "ws"));
        AsVal main = ws.t == V_OBJ ? as_get(vm, ws, as_atom(vm, "main")) : as_undef();
        double before = main.t == V_OBJ ? as_tonum(vm, as_get(vm, main, as_atom(vm, "numitems"))) : -1;
        AsVal fn = as_get(vm, self, as_atom(vm, "f_BuildSettingsMenu"));
        printf("settings builder is %s; numitems before=%g\n", fn.t == V_OBJ ? "a function" : "missing", before);
        if (fn.t == V_OBJ) as_call(vm, fn, self, 0, NULL);
        double after = main.t == V_OBJ ? as_tonum(vm, as_get(vm, main, as_atom(vm, "numitems"))) : -1;
        printf("numitems after=%g\n", after);
    }
    return 0;
}
