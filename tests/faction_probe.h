#ifndef GUEST_FACTION_PROBE_TEST_H
#define GUEST_FACTION_PROBE_TEST_H

#include <stdarg.h>

static HfFactionManager test_manager;
static uintptr_t test_manager_pointer = (uintptr_t)&test_manager;
static uint32_t test_buckets[8][2];
static uint32_t test_masks[8];
static HfPerceptionManager test_perception;
static uintptr_t test_perception_pointer = (uintptr_t)&test_perception;
static uint32_t test_perception_buckets[8][2];
static uint32_t test_observers[8][0x13F8 / sizeof(uint32_t)];
static uint32_t *const test_ally = &test_observers[3][0x13E8 / sizeof(uint32_t)];
static uint32_t test_template[3] = {4, 0, 8};
static uint64_t test_descriptor_resource;
static uint32_t faction_test_role = HF_SESSION_SOLO, faction_test_network_entity = 5;
static unsigned template_calls, template_logs, runtime_logs, unavailable_logs, perception_lookups;
static unsigned unify_logs[9], skip_logs, last_retries;
static char last_skip_reason[64];

static uintptr_t faction_fixture_global(HfMod *mod, const char *name)
{
    (void)mod;
    if (!strcmp(name, "PerceptionManager")) {
        ++perception_lookups;
        return (uintptr_t)&test_perception_pointer;
    }
    assert(!strcmp(name, "FactionManager"));
    return (uintptr_t)&test_manager_pointer;
}

static int faction_fixture_in_region(uintptr_t address, size_t amount, const void *base, size_t size)
{
    return address >= (uintptr_t)base && amount <= size && address - (uintptr_t)base <= size - amount;
}

static int faction_fixture_read(uintptr_t address, void *dest, size_t amount)
{
    if (!faction_fixture_in_region(address, amount, &test_manager_pointer, sizeof test_manager_pointer) &&
        !faction_fixture_in_region(address, amount, &test_manager, sizeof test_manager) &&
        !faction_fixture_in_region(address, amount, &test_buckets, sizeof test_buckets) &&
        !faction_fixture_in_region(address, amount, &test_masks, sizeof test_masks) &&
        !faction_fixture_in_region(address, amount, &test_perception_pointer, sizeof test_perception_pointer) &&
        !faction_fixture_in_region(address, amount, &test_perception, sizeof test_perception) &&
        !faction_fixture_in_region(address, amount, &test_perception_buckets, sizeof test_perception_buckets) &&
        !faction_fixture_in_region(address, amount, &test_observers, sizeof test_observers) &&
        !faction_fixture_in_region(address, amount, &test_descriptor_resource, sizeof test_descriptor_resource) &&
        !faction_fixture_in_region(address, amount, &test_template, sizeof test_template)) return 1;
    memcpy(dest, (const void *)address, amount);
    return 0;
}

static void faction_fixture_session(HfMod *mod, HfSession *session)
{
    (void)mod;
    session->role = faction_test_role;
}

static uint8_t *faction_fixture_descriptor(uint32_t entity)
{
    return entity == 5 ? (uint8_t *)&test_descriptor_resource : NULL;
}

static uintptr_t faction_fixture_function(HfMod *mod, const char *name)
{
    (void)mod;
    assert(!strcmp(name, "EntityDescriptor"));
    return (uintptr_t)faction_fixture_descriptor;
}

static uint32_t faction_fixture_network(HfMod *mod, uint32_t network)
{
    (void)mod;
    assert(network == 1);
    return faction_test_network_entity;
}

static uintptr_t faction_fixture_record(const char *component, uint64_t resource, uint32_t *stride)
{
    assert(!strcmp(component, "FactionComponentData"));
    static const uint64_t expected[] = {
        UINT64_C(0x51eea86bf6997e4e), UINT64_C(0x856e9710e45e760f), UINT64_C(0x78e1497571012c47),
    };
    assert(template_calls < ARRAY_COUNT(expected) && expected[template_calls] == resource);
    ++template_calls;
    if (template_calls == 3) return 0;
    *stride = template_calls == 1 ? sizeof test_template : 4;
    return (uintptr_t)test_template;
}

