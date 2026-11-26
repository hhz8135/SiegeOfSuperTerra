#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include "../src/siege_of_super_terra.c"
#include "faction_probe.h"
#include "menu_regression.h"
#include "lua_menu_regression.h"

static uintptr_t blocked_read;
static int fixture_read(uintptr_t address, void *out, size_t bytes)
{
    if (address == blocked_read) return 1;
    memcpy(out, (const void *)address, bytes);
    return 0;
}

static void put_u32(unsigned char *base, size_t offset, uint32_t value)
{
    memcpy(base + offset, &value, sizeof value);
}

static void put_ptr(unsigned char *base, size_t offset, uintptr_t value)
{
    memcpy(base + offset, &value, sizeof value);
}

static void test_empty_slots(void)
{
    HfApi api = {.read = fixture_read};
    unsigned char manager[DISPATCH_STATES_OFFSET + sizeof(uintptr_t)] = {0};
    unsigned char states[2 * DISPATCH_STATE_STRIDE] = {0};
    unsigned char waves[2 * DISPATCH_WAVE_STRIDE] = {0};
    unsigned char *state = states + DISPATCH_STATE_STRIDE, *wave = waves + DISPATCH_WAVE_STRIDE;
    uintptr_t comp = (uintptr_t)&api;
    DispatchPeek peek;
    put_ptr(manager, DISPATCH_STATES_OFFSET, (uintptr_t)states);
    put_ptr(manager, DISPATCH_WAVES_OFFSET, (uintptr_t)waves);
    put_u32(wave, DISPATCH_LIMIT_OFFSET, 4);
    put_ptr(wave, 2 * sizeof comp, comp);
    put_ptr(wave, 3 * sizeof comp, comp + 1);
    assert(upcoming_composition(&api, (uintptr_t)manager, 1, &peek) == comp);
    assert(peek.cursor_start == 0 && peek.cursor_hit == 2);
    put_u32(state, DISPATCH_CURSOR_OFFSET, 3);
    assert(upcoming_composition(&api, (uintptr_t)manager, 1, &peek) == comp + 1);
    assert(peek.cursor_start == 3 && peek.cursor_hit == 3);
    put_u32(state, DISPATCH_CURSOR_OFFSET, 4);
    assert(!upcoming_composition(&api, (uintptr_t)manager, 1, &peek) && peek.cursor_hit == -1);
    put_u32(state, DISPATCH_CURSOR_OFFSET, 0);
    blocked_read = (uintptr_t)wave;
    assert(!upcoming_composition(&api, (uintptr_t)manager, 1, &peek));
    blocked_read = 0;
    put_ptr(wave, 2 * sizeof comp, 0);
    put_ptr(wave, 3 * sizeof comp, 0);
    assert(!upcoming_composition(&api, (uintptr_t)manager, 1, &peek));
    put_u32(wave, DISPATCH_LIMIT_OFFSET, DISPATCH_MAX_COMPOSITIONS + 1);
    assert(!upcoming_composition(&api, (uintptr_t)manager, 1, &peek));
    assert(!upcoming_composition(&api, UINTPTR_MAX, 1, &peek));

    put_u32(wave, DISPATCH_POS_LIMIT, 2);
    put_u32(state, DISPATCH_POS_CURSOR, 1);
    put_u32(wave, DISPATCH_POS_ORDER + sizeof(uint32_t), 3);
    put_u32(wave, DISPATCH_POS_RECORDS + 3 * DISPATCH_POS_STRIDE + DISPATCH_POS_KEY, 0x12345678);
    upcoming_composition(&api, (uintptr_t)manager, 1, &peek);
    uint32_t key;
    assert(dispatch_position_key(&api, &peek, &key) && key == 0x12345678);
    put_u32(wave, DISPATCH_POS_ORDER + sizeof(uint32_t), DISPATCH_POS_CAPACITY);
    assert(!dispatch_position_key(&api, &peek, &key));
    put_u32(wave, DISPATCH_POS_LIMIT, DISPATCH_POS_CAPACITY + 1);
    assert(!dispatch_position_key(&api, &peek, &key));
}

