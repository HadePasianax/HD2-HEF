/* Build 25480438. Reject hidden rows inside the native eligibility gate,
   before mission-kind selection. Native faction/difficulty/planet checks run first.
   Layout classes are the mission's byte list, not generator map-type enums. */
#define MISSION_TABLE 0x3773420u
#define MISSION_ROWS 162u
#define MISSION_STRIDE 0x380u
static int missions_ready;
static unsigned mission_reports,map_reports,operation_reports;
static uint64_t generation_revision=1;
static uint32_t (*missions_next)(void*,void*,void*,void*,uint32_t,uint32_t,uint64_t,uint32_t,void*,uint32_t*);
typedef uint8_t (*MissionGate)(uint64_t,uint32_t,uint32_t,uint32_t,const uint8_t*,uint32_t,uint32_t,uint8_t,void*);
static MissionGate mission_gate_next;
typedef struct MissionFilterScope {uint32_t accepted_checks,blocked_checks;} MissionFilterScope;
static _Thread_local MissionFilterScope *mission_scope;
typedef uint32_t (*MapSelect)(void*,const uint8_t*,uint32_t,uint32_t,uint64_t,void*);
static MapSelect map_group_next,map_variant_next;
static int mission_claim(uint64_t who,uint32_t kind,uint32_t id,int on){
 if(!missions_ready||!who||!id||(kind==10&&id>255))return 0;
 unsigned empty=cfg.n_claims;
 for(unsigned i=0;i<cfg.n_claims;i++){
  if(!cfg.claims[i].owner)empty=i;
  if(cfg.claims[i].owner==who&&cfg.claims[i].kind==kind&&cfg.claims[i].id==id){
   if(!on)cfg.claims[i].owner=0;
   rule_cache_valid=0;generation_revision++;mission_reports=map_reports=operation_reports=0;return 1;
  }
 }
 if(!on)return 1;
 if(empty==cfg.n_claims&&!APPEND(&cfg,claims))return 0;
 cfg.claims[empty]=(Claim){who,kind,id};rule_cache_valid=0;generation_revision++;mission_reports=map_reports=operation_reports=0;return 1;
}
static int hide_mission(uint64_t owner,uint32_t id,int on){return mission_claim(owner,9,id,on);}
static int hide_layout(uint64_t owner,uint32_t id,int on){return mission_claim(owner,10,id,on);}
static uint32_t mission_catalogue(HefMissionInfo *out,uint32_t capacity){
 if(!out||!capacity||capacity>MISSION_ROWS||!game)return 0;
 uint32_t total=0;
 for(unsigned i=0;i<MISSION_ROWS;i++){
  uint8_t head[0x38];uintptr_t at=game+MISSION_TABLE+i*MISSION_STRIDE;
  if(api->read(at,head,sizeof head))return 0;
  HefMissionInfo info={.row=i};
  memcpy(&info.id,head,4);memcpy(&info.faction,head+8,4);
  memcpy(&info.minimum_difficulty,head+12,4);memcpy(&info.maximum_difficulty,head+16,4);
  info.kind=head[0x34];
  if(!info.id||!head[4]||!info.minimum_difficulty||info.maximum_difficulty<info.minimum_difficulty)continue;
  api->read(at+0x340,&info.title_key,4);
  if(total<capacity)out[total]=info;
  total++;
 }
 return total;
}
/* Expanding wildcard zero keeps native layout matching but excludes claims.
   A zero return is not passed to native code: it would mean 'no matches'. */