static void faction_fixture_log(HfMod *mod, const char *format, ...)
{
    (void)mod;
    char line[320];
    va_list args;
    va_start(args, format);
    vsnprintf(line, sizeof line, format, args);
    va_end(args);
    if (strstr(line, "stage=probe.faction_tpl")) {
        if (++template_logs == 1) assert(strstr(line, "u32_0=0x00000004 u32_1=0x00000000 u32_2=0x00000008"));
        if (template_logs == 2) assert(strstr(line, "found=1 stride=4 readable=0"));
        if (template_logs == 3) assert(strstr(line, "found=0 stride=0 readable=0"));
    } else if (strstr(line, "stage=probe.faction_rt")) {
        ++runtime_logs;
        if (strstr(line, "mask=unavailable")) ++unavailable_logs;
        else {
            unsigned mask;
            const char *field = strstr(line, " mask=");
            assert(field && sscanf(field, " mask=0x%x", &mask) == 1 && mask == test_masks[4]);
        }
    } else if (strstr(line, "stage=faction.unify_skip ")) {
        unsigned entity, faction, old;
        unsigned long long resource;
        assert(sscanf(line, "stage=faction.unify_skip entity=%u resource=%llx faction_mask=0x%x reason=%63s old_ally=0x%x",
                      &entity, &resource, &faction, last_skip_reason, &old) == 5);
        assert(entity && resource && faction == test_masks[4] && (old == 0 || old == *test_ally));
        ++skip_logs;
    } else if (strstr(line, "stage=faction.unify ")) {
        unsigned entity, faction, old, new, readback, verified;
        unsigned long long resource;
        assert(sscanf(line, "stage=faction.unify entity=%u resource=%llx faction_mask=0x%x old_ally=0x%x new_ally=0x%x"
                      " readback=0x%x verified=%u retries=%u", &entity, &resource, &faction, &old, &new,
                      &readback, &verified, &last_retries) == 8);
        assert(entity == 5 && resource && (faction == 2 || faction == 4 || faction == 8) && faction == test_masks[4]);
        assert(!(old & 1) && (old & 0x0e) && old != new && new == (old | 0x0e) &&
               new == *test_ally && readback == new && verified == 1);
        ++unify_logs[faction];
    }
}

static void faction_fixture_mission(HfMod *mod, bool active)
{
    const HfStateEvent event = {.from = active ? 0 : HF_STATE_MISSION, .to = active ? HF_STATE_MISSION : 0};
    on_state(mod, &event, NULL);
}

static void faction_fixture_queue(HfMod *mod, const HfSpawnEvent *spawn)
{
    test_perception_buckets[0][0] = UINT32_MAX;
    on_faction_spawn(mod, spawn, NULL);
    assert(faction_retry_count == 1);
    test_perception_buckets[0][0] = 5;
}

