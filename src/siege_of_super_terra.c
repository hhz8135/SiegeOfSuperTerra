#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <ctype.h>
#include <math.h>
#include <stdbool.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hellforge_mod.h"
#include "hellforge_functions.h"
#include "package_loading.h"

#define ARRAY_COUNT(array) (sizeof (array) / sizeof (array)[0])
#define GUEST_PREFIX "local/guest_faction/"
#define BUGS_LIGHT GUEST_PREFIX "bugs_light"
#define BUGS_MEDIUM GUEST_PREFIX "bugs_medium"
#define BUGS_HEAVY GUEST_PREFIX "bugs_heavy"
#define BOTS_LIGHT GUEST_PREFIX "bots_light"
#define BOTS_MEDIUM GUEST_PREFIX "bots_medium"
#define BOTS_HEAVY GUEST_PREFIX "bots_heavy"
#define SQUIDS_LIGHT GUEST_PREFIX "squids_light"
#define SQUIDS_MEDIUM GUEST_PREFIX "squids_medium"
#define SQUIDS_HEAVY GUEST_PREFIX "squids_heavy"
#define ALL_FACTIONS (HF_ENEMY_TERMINIDS | HF_ENEMY_AUTOMATONS | HF_ENEMY_ILLUMINATE)
#define BUG_GUESTS (HF_ENEMY_AUTOMATONS | HF_ENEMY_ILLUMINATE)
#define BOT_GUESTS (HF_ENEMY_TERMINIDS | HF_ENEMY_ILLUMINATE)
#define SQUID_GUESTS (HF_ENEMY_TERMINIDS | HF_ENEMY_AUTOMATONS)

enum {
    COMPILED_SQUAD_STRIDE = 0xD8,
    COMPILED_SQUAD_SOURCE = 0xA8,
    COMPILED_SQUAD_RESOURCE = 0xB0,
    PACKAGE_DELAY_MS = 2000,
    PACKAGE_POLL_MS = 250,
    PACKAGE_TIMEOUT_MS = 90000,
};

/* The native mission roster loads vanilla units and their packages. */
#define ENEMY(key, id, rosters, group_name, level, points, slots, cap, unit_size, ...) \
    { .size = sizeof(HfEnemy), .name = GUEST_PREFIX key, .unit = UINT64_C(id), .like = 0, \
      .factions = rosters, .group = group_name, .lowest_level = level, .highest_level = 10, \
      .weights = {__VA_ARGS__}, .cost = points, .budget = slots, .alive_cap = cap, .size_class = unit_size, \
      .flags = 0, .packages = {0, 0} }

static const HfEnemy enemies[] = {
    ENEMY("scavenger_t1", 0x51eea86bf6997e4e, BUG_GUESTS, BUGS_LIGHT, 1, 6.0f, 1.0f, 20, 0,
          1.0f, 1.0f, 1.0f, 0.95f, 0.9f, 0.85f, 0.8f, 0.75f, 0.7f, 0.7f),
    ENEMY("pouncer", 0xaab438596f5e8fd9, BUG_GUESTS, BUGS_LIGHT, 1, 8.0f, 1.0f, 20, 0,
          0.7f, 0.75f, 0.8f, 0.85f, 0.9f, 0.95f, 1.0f, 1.0f, 1.0f, 1.0f),
    ENEMY("bile_spitter", 0x72a83e49ced6db3d, BUG_GUESTS, BUGS_LIGHT, 1, 8.0f, 1.0f, 20, 0,
          0.5f, 0.55f, 0.6f, 0.65f, 0.7f, 0.75f, 0.8f, 0.85f, 0.9f, 0.9f),
    ENEMY("hunter_t1", 0x3d0e03e2d574e1ca, BUG_GUESTS, BUGS_LIGHT, 2, 12.0f, 1.0f, 20, 0,
          0.0f, 0.2f, 0.35f, 0.5f, 0.65f, 0.8f, 0.9f, 1.0f, 1.1f, 1.2f),
    ENEMY("warrior_t1", 0xbe39e313a1e46bb9, BUG_GUESTS, BUGS_MEDIUM, 1, 15.0f, 1.0f, 10, 1,
          1.0f, 1.0f, 1.0f, 1.0f, 0.95f, 0.9f, 0.85f, 0.8f, 0.75f, 0.7f),
    ENEMY("brood_commander", 0xd522fd4748d443a5, BUG_GUESTS, BUGS_MEDIUM, 3, 40.0f, 2.0f, 10, 1,
          0.0f, 0.0f, 0.15f, 0.25f, 0.35f, 0.45f, 0.55f, 0.65f, 0.75f, 0.85f),
    ENEMY("charger", 0x1a7fcdff98c664b0, BUG_GUESTS, BUGS_HEAVY, 4, 100.0f, 4.0f, 2, 2,
          0.0f, 0.0f, 0.0f, 0.2f, 0.35f, 0.5f, 0.65f, 0.8f, 0.95f, 1.1f),

    ENEMY("assault_raider", 0x856e9710e45e760f, BOT_GUESTS, BOTS_LIGHT, 1, 8.0f, 1.0f, 20, 0,
          1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f),
    ENEMY("commissar", 0xa71aafd82c6ebc92, BOT_GUESTS, BOTS_LIGHT, 1, 10.0f, 1.0f, 20, 0,
          0.3f, 0.35f, 0.4f, 0.45f, 0.5f, 0.5f, 0.55f, 0.55f, 0.6f, 0.6f),
    ENEMY("berserker", 0xa6a68d8af177f3a1, BOT_GUESTS, BOTS_MEDIUM, 1, 18.0f, 1.0f, 10, 1,
          1.0f, 1.0f, 1.0f, 0.95f, 0.9f, 0.85f, 0.8f, 0.75f, 0.7f, 0.7f),
    ENEMY("devastator", 0xae63e525853d7044, BOT_GUESTS, BOTS_MEDIUM, 1, 25.0f, 1.0f, 10, 1,
          0.35f, 0.45f, 0.55f, 0.65f, 0.75f, 0.85f, 0.95f, 1.0f, 1.0f, 1.0f),
    ENEMY("scout_strider", 0xf8131632aa867107, BOT_GUESTS, BOTS_MEDIUM, 2, 35.0f, 2.0f, 10, 1,
          0.0f, 0.2f, 0.35f, 0.5f, 0.65f, 0.75f, 0.85f, 0.95f, 1.0f, 1.05f),
    ENEMY("hulk_bruiser", 0x137988cea16458f7, BOT_GUESTS, BOTS_HEAVY, 4, 100.0f, 4.0f, 2, 2,
          0.0f, 0.0f, 0.0f, 0.2f, 0.35f, 0.5f, 0.65f, 0.8f, 0.95f, 1.1f),

    ENEMY("voteless", 0x78e1497571012c47, SQUID_GUESTS, SQUIDS_LIGHT, 1, 5.0f, 1.0f, 20, 0,
          1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f),
    ENEMY("overseer", 0xda40bb347c7447f2, SQUID_GUESTS, SQUIDS_MEDIUM, 1, 24.0f, 1.0f, 10, 1,
          1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f),
    ENEMY("elevated_overseer", 0x604a794ec45bb820, SQUID_GUESTS, SQUIDS_MEDIUM, 1, 28.0f, 1.0f, 10, 1,
          0.2f, 0.25f, 0.35f, 0.45f, 0.55f, 0.65f, 0.75f, 0.85f, 0.95f, 1.0f),
    ENEMY("harvester", 0x965eae5a51acdd4a, SQUID_GUESTS, SQUIDS_HEAVY, 4, 120.0f, 5.0f, 2, 2,
          0.0f, 0.0f, 0.0f, 0.15f, 0.25f, 0.4f, 0.55f, 0.7f, 0.85f, 1.0f),
    ENEMY("fleshmob", 0x67dc32dca4f02d33, SQUID_GUESTS, SQUIDS_HEAVY, 4, 80.0f, 3.0f, 2, 2,
          0.0f, 0.0f, 0.0f, 0.35f, 0.5f, 0.65f, 0.75f, 0.85f, 0.95f, 1.05f),
};
#undef ENEMY

#define SQUAD(key, rosters, squad_kind, level, scale, ...) \
    { .size = sizeof(HfEnemySquad), .name = GUEST_PREFIX key, .factions = rosters, \
      .kind = squad_kind, .lowest_level = level, .highest_level = 10, \
      .weight = scale, .members = {__VA_ARGS__} }

