#ifndef GUEST_REINFORCEMENT_REGRESSION_H
#define GUEST_REINFORCEMENT_REGRESSION_H

enum CompositionId { EMPTY, VAN_A, VAN_B, BUG_A, BUG_B, BOT_A, BOT_B, SQUID_A, SQUID_B };

static _Alignas(uintptr_t) unsigned char fixture_director[DIRECTOR_RACE_OFFSET + sizeof(uint32_t)];
static _Alignas(uintptr_t) unsigned char fixture_wave[DISPATCH_WAVE_STRIDE];
static unsigned char fixture_manager[DISPATCH_STATES_OFFSET + sizeof(uintptr_t)];
static unsigned char fixture_state[DISPATCH_STATE_STRIDE];
static uintptr_t fixture_director_ptr = (uintptr_t)fixture_director;
static SourceSquadMember fixture_members[3][HF_SQUAD_MEMBERS];
static uint32_t original_race, expected_race, expected_limit;
static unsigned native_capacity, cargo_count;
static enum CompositionId cargo[4];
static bool check_cargo_race;

static uintptr_t test_composition(enum CompositionId id)
{
    return id == EMPTY ? 0 : fixture_director_ptr + compiled_pools[1].offset +
                             (size_t)(id - 1) * COMPILED_SQUAD_STRIDE;
}

static enum CompositionId wave_composition(uint32_t i)
{
    uintptr_t pointer;
    memcpy(&pointer, fixture_wave + i * sizeof pointer, sizeof pointer);
    if (!pointer) return EMPTY;
    for (enum CompositionId id = VAN_A; id <= SQUID_B; ++id)
        if (pointer == test_composition(id)) return id;
    assert(!"unexpected composition pointer");
    return EMPTY;
}

static uint32_t wave_u32(const unsigned char *base, size_t offset)
{
    uint32_t value;
    memcpy(&value, base + offset, sizeof value);
    return value;
}

static float simulated_dispatch(void *manager, uint32_t slot, uintptr_t opaque)
{
    assert(manager == fixture_manager && slot == 0 && opaque == 42);
    uint32_t race = wave_u32(fixture_director, DIRECTOR_RACE_OFFSET);
    uint32_t limit = wave_u32(fixture_wave, DISPATCH_LIMIT_OFFSET);
    uint32_t cursor = wave_u32(fixture_state, DISPATCH_CURSOR_OFFSET);
    assert(race == expected_race && limit == expected_limit);

    /* Model the native skip-null loop against the limit it sees during the call. */
    static const uint32_t races[] = {0, 0, 0, 2, 2, 8, 8, 4, 4};
    unsigned capacity = race == 2 ? 1 : native_capacity;
    cargo_count = 0;
    while (cursor < limit && cargo_count < capacity) {
        enum CompositionId id = wave_composition(cursor++);
        if (id == EMPTY) continue;
        if (check_cargo_race) assert((races[id] ? races[id] : original_race) == race);
        cargo[cargo_count++] = id;
    }
    put_u32(fixture_state, DISPATCH_CURSOR_OFFSET, cursor);
    return 5.0f;
}

static void fixture_wave_start(uint32_t host_race, bool mixed, const enum CompositionId *entries, uint32_t limit)
{
    memset(fixture_wave, 0, sizeof fixture_wave);
    memset(fixture_state, 0, sizeof fixture_state);
    original_race = host_race;
    native_capacity = ARRAY_COUNT(cargo);
    check_cargo_race = true;
    active_role = HF_SESSION_HOST;
    atomic_store(&g_carrier_switch, true);
    atomic_store(&g_mixed_reinforce_waves, mixed);
    put_u32(fixture_director, DIRECTOR_RACE_OFFSET, host_race);
    put_u32(fixture_wave, DISPATCH_LIMIT_OFFSET, limit);
    for (uint32_t i = 0; i < limit; ++i)
        put_ptr(fixture_wave, i * sizeof(uintptr_t), test_composition(entries[i]));
}

