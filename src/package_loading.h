#ifndef GUEST_TEST_PACKAGE_LOADING_H
#define GUEST_TEST_PACKAGE_LOADING_H

#include <windows.h>

#include "hellforge_mod.h"

/* Build 25480438 package layout and instruction fingerprints from HellForge
 * d8a8b46 native/mod-loader/reference_data.h and packages.c. The SDK's
 * load_package catalog does not contain the two enemy packages. */
typedef struct {
    uintptr_t game;
    uintptr_t exe;
} GuestPackageLoader;

static int package_code_matches(const HfApi *api, uintptr_t address, size_t size, uint64_t expected)
{
    uint8_t bytes[384];
    if (size > sizeof bytes || api->read(address, bytes, size)) return 0;
    uint64_t hash = UINT64_C(0xcbf29ce484222325);
    for (size_t i = 0; i < size; ++i) hash = (hash ^ bytes[i]) * UINT64_C(0x100000001b3);
    return hash == expected;
}

static inline int init_package_loader(const HfApi *api, GuestPackageLoader *loader)
{
    size_t game_size = 0, exe_size = 0;
    uintptr_t game = api->module_base("game.dll", &game_size);
    uintptr_t exe = api->module_base("helldivers2.exe", &exe_size);
    if (!game || !exe || game_size < 0x347ceb8 || exe_size < 0x1a10210) return 0;
    if (!package_code_matches(api, game + 0x12fe350, 384, UINT64_C(0xdf61a401a40be049)) ||
        !package_code_matches(api, exe + 0x321330, 96, UINT64_C(0x26707d33779197d4)) ||
        !package_code_matches(api, exe + 0x60da80, 80, UINT64_C(0x68609e9d5fcfae0e))) return 0;
    *loader = (GuestPackageLoader){game, exe};
    return 1;
}

static uintptr_t package_pointer(const HfApi *api, uintptr_t base, uintptr_t offset)
{
    uintptr_t pointer = 0;
    if (base && api->read(base + offset, &pointer, sizeof pointer) == 0) return pointer;
    return 0;
}

static int package_resident(const HfApi *api, const GuestPackageLoader *loader, uint64_t id)
{
    uintptr_t engine = package_pointer(api, loader->exe, 0x1a10208);
    uintptr_t manager = package_pointer(api, engine, 0x400);
    uintptr_t resources = package_pointer(api, manager, 0x208);
    uintptr_t list = package_pointer(api, resources, 0x88);
    uint32_t count = 0;
    if (!list || api->read(resources + 0x80, &count, sizeof count) || count > 8192) return 0;

    for (uint32_t i = 0; i < count; ++i) {
        uintptr_t package = package_pointer(api, list, i * sizeof(uintptr_t));
        uint64_t key = 0;
        if (!package || api->read(package + 0x10, &key, sizeof key) || key != id) continue;
        uintptr_t parts = package_pointer(api, package, 0x20);
        uint32_t part_count = 0;
        if (!parts || api->read(package + 0x18, &part_count, sizeof part_count) || !part_count || part_count > 64) return 0;
        for (uint32_t j = 0; j < part_count; ++j) {
            uintptr_t part = package_pointer(api, parts, j * sizeof(uintptr_t));
            uint32_t state = 0;
            if (!part || api->read(part + 0x1c, &state, sizeof state) || state != 4) return 0;
        }
        return 1;
    }
    return 0;
}

/* Only called on the game thread. Prove space in the package reference table
 * before requesting a single known package. */