static uint32_t allowed_layouts(const uint8_t *input,uint32_t count,uint8_t out[255]){
 uint8_t raw[255];
 if(!input||!count||count>255||api->read((uintptr_t)input,raw,count))return 0;
 uint32_t n=0;
 if(!raw[0]){
  for(unsigned i=1;i<=255;i++)if(!hidden(10,i))out[n++]=(uint8_t)i;
 }else for(unsigned i=0;i<count;i++){
  if(!raw[i]||hidden(10,raw[i]))continue;
  int duplicate=0;for(unsigned j=0;j<n;j++)duplicate|=out[j]==raw[i];
  if(!duplicate)out[n++]=raw[i];
 }
 return n;
}
static int has_map_claims(void){
 for(unsigned i=0;i<cfg.n_claims;i++)if(cfg.claims[i].owner&&cfg.claims[i].kind==10)return 1;
 return 0;
}
#include "content_layout_fallbacks.inc"
static int row_layout_blocked(uint32_t row){
 if(row>=MISSION_ROWS||!has_map_claims())return 0;
 uintptr_t at=game+MISSION_TABLE+row*MISSION_STRIDE,list=0;uint32_t count=0;
 if(api->read(at+0x368,&list,8)||api->read(at+0x370,&count,4)||!list||!count||count>255)return 0;
 uint8_t layouts[255];return !effective_layouts((const uint8_t*)list,count,layouts);
}
static int mission_blocked(uint32_t row){
 if(row>=MISSION_ROWS)return 0;
 uint32_t id=0;if(api->read(game+MISSION_TABLE+row*MISSION_STRIDE,&id,4))return 0;
 return hidden(9,id)||row_layout_blocked(row);
}
static uint32_t filter_missions(uint32_t *rows,uint32_t count,uint32_t faction,uint32_t difficulty){
 if(!rows||!count||count>MISSION_ROWS)return count;
 uint32_t source[MISSION_ROWS],kept[MISSION_ROWS],n=0;
 if(api->read((uintptr_t)rows,source,count*4))return count;
 for(unsigned i=0;i<count;i++){
  if(source[i]>=MISSION_ROWS)return count;
  if(!mission_blocked(source[i]))kept[n++]=source[i];
 }
 if(n==count)return count;
 /* Returning zero can leave the native operation builder with no mission.
    Preserve the exact native-valid list rather than inventing a replacement. */
 if(content_debug&&mission_reports++<64)api->log(content_owner,
  "Content mission candidates faction=%u difficulty=%u native=%u allowed=%u fallback=%d",
  faction,difficulty,count,n,n==0);
 if(!n||api->write((uintptr_t)rows,kept,n*4))return count;
 return n;
}
/* The collector uses this gate both while discovering available kinds and
   while collecting rows of the chosen kind. Do not alter unrelated callers. */
static uint8_t mission_gate(uint64_t a,uint32_t b,uint32_t c,uint32_t d,const uint8_t *row,uint32_t faction,uint32_t difficulty,uint8_t kind,void *planet){
 uintptr_t base=game+MISSION_TABLE,at=(uintptr_t)row;
 if(!mission_scope||at<base||at-base>=MISSION_ROWS*MISSION_STRIDE||(at-base)%MISSION_STRIDE)
  return mission_gate_next(a,b,c,d,row,faction,difficulty,kind,planet);
 const uint8_t *checked=row;uint8_t scratch[MISSION_STRIDE],choices[255],backups[255];
 uint32_t n=0,raw_count=0;uintptr_t raw=0;
 if(has_map_claims()&&!api->read(at+0x368,&raw,8)&&raw&&!api->read(at+0x370,&raw_count,4)&&raw_count&&raw_count<=255){
  n=allowed_layouts((const uint8_t*)raw,raw_count,choices);
  uint32_t nb=fallback_layouts((const uint8_t*)raw,raw_count,backups);
  for(unsigned i=0;i<nb;i++){
   int duplicate=0;for(unsigned j=0;j<n;j++)duplicate|=choices[j]==backups[i];
   if(!duplicate&&n<255)choices[n++]=backups[i];
  }
  if(n&&!api->read(at,scratch,sizeof scratch)){
   uintptr_t list=(uintptr_t)choices;memcpy(scratch+0x368,&list,8);memcpy(scratch+0x370,&n,4);checked=scratch;
  }
 }
 /* Native checks run on an otherwise byte-identical row. The temporary
    layout list is also used later by the map selectors, never written back. */
 uint8_t valid=mission_gate_next(a,b,c,d,checked,faction,difficulty,kind,planet);
 if(!valid)return valid;
 mission_scope->accepted_checks++;
 if(!mission_blocked((uint32_t)((at-base)/MISSION_STRIDE)))return valid;
 mission_scope->blocked_checks++;return 0;
}
static uint32_t mission_candidates(void*a,void*b,void*c,void*d,uint32_t e,uint32_t faction,uint64_t g,uint32_t difficulty,void*i,uint32_t*rows){
 MissionFilterScope scope={0},*previous=mission_scope;mission_scope=&scope;
 uint32_t count=missions_next(a,b,c,d,e,faction,g,difficulty,i,rows);
 mission_scope=previous;
 if(content_debug&&scope.blocked_checks&&mission_reports++<64)api->log(content_owner,
  "Content early mission filter faction=%u difficulty=%u native_accepted_checks=%u blocked_checks=%u candidates=%u fallback=%d",
  faction,difficulty,scope.accepted_checks,scope.blocked_checks,count,count==0);
 if(!count&&scope.blocked_checks){
  /* Truly exhausted the native-valid operation pool, including other kinds.
     Never invent a cross-faction/difficulty replacement or return an empty
     filtered pool. Temporarily suppress even a surrounding nested scope. */
  mission_scope=NULL;
  count=missions_next(a,b,c,d,e,faction,g,difficulty,i,rows);
  mission_scope=previous;
  return count;
 }
 return filter_missions(rows,count,faction,difficulty);
}

