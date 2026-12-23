
uint32_t HefContentLocalEntity(void);
typedef struct {uint32_t key,section,index;uint8_t blocked,pad[3];} KitCandidate;
static KitCandidate kit_candidates[256];
static size_t kit_candidate_count;
static int kit_building;
static void (*kit_builder_next)(void*,uint32_t);
static int kit_card_hidden(uint32_t key){
 HfCustomizationManager *manager=hf_global_CustomizationManager(content_owner);
 uintptr_t records=0;uint32_t count=0;
 if(!manager||api->read((uintptr_t)&manager->kits,&records,8)||api->read((uintptr_t)&manager->kit_count,&count,4)||count>16384)return 0;
 for(size_t i=0;i<kit_candidate_count;i++)if(kit_candidates[i].key==key){
  if(kit_candidates[i].index>=count)return 0;
  uintptr_t row=0;uint32_t id=0,type=0;
  if(api->read(records+kit_candidates[i].index*8,&row,8)||!row||api->read(row,&id,4)||api->read(row+0x28,&type,4)||type>2)return 0;
  return hidden(HEF_CONTENT_ARMOR+type,id);
 }
 return 0;
}
static void kit_build(void*ui,uint32_t category){
 kit_building=1;kit_candidate_count=0;
 kit_builder_next(ui,category);
 kit_building=0;
}
static void kits_tick(void);
static int equipped_kits(uint32_t out[3]){
 if(api->global)kits_tick();
 if(!out||!active_kits[0])return 0;
 memcpy(out,active_kits,sizeof active_kits);return 1;
}
static uint32_t kit_local_entity(void){
 HfLocalUser *user=hf_global_LocalUser(content_owner);
 HfPlayerManager *players=hf_global_PlayerManager(content_owner);
 uint64_t peer=0;uint32_t count=0;
 if(user&&players&&!api->read((uintptr_t)&user->peer,&peer,8)&&peer&&
    !api->read((uintptr_t)&players->count,&count,4)&&count<=4)
  for(unsigned i=0;i<count;i++){
   uint64_t candidate=0;uintptr_t descriptor=0;uint32_t entity=0;
   if(api->read((uintptr_t)players+0x2c8+i*0x38,&candidate,8)||candidate!=peer)continue;
   if(!api->read((uintptr_t)players+0xe8+i*8,&descriptor,8)&&descriptor&&
      !api->read(descriptor+8,&entity,4)&&entity)return entity;
  }
 return HefContentLocalEntity();
}
static void kits_tick(void){
 uint32_t entity=kit_local_entity(),records=0,capacity=0;
 HfCustomizationManager *manager=hf_global_CustomizationManager(content_owner);
 uintptr_t map=0;
 if(!manager||!entity||
 api->read((uintptr_t)manager+0x8e8,&records,4)||records>64||
 api->read((uintptr_t)manager+0x930,&map,8)||
 api->read((uintptr_t)manager+0x938,&capacity,4)||capacity>65536||!map)return;
 static unsigned preferred;
 for(unsigned step=0;step<capacity;step++){
  unsigned i=(preferred+step)%capacity;
  uint32_t pair[2];
  if(api->read(map+i*8,pair,8))return;
  if(pair[0]!=entity||pair[1]>=records)continue;
  preferred=i; /* Always validate the entity and record before reuse. */
  uint32_t kit[3],next[3];
  if(api->read((uintptr_t)manager+0x96c+pair[1]*0x44+4,kit,sizeof kit))return;
  next[0]=kit[2];next[1]=kit[0];next[2]=kit[1];
  if(memcmp(next,active_kits,sizeof next)){memcpy(active_kits,next,sizeof next);if(content_debug)api->log(content_owner,"Content applied local outfit armor=%u helmet=%u cape=%u",next[0],next[1],next[2]);rebuild();}
  return;
 }
}
static void set_armor(void*,uint32_t,uint32_t);
static HfFn_SetArmorKit set_armor_next;
static int install_kits(void){
 if(api->hook(content_owner,game+0x18d7d50,(void*)kit_build,(void**)&kit_builder_next))return 0;
 hf_hook_SetArmorKit(content_owner,set_armor,&set_armor_next,0);
 api->log(content_owner,"Content armor/helmet/cape selector presentation hook ready");return 1;
}

