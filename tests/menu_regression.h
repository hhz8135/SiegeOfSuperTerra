#ifndef GUEST_MENU_REGRESSION_H
#define GUEST_MENU_REGRESSION_H

static size_t test_menu_index(const char *id)
{
    for (size_t i = 0; i < MENU_ROWS; ++i)
        if (!strcmp(menu_rows[i].id, id)) return i;
    assert(!"unknown menu ID");
    return MENU_ROWS;
}

static VpmMomChanged test_vpm_listener;
static UmmCallback *test_umm_listener;
static Hd2ModOptionChanged test_v1_listener;
static unsigned test_menu_calls[3][MENU_ROWS];

enum { TEST_REGISTER, TEST_SET, TEST_LISTEN };

static int test_vpm_register(const char *id, const VpmMomSpec *spec, const char **error)
{
    (void)error;
    size_t i = test_menu_index(id);
    assert(!strcmp(spec->type, i < 2 ? "slider" : "toggle"));
    assert(!strcmp(spec->mod_id, MENU_MOD_ID) && !strcmp(spec->mod, MENU_NAME));
    assert(!strcmp(spec->label, menu_rows[i].label) && !strcmp(spec->description, menu_rows[i].description));
    assert(spec->has_default && spec->default_value == menu_rows[i].initial);
    if (i < 2)
        assert(spec->has_min && spec->has_max && spec->has_step && spec->min == 0 && spec->max == 30 && spec->step == 1);
    ++test_menu_calls[TEST_REGISTER][i];
    return 1;
}

static int test_vpm_set(const char *id, double value, const char **error)
{
    (void)error;
    size_t i = test_menu_index(id);
    assert(test_menu_calls[TEST_REGISTER][i] == 1 && value == menu_config_value(&menu_rows[i], &g_cfg));
    return ++test_menu_calls[TEST_SET][i] > 1 || i != 0;
}

static int test_vpm_subscribe(const char *id, VpmMomChanged callback, void *user)
{
    size_t i = test_menu_index(id);
    assert((uintptr_t)user == i && test_menu_calls[TEST_SET][i]);
    if (!strcmp(id, MENU_PREFIX "carrier_switch")) test_vpm_listener = callback;
    ++test_menu_calls[TEST_LISTEN][i];
    return 1;
}

static int test_umm_call(UmmCallback *self, int argc, UmmValue *argv, UmmArena *arena,
                         UmmValue *rets, int maxrets, uint32_t flags)
{
    (void)flags;
    assert(argc == 2 && maxrets >= 1 && argv[0].type == UMM_STR);
    size_t i = test_menu_index(argv[0].u.s);
    const MenuRow *row = &menu_rows[i];
    void *data = arena->alloc(arena, 17);
    assert(data && (uintptr_t)data % 16 == 0 && !((unsigned char *)data)[16]);
    uint32_t type = row->slider ? UMM_NUM : UMM_BOOL;
    if (self->user == TEST_REGISTER) {
        assert(argv[1].type == UMM_TAB);
        const UmmTable *spec = argv[1].u.t;
        assert(!strcmp(umm_field(spec, "type").u.s, row->slider ? "slider" : "toggle"));
        assert(!strcmp(umm_field(spec, "mod_id").u.s, MENU_MOD_ID));
        assert(!strcmp(umm_field(spec, "mod").u.s, MENU_NAME) &&
               !strcmp(umm_field(spec, "label").u.s, row->label) &&
               !strcmp(umm_field(spec, "description").u.s, row->description));
        assert(umm_field(spec, "default").type == type);
        if (row->slider) {
            assert(umm_field(spec, "min").u.n == 0 && umm_field(spec, "max").u.n == 30);
            assert(umm_field(spec, "step").u.n == 1);
        }
    } else if (self->user == TEST_SET) {
        assert(test_menu_calls[TEST_REGISTER][i] == 1 && argv[1].type == type);
        double value = row->slider ? argv[1].u.n : argv[1].u.b;
        assert(value == menu_config_value(row, &g_cfg));
    } else {
        assert(self->user == TEST_LISTEN && test_menu_calls[TEST_SET][i] == 1 && argv[1].type == UMM_FN);
        if (!strcmp(row->id, MENU_PREFIX "unify_faction")) test_umm_listener = argv[1].u.fn;
    }
    ++test_menu_calls[self->user][i];
    rets[0] = (UmmValue){.type = UMM_BOOL, .u.b = 1};
    return 1;
}

static int test_v1_register(const Hd2ModOption *option)
{
    size_t i = test_menu_index(option->id);
    assert(!strcmp(option->mod, MENU_NAME) && (uintptr_t)option->user == i);
    assert(!strcmp(option->label, menu_rows[i].label) && !strcmp(option->description, menu_rows[i].description));
    int current = menu_config_value(&menu_rows[i], &g_cfg);
    if (i < 2) {
        assert(option->type == HD2_MOD_OPTION_CHOICE && option->count == V1_PRESET_COUNT);
        assert(atoi(option->choices[option->value]) == current);
    } else {
        assert(option->type == HD2_MOD_OPTION_TOGGLE && option->count == 0 && option->value == current);
    }
    test_v1_listener = option->on_change;
    ++test_menu_calls[TEST_REGISTER][i];
    return 2;
}

static int test_v1_set(const char *mod, const char *id, int32_t value)
{
    size_t i = test_menu_index(id);
    assert(!strcmp(mod, MENU_NAME) && test_menu_calls[TEST_REGISTER][i] == 1);
    assert((i < 2 ? menu_state[i].presets[value] : value) == menu_config_value(&menu_rows[i], &g_cfg));
    ++test_menu_calls[TEST_SET][i];
    return 1;
}