static void check_dispatch(uint32_t target, uint32_t native_limit, uint32_t after,
                           const enum CompositionId *expected, unsigned count)
{
    uint32_t limit = wave_u32(fixture_wave, DISPATCH_LIMIT_OFFSET);
    expected_race = target;
    expected_limit = native_limit;
    assert(reinforce_dispatch_detour(fixture_manager, 0, 42) == 5.0f);
    assert(wave_u32(fixture_director, DIRECTOR_RACE_OFFSET) == original_race);
    assert(wave_u32(fixture_wave, DISPATCH_LIMIT_OFFSET) == limit);
    assert(wave_u32(fixture_state, DISPATCH_CURSOR_OFFSET) == after);
    assert(cargo_count == count);
    for (unsigned i = 0; i < count; ++i) assert(cargo[i] == expected[i]);
}

static void test_reinforcement_waves(void)
{
    const CompiledPool *pool = &compiled_pools[1];
    g_game_base = (uintptr_t)&fixture_director_ptr - DIRECTOR_POINTER_RVA;
    g_orig_reinforce_dispatch = simulated_dispatch;
    put_ptr(fixture_manager, DISPATCH_WAVES_OFFSET, (uintptr_t)fixture_wave);
    put_ptr(fixture_manager, DISPATCH_STATES_OFFSET, (uintptr_t)fixture_state);
    put_u32(fixture_director, pool->count_offset, SQUID_B);
    for (size_t i = 0; i < FACTION_COUNT; ++i) {
        g_carrier_ready[i] = true;
        fixture_members[i][0] = (SourceSquadMember){(uint32_t)i + 101, 3, 0};
        memcpy(guest_squad_members[ARRAY_COUNT(squads) - FACTION_COUNT + i],
               fixture_members[i], sizeof fixture_members[i]);
        for (unsigned j = 0; j < 2; ++j) {
            enum CompositionId id = (enum CompositionId)(BUG_A + 2 * i + j);
            put_ptr((unsigned char *)test_composition(id), COMPILED_SQUAD_SOURCE, (uintptr_t)fixture_members[i]);
        }
    }
    atomic_store(&g_mission_thread, GetCurrentThreadId());
    set_mission_observers(true);

    const enum CompositionId pure[] = {EMPTY, SQUID_A, BOT_A, EMPTY, VAN_A, SQUID_B, BOT_B};
    fixture_wave_start(2, false, pure, ARRAY_COUNT(pure));
    native_capacity = 2;
    check_dispatch(4, 7, 3, (const enum CompositionId[]){SQUID_A, SQUID_A}, 2);
    native_capacity = 4;
    check_dispatch(4, 7, 7, (const enum CompositionId[]){SQUID_A, SQUID_B, SQUID_A}, 3);
    assert(wave_composition(0) == EMPTY && wave_composition(3) == EMPTY);

    const enum CompositionId pure_bugs[] = {BUG_A, SQUID_B, VAN_A, BUG_B};
    fixture_wave_start(8, false, pure_bugs, ARRAY_COUNT(pure_bugs));
    check_dispatch(2, 4, 1, pure_bugs, 1);
    check_dispatch(2, 4, 2, pure_bugs, 1);
    check_dispatch(2, 4, 3, pure_bugs, 1);
    check_dispatch(2, 4, 4, pure_bugs + 3, 1);

    const enum CompositionId pure_host[] = {VAN_B, BUG_A, SQUID_A, VAN_A};
    fixture_wave_start(8, false, pure_host, ARRAY_COUNT(pure_host));
    check_dispatch(8, 4, 4, (const enum CompositionId[]){VAN_B, VAN_B, VAN_B, VAN_A}, 4);
    g_carrier_ready[FACTION_BOTS] = false;
    fixture_wave_start(2, false, (const enum CompositionId[]){BOT_A, VAN_B, SQUID_B}, 3);
    check_dispatch(2, 3, 1, pure_host, 1);
    g_carrier_ready[FACTION_BOTS] = true;
    g_carrier_ready[FACTION_SQUIDS] = false;
    fixture_wave_start(2, false, (const enum CompositionId[]){SQUID_A, BOT_A}, 2);
    check_dispatch(2, 2, 1, (const enum CompositionId[]){VAN_A}, 1);
    check_dispatch(2, 2, 2, (const enum CompositionId[]){VAN_A}, 1);
    g_carrier_ready[FACTION_SQUIDS] = true;

    const enum CompositionId mixed[] = {EMPTY, BOT_A, SQUID_A, EMPTY, BOT_B, VAN_A, SQUID_B, BUG_A, VAN_B};
    fixture_wave_start(2, true, mixed, ARRAY_COUNT(mixed));
    check_dispatch(8, 3, 3, (const enum CompositionId[]){BOT_A, BOT_B}, 2);
    const enum CompositionId partitioned[] = {EMPTY, BOT_A, BOT_B, SQUID_A, EMPTY, VAN_A, SQUID_B, BUG_A, VAN_B};
    for (uint32_t i = 0; i < ARRAY_COUNT(partitioned); ++i) assert(wave_composition(i) == partitioned[i]);
    check_dispatch(4, 5, 5, (const enum CompositionId[]){SQUID_A, SQUID_B}, 2);
    check_dispatch(2, 9, 7, mixed + 5, 1);
    check_dispatch(2, 9, 8, mixed + 7, 1);
    check_dispatch(2, 9, 9, mixed + 8, 1);

    const enum CompositionId mixed_native_ship[] = {VAN_A, SQUID_B, EMPTY, BUG_A, VAN_B, SQUID_A, VAN_A, VAN_B};
    fixture_wave_start(8, true, mixed_native_ship, ARRAY_COUNT(mixed_native_ship));
    native_capacity = 3;
    check_dispatch(8, 4, 3, (const enum CompositionId[]){VAN_A, VAN_B, VAN_A}, 3);
    check_dispatch(8, 4, 4, (const enum CompositionId[]){VAN_B}, 1);
    check_dispatch(4, 6, 6, (const enum CompositionId[]){SQUID_B, SQUID_A}, 2);
    check_dispatch(2, 8, 8, mixed_native_ship + 3, 1);

    for (unsigned mode = 0; mode <= 1; ++mode) {
        fixture_wave_start(2, mode != 0, NULL, 0);
        check_dispatch(2, 0, 0, NULL, 0);
        fixture_wave_start(2, mode != 0, (const enum CompositionId[2]){EMPTY, EMPTY}, 2);
        check_dispatch(2, 2, 2, NULL, 0);
        const enum CompositionId single[] = {BUG_A, BOT_A, SQUID_A};
        const uint32_t targets[] = {2, 8, 4};
        for (size_t i = 0; i < ARRAY_COUNT(single); ++i) {
            fixture_wave_start(i == 0 ? 4 : 2, mode != 0, single + i, 1);
            check_dispatch(targets[i], 1, 1, single + i, 1);
        }
    }

    enum CompositionId bound[DISPATCH_MAX_COMPOSITIONS + 1] = {BOT_A, SQUID_A};
    bound[DISPATCH_MAX_COMPOSITIONS - 1] = BOT_B;
    fixture_wave_start(2, true, bound, DISPATCH_MAX_COMPOSITIONS);
    check_dispatch(8, 2, 2, (const enum CompositionId[]){BOT_A, BOT_B}, 2);
    check_dispatch(4, 3, 3, bound + 1, 1);
    fixture_wave_start(2, true, bound, DISPATCH_MAX_COMPOSITIONS + 1);
    check_cargo_race = false;
    check_dispatch(2, DISPATCH_MAX_COMPOSITIONS + 1, 1, bound, 1);

    for (unsigned gate = 0; gate < 4; ++gate) {
        fixture_wave_start(2, true, mixed, ARRAY_COUNT(mixed));
        check_cargo_race = false;
        if (gate == 0) active_role = HF_SESSION_JOINER;
        if (gate == 1) atomic_store(&g_carrier_switch, false);
        if (gate == 2) atomic_store(&g_mission_thread, 0);
        if (gate == 3) blocked_read = test_composition(SQUID_A) + COMPILED_SQUAD_SOURCE;
        check_dispatch(2, 9, 2, mixed + 1, 1);
        for (uint32_t i = 0; i < ARRAY_COUNT(mixed); ++i) assert(wave_composition(i) == mixed[i]);
        atomic_store(&g_mission_thread, GetCurrentThreadId());
        blocked_read = 0;
    }
    set_mission_observers(false);
    atomic_store(&g_mission_thread, 0);
    g_game_base = 0;
    puts("PASS: pure waves, stable mixed partitions, ship limits, and native pass-through");
}

#endif
