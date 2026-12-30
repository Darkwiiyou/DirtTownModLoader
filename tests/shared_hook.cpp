// Fixture of shared_hook.py: hooks the camera call next to the loader's own camera event and exercises the chain,
// with the game's camera function replaced by a stub. Only for a throwaway process: the game's code is overwritten.
#include "modloader.h"
#include <stdlib.h>
#include <math.h>
#include <string.h>

typedef uint64_t (*CamFn)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
static const MLApi* ml;
static CamFn g_origA, g_origB;
static char g_order[16];
static int g_n;
static uint64_t g_seen;

static void Note(char c) { if (g_n < 15) g_order[g_n++] = c; }
static void OnCamera(uintptr_t cam) { Note('e'); g_seen = cam; }
static int Adjust(MLCameraView* v) {
    Note('v');
    if (v->site != 1 || v->controller != g_seen || v->dt != 0.25f || v->first_person != 1 ||
        v->position[1] != 2 || v->yaw != 1 || v->pitch != 2 || v->roll != 3 || v->near_m != 0.05f || v->fov_deg != 55) return 0;
    v->position[1] += 2; v->pitch = 0.5f; v->roll = 0; v->fov_deg = 70;
    return 1;
}
static int Invalid(MLCameraView* v) { v->yaw = NAN; v->position[0] = 8; return 1; }
static int Observe(MLCameraView* v) {
    if (v->position[0] == 1 && v->position[1] == 4 && v->yaw == 1 && v->pitch == 0.5f && v->roll == 0 && v->fov_deg == 55) Note('o');
    v->yaw = 7;
    return 0;
}
static uint64_t HookA(uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e, uint64_t f, uint64_t g) {
    Note('a'); uint64_t r = g_origA(a, b, c, d, e, f, g); Note('A'); return r;
}
static uint64_t HookB(uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e, uint64_t f, uint64_t g) {
    Note('b'); uint64_t r = g_origB(a, b, c, d, e, f, g); Note('B'); return r;
}
static uint32_t Env(const char* name) { char t[32] = ""; GetEnvironmentVariableA(name, t, sizeof t); return strtoul(t, 0, 16); }

BOOL WINAPI DllMain(HINSTANCE, DWORD why, LPVOID) {
    if (why != DLL_PROCESS_ATTACH || !(ml = MLBind())) return TRUE;
    const char* me = "shared_hook";
    uint32_t site = Env("HOOK_SITE"), fn = Env("HOOK_FN"), late = Env("HOOK_REFUSED"), lateFn = Env("HOOK_REFUSED_FN");
    void* none = 0;
    int event = ml->Subscribe(me, ML_CAMERA, (void*)&OnCamera);
    int wrong = ml->HookCall(me, site, fn + 16, (void*)&HookA, (void**)&g_origA);
    int a = ml->HookCall(me, site, fn, (void*)&HookA, (void**)&g_origA);
    int b = ml->HookCall(me, site, fn, (void*)&HookB, (void**)&g_origB);
    int refused = ml->HookCall(me, late, lateFn, (void*)&HookA, &none);
    ml->Log(me, "event %d, wrong target %d, hooks %d %d, loader's HUD call %d", event, wrong, a, b, refused);
    if (!a || !b) return TRUE;
    // mov rax, [rsp+38h] (the 7th argument); add rax, r9; ret
    static const uint8_t stub[] = { 0x48, 0x8B, 0x44, 0x24, 0x38, 0x4C, 0x01, 0xC8, 0xC3 };
    DWORD old;
    VirtualProtect(ml->game + fn, sizeof stub, PAGE_EXECUTE_READWRITE, &old);
    memcpy(ml->game + fn, stub, sizeof stub);
    FlushInstructionCache(GetCurrentProcess(), ml->game + fn, sizeof stub);
    uint8_t* at = ml->game + site;
    CamFn call = (CamFn)(at + 5 + *(int32_t*)(at + 1));    // where the game's call goes now
    uint64_t r = call(1, 2, 3, 4, 5, 6, 700);
    ml->Log(me, "order %s, event saw %llu, returned %llu", g_order, (unsigned long long)g_seen, (unsigned long long)r);
    int view = ml->Subscribe(me, ML_CAMERA_VIEW, (void*)&Adjust);
    if (view) {
        ml->Subscribe(me, ML_CAMERA_VIEW, (void*)&Invalid);
        ml->Subscribe(me, ML_CAMERA_VIEW, (void*)&Observe);
        uint8_t cam[0x311] = {};
        cam[0x310] = 1;
        struct { double xyz[4]; float yaw, pitch, fov, roll, nearZ; } pose = { {1, 2, 3, 9}, 1, 2, 55, 3, 0.05f };
        g_n = 0;
        r = call(1, 2, (uintptr_t)&pose, (uintptr_t)cam, 0x3e800000, 6, 700);
        view = r == (uintptr_t)cam + 700 && pose.xyz[0] == 1 && pose.xyz[1] == 4 && pose.xyz[2] == 3 &&
               pose.xyz[3] == 9 && pose.yaw == 1 && pose.pitch == 0.5f && pose.roll == 0 && pose.fov == 55 && pose.nearZ == 0.05f;
    }
    ml->Log(me, "view %d order %s", view, g_order);
    return TRUE;
}
