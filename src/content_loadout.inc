/* Build 25480438 native mission loadout draft. Commit at 1467790 calls
   1751350 to save Profile stable IDs, then 13620A0 to publish the loadout.
   Only the current local draft is changed. Loaded mission copies stay intact. */
static void (*loadout_commit_next)(void *);
static uintptr_t loadout_context;
static uint32_t loadout_local_slot=UINT32_MAX;
static int loadout_committing;
static unsigned loadout_native_calls,loadout_tick_commits;
static int loadout_active(void){
 HfMenuStates *m=hf_global_MenuStates(content_owner);uint32_t presenter=0;
 return api->game_state(content_owner)==HF_STATE_SHIP&&m&&
  !api->read((uintptr_t)&m->presenter,&presenter,4)&&presenter==14;
}
static void (*loadout_open_next)(void *);
static int capture_loadout(void *context,const char *source){
 uint32_t slot=UINT32_MAX,count=0;uint8_t second=1;
 if(!context||!loadout_active()||
    api->read((uintptr_t)context+0x27d0,&slot,4)||slot>=4||
    api->read((uintptr_t)context+0x27f9,&second,1)||second||
    api->read((uintptr_t)context+0x10+slot*0x9f0+0x788,&count,4)||count>32)return 0;
 if(loadout_context==(uintptr_t)context&&loadout_local_slot!=slot)return 0;
 if(loadout_context!=(uintptr_t)context)picker_cache_clear();
 if(loadout_context!=(uintptr_t)context)
  api->log(content_owner,"Content briefing captured source=%s context=%llx slot=%u stratagems=%u native_callbacks=%u",
   source,(unsigned long long)(uintptr_t)context,slot,count,loadout_native_calls);
 loadout_context=(uintptr_t)context;loadout_local_slot=slot;return 1;
}
static void loadout_open(void *context){
 loadout_open_next(context);
 capture_loadout(context,"screen-open/update");
}
/* 1469A9F refreshes the lobby mirrors, then 1469AAB updates the panels.
   Capture only. HEF applies edits on its normal tick outside the UI callback. */
