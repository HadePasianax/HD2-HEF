#include <stddef.h>
#include <string.h>
#include "hellforge_mod.h"

int HefContentInit(const HfApi*, HfMod*);
int HefEditorInit(const HfApi* api, HfMod* mod);
int HefWarInit(const HfApi*, HfMod*);
int HefStatusInit(const HfApi* api, HfMod* mod);

HF_MOD_EXPORT int hellforge_mod_init(const HfApi* api, HfMod* mod)
{
    if (!api || !mod || api->version < 20 ||
        api->size < offsetof(HfApi, hook_function) + sizeof(api->hook_function) ||
        !api->build_id || !api->log || !api->mod_id || !api->read ||
        !api->function || !api->subscribe || !api->on_game_thread || !api->game_state)
        return 1;

    const char* build = api->build_id();
    if (!build || strcmp(build, HF_MAPPINGS_BUILD) != 0)
        return 1;

    api->log(mod, "Helldivers Extension Framework 0.1.0 / SDK %u", api->version);
    if (!HefEditorInit(api, mod)) return 1;
    HefWarInit(api,mod);
    HefContentInit(api,mod);
    return HefStatusInit(api, mod) ? 0 : 1;
}