static void test_faction_probe(void)
{
    static const HfApi api = {
        .size = sizeof(HfApi), .global = faction_fixture_global, .read = faction_fixture_read,
        .component_record = faction_fixture_record, .log = faction_fixture_log,
        .session = faction_fixture_session, .function = faction_fixture_function,
        .entity_of_network = faction_fixture_network,
    };
    const HfApi *api_pointer = &api;
    HfMod *mod = (HfMod *)&api_pointer;
    const uintptr_t buckets = (uintptr_t)test_buckets, perception_buckets = (uintptr_t)test_perception_buckets;
    const uint32_t info[3] = {8, UINT32_MAX, 3};
    memcpy((unsigned char *)&test_manager + 0x12050, &buckets, sizeof buckets);
    memcpy((unsigned char *)&test_manager + 0x12058, info, sizeof info);
    test_manager.masks = test_masks;
    memset(test_buckets, 0xff, sizeof test_buckets);
    test_buckets[7][0] = 13;
    test_buckets[0][0] = 5;
    test_buckets[0][1] = 4;
    test_masks[4] = 8;
    memcpy((unsigned char *)&test_perception + 0x30, &perception_buckets, sizeof perception_buckets);
    memcpy((unsigned char *)&test_perception + 0x38, info, sizeof info);
    test_perception.records = test_observers;
    memset(test_perception_buckets, 0xff, sizeof test_perception_buckets);
    test_perception_buckets[7][0] = 13;
    test_perception_buckets[0][0] = 5;
    test_perception_buckets[0][1] = 3;
    *test_ally = 8;

    uint32_t mask;
    assert(read_faction_mask(mod, 5, &mask) && mask == 8);
    assert(!read_faction_mask(mod, 6, &mask));
    assert(!read_faction_mask(mod, UINT32_MAX, &mask));
    test_buckets[0][1] = 8;
    assert(!read_faction_mask(mod, 5, &mask));
    test_buckets[0][1] = 4;
    test_manager.masks = (void *)(UINTPTR_MAX - 1);
    assert(!read_faction_mask(mod, 5, &mask));
    test_manager.masks = test_masks;
    probe_faction_templates(mod, HF_EVENT_ENTITIES_READY, NULL);
    probe_faction_templates(mod, HF_EVENT_ENTITIES_READY, NULL);
    assert(template_calls == 3 && template_logs == 3);

    size_t saved_packages = package_slot_count;
    package_slot_count = 0;
    GuestConfig config = default_config;
    publish_live_config(&config);
    const uint64_t resources[] = {
        UINT64_C(0x51eea86bf6997e4e), UINT64_C(0x856e9710e45e760f), UINT64_C(0x78e1497571012c47),
        UINT64_C(0x4019623142351cb6), UINT64_C(0x4d1c334d294dfa97), UINT64_C(0x75f7e96af7dcd303),
    };
    HfSpawnEvent spawn = {{sizeof spawn, HF_ON_SPAWN, 1}, 5, 1, resources[0], 1};
    on_faction_spawn(mod, &spawn, NULL);
    assert(runtime_logs == 0);
    faction_fixture_mission(mod, true);
    for (size_t i = 0; i < ARRAY_COUNT(resources); ++i) {
        assert(faction_probe_category(resources[i]) == i);
        spawn.resource = resources[i];
        for (int j = 0; j < 8; ++j) on_faction_spawn(mod, &spawn, NULL);
    }
    assert(runtime_logs == 6 && unavailable_logs == 0 && test_masks[4] == 8 && *test_ally == 8);
    assert(!perception_lookups);
    faction_fixture_mission(mod, false);
    on_faction_spawn(mod, &spawn, NULL);
    assert(runtime_logs == 6);
    faction_fixture_mission(mod, true);
    spawn.entity = 6;
    on_faction_spawn(mod, &spawn, NULL);
    assert(runtime_logs == 7 && unavailable_logs == 1);

    config.unify_faction = true;
    publish_live_config(&config);
    spawn.entity = 5;
    spawn.resource = resources[0];
    test_descriptor_resource = spawn.resource;
    const uint32_t enemy_masks[] = {2, 4, 8};
    for (size_t i = 0; i < ARRAY_COUNT(enemy_masks); ++i) {
        uint32_t mask = enemy_masks[i];
        faction_test_role = i == 0 ? HF_SESSION_SOLO : HF_SESSION_HOST;
        test_masks[4] = mask;
        for (unsigned j = 0; j < 8; ++j) {
            *test_ally = mask | 0x10;
            on_faction_spawn(mod, &spawn, NULL);
            assert(test_masks[4] == mask && *test_ally == 0x1e && !faction_retry_count);
        }
        assert(unify_logs[mask] == 6 && last_retries == 0);
        on_faction_spawn(mod, &spawn, NULL);
        assert(test_masks[4] == mask && *test_ally == 0x1e && !faction_retry_count);
    }
    assert(test_observers[3][0x13E4 / sizeof(uint32_t)] == 0 && test_observers[3][0x13EC / sizeof(uint32_t)] == 0);
    assert(test_observers[4][0x13E8 / sizeof(uint32_t)] == 0);
    const uint32_t non_enemy_masks[] = {0, 1, 3, 5, 6, 7, 9, 12, 16, UINT32_MAX};
    unsigned prior_lookups = perception_lookups;
    for (size_t i = 0; i < ARRAY_COUNT(non_enemy_masks); ++i) {
        test_masks[4] = non_enemy_masks[i];
        *test_ally = 2;
        on_faction_spawn(mod, &spawn, NULL);
        assert(test_masks[4] == non_enemy_masks[i] && *test_ally == 2 && !faction_retry_count);
    }
    for (size_t i = PROBE_HELLDIVER; i <= PROBE_SEAF; ++i) {
        spawn.resource = resources[i];
        test_masks[4] = 1;
        on_faction_spawn(mod, &spawn, NULL);
        assert(test_masks[4] == 1 && *test_ally == 2 && faction_retry_count == 0);
    }
    spawn.resource = resources[0];
    assert(runtime_logs == 7);

    faction_test_role = HF_SESSION_JOINER;
    test_masks[4] = 2;
    on_faction_spawn(mod, &spawn, NULL);
    assert(test_masks[4] == 2 && *test_ally == 2 && faction_retry_count == 0);
    assert(perception_lookups == prior_lookups);
    faction_test_role = HF_SESSION_HOST;
    faction_fixture_mission(mod, false);
    on_faction_spawn(mod, &spawn, NULL);
    assert(test_masks[4] == 2 && *test_ally == 2 && faction_retry_count == 0);
    faction_fixture_mission(mod, true);

    memset(unify_logs, 0, sizeof unify_logs);
    const uint32_t unsafe_allies[] = {0, 1, 3, 0x0f, 0x10};
    for (size_t i = 0; i < ARRAY_COUNT(unsafe_allies); ++i) {
        *test_ally = unsafe_allies[i];
        on_faction_spawn(mod, &spawn, NULL);
        for (unsigned tick = 0; tick < 6; ++tick) {
            assert(faction_retry_count == 1 && skip_logs == i);
            on_game_thread(mod, 0, NULL);
            assert(test_masks[4] == 2 && *test_ally == unsafe_allies[i]);
        }
        assert(faction_retry_count == 0 && skip_logs == i + 1 && !unify_logs[2]);
        assert(!strcmp(last_skip_reason, i == 0 ? "ally_uninitialized" : "ally_unexpected"));
    }

    *test_ally = 2;
    test_perception_buckets[0][0] = UINT32_MAX;
    on_faction_spawn(mod, &spawn, NULL);
    for (unsigned tick = 0; tick < 5; ++tick) {
        on_game_thread(mod, 0, NULL);
        assert(faction_retry_count == 1 && *test_ally == 2 && skip_logs == 5);
    }
    test_perception_buckets[0][0] = 5;
    on_game_thread(mod, 0, NULL);
    assert(test_masks[4] == 2 && *test_ally == 0x0e && !faction_retry_count);
    assert(unify_logs[2] == 1 && last_retries == 6);

    *test_ally = 0;
    on_faction_spawn(mod, &spawn, NULL);
    on_game_thread(mod, 0, NULL);
    assert(faction_retry_count == 1 && *test_ally == 0);
    *test_ally = 2;
    on_game_thread(mod, 0, NULL);
    assert(test_masks[4] == 2 && *test_ally == 0x0e && !faction_retry_count);
    assert(unify_logs[2] == 2 && last_retries == 2);

    *test_ally = 2;
    test_perception_buckets[0][0] = UINT32_MAX;
    for (unsigned i = 0; i < 2; ++i) {
        on_faction_spawn(mod, &spawn, NULL);
        for (unsigned tick = 0; tick < 6; ++tick) on_game_thread(mod, 0, NULL);
        assert(test_masks[4] == 2 && *test_ally == 2 && !faction_retry_count && skip_logs == 6);
        assert(!strcmp(last_skip_reason, "perception_unavailable"));
    }
    test_perception_buckets[0][0] = 5;

    for (unsigned i = 0; i < 4; ++i) {
        test_perception_pointer = i == 0 ? 0 : (uintptr_t)&test_perception;
        test_perception.records = i == 1 ? NULL : i == 2 ? (void *)(UINTPTR_MAX - 3) : test_observers;
        test_perception_buckets[0][1] = i == 3 ? 8 : 3;
        on_faction_spawn(mod, &spawn, NULL);
        assert(test_masks[4] == 2 && *test_ally == 2 && faction_retry_count == 1);
        for (unsigned tick = 0; tick < 6; ++tick) on_game_thread(mod, 0, NULL);
        assert(test_masks[4] == 2 && *test_ally == 2 && !faction_retry_count);
    }
    test_perception_buckets[0][1] = 3;

    faction_fixture_queue(mod, &spawn);
    faction_test_network_entity = 6;
    on_game_thread(mod, 0, NULL);
    assert(test_masks[4] == 2 && *test_ally == 2 && !faction_retry_count);
    faction_test_network_entity = 5;
    faction_fixture_queue(mod, &spawn);
    test_descriptor_resource = resources[1];
    on_game_thread(mod, 0, NULL);
    assert(test_masks[4] == 2 && *test_ally == 2 && !faction_retry_count);
    test_descriptor_resource = spawn.resource;
    faction_fixture_queue(mod, &spawn);
    faction_test_role = HF_SESSION_JOINER;
    on_game_thread(mod, 0, NULL);
    assert(test_masks[4] == 2 && *test_ally == 2 && !faction_retry_count);
    faction_test_role = HF_SESSION_HOST;
    faction_fixture_queue(mod, &spawn);
    config.unify_faction = false;
    publish_live_config(&config);
    on_faction_spawn(mod, &spawn, NULL);
    on_game_thread(mod, 0, NULL);
    assert(test_masks[4] == 2 && *test_ally == 2 && !faction_retry_count && skip_logs == 6);
    config.unify_faction = true;
    publish_live_config(&config);
    faction_fixture_queue(mod, &spawn);
    config.unify_faction = false;
    publish_live_config(&config);
    config.unify_faction = true;
    publish_live_config(&config);
    on_game_thread(mod, 0, NULL);
    assert(test_masks[4] == 2 && *test_ally == 2 && !faction_retry_count);
    faction_fixture_queue(mod, &spawn);
    faction_fixture_mission(mod, false);
    faction_fixture_mission(mod, true);
    on_game_thread(mod, 0, NULL);
    assert(test_masks[4] == 2 && *test_ally == 2 && !faction_retry_count);

    faction_fixture_mission(mod, false);
    config.unify_faction = false;
    publish_live_config(&config);
    package_slot_count = saved_packages;
    puts("PASS: faction probes, three observer masks, strict guards, six-tick retries, and log quotas");
}

#endif