static void (*panel_update_next)(void*,float);
static void panel_update(void *context,float dt){
 panel_update_next(context,dt);
 if(!loadout_context)capture_loadout(context,"panel-update");
}
static void install_panel_update(void){
 static const uint8_t pin[]={0x40,0x56,0x41,0x54,0x41,0x55,0x48,0x81,0xec,0xb0,0,0,0,0x8b,0x81,0xc0};
 uint8_t bytes[sizeof pin];
 if(api->read(game+0x146c2f0,bytes,sizeof bytes)||memcmp(bytes,pin,sizeof pin)){
  api->log(content_owner,"Content briefing panel update signature unavailable");return;
 }
 int rc=api->hook(content_owner,game+0x146c2f0,(void*)panel_update,(void**)&panel_update_next);
 api->log(content_owner,"Content briefing panel update hook result=%d",rc);
}
static void loadout_capture_picker(void *picker,void *draft){
 if(!picker||!draft)return;
 uintptr_t root=(uintptr_t)picker-0xd2850;uint32_t slot=UINT32_MAX;
 if(api->read(root+0x27d0,&slot,4)||slot>=4||
    (uintptr_t)draft!=root+0x10+slot*0x9f0)return;
 capture_loadout((void*)root,"picker-open");
}
static void live_rejection(const char *reason,uint32_t slot,uint32_t old,uint32_t target){
 static ULONGLONG times[16];unsigned bucket=slot<4?slot:4;
 ULONGLONG now=GetTickCount64();
 if(content_debug&&(!times[bucket]||now-times[bucket]>=5000)){
  times[bucket]=now;
  api->log(content_owner,"Content live swap skipped reason=%s slot=%u old=%u target=%u picker_open=%d candidates=%u",reason,slot,old,target,picker_open,(unsigned)candidate_count);
 }
}
static uint32_t mapped_stratagem(uint32_t type){
 uint32_t base=type,target=type;
 for(unsigned i=0;i<stratagem_retired_count;i++)if(stratagem_retired[i].variant==type){base=target=stratagem_retired[i].base;break;}
 for(unsigned i=0;i<cfg.n_stratagem_replacements;i++)if(cfg.stratagem_replacements[i].owner&&cfg.stratagem_replacements[i].base==base){target=cfg.stratagem_replacements[i].variant;break;}
 if(target==type)return type;
 int reason=0;
 if(!stratagem_eligible(target,picker_open,&reason)){
  static const char *why[]={"eligible","target-hidden","candidate-blocked","candidate-missing","availability-api-missing","account-unavailable"};
  live_rejection(why[reason],4,type,target);return type;
 }
 return target;
}
static int transform_loadout(uint8_t draft[0x9f0]){
 uint32_t count=0;memcpy(&count,draft+0x788,4);
 if(count>32)return -1;
 int changed=0;
 const uint32_t offsets[]={0,0x60,0xc0};
 const uint32_t defaults[]={HF_ITEM_AR23_LIBERATOR,HF_ITEM_P2_PEACEMAKER,HF_ITEM_G12_HIGH_EXPLOSIVE};
 for(unsigned slot=0;slot<3;slot++){
  uint32_t old=0,next=0;memcpy(&old,draft+offsets[slot],4);
  next=mapped_weapon(old);
  if(!next&&old&&hidden(1,old)&&!(slot==0&&remote_hold(old)))next=defaults[slot];
  if(next&&next!=old&&!hidden(1,next)){
   uint32_t type=0;void *entry=find(next);uint32_t expected=slot?slot+2:1;
   if(entry&&!api->read((uintptr_t)entry+16,&type,4)&&type==expected){
    memcpy(draft+offsets[slot],&next,4);changed=1;
    if(content_debug)api->log(content_owner,"Content briefing weapon slot=%u %08x -> %08x",slot+1,old,next);
   }
  }
 }
 /* Only weapons belong to this path. The four UI slots drive the native
    stratagem rebuild. +180 is unrelated to the selected booster. */
 return changed;
}
static void loadout_log_result(const char*,unsigned,void*,int);
#include "content_live_slots.inc"
static int loadout_transform(void *context){
 uint32_t slot=0;uint8_t second=0;
 if(!loadout_active()||!context||
    api->read((uintptr_t)context+0x27d0,&slot,4)||slot>=4||
    api->read((uintptr_t)context+0x27f9,&second,1)||second)return 0;
 uintptr_t at=(uintptr_t)context+0x10+slot*0x9f0;
 uint8_t draft[0x9f0];
 if(api->read(at,draft,sizeof draft))return 0;
 int changed=transform_loadout(draft);
 if(changed<=0)return 0;
 if(api->write(at,draft,sizeof draft)){api->log(content_owner,"Content briefing write refused");return 0;}
 return 1;
}
static void loadout_log_result(const char *source,unsigned sequence,void *context,int changed){
 HfProfile *profile=hf_global_Profile(content_owner);uint32_t items[3]={0},slot=UINT32_MAX,count=0;
 int read_result=profile?api->read((uintptr_t)&profile->primary,items,sizeof items):-1;
 api->read((uintptr_t)context+0x27d0,&slot,4);
 uint32_t draft_types[4]={0},saved[8]={0};
 if(slot<4){
  uintptr_t draft=(uintptr_t)context+0x10+slot*0x9f0;
  api->read(draft+0x788,&count,4);
  for(unsigned i=0;i<count&&i<4;i++)api->read(draft+0x188+i*0x30,draft_types+i,4);
 }
 if(profile)api->read((uintptr_t)profile+0x4c,saved,sizeof saved);
 api->log(content_owner,"Content briefing commit source=%s sequence=%u returned changed=%d slot=%u profile_read=%d weapons=%08x/%08x/%08x stratagems=%u",
   source,sequence,changed,slot,read_result,items[0],items[1],items[2],count);
 api->log(content_owner,"Content briefing commit source=%s sequence=%u draft_types=%u/%u/%u/%u saved_stable=%08x/%08x/%08x/%08x",
  source,sequence,draft_types[0],draft_types[1],draft_types[2],draft_types[3],saved[0],saved[2],saved[4],saved[6]);
}
static void loadout_commit(void *context){
 unsigned sequence=++loadout_native_calls;
 int trace=content_debug||sequence<=2;
 if(trace)api->log(content_owner,"Content briefing native callback sequence=%u context=%llx active=%d",sequence,(unsigned long long)(uintptr_t)context,loadout_active());
 if(loadout_active()){
  uint32_t slot=UINT32_MAX;uint8_t second=1;
  if(!api->read((uintptr_t)context+0x27d0,&slot,4)&&slot<4&&
     !api->read((uintptr_t)context+0x27f9,&second,1)&&!second){
   loadout_context=(uintptr_t)context;loadout_local_slot=slot;
  }
 }
 int changed=!loadout_committing?loadout_transform(context):0;
 loadout_commit_next(context);
 if(trace||changed)loadout_log_result("native",sequence,context,changed);
}
static int loadout_tick(void){
 if(!loadout_active()){booster_pending.id=0;picker_cache_clear();loadout_context=failed_panel=0;return 0;}
 if(!loadout_context||!loadout_commit_next){
  static ULONGLONG last_wait;
  if(content_debug&&GetTickCount64()-last_wait>=5000){
   last_wait=GetTickCount64();api->log(content_owner,"Content briefing waiting context=%llx hook=%d native_callbacks=%u",
    (unsigned long long)loadout_context,loadout_commit_next!=NULL,loadout_native_calls);
  }
  return 0;
 }
 uint32_t current=UINT32_MAX;
 if(api->read(loadout_context+0x27d0,&current,4)||current!=loadout_local_slot){live_rejection("local-slot-changed-or-unreadable",4,current,loadout_local_slot);return 1;}
 live_slots_tick(loadout_context,current);
 if(loadout_transform((void*)loadout_context)){
  unsigned sequence=++loadout_tick_commits;
  api->log(content_owner,"Content briefing HEF commit sequence=%u invoking native save/publication slot=%u",sequence,current);
  /* 1467790 appends mission grants on every call. Only the final native
     commit should retain them. Restore the original logical length of the
     fixed-capacity array after a scripted save, leaving selected rows intact. */
  uintptr_t length=loadout_context+0x10+current*0x9f0+0x788;
  uint32_t before=0,after=0;
  if(api->read(length,&before,4)||before>32)return 1;
  loadout_committing=1;loadout_commit_next((void*)loadout_context);loadout_committing=0;
  if(!api->read(length,&after,4)&&after>before&&after<=32){
   int rc=api->write(length,&before,4);
   if(content_debug||rc)api->log(content_owner,"Content briefing mission grants selected=%u appended=%u reset_rc=%d",before,after-before,rc);
  }
  pending_equip=explicit_aux[0]=explicit_aux[1]=0;
  picker_dirty=1;rebuild();
  loadout_log_result("HEF",sequence,(void*)loadout_context,1);
 }
 return 1;
}
static int install_loadout_commit(void){
 /* Captured game build 25480438 includes the REX prefix before push rbx. */
 static const uint8_t pin[]={0x40,0x53,0x56,0x57,0x48,0x83,0xec,0x40,0x48,0x8b,0xf1};
 uint8_t code[sizeof pin]={0};
 int read_result=api->read(game+0x1467790,code,sizeof code);
 if(read_result){
  api->log(content_owner,"Content briefing hook read failed site=01467790 result=%d",read_result);return 0;
 }
 if(memcmp(code,pin,sizeof pin)){
  char observed[sizeof pin*3+1];unsigned at=0;
  for(unsigned i=0;i<sizeof pin;i++)at+=(unsigned)snprintf(observed+at,sizeof observed-at,"%02x ",code[i]);
  api->log(content_owner,"Content briefing hook signature mismatch site=01467790 observed=%s",observed);return 0;
 }
 int result=api->hook(content_owner,game+0x1467790,(void*)loadout_commit,(void**)&loadout_commit_next);
 if(result||!loadout_commit_next){
  api->log(content_owner,"Content briefing hook registration failed site=01467790 result=%d original=%llx",
    result,(unsigned long long)(uintptr_t)loadout_commit_next);return 0;
 }
 api->log(content_owner,"Content briefing native commit hook ready site=01467790 signature=validated awaiting callback");
 return 1;
}
static int install_loadout_open(void){
 static const uint8_t pin[]={0x40,0x57,0x48,0x83,0xec,0x40,0x80,0xb9,0x0f,0x28,0,0,0};
 uint8_t code[sizeof pin];
 int result=api->read(game+0x1467b90,code,sizeof code);
 if(result||memcmp(code,pin,sizeof pin)){
  api->log(content_owner,"Content briefing screen hook read/signature rejected site=01467b90 read=%d",result);return 0;
 }
 result=api->hook(content_owner,game+0x1467b90,(void*)loadout_open,(void**)&loadout_open_next);
 api->log(content_owner,"Content briefing screen-open/update hook result=%d original=%llx",result,(unsigned long long)(uintptr_t)loadout_open_next);
 return !result&&loadout_open_next!=NULL;
}
