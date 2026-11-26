#ifndef GUEST_LUA_MENU_REGRESSION_H
#define GUEST_LUA_MENU_REGRESSION_H

#include <stdarg.h>

typedef struct lua_State lua_State;
typedef int (*ModInit)(const HfApi *, HfMod *);

static unsigned lua_menu_ready;
static void lua_fixture_log(HfMod *mod, const char *format, ...)
{
    (void)mod;
    char message[256];
    va_list args;
    va_start(args, format);
    vsnprintf(message, sizeof message, format, args);
    va_end(args);
    if (strcmp(message, "stage=menu.register backend=lua.ModOptionsMenu rows=10/10 registered=10") == 0)
        ++lua_menu_ready;
}

static int lua_fixture_tick(HfMod *mod, HfTickCallback callback, void *user)
{
    (void)mod;
    (void)user;
    return callback != NULL;
}

static const char *lua_fixture_build_id(void) { return "25480438"; }

static void test_lua_menu(const wchar_t *config, const char *mod_path, const char *lua_path,
                          const char *addon_path, const char *fixture_path)
{
    GuestConfig initial = default_config;
    initial.enabled = false;
    initial.patrol_weight = 13;
    initial.encounter_weight = 7;
    initial.unify_faction = true;
    assert(save_config(config, &initial));

    HMODULE dll = LoadLibraryA(mod_path);
    assert(dll);
    assert(GetProcAddress(dll, "siege_of_super_terra_menu_v1") && "The Lua addon needs the native bridge export");
    ModInit init = (ModInit)(void *)GetProcAddress(dll, "hellforge_mod_init");
    const HfApi api = {.size = sizeof api, .version = HF_MOD_SDK_VERSION, .log = lua_fixture_log,
                       .build_id = lua_fixture_build_id, .on_game_thread = lua_fixture_tick};
    const HfApi *pointer = &api;
    assert(init && init(&api, (HfMod *)&pointer) == 0);

    HMODULE jit = LoadLibraryA(lua_path);
    assert(jit);
    lua_State *(*newstate)(void) = (void *)GetProcAddress(jit, "luaL_newstate");
    void (*openlibs)(lua_State *) = (void *)GetProcAddress(jit, "luaL_openlibs");
    int (*loadfile)(lua_State *, const char *) = (void *)GetProcAddress(jit, "luaL_loadfile");
    int (*loadstring)(lua_State *, const char *) = (void *)GetProcAddress(jit, "luaL_loadstring");
    int (*pcall)(lua_State *, int, int, int) = (void *)GetProcAddress(jit, "lua_pcall");
    const char *(*tostring)(lua_State *, int, size_t *) = (void *)GetProcAddress(jit, "lua_tolstring");
    void (*close)(lua_State *) = (void *)GetProcAddress(jit, "lua_close");
    assert(newstate && openlibs && loadfile && loadstring && pcall && tostring && close);

    lua_State *state = newstate();
    assert(state);
    openlibs(state);
    if (loadfile(state, fixture_path) || pcall(state, 0, 0, 0) ||
        loadfile(state, addon_path) || pcall(state, 0, 0, 0) ||
        loadstring(state, "verify_guest_menu()") || pcall(state, 0, 0, 0)) {
        fprintf(stderr, "Lua menu regression: %s\n", tostring(state, -1, NULL));
        exit(EXIT_FAILURE);
    }
    close(state);
    assert(lua_menu_ready == 1);
    GuestConfig saved = read_config(config);
    assert(saved.patrol_weight == 17 && saved.encounter_weight == 7);
    assert(!saved.carrier_switch && saved.mixed_reinforce_waves && !saved.unify_faction &&
           !saved.enable_heavy && !saved.enabled);
    assert(FreeLibrary(jit));
    assert(FreeLibrary(dll));
}

#endif