static void test_ini(void)
{
    assert(g_config_path);
    GuestConfig cfg = read_config(g_config_path);
    assert(cfg.enable_heavy && !cfg.unify_faction && !cfg.mixed_reinforce_waves && cfg.carrier_switch && cfg.enabled);
    assert(cfg.factions == ALL_FACTIONS && cfg.patrol_weight == 8 && cfg.encounter_weight == 3);
    assert(save_config(g_config_path, &cfg));
    FILE *legacy = _wfopen(g_config_path, L"wb");
    assert(legacy);
    assert(fputs("\xef\xbb\xbf" "enabled=0\r\n enable_bots = 0 ; comment\r\n"
                 "patrol_weight=29.6\r\nencounter_weight=34\r\nencounter_weight=nan\r\n"
                 "outpost_enabled=0\r\nobserve_reinforce=0\r\ncarrier_switch=0\r\n", legacy) >= 0);
    assert(!fclose(legacy));
    cfg = read_config(g_config_path);
    assert(!cfg.enabled && !cfg.outpost_enabled && !cfg.observe_reinforce && !cfg.carrier_switch);
    assert(cfg.factions == (HF_ENEMY_TERMINIDS | HF_ENEMY_ILLUMINATE));
    assert(cfg.patrol_weight == 30 && cfg.encounter_weight == 30);
    assert(cfg.enable_heavy && !cfg.unify_faction && !cfg.mixed_reinforce_waves);
    cfg.enable_heavy = false;
    cfg.unify_faction = true;
    cfg.mixed_reinforce_waves = true;
    cfg.encounter_weight = 7;
    assert(save_config(g_config_path, &cfg));
    cfg = read_config(g_config_path);
    assert(!cfg.enable_heavy && cfg.unify_faction && cfg.mixed_reinforce_waves && cfg.encounter_weight == 7);
    assert(!cfg.enabled && !cfg.outpost_enabled && !cfg.observe_reinforce && !cfg.carrier_switch);
    assert(cfg.factions == (HF_ENEMY_TERMINIDS | HF_ENEMY_ILLUMINATE) && cfg.patrol_weight == 30);
}

static unsigned enemies_added, squads_added, heavy_enemies, heavy_squads, ticks;
static uint32_t active_role;
static void quiet_log(HfMod *mod, const char *format, ...) { (void)mod; (void)format; }
static const char *fixture_build_id(void) { return "25480438"; }

static int fixture_tick(HfMod *mod, HfTickCallback callback, void *user)
{
    (void)mod;
    (void)user;
    assert(callback == on_game_thread);
    ++ticks;
    return 1;
}

static int fixture_enemy(HfMod *mod, const HfEnemy *enemy)
{
    (void)mod;
    ++enemies_added;
    heavy_enemies += is_heavy_group(enemy->group);
    return 0;
}

static int fixture_squad(HfMod *mod, const HfEnemySquad *squad)
{
    (void)mod;
    ++squads_added;
    if (is_heavy_group(squad->members[0].group)) {
        assert(squad->kind == HF_SQUAD_PATROL && squad->weight == 4);
        ++heavy_squads;
    }
    return 0;
}

static void test_roster(const HfApi *api)
{
    assert(hellforge_mod_init(api, g_mod) == 0);
    assert(ticks == 1 && !g_cfg.enabled && enemies_added == 0 && squads_added == 0);
    assert(g_cfg.encounter_weight == 7 && !g_cfg.enable_heavy && g_cfg.unify_faction && g_cfg.mixed_reinforce_waves);
    register_guests(api, g_mod, &default_config);
    assert(enemies_added == 18 && squads_added == 12 && heavy_enemies == 4 && heavy_squads == 3);
    enemies_added = squads_added = heavy_enemies = heavy_squads = 0;
    GuestConfig cfg = default_config;
    cfg.enable_heavy = false;
    register_guests(api, g_mod, &cfg);
    assert(enemies_added == 14 && squads_added == 9 && heavy_enemies == 0 && heavy_squads == 0);
    enemies_added = squads_added = 0;
    cfg.outpost_enabled = false;
    cfg.encounter_weight = cfg.patrol_weight = 0;
    register_guests(api, g_mod, &cfg);
    assert(enemies_added == 14 && squads_added == 0);
}