const char* HefContentLocalize(uint32_t key);
static uint32_t find_kits(uint32_t kind,const char *fragment,uint32_t *out,uint32_t capacity){
 if(kind<3||kind>5||!fragment||!fragment[0]||strlen(fragment)>96||!out||!capacity||capacity>256)return 0;
 HfCustomizationManager *manager=hf_global_CustomizationManager(content_owner);
 uintptr_t records=0;uint32_t count=0,total=0;
 if(!manager||api->read((uintptr_t)&manager->kits,&records,8)||api->read((uintptr_t)&manager->kit_count,&count,4)||count>16384)return 0;
 for(unsigned i=0;i<count;i++){
  uintptr_t row=0;uint32_t type=99,key=0,id=0;
  if(api->read(records+i*8,&row,8)||!row||api->read(row+0x28,&type,4)||type!=kind-3||
     api->read(row+16,&key,4)||api->read(row,&id,4)||!id)continue;
  int matches=0;size_t n=strlen(fragment);
  for(unsigned field=0;field<2&&!matches;field++){
   if(field&&api->read(row+12,&key,4))continue;
   const char *text=HefContentLocalize(key);
   if(!text)continue;
   for(size_t j=0;text[j];j++)if(!_strnicmp(text+j,fragment,n)){matches=1;break;}
  }
  if(matches){
   int duplicate=0;for(unsigned k=0;k<total&&k<capacity;k++)if(out[k]==id)duplicate=1;
   if(!duplicate){if(total<capacity)out[total]=id;total++;}
  }
 }
 return total;
}
static uint32_t find_kit(uint32_t kind,const char *fragment){
 uint32_t id=0;return find_kits(kind,fragment,&id,1)==1?id:0;
}
static void set_armor(void*manager,uint32_t entity,uint32_t kit){
 set_armor_next(manager,entity,kit);
 uint32_t local=kit_local_entity();
 if(content_debug)api->log(content_owner,"Content armor selection entity=%u local=%u kit=%u",entity,local,kit);
 if(entity==local&&local){
  HfCustomizationManager *m=(HfCustomizationManager*)manager;
  uintptr_t rows=0;uint32_t count=0;
  if(content_debug&&!api->read((uintptr_t)&m->kits,&rows,8)&&!api->read((uintptr_t)&m->kit_count,&count,4)&&count<=16384)
   for(unsigned i=0;i<count;i++){
    uintptr_t row=0;uint32_t id=0,keys[2];
    if(api->read(rows+i*8,&row,8)||!row||api->read(row,&id,4)||id!=kit||api->read(row+12,keys,8))continue;
    const char *upper=HefContentLocalize(keys[0]),*cased=HefContentLocalize(keys[1]);
    api->log(content_owner,"Content selected armor names upper=%s cased=%s",upper?upper:"<unresolved>",cased?cased:"<unresolved>");
    break;
   }
  active_kits[0]=kit;rebuild();
 }
}

typedef struct {uint32_t entity,previous,target;ULONGLONG retry_after;} KitFallback;
static KitFallback kit_fallbacks[3];
/* Build 25480438 native default-loadout constructor 0x17522B0 writes:
   +0x124 helmet (0x1752479), +0x128 cape (0x1752483),
   +0x12C armor (0x175248D). Use these canonical starter kits. */
static const uint32_t vanilla_default_kits[3]={0x61b31723u,0x261c4a52u,0x4657cfb3u};
static uint32_t default_kit(uint32_t kind){
 if(kind<HEF_CONTENT_ARMOR||kind>HEF_CONTENT_CAPE)return 0;
 uint32_t id=vanilla_default_kits[kind-HEF_CONTENT_ARMOR];
 if(hidden(kind,id))return 0;
 HfCustomizationManager *manager=hf_global_CustomizationManager(content_owner);
 uintptr_t rows=0;uint32_t count=0;
 if(!manager||api->read((uintptr_t)&manager->kits,&rows,8)||!rows||
    api->read((uintptr_t)&manager->kit_count,&count,4)||count>16384)return 0;
 for(unsigned i=0;i<count;i++){
  uintptr_t row=0;uint32_t found=0,type=99;
  if(api->read(rows+i*8,&row,8)||!row||api->read(row,&found,4)||found!=id)continue;
  if(api->read(row+0x28,&type,4)||type!=kind-HEF_CONTENT_ARMOR)return 0;
  return id;
 }
 return 0;
}
/* Native Armory equip path 0x1789550 reads profile appearance at +0x14C.
   Helmet/cape/armor are +4/+8/+C within it. It also copies appearance
   to the local PlayerHistory loadout at +0x120 (row +0x38). */
