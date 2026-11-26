#ifndef GUEST_MENU_ABI_H
#define GUEST_MENU_ABI_H

/* Native menu ABIs from Beelzebub 1.8.19 and Scope's VPM slider layout.
 * VPM toggles are 0/1 doubles, UMM toggles are booleans, and v1 choices are zero-based. */
typedef struct {
    const char *type, *label, *mod, *mod_id, *description;
    const char *const *choices;
    int32_t count, has_default;
    double default_value;
    int32_t has_min, has_max, has_step, pad_4c;
    double min, max, step;
    int32_t flags, pad_6c;
} VpmMomSpec;

typedef void (*VpmMomChanged)(const char *id, double value, void *user);
typedef struct {
    uint32_t version, size, spec_size, reserved;
    int (*register_option)(const char *, const VpmMomSpec *, const char **);
    int (*get)(const char *, double *);
    int (*set)(const char *, double, const char **);
    int (*on_change)(const char *, VpmMomChanged, void *);
    int (*status)(void);
} VpmMomApi;
typedef const VpmMomApi *(*VpmMomApiFn)(uint32_t);
_Static_assert(sizeof(VpmMomSpec) == 112 && offsetof(VpmMomSpec, min) == 0x50, "VPM spec ABI");
_Static_assert(sizeof(VpmMomApi) == 56, "VPM API ABI");

enum { UMM_NIL, UMM_BOOL, UMM_NUM, UMM_STR, UMM_TAB, UMM_FN, UMM_MAXRETS = 8 };
typedef struct UmmTable UmmTable;
typedef struct UmmCallback UmmCallback;
typedef struct UmmArena UmmArena;
typedef struct {
    uint32_t type, len;
    union {
        int32_t b;
        double n;
        const char *s;
        UmmTable *t;
        UmmCallback *fn;
    } u;
} UmmValue;
typedef struct { UmmValue key, value; } UmmPair;
struct UmmTable {
    uint32_t count, flags;
    UmmPair *pairs;
};
struct UmmArena {
    void *(*alloc)(UmmArena *, size_t);
    void *impl;
};
struct UmmCallback {
    uint32_t size, refs;
    int (*call)(UmmCallback *, int, UmmValue *, UmmArena *, UmmValue *, int, uint32_t);
    void (*retain)(UmmCallback *);
    void (*release)(UmmCallback *);
    const void *owner;
    uintptr_t user;
};
typedef struct {
    uint32_t version, size, pid, extensions;
    int (*snapshot)(const char *, UmmArena *, UmmValue *, uint64_t *);
    uint64_t (*generation)(void);
    const char *build;
} UmmApi;
_Static_assert(sizeof(UmmValue) == 16 && sizeof(UmmCallback) == 48 && sizeof(UmmApi) == 40, "UMM ABI");

enum { HD2_MOD_OPTION_TOGGLE = 1, HD2_MOD_OPTION_CHOICE = 2 };
typedef void (*Hd2ModOptionChanged)(void *user, const char *id, int32_t value);
typedef struct {
    uint32_t size;
    const char *mod, *id, *label, *description;
    uint32_t type, count;
    const char *const *choices;
    int32_t value;
    Hd2ModOptionChanged on_change;
    void *user;
} Hd2ModOption;
typedef struct {
    uint32_t version, size;
    int (*register_option)(const Hd2ModOption *);
    int (*get)(const char *, const char *, int32_t *);
    int (*set)(const char *, const char *, int32_t);
} Hd2ModOptionsApi;
_Static_assert(sizeof(Hd2ModOption) == 80 && sizeof(Hd2ModOptionsApi) == 32, "v1 ABI");

static uintptr_t menu_api_address(const char *variable)
{
    char text[64];
    DWORD n = GetEnvironmentVariableA(variable, text, sizeof text);
    unsigned long pid;
    unsigned long long address;
    if (!n || n >= sizeof text || sscanf(text, "%lu:%llx", &pid, &address) != 2 ||
        pid != GetCurrentProcessId()) return 0;
    return (uintptr_t)address;
}

#endif
