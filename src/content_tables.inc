#include "grow.h"
typedef struct {uint64_t owner; uint32_t kind,id;} Claim;
typedef struct {
 uint64_t owner,key;
 uint32_t target_kind,target,count;
 HefContentCondition conditions[8];
 int last_active,reported; unsigned wire_index;
} EquipmentLink;
typedef struct {uint64_t owner;uint32_t key;} ConditionFlag;
typedef struct {uint64_t owner;uint32_t base,variant;} Replacement;
typedef struct {uint64_t owner;uint32_t source,count,choices[8];} LayoutFallback;
typedef struct {uint64_t owner;uint32_t source,count,targets[8];} OperationFallback;
typedef struct {uint64_t owner;uint32_t id,mode;} LiveOperation;
typedef struct {uint64_t owner;uint32_t selected,hidden;} Link;
#define CONTENT_TABLES(X) X(Claim,claims,4096) \
 X(EquipmentLink,equipment_links,2048) \
 X(ConditionFlag,condition_flags,2048) \
 X(Replacement,replacements,512) \
 X(Replacement,stratagem_replacements,512) \
 X(Link,links,1024) \
 X(LiveOperation,live_operations,512) \
 X(LayoutFallback,layout_fallbacks,256) \
 X(OperationFallback,operation_fallbacks,256)

#define DECLARE_ROWS(t,k,m) t *k;unsigned n_##k,cap_##k;
typedef struct {
 CONTENT_TABLES(DECLARE_ROWS)
 uint64_t *owners;unsigned n_owners,cap_owners;
} ContentImage;
#undef DECLARE_ROWS
static ContentImage cfg;
#define DECLARE_LIMIT(t,k,m) enum { LIMIT_##k=m };
CONTENT_TABLES(DECLARE_LIMIT)
#undef DECLARE_LIMIT
enum { LIMIT_owners=128 };
#define RESERVE(img,k,n) grow_rows((void**)&(img)->k,&(img)->cap_##k,n,sizeof *(img)->k,LIMIT_##k)
#define APPEND(img,k) (RESERVE(img,k,(img)->n_##k+1) ? (memset(&(img)->k[(img)->n_##k++],0,sizeof *(img)->k),1):0)
static void dispose_image(ContentImage *img){
#define DROP_ROWS(t,k,m) free(img->k);
 CONTENT_TABLES(DROP_ROWS)
#undef DROP_ROWS
 free(img->owners);*img=(ContentImage){0};
}
static void compact_image(ContentImage *img){
#define COMPACT(t,k,m) do { unsigned used=0; \
 for(unsigned i=0;i<img->n_##k;i++)if(img->k[i].owner)img->k[used++]=img->k[i]; \
 img->n_##k=used; } while(0);
 CONTENT_TABLES(COMPACT)
#undef COMPACT
}
