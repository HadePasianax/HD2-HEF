/* Build 25480438. 146E5E1 applies a stable ID to a card, then rebuilds
   the bound draft from the four cards and publishes it. 146E6B7 saves it.
   146E6DC uses the booster enum for the lobby and the row ID for the UI. */
typedef struct {
 void (*set)(void*,uint32_t,uint32_t);
 void (*publish)(void*,uint64_t);
 void (*save)(void*);
 void (*booster)(void*,uint32_t,uint32_t);
 void (*paint)(void*,uint32_t);
 void (*notify_booster)(void*,uint32_t,uint32_t);
 void *(*player_draft)(void*,uint32_t);
} LiveSlots;
static LiveSlots live;
static uintptr_t failed_panel;
static uint32_t failed_old[4],failed_new[4];
static int live_pin(uintptr_t rva,const uint8_t *pin,size_t n){
 uint8_t bytes[16];
 return n<=sizeof bytes&&!api->read(game+rva,bytes,n)&&!memcmp(bytes,pin,n);
}
static void install_live_slots(void){
 static const uint8_t set[]={0x83,0xfa,4,0x0f,0x83,0xbc,0,0,0,0x48,0x89,0x5c,0x24,8};
 static const uint8_t publish[]={0x40,0x55,0x53,0x57,0x41,0x56,0x48,0x8d,0xac,0x24,8,0xf3,0xff,0xff};
 static const uint8_t save[]={0x48,0x89,0x5c,0x24,8,0x57,0x48,0x83,0xec,0x20,0x8b,1};
 static const uint8_t booster[]={0x48,0x89,0x5c,0x24,8,0x48,0x89,0x74,0x24,0x18,0x89,0x54,0x24,0x10};
 static const uint8_t paint[]={0x48,0x89,0x5c,0x24,8,0x57,0x48,0x83,0xec,0x50,0x48,0x8b,5};
 memset(&live,0,sizeof live);
 if(live_pin(0x189d050,set,sizeof set)&&live_pin(0x189d120,publish,sizeof publish)&&live_pin(0x1751350,save,sizeof save)){
  live.set=(void*)(game+0x189d050);live.publish=(void*)(game+0x189d120);live.save=(void*)(game+0x1751350);
 }
 /* BE5EB0 builds the exact 5D509124 message used at 146E765. It
    translates a local entity to its separate network token internally. */
 static const uint8_t notify[]={0x44,0x89,0x44,0x24,0x18,0x48,0x83,0xec,0x48,0x8b,0xca,0xe8,0x80,0x3b,0x3f,0};
 static const uint8_t resolve[]={0x48,0x89,0x5c,0x24,0x18,0x56,0x48,0x83,0xec,0x20,0x3b,0x15,0x28,0x42,1,2};
 if(live_pin(0x875800,booster,sizeof booster)&&live_pin(0x1893d40,paint,sizeof paint)&&
    live_pin(0xbe5eb0,notify,sizeof notify)&&live_pin(0x1470650,resolve,sizeof resolve)){
  live.booster=(void*)(game+0x875800);live.paint=(void*)(game+0x1893d40);
  live.notify_booster=(void*)(game+0xbe5eb0);live.player_draft=(void*)(game+0x1470650);
 }
 api->log(content_owner,"Content live slots validated stratagem=%d booster=%d native_event=%d",!!live.set,!!live.booster,!!live.notify_booster);
}
static struct {uintptr_t draft;uint32_t id,entity;ULONGLONG retry;} booster_pending;
static void clear_native_booster(uintptr_t root,uintptr_t draft,uint32_t id,uint32_t none){
 HfPlayerManager *manager=hf_global_PlayerManager(content_owner);
 uint32_t count=0,entity=0;uintptr_t array=0;
 if(!manager||!live.player_draft||!live.notify_booster||
    api->read((uintptr_t)manager+0x88,&count,4)||!count||
    api->read((uintptr_t)manager+0xe8,&array,sizeof array)||!array||
    api->read(array+8,&entity,4)||entity==UINT32_MAX||
    (uintptr_t)live.player_draft((void*)root,entity)!=draft){
  live_rejection("booster-local-player-unresolved",4,id,entity);return;
 }
 /* The guest mirror can echo HSO for several frames before host acknowledgement.
    Keep the draft empty without resending the same request every frame. */
 if(api->write(draft+0x130,&none,4)){live_rejection("booster-mirror-write-refused",4,id,none);return;}
 ULONGLONG now=GetTickCount64();
 if(booster_pending.draft!=draft||booster_pending.entity!=entity||booster_pending.id!=id||now>=booster_pending.retry){
  booster_pending.draft=draft;booster_pending.entity=entity;booster_pending.id=id;booster_pending.retry=now+500;
  live.booster(NULL,0,0);
  live.notify_booster(NULL,entity,none);
  api->log(content_owner,"Content native booster clear entity=%08x prior=%08x event=5d509124 empty=%08x",entity,id,none);
 }
 live.paint((void*)(root+0x620e8),none);
}
static void booster_cards(uintptr_t root,unsigned local,uintptr_t draft){
 uint32_t active=0,shown=0,none=0;
 if(!live.paint||api->read(game+0x32fda90,&none,4)||!none||
    api->read(draft+0x130,&active,4)||api->read(root+0x624ac,&shown,4))return;
 if(active&&active!=none&&active!=booster_pending.id)booster_pending.id=0;
 for(unsigned b=1;b<21;b++)if(hidden(HEF_CONTENT_BOOSTER,b)){
  uint32_t id=0;
  if(api->read(game+0x32fda90+b*56,&id,4)||!id||id==none)continue;
  if(active==id)clear_native_booster(root,draft,id,none);
  else if(shown==id){
   /* A stale display must never unequip a newer, allowed choice. */
   live.paint((void*)(root+0x620e8),active?active:none);
  }
  for(unsigned i=1;i<4;i++){
   uintptr_t base=root+i*0x1ee18,bound=0;
   uint32_t remote=0,slot=UINT32_MAX,reverse=UINT32_MAX;
   if(api->read(base+0x624ac,&remote,4)||remote!=id||
      api->read(base+0x72868,&bound,sizeof bound))continue;
   uintptr_t delta=bound-(root+0x10);
   if(delta%0x9f0==0&&delta/0x9f0<4)slot=(uint32_t)(delta/0x9f0);
   else if(api->read(root+0x27e8+i*4,&slot,4)||slot>=4||
           api->read(root+0x27d8+slot*4,&reverse,4)||reverse!=i)continue;
   if(slot==local)continue;
   /* Repaint only the card. Its owner publishes the authoritative change. */
   live.paint((void*)(base+0x620e8),none);
   if(content_debug)api->log(content_owner,"Content remote booster empty panel=%u slot=%u prior=%08x",i,slot,id);
  }
 }
}
static uint32_t live_stable(uint32_t type){
 /* get_live resolves the currently loaded row by identity, including vanilla.
    Read both fields so a stale or mismatched row cannot become a rollback ID. */
 if(!type||!api->get_live)return 0;
 HfField identity={"StratagemDefinition",25480438u,0,4,HF_TYPE_U32,__LINE__};
 HfField stable={"StratagemDefinition",25480438u,4,4,HF_TYPE_U32,__LINE__};
 HfLiveValue a={0},b={0};
 if(!api->get_live(content_owner,type,&identity,&a)||a.now.type!=HF_TYPE_U32||a.now.number!=type||
    !api->get_live(content_owner,type,&stable,&b)||b.now.type!=HF_TYPE_U32||
    b.now.number<1||b.now.number>UINT32_MAX)return 0;
 uint32_t result=(uint32_t)b.now.number;
 if(b.now.number!=result)return 0;
 return result;
}
static void live_slots_tick(uintptr_t root,uint32_t index){
 if(index>=4||loadout_committing||(!live.set&&!live.booster)){
  live_rejection(index>=4?"invalid-local-index":loadout_committing?"commit-in-progress":"native-functions-unavailable",index,0,0);return;
 }
 uintptr_t panel=root+0x53a78,draft=root+0x10+index*0x9f0,bound=0;
 uint8_t second=1;
 if(api->read(root+0x27f9,&second,1)||second||
    api->read(panel+0x1edf0,&bound,sizeof bound)||bound!=draft){
  live_rejection("unbound-or-nonlocal-panel",4,index,(uint32_t)bound);
  return;
 }
 if(live.booster)booster_cards(root,index,draft);
 if(!stratagem_retired_count&&!cfg.n_stratagem_replacements)return;
 if(!live.set){live_rejection("stratagem-setter-unavailable",4,0,0);return;}
 uint32_t old[4],next[4],ids[4]={0};int changed=0;
 for(unsigned i=0;i<4;i++){
  if(api->read(root+0x6373c+i*0x12a8,old+i,4)){live_rejection("card-read-failed",i,0,0);return;}
  if(old[i]>=1174){live_rejection("card-type-out-of-range",i,old[i],0);return;}
  next[i]=old[i]?mapped_stratagem(old[i]):0;
 }
 static ULONGLONG last_snapshot;
 if(content_debug&&GetTickCount64()-last_snapshot>=5000){
  last_snapshot=GetTickCount64();
  api->log(content_owner,"Content live slot snapshot local=%u types=%u/%u/%u/%u targets=%u/%u/%u/%u active=%u retired=%u",
   index,old[0],old[1],old[2],old[3],next[0],next[1],next[2],next[3],cfg.n_stratagem_replacements,stratagem_retired_count);
 }
 for(unsigned i=0;i<4;i++)if(next[i]!=old[i]){

  for(unsigned j=0;j<4;j++)if(next[j]==next[i]&&(old[j]==next[i]||j<i)){next[i]=0;break;}
  if(next[i]&&!(ids[i]=live_stable(next[i]))){live_rejection("target-stable-id-unavailable",i,old[i],next[i]);return;}
  changed|=1<<i;
 }
 if(!changed){failed_panel=0;return;}
 if(failed_panel==panel&&!memcmp(old,failed_old,sizeof old)&&!memcmp(next,failed_new,sizeof next)){live_rejection("previous-setter-mismatch",4,0,0);return;}
 uint32_t prior[4]={0};
 for(unsigned i=0;i<4;i++)if((changed&(1<<i))&&!(prior[i]=live_stable(old[i]))){live_rejection("rollback-stable-id-unavailable",i,old[i],next[i]);return;}
 loadout_committing=1;
 for(unsigned i=0;i<4;i++)if(changed&(1<<i)){
  live.set((void*)panel,i,ids[i]);
  uint32_t got=UINT32_MAX;
  api->read(root+0x6373c+i*0x12a8,&got,4);
  api->log(content_owner,"Content live stratagem slot=%u old=%u target=%u stable=%08x actual=%u",i,old[i],next[i],ids[i],got);
  if(got!=next[i]){
   for(unsigned j=0;j<=i;j++)if(changed&(1<<j))live.set((void*)panel,j,prior[j]);
   failed_panel=panel;memcpy(failed_old,old,sizeof old);memcpy(failed_new,next,sizeof next);
   api->log(content_owner,"Content live stratagem setter mismatch, requested rollback and suspended unchanged request");
   loadout_committing=0;return;
  }
 }
 failed_panel=0;
 live.publish((void*)panel,UINT64_MAX);
 live.save((void*)draft);
 loadout_committing=0;
 picker_dirty=1;
 if(content_debug)loadout_log_result("cards",0,(void*)root,1);
}
