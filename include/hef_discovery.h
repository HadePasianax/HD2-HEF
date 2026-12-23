#pragma once
#include "hef_status.h"
#include "hef_content.h"
#if defined(_WIN32) && !defined(HEF_PROVIDER)
static inline const HefContentApi *HefFindContentApi(void)
{
    HMODULE modules[1024];
    DWORD bytes = 0;
    if (!K32EnumProcessModules(GetCurrentProcess(), modules, sizeof modules, &bytes)
        || bytes > sizeof modules) return NULL;
    const HefContentApi *result = NULL;
    for (DWORD i = 0; i < bytes / sizeof(HMODULE); ++i) {
        HefGetContentApi get = (HefGetContentApi)(uintptr_t)GetProcAddress(modules[i], "hef_get_content_api");
        if (!get) continue;
        const HefContentApi *api = get(HEF_CONTENT_ABI);
        if (result || !api || api->size < sizeof(*api) || api->abi != HEF_CONTENT_ABI ||
            !api->hide || !api->release) return NULL;
        result = api;
    }
    return result;
}
#endif