static int request_package(const HfApi *api, const GuestPackageLoader *loader, const uint64_t *id)
{
    uintptr_t system = package_pointer(api, loader->game, 0x347ceb0);
    uintptr_t entries = package_pointer(api, system, 0);
    uint32_t capacity = 0;
    if (!entries || api->read(system + 8, &capacity, sizeof capacity) || capacity < 16 ||
        capacity > 65536 || (capacity & (capacity - 1)) != 0) return 0;

    uint32_t used = 0;
    uint64_t chunk[512];
    for (uint32_t at = 0; at < capacity;) {
        uint32_t span = capacity - at;
        if (span > 256) span = 256;
        if (api->read(entries + (uintptr_t)at * 16, chunk, span * 16)) return 0;
        for (uint32_t i = 0; i < span; ++i) used += chunk[i * 2] != 0;
        at += span;
    }
    if (used * 4 >= capacity * 3) return 0;

    typedef void (*RequestPackage)(uintptr_t system, const uint64_t *ids, uint32_t count);
    RequestPackage request = (RequestPackage)(loader->game + 0x12fe350);
    request(system, id, 1);
    return 1;
}

typedef enum {
    GUEST_PKG_IDLE,
    GUEST_PKG_REQUESTED,
    GUEST_PKG_READY,
    GUEST_PKG_FAILED
} GuestPackageState;

typedef struct {
    uint64_t id;
    ULONGLONG requested_at;
    GuestPackageState state;
} GuestPackageSlot;

typedef enum {
    GUEST_PKG_STEP_NONE,
    GUEST_PKG_STEP_ALREADY_RESIDENT,
    GUEST_PKG_STEP_REQUESTED,
    GUEST_PKG_STEP_BECAME_READY,
    GUEST_PKG_STEP_REFUSED,
    GUEST_PKG_STEP_TIMEOUT
} GuestPackageStepResult;

typedef struct {
    GuestPackageStepResult result;
    size_t slot_index;
} GuestPackageEvent;

static inline void guest_packages_init(GuestPackageSlot *slots, const uint64_t *ids, size_t count)
{
    for (size_t i = 0; i < count; ++i)
        slots[i] = (GuestPackageSlot){.id = ids[i], .state = GUEST_PKG_IDLE};
}

/* Keep the IDs and check residency again as each slot comes up next mission. */
static inline void guest_packages_reset_for_mission(GuestPackageSlot *slots, size_t count)
{
    for (size_t i = 0; i < count; ++i) {
        slots[i].requested_at = 0;
        slots[i].state = GUEST_PKG_IDLE;
    }
}

/* On the game thread with an initialized loader, visit the first unfinished
 * slot only. A pending request blocks the queue until ready or timed out.
 * The event index is SIZE_MAX if no slot changed state. */
static inline void guest_packages_step(const HfApi *api, const GuestPackageLoader *loader,
                                       GuestPackageSlot *slots, size_t count, ULONGLONG now_ms,
                                       ULONGLONG timeout_ms, GuestPackageEvent *out_event)
{
    *out_event = (GuestPackageEvent){GUEST_PKG_STEP_NONE, SIZE_MAX};
    for (size_t i = 0; i < count; ++i) {
        GuestPackageSlot *slot = &slots[i];
        if (slot->state == GUEST_PKG_READY || slot->state == GUEST_PKG_FAILED) continue;

        GuestPackageStepResult result;
        if (package_resident(api, loader, slot->id) == 1) {
            result = slot->state == GUEST_PKG_REQUESTED ? GUEST_PKG_STEP_BECAME_READY : GUEST_PKG_STEP_ALREADY_RESIDENT;
            slot->state = GUEST_PKG_READY;
        } else if (slot->state == GUEST_PKG_REQUESTED) {
            if (now_ms - slot->requested_at < timeout_ms) return;
            slot->state = GUEST_PKG_FAILED;
            result = GUEST_PKG_STEP_TIMEOUT;
        } else if (request_package(api, loader, &slot->id)) {
            slot->requested_at = now_ms;
            slot->state = GUEST_PKG_REQUESTED;
            result = GUEST_PKG_STEP_REQUESTED;
        } else {
            slot->state = GUEST_PKG_FAILED;
            result = GUEST_PKG_STEP_REFUSED;
        }
        *out_event = (GuestPackageEvent){result, i};
        return;
    }
}

#endif