static const HfEnemySquad squads[] = {
    SQUAD("patrol_bugs", BUG_GUESTS, HF_SQUAD_PATROL, 1, 1.0f, {BUGS_LIGHT, 4}, {BUGS_MEDIUM, 2}),
    SQUAD("patrol_bots", BOT_GUESTS, HF_SQUAD_PATROL, 1, 1.0f, {BOTS_LIGHT, 4}, {BOTS_MEDIUM, 2}),
    SQUAD("patrol_squids", SQUID_GUESTS, HF_SQUAD_PATROL, 1, 1.0f, {SQUIDS_LIGHT, 5}, {SQUIDS_MEDIUM, 2}),
    SQUAD("patrol_bugs_heavy", BUG_GUESTS, HF_SQUAD_PATROL, 5, 0.5f,
          {BUGS_HEAVY, 1}, {BUGS_LIGHT, 3}, {BUGS_MEDIUM, 1}),
    SQUAD("patrol_bots_heavy", BOT_GUESTS, HF_SQUAD_PATROL, 5, 0.5f,
          {BOTS_HEAVY, 1}, {BOTS_LIGHT, 3}, {BOTS_MEDIUM, 1}),
    SQUAD("patrol_squids_heavy", SQUID_GUESTS, HF_SQUAD_PATROL, 5, 0.5f,
          {SQUIDS_HEAVY, 1}, {SQUIDS_LIGHT, 4}, {SQUIDS_MEDIUM, 1}),
    /* Outpost pools apply at all difficulties and draw from Behavior-backed groups. */
    SQUAD("outpost_bugs", BUG_GUESTS, HF_SQUAD_OUTPOST, 1, 1.0f, {BUGS_LIGHT, 999}, {BUGS_MEDIUM, 999}),
    SQUAD("outpost_bots", BOT_GUESTS, HF_SQUAD_OUTPOST, 1, 1.0f, {BOTS_LIGHT, 999}, {BOTS_MEDIUM, 999}),
    SQUAD("outpost_squids", SQUID_GUESTS, HF_SQUAD_OUTPOST, 1, 1.0f, {SQUIDS_LIGHT, 999}, {SQUIDS_MEDIUM, 999}),
    SQUAD("encounter_bugs", BUG_GUESTS, HF_SQUAD_ENCOUNTER, 1, 1.0f, {BUGS_LIGHT, 3}, {BUGS_MEDIUM, 1}),
    SQUAD("encounter_bots", BOT_GUESTS, HF_SQUAD_ENCOUNTER, 1, 1.0f, {BOTS_LIGHT, 3}, {BOTS_MEDIUM, 1}),
    SQUAD("encounter_squids", SQUID_GUESTS, HF_SQUAD_ENCOUNTER, 1, 1.0f, {SQUIDS_LIGHT, 4}, {SQUIDS_MEDIUM, 1}),
};
#undef SQUAD

enum GuestFaction {
    FACTION_BUGS,
    FACTION_BOTS,
    FACTION_SQUIDS,
    FACTION_COUNT,
};

static const struct {
    uint32_t faction;
    const char *config_key;
    uint64_t package;
    uint32_t director_race;
} guest_factions[FACTION_COUNT] = {
    [FACTION_BUGS] = {HF_ENEMY_TERMINIDS, "enable_bugs", UINT64_C(0x89de9c3d26d2adc1), 2},
    [FACTION_BOTS] = {HF_ENEMY_AUTOMATONS, "enable_bots", UINT64_C(0xfdf011daecf24312), 8},
    [FACTION_SQUIDS] = {HF_ENEMY_ILLUMINATE, "enable_squids", UINT64_C(0x046d4441a6dae0a9), 4},
};
static const uint64_t bug_breach_vfx_package = UINT64_C(0x48755fddb4b0d1a4);

typedef struct {
    bool enabled;
    uint32_t factions;
    float patrol_weight;
    bool outpost_enabled;
    float encounter_weight;
    bool observe_reinforce;
    bool carrier_switch;
    bool mixed_reinforce_waves;
    bool enable_heavy;
    bool unify_faction;
} GuestConfig;

static const GuestConfig default_config = {
    .enabled = true,
    .factions = ALL_FACTIONS,
    .patrol_weight = 8.0f,
    .outpost_enabled = true,
    .encounter_weight = 3.0f,
    .observe_reinforce = true,
    .carrier_switch = true,
    .enable_heavy = true,
};
static GuestConfig g_cfg;
static atomic_bool g_carrier_switch, g_mixed_reinforce_waves, g_unify_faction;
static atomic_uint g_unify_epoch;
static SRWLOCK g_unify_lock = SRWLOCK_INIT;

static void publish_live_config(const GuestConfig *config)
{
    atomic_store_explicit(&g_carrier_switch, config->carrier_switch, memory_order_relaxed);
    atomic_store_explicit(&g_mixed_reinforce_waves, config->mixed_reinforce_waves, memory_order_relaxed);
    AcquireSRWLockExclusive(&g_unify_lock);
    if (atomic_exchange_explicit(&g_unify_faction, config->unify_faction, memory_order_relaxed) !=
        config->unify_faction)
        atomic_fetch_add_explicit(&g_unify_epoch, 1, memory_order_relaxed);
    ReleaseSRWLockExclusive(&g_unify_lock);
}

enum { WEIGHT_MAX = 30 };

static int clamp_menu_value(double value, int max)
{
    if (!isfinite(value)) return -1;
    if (value <= 0) return 0;
    if (value >= max) return max;
    return (int)(value + 0.5);
}

static char *trim(char *text)
{
    while (isspace((unsigned char)*text)) ++text;
    size_t length = strlen(text);
    while (length && isspace((unsigned char)text[length - 1])) --length;
    text[length] = '\0';
    return text;
}

static void apply_config_line(GuestConfig *result, char *line)
{
    char *equals = strchr(line, '=');
    if (!equals) return;
    *equals = '\0';
    const char *key = trim(line);
    const char *value = trim(equals + 1);
    char *end;

    float *weight_setting = NULL;
    if (strcmp(key, "patrol_weight") == 0) weight_setting = &result->patrol_weight;
    if (strcmp(key, "encounter_weight") == 0) weight_setting = &result->encounter_weight;
    if (weight_setting) {
        double weight = strtod(value, &end);
        int step = clamp_menu_value(weight, WEIGHT_MAX);
        if (end != value && !*end && weight >= 0 && step >= 0)
            *weight_setting = (float)step;
        return;
    }

    long number = strtol(value, &end, 10);
    if (end == value || *end || (number != 0 && number != 1)) return;
    if (strcmp(key, "enabled") == 0) result->enabled = number == 1;
    if (strcmp(key, "outpost_enabled") == 0) result->outpost_enabled = number == 1;
    if (strcmp(key, "observe_reinforce") == 0) result->observe_reinforce = number == 1;
    if (strcmp(key, "carrier_switch") == 0) result->carrier_switch = number == 1;
    if (strcmp(key, "mixed_reinforce_waves") == 0) result->mixed_reinforce_waves = number == 1;
    if (strcmp(key, "enable_heavy") == 0) result->enable_heavy = number == 1;
    if (strcmp(key, "unify_faction") == 0) result->unify_faction = number == 1;
    for (size_t i = 0; i < ARRAY_COUNT(guest_factions); ++i) {
        if (strcmp(key, guest_factions[i].config_key) != 0) continue;
        if (number) result->factions |= guest_factions[i].faction;
        else result->factions &= ~guest_factions[i].faction;
        break;
    }
}

static wchar_t *config_path(void)
{
    static const wchar_t suffix[] = L"\\CowboyBingus\\Helldivers2\\SiegeOfSuperTerra.ini";
    DWORD capacity = GetEnvironmentVariableW(L"LOCALAPPDATA", NULL, 0);
    if (!capacity) return NULL;
    wchar_t *path = malloc(((size_t)capacity + ARRAY_COUNT(suffix)) * sizeof *path);
    if (!path) return NULL;
    DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", path, capacity);
    if (!length || length >= capacity) {
        free(path);
        return NULL;
    }
    memcpy(path + length, suffix, sizeof suffix);
    return path;
}