static const uint32_t kit_profile_offset[3]={0x158,0x150,0x154};
static const uint32_t kit_history_offset[3]={0x12c,0x124,0x128};
static uint32_t selected_profile_kit(unsigned index){
 HfProfile *profile=hf_global_Profile(content_owner);uint32_t value=0;
 if(index<3&&profile)api->read((uintptr_t)profile+kit_profile_offset[index],&value,4);
 return value;
}
static int sync_kit_selection(unsigned index,uint32_t target){
 if(index>=3||!target)return 0;
 HfProfile *profile=hf_global_Profile(content_owner);
 if(!profile||api->write((uintptr_t)profile+kit_profile_offset[index],&target,4))return 0;
 HfLocalUser *user=hf_global_LocalUser(content_owner);
 HfPlayerHistory *history=hf_global_PlayerHistory(content_owner);
 uint64_t peer=0;uint32_t count=0;
 if(user&&history&&!api->read((uintptr_t)&user->peer,&peer,8)&&peer&&
    !api->read((uintptr_t)&history->count,&count,4)&&count<=32)
  for(unsigned i=0;i<count;i++){
   uintptr_t row=(uintptr_t)history+i*0x1690;uint64_t candidate=0;
   if(api->read(row,&candidate,8)||candidate!=peer)continue;
   if(api->write(row+0x38+kit_history_offset[index],&target,4))return 0;
   break;
  }
 uint32_t verified=selected_profile_kit(index);
 api->log(content_owner,"Content Armory selection sync kind=%u target=%u selected=%u",index+3,target,verified);
 return verified==target;
}
static void kit_fallback_tick(void){
 if(api->game_state(content_owner)!=HF_STATE_SHIP)return;
 uint32_t entity=kit_local_entity();
 HfCustomizationManager *manager=hf_global_CustomizationManager(content_owner);
 if(!entity||!manager)return;
 ULONGLONG now=GetTickCount64();
 for(unsigned i=0;i<3;i++){
  KitFallback *request=&kit_fallbacks[i];
  uint32_t current=active_kits[i],kind=HEF_CONTENT_ARMOR+i;
  if(request->target&&request->entity==entity&&current==request->target){
   api->log(content_owner,"Content outfit fallback observed kind=%u kit=%u",kind,current);
   memset(request,0,sizeof *request);
  }
  uint32_t selected_kit=selected_profile_kit(i);
  if(!current||current==UINT32_MAX||(!hidden(kind,current)&&!hidden(kind,selected_kit)))continue;
  if(request->entity==entity&&request->previous==current&&now<request->retry_after)continue;
  uint32_t target=default_kit(kind);
  HfFn_SetArmorKit set=i==0?hf_fn_SetArmorKit(content_owner):i==1?hf_fn_SetHelmetKit(content_owner):hf_fn_SetCapeKit(content_owner);
  *request=(KitFallback){entity,current,target,now+10000};
  if(!target||!set){
   api->log(content_owner,"Content outfit fallback unavailable kind=%u old=%u; equipped piece retained",kind,current);
   continue;
  }
  api->log(content_owner,"Content outfit fallback request kind=%u old=%u default=%u entity=%u",kind,current,target,entity);
  if(!sync_kit_selection(i,target)){
   api->log(content_owner,"Content Armory selection sync failed kind=%u; fallback deferred",kind);
   continue;
  }
  if(i==0&&draft_armor)draft_armor=target;
  set(manager,entity,target);
 }
}
