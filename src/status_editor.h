#pragma once
#include "hellforge_mod.h"
#define HEF_STATUS_COMPONENT "HefScaleStatus"
#define HEF_STATUS_LIMIT 1024
#define HEF_TEMPLATE_LIMIT 512
#define HEF_FIELD_COMPONENT "HefGroundField"
typedef struct {
    uint64_t id;
    char name[96];
    uint32_t kind;
} HefStatusEntry;

#ifdef __cplusplus
extern "C" {
#endif
unsigned HefFieldSnapshot(HefStatusEntry *out);
int HefFieldGet(HfRef,const HfField *,HfLiveValue *);
int HefFieldSet(HfRef,const HfField *,const HfValue *);
unsigned HefStatusSnapshot(HefStatusEntry *out);
int HefStatusGet(HfRef ref, const HfField *field, HfLiveValue *out);
int HefStatusSet(HfRef ref, const HfField *field, const HfValue *value);
#ifdef __cplusplus
}
#endif