static GuestConfig read_config(const wchar_t *path)
{
    GuestConfig result = default_config;
    FILE *file = path ? _wfopen(path, L"rb") : NULL;
    if (!file) return result;

    char buffer[512];
    bool first_line = true;
    while (fgets(buffer, sizeof buffer, file)) {
        char *line = buffer;
        if (first_line && strncmp(line, "\xef\xbb\xbf", 3) == 0) line += 3;
        first_line = false;
        char *comment = strpbrk(line, "#;");
        bool complete = strchr(line, '\n') != NULL || feof(file);
        if (!complete) {
            int next = fgetc(file);
            complete = next == '\n' || next == EOF;
            while (next != '\n' && next != EOF) next = fgetc(file);
        }
        if (comment) *comment = '\0';
        if (complete || comment) apply_config_line(&result, line);
    }
    if (ferror(file)) result = default_config;
    fclose(file);
    return result;
}

static bool save_config(const wchar_t *path, const GuestConfig *config)
{
    if (!path) return false;
    const wchar_t *filename = wcsrchr(path, L'\\');
    wchar_t directory[MAX_PATH];
    if (!filename || filename - path >= MAX_PATH) return false;
    size_t length = (size_t)(filename - path);
    memcpy(directory, path, length * sizeof *directory);
    directory[length] = L'\0';
    wchar_t *parent = wcsrchr(directory, L'\\');
    if (parent) {
        *parent = L'\0';
        CreateDirectoryW(directory, NULL);
        *parent = L'\\';
    }
    CreateDirectoryW(directory, NULL);
    wchar_t temp[MAX_PATH];
    if (!GetTempFileNameW(directory, L"sgf", 0, temp)) return false;

    FILE *file = _wfopen(temp, L"wb");
    bool ok = file && fprintf(file,
        "enabled=%d\r\nenable_bugs=%d\r\nenable_bots=%d\r\nenable_squids=%d\r\n"
        "patrol_weight=%d\r\noutpost_enabled=%d\r\nencounter_weight=%d\r\n"
        "observe_reinforce=%d\r\ncarrier_switch=%d\r\nmixed_reinforce_waves=%d\r\nenable_heavy=%d\r\nunify_faction=%d\r\n",
        config->enabled, !!(config->factions & HF_ENEMY_TERMINIDS), !!(config->factions & HF_ENEMY_AUTOMATONS),
        !!(config->factions & HF_ENEMY_ILLUMINATE), (int)config->patrol_weight, config->outpost_enabled,
        (int)config->encounter_weight, config->observe_reinforce, config->carrier_switch,
        config->mixed_reinforce_waves, config->enable_heavy, config->unify_faction) >= 0;
    if (file && fclose(file) != 0) ok = false;
    if (ok && MoveFileExW(temp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
    DeleteFileW(temp);
    return false;
}

static bool is_heavy_group(const char *group)
{
    return strcmp(group, BUGS_HEAVY) == 0 || strcmp(group, BOTS_HEAVY) == 0 || strcmp(group, SQUIDS_HEAVY) == 0;
}

/* The source row stores each group key and count in a 12-byte member record. */
typedef struct {
    uint32_t key;
    uint32_t count;
    uint32_t reserved;
} SourceSquadMember;

static SourceSquadMember guest_squad_members[ARRAY_COUNT(squads)][HF_SQUAD_MEMBERS];

static void register_guests(const HfApi *api, HfMod *mod, const GuestConfig *config)
{
    for (size_t i = 0; i < ARRAY_COUNT(enemies); ++i) {
        const HfEnemy *enemy = &enemies[i];
        if (!(config->factions & ~enemy->factions) || (!config->enable_heavy && is_heavy_group(enemy->group)))
            continue;
        int result = api->add_enemy(mod, enemy);
        api->log(mod, "stage=enemy.register name=%s unit=%016llx result=%d",
                 enemy->name, (unsigned long long)enemy->unit, result);
    }
    const float kind_weights[] = {
        [HF_SQUAD_PATROL] = config->patrol_weight,
        [HF_SQUAD_OUTPOST] = config->outpost_enabled ? 1.0f : 0.0f,
        [HF_SQUAD_ENCOUNTER] = config->encounter_weight,
    };
    for (size_t i = 0; i < ARRAY_COUNT(squads); ++i) {
        HfEnemySquad squad = squads[i];
        if (!(config->factions & ~squad.factions) || (!config->enable_heavy && is_heavy_group(squad.members[0].group)))
            continue;
        squad.weight *= kind_weights[squad.kind];
        if (squad.weight <= 0.0f) continue;
        int result = api->add_enemy_squad(mod, &squad);
        if (!result && api->resource_hash && (squad.kind == HF_SQUAD_ENCOUNTER ||
            (squad.kind == HF_SQUAD_PATROL && config->observe_reinforce))) {
            for (size_t j = 0; j < HF_SQUAD_MEMBERS && squad.members[j].group; ++j) {
                uint32_t key = (uint32_t)(api->resource_hash(squad.members[j].group) >> 32);
                guest_squad_members[i][j] = (SourceSquadMember){key, squad.members[j].count, 0};
            }
        }
        api->log(mod, "stage=squad.register name=%s kind=%u weight=%g result=%d",
                 squad.name, squad.kind, squad.weight, result);
    }
}

static HfMod *g_mod;
#include "siege_options.h"

static HfFn_SpawnSquad original_spawn_squad;
static atomic_ulong g_mission_thread;
static bool g_carrier_ready[FACTION_COUNT];

typedef struct {
    unsigned limit;
    atomic_uint used;
} MissionQuota;

/* The saturated value also disables logging outside missions. */
#define MISSION_QUOTA(max) { (max), (max) }
static MissionQuota spawn_logs[] = {
    MISSION_QUOTA(5),  /* ProducedFighter and other reasons */
    MISSION_QUOTA(15), /* Patrol */
    MISSION_QUOTA(5),  /* GuardForce */
    MISSION_QUOTA(15), /* Encounter */
};
static MissionQuota carrier_logs = MISSION_QUOTA(30);
static MissionQuota dispatch_pass_logs = MISSION_QUOTA(20);
static MissionQuota faction_unify_logs[FACTION_COUNT] = {
    [FACTION_BUGS] = MISSION_QUOTA(6),
    [FACTION_BOTS] = MISSION_QUOTA(6),
    [FACTION_SQUIDS] = MISSION_QUOTA(6),
};
static MissionQuota faction_skip_logs = MISSION_QUOTA(6);
enum {
    PROBE_VANILLA = FACTION_COUNT,
    PROBE_HELLDIVER,
    PROBE_SEAF,
    PROBE_CATEGORY_COUNT,
};
/* One sample per species or control category, six total per mission. */
static MissionQuota faction_spawn_logs[PROBE_CATEGORY_COUNT] = {
    [FACTION_BUGS] = MISSION_QUOTA(1),
    [FACTION_BOTS] = MISSION_QUOTA(1),
    [FACTION_SQUIDS] = MISSION_QUOTA(1),
    [PROBE_VANILLA] = MISSION_QUOTA(1),
    [PROBE_HELLDIVER] = MISSION_QUOTA(1),
    [PROBE_SEAF] = MISSION_QUOTA(1),
};
#undef MISSION_QUOTA

static void set_mission_quota(MissionQuota *quota, bool active)
{
    atomic_store_explicit(&quota->used, active ? 0 : quota->limit, memory_order_relaxed);
}

static void set_mission_observers(bool active)
{
    for (size_t i = 0; i < ARRAY_COUNT(spawn_logs); ++i) set_mission_quota(&spawn_logs[i], active);
    set_mission_quota(&carrier_logs, active);
    set_mission_quota(&dispatch_pass_logs, active);
    for (size_t i = 0; i < ARRAY_COUNT(faction_unify_logs); ++i)
        set_mission_quota(&faction_unify_logs[i], active);
    set_mission_quota(&faction_skip_logs, active);
    for (size_t i = 0; i < ARRAY_COUNT(faction_spawn_logs); ++i)
        set_mission_quota(&faction_spawn_logs[i], active);
}

static bool reserve_log(MissionQuota *quota)
{
    unsigned count = atomic_load_explicit(&quota->used, memory_order_relaxed);
    while (count < quota->limit) {
        if (atomic_compare_exchange_weak_explicit(&quota->used, &count, count + 1,
                                                  memory_order_relaxed, memory_order_relaxed)) return true;
    }
    return false;
}

typedef struct {
    const char *name;
    uint32_t kind;
    uintptr_t offset;
    uintptr_t count_offset;
    uint32_t capacity;
} CompiledPool;

/* Inline arrays and limits from the build 25480438 director's plan. */
static const CompiledPool compiled_pools[] = {
    {"patrol", HF_SQUAD_PATROL, 0x3A538, 0x5187C, 96},
    {"encounter", HF_SQUAD_ENCOUNTER, 0x432F8, 0x5188C, 64},
};

static const CompiledPool *find_compiled_pool(const HfApi *api, uintptr_t hive, uintptr_t comp,
                                              int *slot, uint32_t *pool_count)
{
    if (!hive || comp < hive) return NULL;
    uintptr_t offset = comp - hive;
    for (size_t i = 0; i < ARRAY_COUNT(compiled_pools); ++i) {
        const CompiledPool *pool = &compiled_pools[i];
        if (offset < pool->offset || hive > UINTPTR_MAX - pool->count_offset) continue;
        uintptr_t delta = offset - pool->offset;
        uintptr_t index = delta / COMPILED_SQUAD_STRIDE;
        if (index >= pool->capacity || delta % COMPILED_SQUAD_STRIDE) continue;
        uint32_t count;
        if (api->read(hive + pool->count_offset, &count, sizeof count) != 0 ||
            count > pool->capacity || index >= count) return NULL;
        *slot = (int)index;
        *pool_count = count;
        return pool;
    }
    return NULL;
}

static bool read_composition_members(const HfApi *api, uintptr_t comp, SourceSquadMember members[HF_SQUAD_MEMBERS])
{
    uintptr_t source;
    size_t size = HF_SQUAD_MEMBERS * sizeof *members;
    if (!comp || comp > UINTPTR_MAX - COMPILED_SQUAD_SOURCE - sizeof source ||
        api->read(comp + COMPILED_SQUAD_SOURCE, &source, sizeof source)) return false;
    if (source) return source <= UINTPTR_MAX - size && !api->read(source, members, size);
    memset(members, 0, size);
    return true;
}

static const HfEnemySquad *identify_guest_squad(const SourceSquadMember members[HF_SQUAD_MEMBERS], uint32_t kind)
{
    for (size_t i = 0; i < ARRAY_COUNT(squads); ++i) {
        const SourceSquadMember *guest = guest_squad_members[i];
        if (squads[i].kind != kind || !guest[0].key) continue;
        size_t j = 0;
        while (j < HF_SQUAD_MEMBERS && members[j].key == guest[j].key &&
               members[j].count == guest[j].count) ++j;
        if (j == HF_SQUAD_MEMBERS) return &squads[i];
    }
    return NULL;
}

static void *observe_spawn_squad(void *hivemind, void *composition, const float *position, uint32_t reason,
                                uint32_t flags, uint64_t s6, uint64_t s7, uint64_t s8, float s9, uint32_t s10)
{
    size_t bucket = reason < ARRAY_COUNT(spawn_logs) ? reason : 0;
    if (!reserve_log(&spawn_logs[bucket]))
        return original_spawn_squad(hivemind, composition, position, reason, flags, s6, s7, s8, s9, s10);

    const HfApi *api = HF_API(g_mod);
    float pos[3] = {NAN, NAN, NAN};
    float snapshot[3];
    if (position && api->read((uintptr_t)position, snapshot, sizeof snapshot) == 0)
        memcpy(pos, snapshot, sizeof pos);
    uintptr_t comp = (uintptr_t)composition;
    int slot = -1;
    uint32_t pool_count = 0;
    const CompiledPool *pool = find_compiled_pool(api, (uintptr_t)hivemind, comp, &slot, &pool_count);
    SourceSquadMember members[HF_SQUAD_MEMBERS];
    const HfEnemySquad *guest = pool && read_composition_members(api, comp, members) ?
                              identify_guest_squad(members, pool->kind) : NULL;
    uint64_t comp_res = 0;
    bool comp_res_read = comp && comp <= UINTPTR_MAX - COMPILED_SQUAD_RESOURCE &&
                         api->read(comp + COMPILED_SQUAD_RESOURCE, &comp_res, sizeof comp_res) == 0;
    void *result = original_spawn_squad(hivemind, composition, position, reason, flags, s6, s7, s8, s9, s10);
    api->log(g_mod, "stage=squad.spawn reason=%u pool=%s pool_index=%d pool_count=%u guest_squad=%s"
             " comp_res=%016llx comp_res_read=%u flags=0x%x comp=%p s6=%p ret=%p pos=(%.1f,%.1f,%.1f)"
             " hivemind=%p pos_ptr=%p s7=0x%016llx s8=0x%016llx s9=%a s10=%u",
             reason, pool ? pool->name : "unknown", slot, pool_count, guest ? guest->name : "unknown",
             (unsigned long long)(comp_res_read ? comp_res : 0), (unsigned)comp_res_read,
             flags, composition, (void *)(uintptr_t)s6, result, pos[0], pos[1], pos[2],
             hivemind, (const void *)position, (unsigned long long)s7, (unsigned long long)s8, s9, s10);
    return result;
}

typedef float (*ReinforceDispatch)(void *manager, uint32_t slot, uintptr_t opaque);
static ReinforceDispatch g_orig_reinforce_dispatch;
static uintptr_t g_game_base;
static bool dispatch_in_progress;

enum {
    kReinforceDispatchRva = 0x8B7900,
    DIRECTOR_POINTER_RVA = 0x3326D10,
    DIRECTOR_RACE_OFFSET = 0x518BC,
    DISPATCH_WAVES_OFFSET = 0x970,
    DISPATCH_STATES_OFFSET = 0x978,
    DISPATCH_WAVE_STRIDE = 0x10D8,
    DISPATCH_STATE_STRIDE = 0x38,
    DISPATCH_CURSOR_OFFSET = 0x2C,
    DISPATCH_LIMIT_OFFSET = 0x1000,
    DISPATCH_MAX_COMPOSITIONS = 64,
    DISPATCH_POS_CURSOR = 0x30,
    DISPATCH_POS_LIMIT = 0x100C,
    DISPATCH_POS_RECORDS = 0x1010,
    DISPATCH_POS_ORDER = 0x1090,
    DISPATCH_POS_STRIDE = 0x10,
    DISPATCH_POS_KEY = 0x0C,
    DISPATCH_POS_CAPACITY = (DISPATCH_POS_ORDER - DISPATCH_POS_RECORDS) / DISPATCH_POS_STRIDE,
};

static const uint8_t kReinforceDispatchFingerprint[28] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10,
    0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x41, 0x54, 0x41, 0x55,
    0x41, 0x56, 0x41, 0x57, 0x48, 0x83, 0xEC, 0x70,
};

typedef struct {
    uintptr_t wave;
    uintptr_t state;
    int cursor_start;
    int cursor_hit;
    uint32_t limit;
} DispatchPeek;

static uintptr_t upcoming_composition(const HfApi *api, uintptr_t manager, uint32_t slot, DispatchPeek *peek)
{
    *peek = (DispatchPeek){.cursor_start = -1, .cursor_hit = -1};
    if (!manager || manager > UINTPTR_MAX - DISPATCH_STATES_OFFSET - sizeof(uintptr_t)) return 0;
    uintptr_t states = package_pointer(api, manager, DISPATCH_STATES_OFFSET);
    uintptr_t waves = package_pointer(api, manager, DISPATCH_WAVES_OFFSET);
    uintptr_t state_offset = (uintptr_t)slot * DISPATCH_STATE_STRIDE;
    uintptr_t wave_offset = (uintptr_t)slot * DISPATCH_WAVE_STRIDE;
    if (!states || !waves || states > UINTPTR_MAX - state_offset - DISPATCH_STATE_STRIDE ||
        waves > UINTPTR_MAX - wave_offset - DISPATCH_WAVE_STRIDE) return 0;

    uint32_t cursor, limit;
    peek->wave = waves + wave_offset;
    peek->state = states + state_offset;
    if (api->read(peek->state + DISPATCH_CURSOR_OFFSET, &cursor, sizeof cursor)) return 0;
    if (cursor <= INT32_MAX) peek->cursor_start = (int)cursor;
    if (api->read(peek->wave + DISPATCH_LIMIT_OFFSET, &limit, sizeof limit) ||
        limit > DISPATCH_MAX_COMPOSITIONS) return 0;
    peek->limit = limit;
    for (; cursor < limit; ++cursor) {
        uintptr_t comp;
        if (api->read(peek->wave + (uintptr_t)cursor * sizeof comp, &comp, sizeof comp)) return 0;
        if (comp) {
            peek->cursor_hit = (int)cursor;
            return comp;
        }
    }
    return 0;
}

static bool dispatch_position_key(const HfApi *api, const DispatchPeek *peek, uint32_t *key)
{
    uint32_t cursor, limit, index;
    return peek->state && peek->wave &&
           !api->read(peek->state + DISPATCH_POS_CURSOR, &cursor, sizeof cursor) &&
           !api->read(peek->wave + DISPATCH_POS_LIMIT, &limit, sizeof limit) &&
           cursor < limit && limit <= DISPATCH_POS_CAPACITY &&
           !api->read(peek->wave + DISPATCH_POS_ORDER + cursor * sizeof index, &index, sizeof index) &&
           index < DISPATCH_POS_CAPACITY &&
           !api->read(peek->wave + DISPATCH_POS_RECORDS + index * DISPATCH_POS_STRIDE + DISPATCH_POS_KEY,
                      key, sizeof *key);
}

static uintptr_t read_director_race(const HfApi *api, uint32_t *race)
{
    uintptr_t director = package_pointer(api, g_game_base, DIRECTOR_POINTER_RVA);
    if (!director || director > UINTPTR_MAX - DIRECTOR_RACE_OFFSET - sizeof *race) return 0;
    uintptr_t address = director + DIRECTOR_RACE_OFFSET;
    uint32_t value;
    if (api->read(address, &value, sizeof value)) return 0;
    *race = value;
    return address;
}

static bool writable_range(uintptr_t address, size_t size, size_t alignment)
{
    MEMORY_BASIC_INFORMATION region;
    if (!address || address % alignment ||
        !VirtualQuery((const void *)address, &region, sizeof region) ||
        region.State != MEM_COMMIT || (region.Protect & PAGE_GUARD)) return false;
    uintptr_t offset = address - (uintptr_t)region.BaseAddress;
    if (offset > region.RegionSize || size > region.RegionSize - offset) return false;
    switch (region.Protect & 0xff) {
        case PAGE_READWRITE:
        case PAGE_WRITECOPY:
        case PAGE_EXECUTE_READWRITE:
        case PAGE_EXECUTE_WRITECOPY:
            return true;
        default:
            return false;
    }
}

static bool enemy_race(uint32_t race)
{
    return race == 2 || race == 4 || race == 8;
}

static bool mission_game_thread(void)
{
    return GetCurrentThreadId() == atomic_load_explicit(&g_mission_thread, memory_order_relaxed);
}

static bool host_session(HfMod *mod)
{
    const HfApi *api = HF_API(mod);
    if (!api->session) return false;
    HfSession session = {.role = UINT32_MAX};
    api->session(mod, &session);
    return session.role == HF_SESSION_SOLO || session.role == HF_SESSION_HOST;
}

static uint32_t composition_race(const HfApi *api, uintptr_t comp, uint32_t orig_race)
{
    SourceSquadMember members[HF_SQUAD_MEMBERS];
    if (!read_composition_members(api, comp, members)) return 0;
    const HfEnemySquad *squad = identify_guest_squad(members, HF_SQUAD_ENCOUNTER);
    if (!squad) return orig_race;
    uint32_t faction = ALL_FACTIONS & ~squad->factions;
    for (size_t i = 0; i < FACTION_COUNT; ++i) {
        if (faction == guest_factions[i].faction) return guest_factions[i].director_race;
    }
    return 0;
}

static bool carrier_ready(uint32_t race, uint32_t orig_race)
{
    if (race == orig_race) return true;
    for (size_t i = 0; i < FACTION_COUNT; ++i) {
        if (race == guest_factions[i].director_race) return g_carrier_ready[i];
    }
    return false;
}

typedef struct {
    uintptr_t entries[DISPATCH_MAX_COMPOSITIONS];
    uint32_t target_race, same_count, limit;
    bool reorder;
} DispatchPlan;

static bool plan_dispatch(const HfApi *api, const DispatchPeek *peek, uintptr_t director,
                          uint32_t orig_race, bool mixed, DispatchPlan *plan)
{
    const CompiledPool *pool = &compiled_pools[1];
    uint32_t pool_count;
    if (peek->cursor_hit < 0 || director > UINTPTR_MAX - pool->count_offset - sizeof pool_count ||
        api->read(director + pool->count_offset, &pool_count, sizeof pool_count) ||
        !pool_count || pool_count > pool->capacity) return false;

    uintptr_t entries[DISPATCH_MAX_COMPOSITIONS], vanilla = 0;
    uint32_t races[DISPATCH_MAX_COMPOSITIONS] = {0};
    const uintptr_t pool_start = director + pool->offset;
    const uint32_t hit = (uint32_t)peek->cursor_hit, limit = peek->limit;
    if (hit >= limit || limit > DISPATCH_MAX_COMPOSITIONS ||
        api->read(peek->wave, entries, limit * sizeof *entries) || !entries[hit]) return false;
    for (uint32_t i = 0; i < limit; ++i) {
        if (!entries[i]) continue;
        uintptr_t delta = entries[i] - pool_start;
        if (entries[i] < pool_start || delta % COMPILED_SQUAD_STRIDE ||
            delta / COMPILED_SQUAD_STRIDE >= pool_count) return false;
        races[i] = composition_race(api, entries[i], orig_race);
        if (!races[i]) return false;
        if (races[i] == orig_race && !vanilla) vanilla = entries[i];
    }

    uint32_t target = races[hit];
    uintptr_t replacement = entries[hit];
    if (!carrier_ready(target, orig_race)) {
        target = orig_race;
        for (uint32_t i = 0; !vanilla && i < pool_count; ++i) {
            uintptr_t candidate = pool_start + (size_t)i * COMPILED_SQUAD_STRIDE;
            if (composition_race(api, candidate, orig_race) == orig_race) vanilla = candidate;
        }
        if (!vanilla) return false;
        replacement = vanilla;
    }

    plan->target_race = target;
    plan->limit = limit;
    plan->same_count = 0;
    if (!mixed) {
        for (uint32_t i = hit; i < limit; ++i) {
            plan->entries[i] = entries[i];
            if (!entries[i]) continue;
            ++plan->same_count;
            if (races[i] != target) plan->entries[i] = replacement;
        }
    } else if (target == 4 || target == 8) {
        /* The native ship skips nulls. Only the limit can stop its scan at
         * the end of this faction. Keep both partitions stable for later calls. */
        uint32_t next = hit;
        plan->entries[next++] = replacement;
        for (uint32_t i = hit + 1; i < limit; ++i)
            if (races[i] == target) plan->entries[next++] = entries[i];
        plan->limit = next;
        plan->same_count = next - hit;
        for (uint32_t i = hit + 1; i < limit; ++i)
            if (races[i] != target) plan->entries[next++] = entries[i];
    } else {
        memcpy(plan->entries + hit, entries + hit, (limit - hit) * sizeof *entries);
        plan->entries[hit] = replacement;
        plan->same_count = 1;
    }
    plan->reorder = memcmp(plan->entries + hit, entries + hit, (limit - hit) * sizeof *entries) != 0;
    return true;
}

static float reinforce_dispatch_detour(void *manager, uint32_t slot, uintptr_t opaque)
{
    if (!mission_game_thread() || dispatch_in_progress)
        return g_orig_reinforce_dispatch(manager, slot, opaque);
    const HfApi *api = HF_API(g_mod);
    DispatchPeek peek;
    uintptr_t comp = upcoming_composition(api, (uintptr_t)manager, slot, &peek);
    uint32_t orig_race = 0;
    uintptr_t address = read_director_race(api, &orig_race);
    bool mixed = atomic_load_explicit(&g_mixed_reinforce_waves, memory_order_relaxed);
    DispatchPlan plan;
    bool planned = comp && enemy_race(orig_race) &&
                   atomic_load_explicit(&g_carrier_switch, memory_order_relaxed) && host_session(g_mod) &&
                   plan_dispatch(api, &peek, address - DIRECTOR_RACE_OFFSET, orig_race, mixed, &plan);
    uint32_t target_race = planned ? plan.target_race : orig_race;
    volatile LONG *race_field = (volatile LONG *)address;
    bool switched = false, clamped = false;
    if (planned) {
        uint32_t hit = (uint32_t)peek.cursor_hit;
        size_t bytes = (peek.limit - hit) * sizeof(uintptr_t);
        uintptr_t first = peek.wave + hit * sizeof(uintptr_t);
        uintptr_t limit_address = peek.wave + DISPATCH_LIMIT_OFFSET;
        bool swap_race = target_race != orig_race;
        clamped = plan.limit != peek.limit;
        planned = (!plan.reorder || writable_range(first, bytes, _Alignof(uintptr_t))) &&
                  (!clamped || writable_range(limit_address, sizeof(uint32_t), _Alignof(uint32_t)));
        dispatch_in_progress = planned;
        if (planned && swap_race) {
            switched = writable_range(address, sizeof *race_field, _Alignof(LONG)) &&
                       InterlockedCompareExchange(race_field, (LONG)target_race, (LONG)orig_race) == (LONG)orig_race;
            planned = switched;
        }
        clamped &= planned;
        if (planned && plan.reorder) memcpy((void *)first, plan.entries + hit, bytes);
        if (clamped) *(volatile uint32_t *)limit_address = plan.limit;
    }

    uint32_t pos_key = 0;
    MissionQuota *quota = planned ? &carrier_logs : &dispatch_pass_logs;
    bool sample = reserve_log(quota);
    bool pos_read = sample && dispatch_position_key(api, &peek, &pos_key);
    float ret = g_orig_reinforce_dispatch(manager, slot, opaque);
    if (clamped) *(volatile uint32_t *)(peek.wave + DISPATCH_LIMIT_OFFSET) = peek.limit;
    if (switched) {
        LONG previous = InterlockedCompareExchange(race_field, (LONG)orig_race, (LONG)target_race);
        if (previous != (LONG)target_race && previous != (LONG)orig_race)
            api->log(g_mod, "stage=reinforce.restore status=conflict slot=%u race=%u", slot, (uint32_t)previous);
    }
    dispatch_in_progress = false;
    if (sample) {
        uint32_t after;
        int cursor_after = peek.state && !api->read(peek.state + DISPATCH_CURSOR_OFFSET, &after, sizeof after) &&
                           after <= INT32_MAX ? (int)after : -1;
        uint32_t race = planned ? target_race : orig_race;
        uint64_t carrier = race == 8 ? UINT64_C(0xDB90077E76FAA025) :
                           race == 4 ? UINT64_C(0x74E2285C01DA4F71) : 0;
        const char *pos_gate = race == 8 ? "bypassed" : "unconfirmed";
        if ((race == 2 || race == 4) && peek.cursor_start >= 0 && cursor_after > peek.cursor_start)
            pos_gate = "passed";
        api->log(g_mod, "stage=reinforce.%s slot=%u mixed_waves=%u orig_race=%u target_race=%u same_count=%u"
                 " cursor_start=%d cursor_hit=%d cursor_after=%d pos_key=0x%08x pos_key_read=%u pos_gate=%s"
                 " carrier_expected=%016llx ret=%.2f",
                 planned ? "carrier" : "pass", slot, (unsigned)mixed, orig_race, race, planned ? plan.same_count : 0,
                 peek.cursor_start, peek.cursor_hit, cursor_after, pos_read ? pos_key : 0, (unsigned)pos_read, pos_gate,
                 (unsigned long long)carrier, ret);
    }
    return ret;
}

static void on_reinforce_game_loaded(HfMod *mod, HfEvent event, void *user)
{
    (void)event;
    (void)user;
    const HfApi *api = HF_API(mod);
    size_t size = 0;
    uintptr_t base = api->module_base("game.dll", &size);
    uint8_t bytes[sizeof kReinforceDispatchFingerprint];
    bool ready = false;
    if (base && size >= DIRECTOR_POINTER_RVA + sizeof(uintptr_t) &&
        base <= UINTPTR_MAX - DIRECTOR_POINTER_RVA - sizeof(uintptr_t) &&
        api->read_code && api->hook_ex &&
        !api->read_code(base + kReinforceDispatchRva, bytes, sizeof bytes) &&
        memcmp(bytes, kReinforceDispatchFingerprint, sizeof bytes) == 0) {
        g_game_base = base;
        ready = api->hook_ex(mod, base + kReinforceDispatchRva, (void *)reinforce_dispatch_detour,
                             (void **)&g_orig_reinforce_dispatch, 0) == 0;
    }
    api->log(mod, "stage=reinforce.hook status=%s", ready ? "ready" : "refused");
}

/* Mission state and package queue are updated only on the game thread. */
static GuestPackageLoader package_loader;
static GuestPackageSlot package_slots[FACTION_COUNT + 1];
static size_t package_slot_count;
static ULONGLONG package_poll_at;

static void configure_guest_packages(uint32_t factions)
{
    uint64_t ids[ARRAY_COUNT(package_slots)];
    package_slot_count = 0;
    for (size_t i = 0; i < FACTION_COUNT; ++i) {
        if (factions & guest_factions[i].faction)
            ids[package_slot_count++] = guest_factions[i].package;
    }
    if (factions & HF_ENEMY_TERMINIDS) ids[package_slot_count++] = bug_breach_vfx_package;
    guest_packages_init(package_slots, ids, package_slot_count);
}

static void update_carrier_readiness(void)
{
    bool breach_ready = false;
    memset(g_carrier_ready, 0, sizeof g_carrier_ready);
    for (size_t i = 0; i < package_slot_count; ++i) {
        if (package_slots[i].state != GUEST_PKG_READY) continue;
        if (package_slots[i].id == bug_breach_vfx_package) breach_ready = true;
        for (size_t faction = 0; faction < FACTION_COUNT; ++faction) {
            if (package_slots[i].id == guest_factions[faction].package)
                g_carrier_ready[faction] = true;
        }
    }
    g_carrier_ready[FACTION_BUGS] &= breach_ready;
}

static atomic_bool faction_templates_sampled;

static bool probe_read(const HfApi *api, uintptr_t base, size_t offset, void *out, size_t size)
{
    return base && offset <= UINTPTR_MAX - base && size <= UINTPTR_MAX - base - offset &&
           api->read(base + offset, out, size) == 0;
}

static void probe_faction_templates(HfMod *mod, HfEvent event, void *user)
{
    (void)event;
    (void)user;
    if (atomic_exchange_explicit(&faction_templates_sampled, true, memory_order_relaxed)) return;
    const HfApi *api = HF_API(mod);
    /* The first roster row of each species is its representative light unit. */
    for (size_t faction = 0; faction < FACTION_COUNT; ++faction) {
        for (size_t i = 0; i < ARRAY_COUNT(enemies); ++i) {
            const HfEnemy *enemy = &enemies[i];
            if ((ALL_FACTIONS & ~enemy->factions) != guest_factions[faction].faction) continue;
            uint32_t stride = 0, values[3];
            uintptr_t record = api->component_record("FactionComponentData", enemy->unit, &stride);
            if (stride >= sizeof values && probe_read(api, record, 0, values, sizeof values)) {
                api->log(mod, "stage=probe.faction_tpl name=%s resource=%016llx found=1 stride=%u"
                         " u32_0=0x%08x u32_1=0x%08x u32_2=0x%08x",
                         enemy->name, (unsigned long long)enemy->unit, stride, values[0], values[1], values[2]);
            } else {
                api->log(mod, "stage=probe.faction_tpl name=%s resource=%016llx found=%u stride=%u readable=0",
                         enemy->name, (unsigned long long)enemy->unit, (unsigned)(record != 0), stride);
            }
            break;
        }
    }
}

enum {
    FACTION_MAP_OFFSET = 0x12050,
    PERCEPTION_MAP_OFFSET = 0x30,
    OBSERVER_STRIDE = 0x13F8,
    OBSERVER_ALLY_OFFSET = 0x13E8,
    ENEMY_ALLY_BITS = 0x0E, /* Runtime masks differ from the SDK's roster flags. */
    SUPER_EARTH_ALLY_BIT = 0x01,
    FACTION_RETRY_TICKS = 6,
};

/* BhvMapFind layout: buckets +0, capacity +8, empty key +0xC, multiplier +0x10.
 * Each bucket holds a u32 entity and a u32 record index. */
static bool find_entity_index(const HfApi *api, uintptr_t manager, size_t map_offset,
                              uint32_t entity, uint32_t *index)
{
    struct {
        uintptr_t buckets;
        uint32_t capacity, empty, multiplier;
    } map;
    const size_t header_size = sizeof map.buckets + 3 * sizeof(uint32_t);
    if (!entity || entity == UINT32_MAX ||
        !probe_read(api, manager, map_offset, &map, header_size) ||
        !map.buckets || !map.capacity || map.capacity > UINT32_C(1048576) ||
        (map.capacity & (map.capacity - 1)) || entity == map.empty)
        return false;

    const uint32_t probes = map.capacity < 128 ? map.capacity : 128;
    const uint32_t start = entity * map.multiplier;
    for (uint32_t i = 0; i < probes; ++i) {
        uint32_t slot = (start + i) & (map.capacity - 1);
        uint32_t entry[2];
        if (!probe_read(api, map.buckets, (size_t)slot * sizeof entry, entry, sizeof entry) ||
            entry[0] == map.empty) break;
        if (entry[0] == entity) {
            if (entry[1] >= map.capacity) return false;
            *index = entry[1];
            return true;
        }
    }
    return false;
}

static bool read_faction_mask(HfMod *mod, uint32_t entity, uint32_t *mask)
{
    const HfApi *api = HF_API(mod);
    uintptr_t manager = (uintptr_t)hf_global_FactionManager(mod), masks;
    uint32_t index;
    return find_entity_index(api, manager, FACTION_MAP_OFFSET, entity, &index) &&
           probe_read(api, manager, offsetof(HfFactionManager, masks), &masks, sizeof masks) &&
           probe_read(api, masks, (size_t)index * sizeof *mask, mask, sizeof *mask);
}

static uintptr_t read_observer_ally(HfMod *mod, uint32_t entity, uint32_t *ally)
{
    const HfApi *api = HF_API(mod);
    uintptr_t manager = (uintptr_t)hf_global_PerceptionManager(mod), records;
    uint32_t index;
    if (!find_entity_index(api, manager, PERCEPTION_MAP_OFFSET, entity, &index) ||
        !probe_read(api, manager, offsetof(HfPerceptionManager, records), &records, sizeof records)) return 0;
    const size_t offset = (size_t)index * OBSERVER_STRIDE + OBSERVER_ALLY_OFFSET;
    return probe_read(api, records, offset, ally, sizeof *ally) ? records + offset : 0;
}

static unsigned faction_probe_category(uint64_t resource)
{
    /* Control resources from the 25480438 editor catalogs. These vanilla-only
     * enemies are absent from the guest roster above. */
    static const uint64_t vanilla_units[] = {
        UINT64_C(0xa1f37bf2a40fbde4), /* Hive Guard */
        UINT64_C(0x36aa99cce5e60146), /* Bile Spewer */
        UINT64_C(0x9e2e17f2ccccafdd), /* Bile Titan */
        UINT64_C(0x4019623142351cb6), /* Trooper Tier 1 */
        UINT64_C(0xd8cbc4a807a6d035), /* Brawler */
        UINT64_C(0xb92435fbf60f0748), /* Heavy Devastator */
        UINT64_C(0xac60e78435098c9d), /* Watcher */
        UINT64_C(0x0adc9f9173ad8e1d), /* Voteless V2 */
        UINT64_C(0x44458a2c52b002fb), /* Voteless V3 */
    };
    static const uint64_t seaf_units[] = {
        UINT64_C(0x75f7e96af7dcd303), UINT64_C(0x6b22ae8e5f669d4f), UINT64_C(0xa00331f24deef2ee),
        UINT64_C(0x548136f66f5c9b5c), UINT64_C(0xbcfc57848f206106), UINT64_C(0x78dabc7344e50234),
        UINT64_C(0x14453b8fcb040099), UINT64_C(0x6fb1e73e00a84329), UINT64_C(0xc47287d738be91c3),
        UINT64_C(0xbfb5c88d557595d8), UINT64_C(0xa6dcc225e1263606),
    };
    if (resource == UINT64_C(0x4d1c334d294dfa97)) return PROBE_HELLDIVER;
    for (size_t i = 0; i < ARRAY_COUNT(seaf_units); ++i)
        if (resource == seaf_units[i]) return PROBE_SEAF;
    for (size_t i = 0; i < ARRAY_COUNT(vanilla_units); ++i)
        if (resource == vanilla_units[i]) return PROBE_VANILLA;
    for (size_t i = 0; i < ARRAY_COUNT(enemies); ++i) {
        if (resource != enemies[i].unit) continue;
        uint32_t faction = ALL_FACTIONS & ~enemies[i].factions;
        for (unsigned j = 0; j < FACTION_COUNT; ++j)
            if (faction == guest_factions[j].faction) return j;
        break;
    }
    return PROBE_CATEGORY_COUNT;
}

static void probe_faction_spawn(HfMod *mod, const HfSpawnEvent *spawn)
{
    unsigned category = faction_probe_category(spawn->resource);
    if (category >= PROBE_CATEGORY_COUNT || !reserve_log(&faction_spawn_logs[category])) return;

    /* Guest and vanilla copies of the same roster unit share a resource ID. */
    static const char *const categories[PROBE_CATEGORY_COUNT] = {
        [FACTION_BUGS] = "terminid_roster_unit", [FACTION_BOTS] = "automaton_roster_unit",
        [FACTION_SQUIDS] = "illuminate_roster_unit", [PROBE_VANILLA] = "vanilla_reference",
        [PROBE_HELLDIVER] = "helldiver", [PROBE_SEAF] = "seaf",
    };
    const HfApi *api = HF_API(mod);
    uint32_t mask;
    if (read_faction_mask(mod, spawn->entity, &mask)) {
        api->log(mod, "stage=probe.faction_rt category=%s resource=%016llx entity=%u authority=%u mask=0x%08x",
                 categories[category], (unsigned long long)spawn->resource, spawn->entity, spawn->authority, mask);
    } else {
        api->log(mod, "stage=probe.faction_rt category=%s resource=%016llx entity=%u authority=%u mask=unavailable",
                 categories[category], (unsigned long long)spawn->resource, spawn->entity, spawn->authority);
    }
}

/* Only the mission game thread owns the pending spawns. */
typedef struct {
    uint32_t entity, network;
    uint64_t resource;
    unsigned epoch, attempts;
} FactionRetry;
static FactionRetry faction_retries[128];
static size_t faction_retry_count;

static const char *update_observer_ally(HfMod *mod, const FactionRetry *spawn, uint32_t mask, uint32_t *old_ally)
{
    uintptr_t address = read_observer_ally(mod, spawn->entity, old_ally);
    if (!address) {
        *old_ally = 0;
        return "perception_unavailable";
    }
    if (!*old_ally) return "ally_uninitialized";
    if ((*old_ally & SUPER_EARTH_ALLY_BIT) || !(*old_ally & ENEMY_ALLY_BITS)) return "ally_unexpected";
    uint32_t new_ally = *old_ally | ENEMY_ALLY_BITS;
    if (new_ally == *old_ally) return NULL;
    if (!writable_range(address, sizeof *old_ally, _Alignof(LONG))) return "ally_not_writable";

    /* Serialize the write with menu changes and recheck the exact value at the field. */
    AcquireSRWLockShared(&g_unify_lock);
    bool enabled = atomic_load_explicit(&g_unify_faction, memory_order_relaxed) &&
                   spawn->epoch == atomic_load_explicit(&g_unify_epoch, memory_order_relaxed);
    bool written = enabled && InterlockedCompareExchange((volatile LONG *)address, (LONG)new_ally,
                                                         (LONG)*old_ally) == (LONG)*old_ally;
    ReleaseSRWLockShared(&g_unify_lock);
    if (!enabled) return NULL;
    if (!written) return "ally_changed";

    const HfApi *api = HF_API(mod);
    uint32_t readback = 0;
    bool verified = probe_read(api, address, 0, &readback, sizeof readback) && readback == new_ally;
    for (size_t i = 0; i < FACTION_COUNT; ++i) {
        if (guest_factions[i].director_race != mask) continue;
        if (reserve_log(&faction_unify_logs[i]))
            api->log(mod, "stage=faction.unify entity=%u resource=%016llx faction_mask=0x%08x"
                     " old_ally=0x%08x new_ally=0x%08x readback=0x%08x verified=%u retries=%u",
                     spawn->entity, (unsigned long long)spawn->resource, mask, *old_ally, new_ally,
                     readback, (unsigned)verified, spawn->attempts);
        break;
    }
    return NULL;
}

static bool unify_spawn_faction(HfMod *mod, const FactionRetry *spawn, bool can_retry)
{
    uint32_t mask;
    if (!read_faction_mask(mod, spawn->entity, &mask) || !enemy_race(mask)) return false;
    uint32_t old_ally = 0;
    const char *reason = update_observer_ally(mod, spawn, mask, &old_ally);
    if (!reason) return false;
    if (can_retry) return true;
    if (reserve_log(&faction_skip_logs))
        HF_API(mod)->log(mod, "stage=faction.unify_skip entity=%u resource=%016llx faction_mask=0x%08x"
                    " reason=%s old_ally=0x%08x", spawn->entity, (unsigned long long)spawn->resource,
                    mask, reason, old_ally);
    return false;
}

static void on_faction_spawn(HfMod *mod, const HfSpawnEvent *spawn, void *user)
{
    (void)user;
    if (!mission_game_thread() || !spawn->entity || spawn->entity == UINT32_MAX || !spawn->resource) return;
    unsigned epoch = atomic_load_explicit(&g_unify_epoch, memory_order_relaxed);
    if (!atomic_load_explicit(&g_unify_faction, memory_order_relaxed)) {
        probe_faction_spawn(mod, spawn);
    } else if (host_session(mod)) {
        FactionRetry pending = {.entity = spawn->entity, .network = spawn->network,
                                .resource = spawn->resource, .epoch = epoch};
        if (unify_spawn_faction(mod, &pending, faction_retry_count < ARRAY_COUNT(faction_retries)))
            faction_retries[faction_retry_count++] = pending;
    }
}

static void retry_spawn_factions(HfMod *mod)
{
    size_t count = faction_retry_count;
    faction_retry_count = 0;
    if (!count || !atomic_load_explicit(&g_unify_faction, memory_order_relaxed) || !host_session(mod)) return;
    const HfApi *api = HF_API(mod);
    HfFn_EntityDescriptor descriptor = api->function ? hf_fn_EntityDescriptor(mod) : NULL;
    if (!descriptor) return;
    unsigned epoch = atomic_load_explicit(&g_unify_epoch, memory_order_relaxed);
    for (size_t i = 0; i < count; ++i) {
        FactionRetry retry = faction_retries[i];
        if (retry.epoch != epoch) continue;
        if (retry.network && retry.network != 0x7fff && retry.network != UINT32_MAX &&
            api->entity_of_network && api->entity_of_network(mod, retry.network) != retry.entity) continue;
        uint64_t resource;
        if (!probe_read(api, (uintptr_t)descriptor(retry.entity), 0, &resource, sizeof resource) ||
            resource != retry.resource) continue;
        ++retry.attempts;
        if (unify_spawn_faction(mod, &retry, retry.attempts < FACTION_RETRY_TICKS))
            faction_retries[faction_retry_count++] = retry;
    }
}

static void register_faction_probe(const HfApi *api, HfMod *mod)
{
    if (!api->on || !api->read || !api->component_record || hf_on_entities_ready(mod, probe_faction_templates, NULL))
        api->log(mod, "stage=probe.faction_tpl status=callback_refused");
    if (api->size < offsetof(HfApi, global) + sizeof api->global || !api->global || !api->read ||
        hf_on_spawn(mod, on_faction_spawn, NULL, 0))
        api->log(mod, "stage=probe.faction_rt status=callback_refused");
}

static void on_state(HfMod *mod, const HfStateEvent *event, void *user)
{
    (void)mod;
    (void)user;
    if (event->to == HF_STATE_MISSION && event->from != HF_STATE_MISSION) {
        set_mission_observers(true);
        memset(g_carrier_ready, 0, sizeof g_carrier_ready);
        faction_retry_count = 0;
        atomic_store_explicit(&g_mission_thread, GetCurrentThreadId(), memory_order_relaxed);
        if (package_slot_count) {
            guest_packages_reset_for_mission(package_slots, package_slot_count);
            package_poll_at = GetTickCount64() + PACKAGE_DELAY_MS;
        }
    } else if (event->from == HF_STATE_MISSION && event->to != HF_STATE_MISSION) {
        atomic_store_explicit(&g_mission_thread, 0, memory_order_relaxed);
        faction_retry_count = 0;
        memset(g_carrier_ready, 0, sizeof g_carrier_ready);
        set_mission_observers(false);
        package_poll_at = 0;
    }
}

static void on_game_thread(HfMod *mod, float dt, void *user)
{
    (void)dt;
    (void)user;
    ULONGLONG now = GetTickCount64();
    poll_menu(mod, now);
    const HfApi *api = HF_API(mod);
    if (mission_game_thread() && !dispatch_in_progress) retry_spawn_factions(mod);
    if (!package_poll_at || now < package_poll_at) return;

    if (!package_loader.game && !init_package_loader(api, &package_loader)) {
        api->log(mod, "stage=package.loader status=refused");
        package_poll_at = 0;
        return;
    }
    static const char *const stages[] = {
        [GUEST_PKG_STEP_ALREADY_RESIDENT] = "resident",
        [GUEST_PKG_STEP_REQUESTED] = "requested",
        [GUEST_PKG_STEP_BECAME_READY] = "ready",
        [GUEST_PKG_STEP_REFUSED] = "refused",
        [GUEST_PKG_STEP_TIMEOUT] = "timeout",
    };
    GuestPackageEvent event;
    guest_packages_step(api, &package_loader, package_slots, package_slot_count,
                        now, PACKAGE_TIMEOUT_MS, &event);
    package_poll_at = now + PACKAGE_POLL_MS;
    if (event.result == GUEST_PKG_STEP_NONE) return;

    update_carrier_readiness();
    api->log(mod, "stage=package.%s package=%016llx", stages[event.result],
             (unsigned long long)package_slots[event.slot_index].id);
    if (event.slot_index == package_slot_count - 1 && event.result != GUEST_PKG_STEP_REQUESTED)
        package_poll_at = 0;
}

HF_MOD_EXPORT int hellforge_mod_init(const HfApi *api, HfMod *mod)
{
    if (!api || api->version < HF_MOD_SDK_VERSION ||
        api->size < offsetof(HfApi, add_enemy_squad) + sizeof api->add_enemy_squad)
        return 1;
    const char *build = api->build_id();
    if (!build || strcmp(build, "25480438") != 0) return 1;

    g_config_path = config_path();
    GuestConfig config = read_config(g_config_path);
    g_mod = mod;
    g_cfg = config;
    publish_live_config(&config);
    api->log(mod, "stage=mod.init version=1.0.0 game=%s sdk=%u enabled=%u guest_factions=0x%x patrol_weight=%g"
             " outpost_enabled=%u encounter_weight=%g observe_reinforce=%u carrier_switch=%u"
             " mixed_reinforce_waves=%u enable_heavy=%u unify_faction=%u",
             build, api->version, (unsigned)config.enabled, config.factions, config.patrol_weight,
             (unsigned)config.outpost_enabled, config.encounter_weight, (unsigned)config.observe_reinforce,
             (unsigned)config.carrier_switch, (unsigned)config.mixed_reinforce_waves,
             (unsigned)config.enable_heavy, (unsigned)config.unify_faction);
    if (hf_on_game_thread(mod, on_game_thread, NULL)) {
        api->log(mod, "stage=menu.register status=callback_refused");
        return 1;
    }
    if (!config.enabled) return 0;

    configure_guest_packages(config.factions);
    if (hf_on_state(mod, on_state, NULL, 0)) {
        api->log(mod, "stage=package.loader status=callback_refused");
        return 1;
    }

    register_guests(api, mod, &config);
    if (config.observe_reinforce) {
        int result = hf_hook_SpawnSquad(mod, observe_spawn_squad, &original_spawn_squad, 0);
        api->log(mod, "stage=squad.hook status=%s", result ? "refused" : "requested");
    }
    if (!api->on || hf_on_game_loaded(mod, on_reinforce_game_loaded, NULL))
        api->log(mod, "stage=reinforce.hook status=refused");
    register_faction_probe(api, mod);
    return 0;
}