static void fixture_session(HfMod *mod, HfSession *session)
{
    (void)mod;
    session->role = active_role;
}

#include "reinforcement_regression.h"

static void test_reinforcement(void)
{
    configure_guest_packages(ALL_FACTIONS);
    assert(package_slot_count == 4 && package_slots[3].id == bug_breach_vfx_package);
    package_slots[0].state = package_slots[1].state = package_slots[2].state = GUEST_PKG_READY;
    update_carrier_readiness();
    assert(!g_carrier_ready[FACTION_BUGS] && g_carrier_ready[FACTION_BOTS] && g_carrier_ready[FACTION_SQUIDS]);
    package_slots[3].state = GUEST_PKG_READY;
    update_carrier_readiness();
    assert(g_carrier_ready[FACTION_BUGS]);
    atomic_store(&g_mission_thread, GetCurrentThreadId());
    atomic_store(&g_carrier_switch, true);
    active_role = HF_SESSION_SOLO;
    assert(host_session(g_mod) && carrier_ready(4, 2) && carrier_ready(4, 4));
    active_role = HF_SESSION_HOST;
    assert(host_session(g_mod));
    active_role = HF_SESSION_JOINER;
    assert(!host_session(g_mod));
    g_carrier_ready[FACTION_BUGS] = g_carrier_ready[FACTION_BOTS] = false;
    assert(!carrier_ready(2, 4) && !carrier_ready(8, 4));

    set_mission_observers(true);
    for (int i = 0; i < 30; ++i) assert(reserve_log(&carrier_logs));
    for (int i = 0; i < 20; ++i) assert(reserve_log(&dispatch_pass_logs));
    assert(!reserve_log(&carrier_logs) && !reserve_log(&dispatch_pass_logs));
    set_mission_observers(false);
    assert(!reserve_log(&spawn_logs[1]));
    set_mission_observers(true);
    assert(reserve_log(&carrier_logs) && reserve_log(&spawn_logs[1]));
    set_mission_observers(false);
    guest_packages_reset_for_mission(package_slots, package_slot_count);
    for (size_t i = 0; i < package_slot_count; ++i) assert(package_slots[i].state == GUEST_PKG_IDLE);
    atomic_store(&g_mission_thread, 0);
}

int main(int argc, char **argv)
{
    if (argc != 6 || strcmp(argv[1], "--isolated-localappdata") != 0) {
        fputs("Run this regression with build.ps1 for an isolated LOCALAPPDATA.\n", stderr);
        return 1;
    }
    const HfApi api = {.size = sizeof api, .version = HF_MOD_SDK_VERSION, .log = quiet_log, .read = fixture_read,
                       .build_id = fixture_build_id, .on_game_thread = fixture_tick, .add_enemy = fixture_enemy,
                       .add_enemy_squad = fixture_squad, .session = fixture_session};
    const HfApi *api_pointer = &api;
    g_mod = (HfMod *)&api_pointer;
    g_config_path = config_path();
    if (!g_config_path || GetFileAttributesW(g_config_path) != INVALID_FILE_ATTRIBUTES) {
        fputs("Regression requires a fresh configuration path.\n", stderr);
        free(g_config_path);
        return 1;
    }
    test_ini();
    puts("PASS: legacy INI and atomic configuration roundtrip");
    free(g_config_path);
    test_roster(&api);
    puts("PASS: disabled startup and heavy roster registration");
    test_empty_slots();
    puts("PASS: empty-entry scan and position-key bounds");
    test_menu();
    puts("PASS: VPM, UMM and v1 registration and value mapping");
    test_reinforcement();
    puts("PASS: reinforcement authority, package readiness and mission quotas");
    test_reinforcement_waves();
    test_faction_probe();
    test_lua_menu(g_config_path, argv[2], argv[3], argv[4], argv[5]);
    puts("PASS: CowboyBingus Lua registration, retry, and native INI writeback");
    free(g_config_path);
    return 0;
}
