/* The Vanilla Plus Megapack's (cowboybingus.vanilla-plus-megapack, 0.2.0) Mod Options Menu, for C mods: the DLL's
 * export vpm_mom_api(1) returns this table (NULL when its Mod Options Menu component is off). The megapack ships no
 * header for it; this layout was read from its 0.2.0 build (vpm_mom_api, its register_option, get, set and on_change)
 * and is checked at run time by the table's own version and sizes (1, 56, 112). Values are the Lua ModOptionsMenu's:
 * a choice is 1-based. Anything unexpected and the pack falls back to its older menu paths (flak_options.c). */
#pragma once
#include <stdint.h>

typedef struct VpmMomSpec        /* 112 bytes: the Lua spec table's fields */
{
    const char* type;            /* "toggle", "choice" or "slider" */
    const char* label;
    const char* mod;             /* the MODS entry (NULL with mod_id NULL: "mods/<the calling DLL>") */
    const char* mod_id;
    const char* description;
    const char* const* choices;  /* choice: 2 to 16 names */
    int32_t count;
    int32_t has_default;
    double default_value;        /* choice: 1-based */
    uint64_t reserved_40;
    int32_t reserved_48, pad_4c;
    double min, max, step;       /* slider */
    int32_t reserved_68, pad_6c;
} VpmMomSpec;
_Static_assert(sizeof(VpmMomSpec) == 112, "VpmMomSpec");

typedef void (*VpmMomChanged)(const char* id, double value, void* user);

typedef struct VpmMomApi
{
    uint32_t version;            /* 1 */
    uint32_t size;               /* 56 */
    uint32_t spec_size;          /* 112 */
    uint32_t reserved;
    int (*register_option)(const char* id, const VpmMomSpec* spec, const char** error);
    int (*get)(const char* id, double* value);
    int (*set)(const char* id, double value, const char** error);
    int (*on_change)(const char* id, VpmMomChanged fn, void* user);
    int (*status)(void);
} VpmMomApi;
_Static_assert(sizeof(VpmMomApi) == 56, "VpmMomApi");

typedef const VpmMomApi* (*VpmMomApiFn)(uint32_t version);