static int layout_in(uint8_t value,const uint8_t *layouts,uint32_t count){
 for(unsigned i=0;i<count;i++)if(layouts[i]==value)return 1;
 return 0;
}
static int usable_variant(uintptr_t variants,uint32_t index,const uint8_t *layouts,uint32_t count){
 float weight=0;uint8_t layout=0;
 return index<8&&!api->read(variants+index*0x11c+0x940,&weight,4)&&weight>0&&
  !api->read(variants+index*0x11c+0x958,&layout,1)&&layout_in(layout,layouts,count);
}
static int usable_group(uintptr_t rows,uint32_t index,const uint8_t *layouts,uint32_t count){
 uintptr_t variants=0;float weight=0;
 if(api->read(rows+index*0x38+0x10,&weight,4)||!(weight>0)||
    api->read(rows+index*0x38+0x30,&variants,8)||!variants)return 0;
 for(unsigned i=0;i<8;i++)if(usable_variant(variants,i,layouts,count))return 1;
 return 0;
}
static uint32_t map_group(void *context,const uint8_t *input,uint32_t count,uint32_t seed,uint64_t extra,void *allocator){
 if(!has_map_claims())return map_group_next(context,input,count,seed,extra,allocator);
 uint8_t layouts[255],fallbacks[255];uint32_t n=allowed_layouts(input,count,layouts),nf=fallback_layouts(input,count,fallbacks),groups=0;
 uintptr_t table=0,rows=0;
 if(context&&!api->read((uintptr_t)context+0x10,&table,8)&&table&&
    !api->read(table+0x20,&rows,8)&&rows&&!api->read(table+0x28,&groups,4)&&groups<=256){
  for(unsigned pass=0;pass<=nf;pass++){
   const uint8_t *choices=pass?fallbacks+pass-1:layouts;uint32_t size=pass?1:n;int usable=0;
   if(!size)continue;
   for(unsigned i=0;i<groups&&!usable;i++)usable=usable_group(rows,i,choices,size);
   if(!usable)continue;
   uint32_t result=map_group_next(context,choices,size,seed,extra,allocator);
   if(result<groups&&usable_group(rows,result,choices,size)){
    if(content_debug&&map_reports++<64)api->log(content_owner,"Content map group filtered layouts=%u -> %u group=%u configured_fallback=%u",count,size,result,pass?choices[0]:0);
    return result;
   }
  }
 }
 if(map_reports++<64)api->log(content_owner,"Content map group fallback exhausted: no compatible planet group; native legacy caller retained");
 return map_group_next(context,input,count,seed,extra,allocator);
}
static uint32_t map_variant(void *variants,const uint8_t *input,uint32_t count,uint32_t seed,uint64_t extra,void *restrictions){
 if(!has_map_claims())return map_variant_next(variants,input,count,seed,extra,restrictions);
 uint8_t layouts[255],fallbacks[255];uint32_t n=allowed_layouts(input,count,layouts),nf=fallback_layouts(input,count,fallbacks);
 if(variants)for(unsigned pass=0;pass<=nf;pass++){
  const uint8_t *choices=pass?fallbacks+pass-1:layouts;uint32_t size=pass?1:n;int usable=0;
  if(!size)continue;
  for(unsigned i=0;i<8&&!usable;i++)usable=usable_variant((uintptr_t)variants,i,choices,size);
  if(!usable)continue;
  uint32_t result=map_variant_next(variants,choices,size,seed,extra,restrictions);
  if(usable_variant((uintptr_t)variants,result,choices,size)){
   uint8_t layout=0;api->read((uintptr_t)variants+result*0x11c+0x958,&layout,1);
   if(content_debug&&map_reports++<64)api->log(content_owner,"Content map variant filtered layouts=%u -> %u variant=%u selected_layout=%u configured_fallback=%u",count,size,result,layout,pass?choices[0]:0);
   return result;
  }
 }
 uint32_t result=map_variant_next(variants,input,count,seed,extra,restrictions);
 uint8_t layout=0;if(variants&&result<8)api->read((uintptr_t)variants+result*0x11c+0x958,&layout,1);
 if(map_reports++<64)api->log(content_owner,"Content map variant fallback exhausted: legacy caller retained; selected_layout=%u",layout);
 return result;
}
#include "content_operations.inc"
static void install_missions(void){
 static const uint32_t sites[6]={0x11e5100,0x1758d40,0x1758fc0,0x11e6800,0x14242a0,0x732b70};
 static const uint8_t pins[6][16]={
  {0x40,0x53,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x81,0xec},
  {0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57},
  {0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x48},
  {0x40,0x53,0x57,0x48,0x83,0xec,0x38,0x48,0x8b,0x7c,0x24,0x70,0x48,0x85,0xff,0x0f},
  {0x40,0x55,0x53,0x57,0x41,0x56,0x48,0x8d,0xac,0x24,0x38,0xff,0xff,0xff,0x48,0x81},
  {0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x41,0x8b,0xf1,0x44,0x8b,0xd2},
 };
 uint8_t code[16];
 static const uint8_t lifetime_pin[9]={0xe8,0xa0,0x0c,0x00,0x00,0x84,0xc0,0x75,0x05};
 if(api->read(game+0x731ecb,code,sizeof lifetime_pin)||memcmp(code,lifetime_pin,sizeof lifetime_pin)){
  api->log(content_owner,"Content marker lifetime call mismatch; mission/map hooks unavailable");return;
 }
 for(unsigned i=0;i<6;i++)if(api->read(game+sites[i],code,16)||memcmp(code,pins[i],16)){
  api->log(content_owner,"Content mission/map hooks unavailable: code mismatch site=%x",sites[i]);return;
 }
 void *detours[6]={(void*)mission_candidates,(void*)map_group,(void*)map_variant,(void*)mission_gate,(void*)operation_draw,(void*)operation_available};
 void **originals[6]={(void**)&missions_next,(void**)&map_group_next,(void**)&map_variant_next,(void**)&mission_gate_next,(void**)&operation_draw_next,(void**)&operation_available_next};
 for(unsigned i=0;i<6;i++)if(api->hook(content_owner,game+sites[i],detours[i],originals[i])){
  for(unsigned j=0;j<i;j++)api->unhook(content_owner,game+sites[j]);
  api->log(content_owner,"Content mission/map hook refused site=%x; filtering disabled",sites[i]);return;
 }
 if(hf_hook_CollectOperationsForDifficulty(content_owner,operation_candidates,&operations_next,0)){
  for(unsigned j=0;j<6;j++)api->unhook(content_owner,game+sites[j]);
  api->log(content_owner,"Content operation collector hook unavailable; mission/map filtering disabled");return;
 }
 missions_ready=1;
 api->log(content_owner,"Content mission/map filtering ready; early mission gate, operation templates, live cached markers and interaction availability; compatible layout fallbacks enabled");
}
