#pragma once
#include <stdint.h>
#define HEF_ATTACH_ABI 2u
enum { HEF_UNDERBARREL=1, HEF_OPTIC=2, HEF_PATTERN=3, HEF_MUZZLE=4, HEF_MAGAZINE=5, HEF_AMMUNITION=6 };
#define HEF_ATTACH_MAX 16u
#define HEF_SLOT_BIT(slot) (1u<<(slot))
typedef struct {
 uint32_t size,weapon,slots,default_optic;
 uint32_t count,added[HEF_ATTACH_MAX]; /* SDK add_attachment IDs, granted with this weapon */
 uint32_t excluded_count;
 uint64_t excluded_paths[HEF_ATTACH_MAX]; /* inherited optic resource hashes */
} HefAttachmentPlan;
typedef struct {
 uint32_t size,abi;
 int (*configure)(uint64_t owner,const HefAttachmentPlan *plan);
 int (*available)(uint64_t owner,uint32_t weapon,uint32_t item,int enabled);
 /* One added default per managed slot. Leave other indices zero. */
 int (*configure_slots)(uint64_t owner,const HefAttachmentPlan *plan,const uint32_t defaults[10]);
} HefAttachmentApi;
typedef const HefAttachmentApi* (*HefGetAttachmentApi)(uint32_t);
