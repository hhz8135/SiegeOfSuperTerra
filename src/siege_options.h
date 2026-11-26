#ifndef SIEGE_OPTIONS_H
#define SIEGE_OPTIONS_H

#include "menu_abi.h"

#define MENU_NAME "泰拉围城：全敌降临"
#define MENU_MOD_ID "hhz8135.siege-of-super-terra"
#define MENU_PREFIX "siege_of_super_terra."
#define RESTART "修改后需重启游戏生效。"

typedef struct {
    const char *id, *label, *description;
    size_t offset;
    uint32_t faction;
    bool slider;
    int initial;
} MenuRow;

#define CONFIG_ROW(key, label, description, slider, initial) \
    {MENU_PREFIX #key, label, description, offsetof(GuestConfig, key), 0, slider, initial}
#define FACTION_ROW(key, label, description, faction) \
    {MENU_PREFIX #key, label, description RESTART, 0, faction, false, 1}
static const MenuRow menu_rows[] = {
    CONFIG_ROW(patrol_weight, "巡逻队权重", "客串巡逻队刷新权重（重型护卫取一半）。" RESTART, true, 8),
    CONFIG_ROW(encounter_weight, "增援权重", "客串增援编成刷新权重。" RESTART, true, 3),
    CONFIG_ROW(outpost_enabled, "据点客串守军", "是否在敌方据点中混入客串势力守军。" RESTART, false, 1),
    FACTION_ROW(enable_bugs, "生成终结族（虫族）", "允许在非虫族战场客串生成终结族单位。", HF_ENEMY_TERMINIDS),
    FACTION_ROW(enable_bots, "生成机器人（生化人）", "允许在非机器人战场客串生成机器人单位。", HF_ENEMY_AUTOMATONS),
    FACTION_ROW(enable_squids, "生成光能族", "允许在非光能战场客串生成光能族单位。", HF_ENEMY_ILLUMINATE),
    CONFIG_ROW(enable_heavy, "生成重甲单位", "允许客串生成冲锋虫、巨型浩克、收割者、血肉巨兽及重型巡逻队。" RESTART, false, 1),
    CONFIG_ROW(carrier_switch, "跨阵营增援载具切换",
               "机器人增援使用运输船、光能族使用跃迁舰、虫族使用虫洞。保存后下一次增援生效。", false, 1),
    CONFIG_ROW(mixed_reinforce_waves, "增援波次交替刷出",
               "关闭时每次增援整波保持单一势力；开启时同一场增援可交替刷出不同势力（单艘载具仍保持纯单族）。保存后下一次增援生效。", false, 0),
    CONFIG_ROW(unify_faction, "统一敌方阵营（禁止内斗）",
               "单人或房主开启后，新生成的三族敌人会将其他敌族视为友军，并保留原有阵营归属。保存后对新生成单位生效。", false, 0),
};
#undef CONFIG_ROW
#undef FACTION_ROW
#undef RESTART

enum { MENU_ROWS = ARRAY_COUNT(menu_rows), V1_PRESET_COUNT = 16 };
typedef struct {
    bool registered, synced, ready;
    int presets[V1_PRESET_COUNT];
    const char *choices[V1_PRESET_COUNT];
} MenuRowState;
static MenuRowState menu_state[MENU_ROWS];
static wchar_t *g_config_path;
enum { MENU_NONE, MENU_VPM, MENU_UMM, MENU_V1, MENU_LUA };
static unsigned menu_backend, menu_logged_ready;

static int menu_config_value(const MenuRow *row, const GuestConfig *config)
{
    const unsigned char *field = (const unsigned char *)config + row->offset;
    if (row->faction) return (config->factions & row->faction) != 0;
    if (row->slider) return (int)*(const float *)field;
    return *(const bool *)field;
}

static void set_menu_config_value(const MenuRow *row, GuestConfig *config, int value)
{
    unsigned char *field = (unsigned char *)config + row->offset;
    if (row->faction) {
        if (value) config->factions |= row->faction;
        else config->factions &= ~row->faction;
    } else if (row->slider) {
        *(float *)field = (float)value;
    } else {
        *(bool *)field = value != 0;
    }
}

static void menu_changed(size_t i, double raw)
{
    if (i >= MENU_ROWS) return;
    const MenuRow *row = &menu_rows[i];
    int value = clamp_menu_value(raw, row->slider ? WEIGHT_MAX : 1);
    if (value < 0 || value == menu_config_value(row, &g_cfg)) return;
    set_menu_config_value(row, &g_cfg, value);
    publish_live_config(&g_cfg);
    bool saved = save_config(g_config_path, &g_cfg);
    HF_API(g_mod)->log(g_mod, "stage=menu.change id=%s value=%d ini=%s",
                       row->id, value, saved ? "saved" : "write_failed");
}

static void vpm_changed(const char *id, double value, void *user)
{
    (void)id;
    menu_changed((uintptr_t)user, value);
}

static void register_vpm_rows(const VpmMomApi *api)
{
    for (size_t i = 0; i < MENU_ROWS; ++i) {
        MenuRowState *state = &menu_state[i];
        if (state->ready) continue;
        const MenuRow *row = &menu_rows[i];
        const char *error = NULL;
        if (!state->registered) {
            VpmMomSpec spec = {
                .type = row->slider ? "slider" : "toggle", .label = row->label, .mod = MENU_NAME,
                .mod_id = MENU_MOD_ID, .description = row->description,
                .has_default = 1, .default_value = row->initial,
                .has_min = row->slider, .has_max = row->slider, .has_step = row->slider,
                .min = 0, .max = WEIGHT_MAX, .step = 1,
            };
            state->registered = api->register_option(row->id, &spec, &error) != 0;
        }
        if (state->registered && !state->synced)
            state->synced = api->set(row->id, menu_config_value(row, &g_cfg), &error) != 0;
        if (state->synced)
            state->ready = api->on_change(row->id, vpm_changed, (void *)(uintptr_t)i) != 0;
    }
}

static void try_vpm_menu(void)
{
    HMODULE module = GetModuleHandleW(L"vanilla_plus_megapack.dll");
    if (!module) return;
    VpmMomApiFn find = (VpmMomApiFn)(void *)GetProcAddress(module, "vpm_mom_api");
    const VpmMomApi *api = find ? find(1) : NULL;
    if (api && api->version == 1 && api->size >= sizeof *api && api->spec_size == sizeof(VpmMomSpec) &&
        api->register_option && api->set && api->on_change)
        register_vpm_rows(api);
}

typedef struct MenuAllocation { struct MenuAllocation *next; } MenuAllocation;

static void *umm_alloc(UmmArena *arena, size_t bytes)
{
    if (bytes > SIZE_MAX - sizeof(MenuAllocation) - 15) return NULL;
    MenuAllocation *block = calloc(1, sizeof *block + 15 + bytes);
    if (!block) return NULL;
    block->next = arena->impl;
    arena->impl = block;
    return (void *)(((uintptr_t)(block + 1) + 15) & ~(uintptr_t)15);
}

static void umm_free(UmmArena *arena)
{
    while (arena->impl) {
        MenuAllocation *block = arena->impl;
        arena->impl = block->next;
        free(block);
    }
}

static UmmValue umm_string(const char *text)
{
    return (UmmValue){.type = UMM_STR, .len = (uint32_t)strlen(text), .u.s = text};
}

static UmmValue umm_menu_value(const MenuRow *row, int value)
{
    if (row->slider) return (UmmValue){.type = UMM_NUM, .u.n = value};
    return (UmmValue){.type = UMM_BOOL, .u.b = value};
}

static UmmValue umm_field(const UmmTable *table, const char *name)
{
    for (uint32_t i = 0; table && i < table->count; ++i) {
        const UmmPair *pair = &table->pairs[i];
        if (pair->key.type == UMM_STR && pair->key.u.s && strcmp(pair->key.u.s, name) == 0)
            return pair->value;
    }
    return (UmmValue){0};
}

static UmmCallback *umm_function(const UmmTable *table, const char *name)
{
    UmmValue field = umm_field(table, name);
    return field.type == UMM_FN && field.u.fn && field.u.fn->call ? field.u.fn : NULL;
}

static bool umm_call(UmmCallback *fn, UmmValue args[2])
{
    UmmArena arena = {.alloc = umm_alloc};
    UmmValue rets[UMM_MAXRETS] = {0};
    int count = fn->call(fn, 2, args, &arena, rets, UMM_MAXRETS, 0);
    bool ok = count > 0 && rets[0].type != UMM_NIL && (rets[0].type != UMM_BOOL || rets[0].u.b);
    umm_free(&arena);
    return ok;
}

static void umm_retain(UmmCallback *self) { ++self->refs; }
static void umm_release(UmmCallback *self) { if (self->refs) --self->refs; }

static int umm_changed(UmmCallback *self, int argc, UmmValue *argv, UmmArena *out,
                       UmmValue *rets, int maxrets, uint32_t flags)
{
    (void)out;
    (void)rets;
    (void)maxrets;
    (void)flags;
    size_t i = self->user;
    if (argc > 0 && i < MENU_ROWS) {
        if (menu_rows[i].slider && argv[0].type == UMM_NUM) menu_changed(i, argv[0].u.n);
        if (!menu_rows[i].slider && argv[0].type == UMM_BOOL) menu_changed(i, argv[0].u.b);
    }
    return 0;
}

static void register_umm_rows(const UmmTable *table)
{
    UmmValue version = umm_field(table, "api");
    if (version.type == UMM_TAB) table = version.u.t;
    else if (version.type != UMM_NUM || version.u.n != 1) return;
    UmmCallback *reg = umm_function(table, "register_option");
    UmmCallback *set = umm_function(table, "set");
    UmmCallback *on_change = umm_function(table, "on_change");
    if (!reg || !set || !on_change) return;

    static const char owner;
    static UmmCallback callbacks[MENU_ROWS];
    for (size_t i = 0; i < MENU_ROWS; ++i) {
        MenuRowState *state = &menu_state[i];
        if (state->ready) continue;
        const MenuRow *row = &menu_rows[i];
        UmmValue id = umm_string(row->id);
        if (!state->registered) {
            UmmPair pairs[] = {
                {umm_string("type"), umm_string(row->slider ? "slider" : "toggle")},
                {umm_string("label"), umm_string(row->label)},
                {umm_string("mod"), umm_string(MENU_NAME)},
                {umm_string("mod_id"), umm_string(MENU_MOD_ID)},
                {umm_string("description"), umm_string(row->description)},
                {umm_string("default"), umm_menu_value(row, row->initial)},
                {umm_string("min"), umm_menu_value(row, 0)},
                {umm_string("max"), umm_menu_value(row, WEIGHT_MAX)},
                {umm_string("step"), umm_menu_value(row, 1)},
            };
            UmmTable spec = {.count = row->slider ? ARRAY_COUNT(pairs) : ARRAY_COUNT(pairs) - 3, .pairs = pairs};
            state->registered = umm_call(reg, (UmmValue[]){id, {.type = UMM_TAB, .u.t = &spec}});
        }
        if (state->registered && !state->synced)
            state->synced = umm_call(set, (UmmValue[]){id, umm_menu_value(row, menu_config_value(row, &g_cfg))});
        if (state->synced) {
            if (!callbacks[i].size)
                callbacks[i] = (UmmCallback){sizeof(UmmCallback), 0, umm_changed, umm_retain, umm_release, &owner, i};
            state->ready = umm_call(on_change, (UmmValue[]){id, {.type = UMM_FN, .u.fn = &callbacks[i]}});
        }
    }
}

static void try_umm_menu(void)
{
    const UmmApi *api = (const UmmApi *)menu_api_address("HD2_UMM_API_v1");
    if (!api || api->version < 1 || api->size < sizeof *api || api->pid != GetCurrentProcessId() ||
        !api->snapshot) return;
    UmmArena arena = {.alloc = umm_alloc};
    UmmValue fields = {0};
    uint64_t instance = 0;
    if (api->snapshot("ModOptionsMenu", &arena, &fields, &instance) && fields.type == UMM_TAB)
        register_umm_rows(fields.u.t);
    umm_free(&arena);
}

/* Some v1 providers route their choices through MOM (16 items max).
 * Keep endpoints and the row default, and show the exact saved integer. */
static void v1_presets(const MenuRow *row, MenuRowState *state, int current)
{
    static const char *const labels[] = {
        "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12", "13", "14", "15",
        "16", "17", "18", "19", "20", "21", "22", "23", "24", "25", "26", "27", "28", "29", "30",
    };
    for (int i = 0; i < V1_PRESET_COUNT; ++i) state->presets[i] = i * 2;
    if (row->initial == 3) state->presets[2] = 3;
    for (int i = 0; i < V1_PRESET_COUNT; ++i) {
        if (state->presets[i] == current) break;
        if (state->presets[i] < current) continue;
        /* Replace the next preset unless it is protected, then use the prior one. */
        int replace = i;
        if (state->presets[i] == row->initial || state->presets[i] == WEIGHT_MAX)
            replace = i - 1;
        state->presets[replace] = current;
        break;
    }
    for (int i = 0; i < V1_PRESET_COUNT; ++i) state->choices[i] = labels[state->presets[i]];
}

static int v1_index(const MenuRowState *state, int value)
{
    for (int i = 0; i < V1_PRESET_COUNT; ++i)
        if (state->presets[i] == value) return i;
    return 0;
}

static void v1_changed(void *user, const char *id, int32_t value)
{
    (void)id;
    size_t i = (uintptr_t)user;
    if (i >= MENU_ROWS) return;
    if (!menu_rows[i].slider) menu_changed(i, value);
    else if (value >= 0 && value < V1_PRESET_COUNT) menu_changed(i, menu_state[i].presets[value]);
}

static void register_v1_rows(const Hd2ModOptionsApi *api)
{
    for (size_t i = 0; i < MENU_ROWS; ++i) {
        MenuRowState *state = &menu_state[i];
        if (state->ready) continue;
        const MenuRow *row = &menu_rows[i];
        int value = menu_config_value(row, &g_cfg);
        if (row->slider) {
            if (!state->registered) v1_presets(row, state, value);
            value = v1_index(state, value);
        }
        if (!state->registered) {
            Hd2ModOption option = {
                .size = sizeof option, .mod = MENU_NAME, .id = row->id, .label = row->label,
                .description = row->description,
                .type = row->slider ? HD2_MOD_OPTION_CHOICE : HD2_MOD_OPTION_TOGGLE,
                .count = row->slider ? V1_PRESET_COUNT : 0, .choices = row->slider ? state->choices : NULL,
                .value = value, .on_change = v1_changed, .user = (void *)(uintptr_t)i,
            };
            state->registered = api->register_option(&option) != 0;
        }
        if (state->registered)
            state->ready = api->set(MENU_NAME, row->id, value) != 0;
    }
}

static void try_v1_menu(void)
{
    const Hd2ModOptionsApi *api = (const Hd2ModOptionsApi *)menu_api_address("HD2_MOD_OPTIONS_v1");
    if (api && api->version >= 1 && api->size >= sizeof *api && api->register_option && api->set)
        register_v1_rows(api);
}

static void report_menu(HfMod *mod, unsigned backend, const char *name, unsigned ready, unsigned registered)
{
    if (menu_backend != backend || menu_logged_ready != ready)
        HF_API(mod)->log(mod, "stage=menu.register backend=%s rows=%u/%u registered=%u",
                         name, ready, (unsigned)MENU_ROWS, registered);
    menu_backend = backend;
    menu_logged_ready = ready;
}

/* Shared with src/siege_options.lua. Both sides run on the game's update thread. */
typedef struct {
    const char *id, *label, *description;
    int32_t slider, initial, current;
} GuestLuaMenuRow;

static int lua_menu_read(uint32_t index, GuestLuaMenuRow *out)
{
    if (menu_backend != MENU_NONE && menu_backend != MENU_LUA) return -1;
    if (!out || index >= MENU_ROWS) return 0;
    const MenuRow *row = &menu_rows[index];
    *out = (GuestLuaMenuRow){row->id, row->label, row->description, row->slider, row->initial,
                             menu_config_value(row, &g_cfg)};
    return 1;
}

static void lua_menu_changed(uint32_t index, double value)
{
    if (menu_backend == MENU_LUA) menu_changed(index, value);
}

static void lua_menu_report(uint32_t ready, uint32_t registered)
{
    if ((menu_backend == MENU_NONE || menu_backend == MENU_LUA) && registered &&
        registered <= MENU_ROWS && ready <= registered)
        report_menu(g_mod, MENU_LUA, "lua.ModOptionsMenu", ready, registered);
}

typedef struct {
    uint32_t count, weight_max;
    const char *name, *mod_id;
    int (*read)(uint32_t, GuestLuaMenuRow *);
    void (*change)(uint32_t, double);
    void (*report)(uint32_t, uint32_t);
    /* v0.7.0 extends the v1 prefix; earlier readers can still enumerate all rows. */
    uint32_t size, abi_version;
} GuestLuaMenuApi;
_Static_assert(sizeof(GuestLuaMenuRow) == 40 && offsetof(GuestLuaMenuApi, size) == 48 &&
               sizeof(GuestLuaMenuApi) == 56, "guest menu ABI v1");

HF_MOD_EXPORT const GuestLuaMenuApi *siege_of_super_terra_menu_v1(void)
{
    static const GuestLuaMenuApi api = {
        .count = MENU_ROWS, .weight_max = WEIGHT_MAX, .name = MENU_NAME, .mod_id = MENU_MOD_ID,
        .read = lua_menu_read, .change = lua_menu_changed, .report = lua_menu_report,
        .size = sizeof(GuestLuaMenuApi), .abi_version = 1,
    };
    return g_mod ? &api : NULL;
}

static void poll_menu(HfMod *mod, ULONGLONG now)
{
    static ULONGLONG started, next_poll;
    static bool logged_missing;
    static const struct {
        const char *name;
        void (*attempt)(void);
    } backends[] = {
        {"vpm_mom_api", try_vpm_menu},
        {"umm_api.ModOptionsMenu", try_umm_menu},
        {"HD2_MOD_OPTIONS_v1", try_v1_menu},
    };
    if (menu_backend == MENU_LUA || menu_logged_ready == MENU_ROWS || now < next_poll) return;
    if (!next_poll) started = now;
    next_poll = now + 250;

    for (unsigned i = 0; i < ARRAY_COUNT(backends); ++i) {
        unsigned backend = MENU_VPM + i;
        if (menu_backend && menu_backend != backend) continue;
        if (backend == MENU_V1 && now - started < 5000) break;
        backends[i].attempt();
        unsigned registered = 0, ready = 0;
        for (size_t j = 0; j < MENU_ROWS; ++j) {
            registered += menu_state[j].registered;
            ready += menu_state[j].ready;
        }
        if (!registered) continue;
        report_menu(mod, backend, backends[i].name, ready, registered);
        return;
    }
    if (!logged_missing && now - started >= 30000) {
        HF_API(mod)->log(mod, "stage=menu.register backend=none rows=0/%u ini_only=1", (unsigned)MENU_ROWS);
        logged_missing = true;
    }
}

#endif