static void test_menu_check_ready(bool subscribed)
{
    for (size_t i = 0; i < MENU_ROWS; ++i) {
        assert(menu_state[i].ready && test_menu_calls[TEST_REGISTER][i] == 1 && test_menu_calls[TEST_SET][i] >= 1);
        assert(test_menu_calls[TEST_LISTEN][i] == (unsigned)subscribed);
    }
    memset(menu_state, 0, sizeof menu_state);
    memset(test_menu_calls, 0, sizeof test_menu_calls);
}

static void test_menu(void)
{
    assert(MENU_ROWS == 10 && !strcmp(MENU_NAME, "泰拉围城：全敌降临"));
    const GuestLuaMenuApi *api = siege_of_super_terra_menu_v1();
    assert(api && api->count == 10 && api->abi_version == 1 && api->size == sizeof *api);
    assert(clamp_menu_value(-3, 30) == 0 && clamp_menu_value(100, 30) == 30);
    assert(clamp_menu_value(8.49, 30) == 8 && clamp_menu_value(8.5, 30) == 9);
    assert(clamp_menu_value(NAN, 30) == -1 && clamp_menu_value(INFINITY, 30) == -1);
    assert(clamp_menu_value(0.4, 1) == 0 && clamp_menu_value(0.5, 1) == 1);
    for (size_t i = 0; i < MENU_ROWS; ++i)
        assert(menu_config_value(&menu_rows[i], &default_config) == menu_rows[i].initial);
    for (size_t i = 0; i < 2; ++i) {
        for (int value = 0; value <= WEIGHT_MAX; ++value) {
            MenuRowState state = {0};
            v1_presets(&menu_rows[i], &state, value);
            assert(state.presets[0] == 0 && state.presets[V1_PRESET_COUNT - 1] == WEIGHT_MAX);
            assert(state.presets[v1_index(&state, value)] == value);
            assert(state.presets[v1_index(&state, menu_rows[i].initial)] == menu_rows[i].initial);
            for (size_t j = 1; j < V1_PRESET_COUNT; ++j) assert(state.presets[j - 1] < state.presets[j]);
        }
    }

    const VpmMomApi vpm = {.register_option = test_vpm_register, .set = test_vpm_set, .on_change = test_vpm_subscribe};
    register_vpm_rows(&vpm);
    assert(!menu_state[0].ready && menu_state[1].ready);
    register_vpm_rows(&vpm);
    test_menu_check_ready(true);
    size_t carrier = test_menu_index(MENU_PREFIX "carrier_switch");
    test_vpm_listener(menu_rows[carrier].id, 1, (void *)(uintptr_t)carrier);
    assert(g_cfg.carrier_switch && atomic_load(&g_carrier_switch) && read_config(g_config_path).carrier_switch);

    UmmCallback fns[] = {
        {.call = test_umm_call, .user = TEST_REGISTER},
        {.call = test_umm_call, .user = TEST_SET},
        {.call = test_umm_call, .user = TEST_LISTEN},
    };
    UmmPair fields[] = {
        {umm_string("api"), {.type = UMM_NUM, .u.n = 1}},
        {umm_string("register_option"), {.type = UMM_FN, .u.fn = &fns[0]}},
        {umm_string("set"), {.type = UMM_FN, .u.fn = &fns[1]}},
        {umm_string("on_change"), {.type = UMM_FN, .u.fn = &fns[2]}},
    };
    UmmTable table = {.count = ARRAY_COUNT(fields), .pairs = fields};
    register_umm_rows(&table);
    test_menu_check_ready(true);
    UmmValue off = {.type = UMM_BOOL, .u.b = 0};
    test_umm_listener->call(test_umm_listener, 1, &off, NULL, NULL, 0, 0);
    assert(!g_cfg.unify_faction && !atomic_load(&g_unify_faction) && !read_config(g_config_path).unify_faction);
    UmmPair nested = {umm_string("api"), {.type = UMM_TAB, .u.t = &table}};
    UmmTable wrapper = {.count = 1, .pairs = &nested};
    register_umm_rows(&wrapper);
    test_menu_check_ready(true);

    Hd2ModOptionsApi v1 = {.version = 1, .size = sizeof v1, .register_option = test_v1_register, .set = test_v1_set};
    char publication[64];
    snprintf(publication, sizeof publication, "%lu:%llx", GetCurrentProcessId(), (unsigned long long)(uintptr_t)&v1);
    assert(SetEnvironmentVariableA("HD2_MOD_OPTIONS_v1", publication));
    poll_menu(g_mod, 100);
    poll_menu(g_mod, 4000);
    assert(!menu_state[0].registered);
    poll_menu(g_mod, 5100);
    assert(SetEnvironmentVariableA("HD2_MOD_OPTIONS_v1", NULL));
    test_v1_listener(NULL, menu_rows[0].id, 0);
    assert(g_cfg.patrol_weight == 0 && read_config(g_config_path).patrol_weight == 0);
    test_v1_listener(NULL, menu_rows[0].id, V1_PRESET_COUNT);
    assert(g_cfg.patrol_weight == 0);
    size_t mixed = test_menu_index(MENU_PREFIX "mixed_reinforce_waves");
    bool alternate = !g_cfg.mixed_reinforce_waves;
    test_v1_listener((void *)(uintptr_t)mixed, menu_rows[mixed].id, alternate);
    assert(g_cfg.mixed_reinforce_waves == alternate && atomic_load(&g_mixed_reinforce_waves) == alternate &&
           read_config(g_config_path).mixed_reinforce_waves == alternate);
    test_menu_check_ready(false);
}

#endif
