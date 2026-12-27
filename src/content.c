
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string.h>
#include <stdio.h>
static int content_debug;
#include "hellforge_mod.h"
#include "hef_content.h"
static const HfApi *api;
#include "content_tables.inc"



static uint32_t equipped_items[3];
static uint32_t active_kits[3];
static uint32_t protected_primary;
static uint32_t draft_armor;
static uint32_t condition_armor(void){return draft_armor?draft_armor:active_kits[0];}


static uintptr_t game;
static HfMod *content_owner;
#include "content_diagnostics.inc"
static int hooks_ready;
static ULONGLONG next_attempt;
static int install_hooks(void);
static int capture_loadout(void *,const char *);
static void loadout_capture_picker(void *,void *);
static void release_generation_state(uint64_t owner);


static void* find(uint32_t id);
static int visible_primary(uint32_t id);
static int replace_weapon(uint64_t who,uint32_t base,uint32_t variant);
static uint32_t pending_equip,explicit_aux[2];


static HfFn_ArmoryEntryOf lookup;
static int weapons_ready;
static unsigned weapon_revision;
/* A revision covers configuration, host reservations and remote matches.
   The draft can change during a native callback, before the next tick. */
typedef struct {unsigned revision;uint32_t items[3],armor;} RuleInputs;
static RuleInputs rule_inputs;
static int rule_cache_valid;
static uint64_t *hidden_keys;
static unsigned hidden_size;
static int prepare_hidden_cache(void){
 unsigned size=16;
 while(size<2*(cfg.n_claims+cfg.n_equipment_links+4))size*=2;
 if(size!=hidden_size){
  uint64_t *keys=calloc(size,sizeof *keys);
  if(!keys){rule_cache_valid=0;return 0;}
  free(hidden_keys);hidden_keys=keys;hidden_size=size;
 }else memset(hidden_keys,0,size*sizeof *hidden_keys);
 return 1;
}
static RuleInputs current_inputs(void){
 RuleInputs in={weapon_revision,{equipped_items[0],equipped_items[1],equipped_items[2]},condition_armor()};
 return in;
}
static int inputs_match(RuleInputs a,RuleInputs b){
 return a.revision==b.revision&&a.armor==b.armor&&!memcmp(a.items,b.items,sizeof a.items);
}
static void rebuild(void){weapon_revision++;rule_cache_valid=0;}
static int cached_hidden(uint32_t kind,uint32_t id,int insert){
 uint64_t key=((uint64_t)kind<<32)|id;
 unsigned i=((id*2654435761u)^(kind*53u))&(hidden_size-1);
 while(hidden_keys[i]&&hidden_keys[i]!=key)i=(i+1)&(hidden_size-1);
 if(insert)hidden_keys[i]=key;
 return hidden_keys[i]!=0;
}

static int is_selected(uint32_t type);

static int local_rule_matches(const EquipmentLink *r){
 if(!r->owner)return 0;
 for(unsigned i=0;i<r->count;i++){
  const HefContentCondition *c=&r->conditions[i];
  if(c->kind==HEF_CONDITION_EQUIPPED){
   if(equipped_items[c->slot-1]!=c->id)return 0;
  }else if(c->kind==HEF_CONDITION_STRATAGEM){
   if(!is_selected(c->id))return 0;
  }else if(c->kind==HEF_CONDITION_ARMOR){
   if(condition_armor()!=c->id)return 0;
  }else{
   int found=0;
   for(unsigned j=0;j<cfg.n_condition_flags;j++)if(cfg.condition_flags[j].owner==r->owner&&cfg.condition_flags[j].key==c->id){found=1;break;}
   if(!found)return 0;
  }
 }
 return 1;
}
static int squad_match(const EquipmentLink *r);
static int guest_yields(const EquipmentLink *r);
static int rule_matches(const EquipmentLink *r){
 return (local_rule_matches(r)&&!guest_yields(r))||(r->owner&&squad_match(r));
}
static int host_conflict(uint32_t kind,uint32_t id);
static int hidden(uint32_t kind,uint32_t id){
 if(rule_cache_valid&&inputs_match(rule_inputs,current_inputs()))return cached_hidden(kind,id,0);
 if(host_conflict(kind,id))return 1;
 for(unsigned i=0;i<cfg.n_equipment_links;i++)if(cfg.equipment_links[i].target_kind==kind&&cfg.equipment_links[i].target==id&&rule_matches(&cfg.equipment_links[i]))return 1;
 for(unsigned i=0;i<cfg.n_claims;i++)if(cfg.claims[i].owner&&cfg.claims[i].kind==kind&&cfg.claims[i].id==id)return 1;
 return 0;
}
static uint64_t hold_owner;
static uint32_t held_primary,fallback_from,aux_from[2];
static unsigned trace_seq,trace_step,native_budget;
static ULONGLONG trace_start;
static int inside_push;
static int hold_remote_primary(uint64_t owner,int hold){
 if(!owner||(hold_owner&&hold_owner!=owner))return 0;
 hold_owner=hold?owner:0;
 api->log(content_owner,"Content diagnostic remote primary hold=%d",!!hold);
 return 1;
}
static int remote_hold(uint32_t id){
 if(!hold_owner||!id)return 0;
 if(host_conflict(1,id))return 1;
 for(unsigned i=0;i<cfg.n_claims;i++)if(cfg.claims[i].owner&&cfg.claims[i].kind==1&&cfg.claims[i].id==id)return 0;
 int matched=0;
 for(unsigned i=0;i<cfg.n_equipment_links;i++){
  EquipmentLink *r=cfg.equipment_links+i;
  if(!r->owner||r->target_kind!=1||r->target!=id||!rule_matches(r))continue;
  if(r->owner!=hold_owner||local_rule_matches(r))return 0;
  matched=1;
 }
 return matched;
}
static int remote_weapon(uint32_t id){
 if(host_conflict(1,id))return 1;
 for(unsigned i=0;i<cfg.n_equipment_links;i++){
  EquipmentLink *r=cfg.equipment_links+i;
  if(r->owner&&r->target_kind==1&&r->target==id&&squad_match(r))return 1;
 }
 return 0;
}
/* Use the native read-only lookup. Never publish a substitute registry. */
static void *find(uint32_t id){
 if(!lookup||!id||(game&&!hf_global_Armory(content_owner)))return NULL;
 return lookup(id);
}
/* Keep the missing-ID guard for a stale customization preview. */
static uintptr_t (*armory_model_next)(uint32_t);
static uintptr_t armory_model(uint32_t id){
 return find(id)?armory_model_next(id):0;
}
static int visible_primary(uint32_t id){
 void *entry=find(id);uint32_t type=0;
 return entry&&!hidden(1,id)&&!api->read((uintptr_t)entry+16,&type,4)&&type==1;
}
static Replacement *retired;
static unsigned retired_cursor,retired_capacity,retired_count;
static void retire_variant(Replacement old){
 if(!old.owner||!old.variant)return;
 for(unsigned i=0;i<retired_count;i++)if(retired[i].variant==old.variant){
  retired[i]=old;return;
 }
 if(retired_count<LIMIT_replacements){
  if(!grow_rows((void**)&retired,&retired_capacity,retired_count+1,sizeof *retired,LIMIT_replacements))return;
  retired[retired_count++]=old;
 }else retired[retired_cursor++%LIMIT_replacements]=old;
}
static uint32_t mapped_weapon(uint32_t item){
 uint32_t base=item,target=0;
 for(unsigned i=0;i<retired_count;i++)if(retired[i].owner&&retired[i].variant==item){
  base=target=retired[i].base;
  break;
 }
 for(unsigned i=0;i<cfg.n_replacements;i++)if(cfg.replacements[i].owner&&cfg.replacements[i].base==base){
  target=cfg.replacements[i].variant;break;
 }
 uint32_t a=0,b=0;void *src=find(item),*dst=find(target);
 return target&&target!=item&&!hidden(1,target)&&src&&dst&&!api->read((uintptr_t)src+16,&a,4)&&!api->read((uintptr_t)dst+16,&b,4)&&a==b&&(a==1||a==3||a==4)?target:0;
}
static uint32_t mapped_primary(uint32_t item){uint32_t id=mapped_weapon(item);return id&&visible_primary(id)?id:0;}
/* A profile change precedes the local PlayerHistory echo. Keep the local
   decision authoritative while the Armory is open and briefly after exit. */
static ULONGLONG edit_until;
static int editing_loadout;
static int in_armory(void){
 HfMenuStates *menu=hf_global_MenuStates(content_owner);
 uint32_t depth=0,top=0;
 return menu&&!api->read((uintptr_t)&menu->depth,&depth,4)&&depth&&depth<=5&&
  !api->read((uintptr_t)menu+0x429c+(depth-1)*4,&top,4)&&top==5;
}
static void note_local_edit(void){
 editing_loadout=1;edit_until=GetTickCount64()+2500;
}
/* Reviewed from build 25480438 callers and code. Six native arguments;
   the sixth is the force byte at entry RSP+0x30. The routine scans Armory
   inline, so keeping only ArmoryEntryOf safe is insufficient. */
static uintptr_t (*equip_next)(void*,uint32_t,uint32_t,uint32_t,uint64_t,uint64_t);
static uintptr_t equip_inner(void*history,uint32_t kind,uint32_t loadslot,uint32_t item,uint64_t arg5,uint64_t force){
 /* Remote avatar resolution must never write our Profile. The ship tick
    handles squad conflicts using this client's validated slots only. */
 if(kind==1&&api->game_state(content_owner)==HF_STATE_SHIP&&hidden(HEF_CONTENT_WEAPON,item)&&!remote_weapon(item)){
  uint32_t target=mapped_primary(item);
  if(!target&&!(item==equipped_items[0]&&remote_hold(item))&&!hidden(1,HF_ITEM_AR23_LIBERATOR)&&find(HF_ITEM_AR23_LIBERATOR))target=HF_ITEM_AR23_LIBERATOR;
  if(target){
   api->log(content_owner,"Content native equip redirected hidden primary %08x to %08x",item,target);
   item=target;
   HfProfile *profile=hf_global_Profile(content_owner);
   if(profile&&!api->write((uintptr_t)&profile->primary,&item,4))note_local_edit();
  }
 }
 return equip_next(history,kind,loadslot,item,arg5,force);
}
static uintptr_t equip_native(void *history,uint32_t kind,uint32_t loadslot,uint32_t item,uint64_t arg5,uint64_t force){
 int log_call=native_budget&&(kind==1||kind==3||kind==4);
 unsigned seq=trace_seq;
 if(log_call){
  native_budget--;
  api->log(content_owner,"Content trace #%u native enter kind=%u slot=%u item=%08x force=%u pushing=%d",seq,kind,loadslot,item,(unsigned)(force&255),inside_push);
 }
 /* A remote avatar may pass through this routine too. Only the native
    primary call in PushArmoryLoadout can redirect a stale local selection. */
 int local=inside_push||(uintptr_t)__builtin_return_address(0)==game+0x11f50ac;
 uintptr_t result=local?equip_inner(history,kind,loadslot,item,arg5,force):
                         equip_next(history,kind,loadslot,item,arg5,force);
 if(log_call)api->log(content_owner,"Content trace #%u native returned kind=%u item=%08x",seq,kind,item);
 return result;
}
#include "content_kits.inc"
#include "content_boosters.inc"
#include "content_picker.inc"
static int hide(uint64_t who,uint32_t kind,uint32_t id,int on){
 if((kind==2&&!picker_ready)||!weapons_ready||!lookup||!who||!id||(kind<1||kind>8))return 0;
 unsigned free=cfg.n_claims;
 for(unsigned i=0;i<cfg.n_claims;i++){
  if(!cfg.claims[i].owner)free=i;
  if(cfg.claims[i].owner==who&&cfg.claims[i].kind==kind&&cfg.claims[i].id==id){if(!on)cfg.claims[i].owner=0;rebuild();picker_dirty=1;return 1;}
 }
 if(!on)return 1;
 if(free==cfg.n_claims&&!APPEND(&cfg,claims))return 0;
 cfg.claims[free]=(Claim){who,kind,id};rebuild();picker_dirty=1;return 1;
}
static void release(uint64_t who){for(unsigned i=0;i<cfg.n_stratagem_replacements;i++)if(cfg.stratagem_replacements[i].owner==who){retire_stratagem(cfg.stratagem_replacements[i]);cfg.stratagem_replacements[i].owner=0;}if(hold_owner==who)hold_owner=0;release_generation_state(who);for(unsigned i=0;i<cfg.n_condition_flags;i++)if(cfg.condition_flags[i].owner==who)cfg.condition_flags[i].owner=0;for(unsigned i=0;i<cfg.n_equipment_links;i++)if(cfg.equipment_links[i].owner==who)cfg.equipment_links[i].owner=0;for(unsigned i=0;i<cfg.n_replacements;i++)if(cfg.replacements[i].owner==who){retire_variant(cfg.replacements[i]);cfg.replacements[i].owner=0;}for(unsigned i=0;i<cfg.n_links;i++)if(cfg.links[i].owner==who)cfg.links[i].owner=0;picker_dirty=1;for(unsigned i=0;i<cfg.n_claims;i++)if(cfg.claims[i].owner==who)cfg.claims[i].owner=0;compact_image(&cfg);rebuild();}
static int replace_weapon(uint64_t who,uint32_t base,uint32_t variant){
 if(!hooks_ready||!who||!base||!api->global||api->game_state(content_owner)!=HF_STATE_SHIP)return 0;
 void *b=find(base),*v=variant?find(variant):NULL;
 uint32_t type=0;
 if(!b||api->read((uintptr_t)b+16,&type,4)||(type!=1&&type!=3&&type!=4))return 0;
 uint32_t base_type=type,slot=type==1?0:type-2;
 if(variant&&(!v||variant==base||api->read((uintptr_t)v+16,&type,4)||type!=base_type))return 0;
 unsigned index=cfg.n_replacements;uint32_t previous=base;
 for(unsigned i=0;i<cfg.n_replacements;i++){
  if(!cfg.replacements[i].owner&&index==cfg.n_replacements)index=i;
  if(cfg.replacements[i].owner&&cfg.replacements[i].base==base){
   if(cfg.replacements[i].owner!=who)return 0;
   index=i;previous=cfg.replacements[i].variant;break;
  }
 }
 if(index==cfg.n_replacements&&!variant)return 1;
 HfProfile *profile=hf_global_Profile(content_owner);uint32_t equipped=0;
 if(!profile||api->read((uintptr_t)&profile->primary+slot*4,&equipped,4))return 0;
 uint32_t next=variant?variant:base;
 if((equipped==base||equipped==previous)&&equipped!=next){
  if(!hf_fn_PushArmoryLoadout(content_owner))return 0;
 }
 if(index==cfg.n_replacements&&!APPEND(&cfg,replacements))return 0;
 if(previous!=next)retire_variant(cfg.replacements[index]);
 cfg.replacements[index]=(Replacement){variant?who:0,base,variant};
 rebuild();
 if((equipped==base||equipped==previous)&&equipped!=next){if(slot==0)pending_equip=next;else explicit_aux[slot-1]=next;}

 return 1;
}
static int equip_replacement(uint64_t who,uint32_t base){
 if(!who||!api->global||api->game_state(content_owner)!=HF_STATE_SHIP)return 0;
 for(unsigned i=0;i<cfg.n_replacements;i++)if(cfg.replacements[i].owner==who&&cfg.replacements[i].base==base){
  uint32_t id=cfg.replacements[i].variant;
  if(!find(id)||hidden(HEF_CONTENT_WEAPON,id)||!hf_fn_PushArmoryLoadout(content_owner))return 0;
  uint32_t type=0;if(api->read((uintptr_t)find(id)+16,&type,4))return 0;
  if(type==1)pending_equip=id;else if(type==3||type==4){explicit_aux[type-3]=id;}else return 0;return 1;
 }
 return 0;
}
#include "content_rules.inc"
#include "attachments.inc"
#include "content_skins.inc"
#include "content_missions.inc"
/* Claims 1..11 are reserved for the other filtering systems. */
#define PASSIVE_CLAIM 12u
static int passive_supported(uint32_t id){return id<42&&id!=17&&id!=19;}
static int passive_valid(uint32_t id){
 return passive_supported(id>>8)&&passive_supported(id&255)&&(id>>8)!=(id&255);
}
#include "content_sync.inc"
#include "content_passives.inc"
static HefContentApi service={sizeof service,HEF_CONTENT_ABI,synced_hide,synced_release,hidden,synced_replace_weapon,synced_link_selected,synced_equip_replacement,synced_link_equipped,synced_link_equipped_pair,synced_set_rule,synced_remove_rule,synced_set_condition_flag,equipped_kits,find_kit,find_kits,skin_test_targets,find_skins,synced_hide_mission,synced_hide_layout,mission_catalogue,synced_hide_operation,operation_catalogue,synced_set_operation_mode,synced_set_layout_fallbacks,synced_set_operation_fallbacks,content_sync_policy,content_sync_status,hold_remote_primary,synced_replace_stratagem,replace_passive,effective_passive};
HF_MOD_EXPORT const HefContentApi* hef_get_content_api(uint32_t abi){return abi==HEF_CONTENT_ABI&&hooks_ready?&service:NULL;}

/* 1751636..175165A constructs primary/secondary/throwable at 0/60/C0.
   PlayerHistory +38 holds the selected loadout for each peer. */
static uintptr_t tick_loadout;
static int reading_loadout;
static int local_history_loadout(uintptr_t *out){
 if(reading_loadout&&tick_loadout){*out=tick_loadout;return 1;}
 HfLocalUser *user=hf_global_LocalUser(content_owner);
 HfPlayerHistory *history=hf_global_PlayerHistory(content_owner);
 uint64_t peer=0;uint32_t count=0;
 if(!user||!history||api->read((uintptr_t)&user->peer,&peer,8)||!peer||
    api->read((uintptr_t)&history->count,&count,4)||count>32)return 0;
 static unsigned preferred;
 for(unsigned step=0;step<count;step++){
  unsigned i=(preferred+step)%count;
  uintptr_t row=(uintptr_t)history+i*0x1690;uint64_t found=0;
  if(api->read(row,&found,8))return 0;
  if(found==peer){preferred=i;*out=row+0x38;if(reading_loadout)tick_loadout=*out;return 1;}
 }
 return 0;
}
static int local_equipment(uint32_t out[3]){
 if(editing_loadout){
  ULONGLONG now=GetTickCount64();
  if(in_armory())edit_until=now+2500;
  HfProfile *p=hf_global_Profile(content_owner);
  if(now<edit_until&&p&&!api->read((uintptr_t)&p->primary,out,12)&&out[0]&&out[0]!=UINT32_MAX)return 1;
  editing_loadout=0;draft_armor=0;
 }
 uintptr_t loadout=0;
 if(local_history_loadout(&loadout)){
  uint32_t values[3];
  if(!api->read(loadout,values,4)&&!api->read(loadout+0x60,values+1,4)&&
     !api->read(loadout+0xc0,values+2,4)&&values[0]&&values[0]!=UINT32_MAX){
   memcpy(out,values,sizeof values);return 1;
  }
 }
 HfProfile *profile=hf_global_Profile(content_owner);
 return profile&&!api->read((uintptr_t)&profile->primary,out,12);
}
/* Observe Profile and both local history copies independently of the draft cache. */
static int trace_slots(uintptr_t at,uint32_t ids[3]){
 return !api->read(at,ids,4)&&!api->read(at+0x60,ids+1,4)&&!api->read(at+0xc0,ids+2,4);
}
static HfWeaponEvent held_event;
static void observe_held(HfMod *m,const HfWeaponEvent *event,void *user){
 held_event=*event;
 if(native_budget)api->log(m,"Content trace #%u avatar=%u held slot=%u entity=%u resource=%llx",trace_seq,event->avatar,event->selection,event->entity,(unsigned long long)event->resource);
}
static void trace_loadout(const char *phase){
 if(!content_debug)return;
 uint32_t p[3]={0},s[3]={0},l[3]={0};
 HfProfile *profile=hf_global_Profile(content_owner);
 uintptr_t at=0;
 int a=profile&&!api->read((uintptr_t)&profile->primary,p,12);
 int b=local_history_loadout(&at),c=b&&trace_slots(at+0x9f0,l);
 b=b&&trace_slots(at,s);
 if(held_event.avatar&&held_event.selection>=1&&held_event.selection<=2&&a){
  uint64_t expected=0;void *entry=find(p[held_event.selection-1]);
  if(entry&&!api->read((uintptr_t)entry+8,&expected,8))
   api->log(content_owner,"Content trace #%u %s last held slot=%u resource=%llx armory entity=%llx",trace_seq,phase,held_event.selection,(unsigned long long)held_event.resource,(unsigned long long)expected);
 }
 api->log(content_owner,"Content trace #%u %s +%ums role=%u armory=%d valid=%d%d%d profile=%08x/%08x/%08x selected=%08x/%08x/%08x loaded=%08x/%08x/%08x",
  trace_seq,phase,(unsigned)(GetTickCount64()-trace_start),(unsigned)sync_role,in_armory(),a,b,c,p[0],p[1],p[2],s[0],s[1],s[2],l[0],l[1],l[2]);
}
static void begin_trace(const char *phase,uint32_t from,uint32_t to){
 if(!content_debug)return;
 trace_seq++;trace_start=GetTickCount64();trace_step=0;native_budget=18;
 api->log(content_owner,"Content trace #%u %s from=%08x to=%08x",trace_seq,phase,from,to);
 trace_loadout("baseline");
}
static void trace_tick(void){
 static const unsigned delays[]={250,1000,3000,6000,9000,12000};
 if(!trace_seq||trace_step>=6||GetTickCount64()-trace_start<delays[trace_step])return;
 trace_loadout("followup");
 if(++trace_step==6)native_budget=0;
}
static const uint32_t aux_defaults[2]={HF_ITEM_P2_PEACEMAKER,HF_ITEM_G12_HIGH_EXPLOSIVE};
static int valid_aux_default(unsigned i){
 uint32_t id=aux_defaults[i],type=0;
 if(hidden(1,id)||!lookup)return 0;
 void *entry=find(id);
 return entry&&!api->read((uintptr_t)entry+16,&type,4)&&type==3+i;
}
static void equipment_tick(void){
 if(!api->global||api->game_state(content_owner)!=HF_STATE_SHIP)return;
 uint32_t current[3];
 if(!local_equipment(current))return;
 int changed=memcmp(current,equipped_items,sizeof current)!=0;
 memcpy(equipped_items,current,sizeof current);
 if(content_debug&&changed)api->log(content_owner,"Content local equipment primary=%08x secondary=%08x throwable=%08x armor=%u",current[0],current[1],current[2],active_kits[0]);
 for(unsigned i=0;i<2;i++){
  uint32_t id=current[i+1];
  uint32_t mapped=mapped_weapon(id);
  aux_from[i]=mapped||(id&&id!=UINT32_MAX&&id!=aux_defaults[i]&&hidden(1,id)&&valid_aux_default(i))?id:0;
 }
 if(held_primary&&(held_primary!=current[0]||!remote_hold(current[0]))){
  api->log(content_owner,"Content trace #%u hold released %08x",trace_seq,held_primary);
  held_primary=0;changed=1;
 }
 if(protected_primary&&(protected_primary!=current[0]||!hidden(1,current[0]))){
  protected_primary=0;changed=1;
 }
 if(current[0]&&(mapped_primary(current[0])||hidden(HEF_CONTENT_WEAPON,current[0]))){
  uint32_t mapped=mapped_primary(current[0]);
  if(mapped||pending_equip){
   HfProfile *profile=hf_global_Profile(content_owner);uint32_t committed=0;
   if(mapped&&!pending_equip&&profile&&!api->read((uintptr_t)&profile->primary,&committed,4)&&committed!=mapped)
    pending_equip=mapped;
   if(changed)rebuild();
   return;
  }
  /* Preserve the old card while the game's asynchronous equip request uses
     the armory. Never remove the currently equipped primary before fallback. */
  if(protected_primary!=current[0]){
   protected_primary=current[0];changed=1;
   api->log(content_owner,"Content filter protects equipped primary %08x during fallback",current[0]);
  }

  if(remote_hold(current[0])){
   if(!held_primary){held_primary=current[0];begin_trace("held",current[0],0);changed=1;}
   if(changed)rebuild();
   return;
  }
  HfProfile *live=hf_global_Profile(content_owner);
  uint32_t profile_id=0;
  if(current[0]!=HF_ITEM_AR23_LIBERATOR&&live&&!api->read((uintptr_t)&live->primary,&profile_id,4)&&profile_id==current[0]&&!hidden(HEF_CONTENT_WEAPON,HF_ITEM_AR23_LIBERATOR)&&
     find(HF_ITEM_AR23_LIBERATOR)&&hf_fn_PushArmoryLoadout(content_owner)){
   fallback_from=current[0];
   api->log(content_owner,"Content fallback queued primary=%08x",fallback_from);
   pending_equip=HF_ITEM_AR23_LIBERATOR;
  }
 }
 if(changed)rebuild();
}
/* 25480438: 1455A90 copies the Armory draft to Profile for each click.
   The push to PlayerHistory normally happens only on closing the menu.
   Never retain the screen address or a pointer into its card list. */
static void (*armory_apply_next)(void*,uint8_t);
static void armory_apply(void *screen,uint8_t push){
 HfProfile *p=hf_global_Profile(content_owner);
 uint32_t prior[3],draft[3],armor=0;
 uintptr_t at=(uintptr_t)screen;
 if(!hooks_ready||!screen||!p||api->game_state(content_owner)!=HF_STATE_SHIP||
    api->read((uintptr_t)&p->primary,prior,12)||api->read(at+0x90,draft,12)||
    api->read(at+0x70,&armor,4)){
  armory_apply_next(screen,push);return;
 }
 /* Reject a stale card using the last accepted selection, before the
    native commit can produce a mutually excluded pair or triple. */
 memcpy(equipped_items,prior,12);
 uint32_t worn=selected_profile_kit(0);
 draft_armor=worn!=UINT32_MAX?worn:0;
 for(unsigned i=0;i<3;i++){
  uint32_t mapped=mapped_weapon(draft[i]);
  if(!draft[i]||(!mapped&&!hidden(1,draft[i])))continue;
  uint32_t target=mapped;
  if(!target&&prior[i]&&prior[i]!=UINT32_MAX&&!hidden(1,prior[i]))target=prior[i];
  if(target&&!api->write(at+0x90+4*i,&target,4)){
   api->log(content_owner,"Content Armory stale slot=%u %08x -> %08x",i+1,draft[i],target);
   draft[i]=target;
  }
 }
 if(armor&&hidden(HEF_CONTENT_ARMOR,armor)&&draft_armor&&!hidden(HEF_CONTENT_ARMOR,draft_armor)&&
    !api->write(at+0x70,&draft_armor,4))armor=draft_armor;
 if(armor&&armor!=UINT32_MAX)draft_armor=armor;
 memcpy(equipped_items,draft,12);
 note_local_edit();
 rules_tick();
 armory_apply_next(screen,push);
 static unsigned draft_reports;
 if(content_debug&&draft_reports++<256)api->log(content_owner,"Content Armory draft %08x/%08x/%08x armor=%u push=%u",draft[0],draft[1],draft[2],draft_armor,push);
}
/* Recompute polling needs only when the effective configuration changes. */
typedef struct {int gear,kits,outfit,stratagems;} FilterWork;
static FilterWork filter_work(void){
 static unsigned revision;
 static FilterWork work;
 if(revision==weapon_revision&&rule_cache_valid)return work;
 revision=weapon_revision;work=(FilterWork){0};
 for(unsigned i=0;i<cfg.n_claims;i++)if(cfg.claims[i].owner){
  work.gear|=cfg.claims[i].kind==1;
  work.outfit|=cfg.claims[i].kind>=3&&cfg.claims[i].kind<=5;
 }
 for(unsigned i=0;i<cfg.n_equipment_links;i++){

  EquipmentLink *r=cfg.equipment_links+i;
  if(!r->owner)continue;
  work.gear|=r->target_kind==1;
  work.outfit|=r->target_kind>=3&&r->target_kind<=5;
  if(squad_enabled(r->owner))work.gear=work.kits=1;
  for(unsigned j=0;j<r->count;j++){
   work.gear|=r->conditions[j].kind==HEF_CONDITION_EQUIPPED;
   work.kits|=r->conditions[j].kind==HEF_CONDITION_ARMOR;
   work.stratagems|=r->conditions[j].kind==HEF_CONDITION_STRATAGEM;
   /* A guest armor condition may yield to a host weapon. */
   work.outfit|=r->conditions[j].kind==HEF_CONDITION_ARMOR&&squad_enabled(r->owner);
  }
 }
 work.gear|=cfg.n_replacements>0;
 work.kits|=work.outfit;return work;
}
#include "content_loadout.inc"
void HefContentTick(void){
 if(!api||!api->module_base)return;
 diagnostics_tick();
 if(!hooks_ready){
  ULONGLONG now=GetTickCount64();
  if(now<next_attempt)return;
  next_attempt=now+2000;
  if(!install_hooks())return;
 }
 int on_ship=api->game_state(content_owner)==HF_STATE_SHIP;
 if(!on_ship){picker_cache_clear();loadout_context=failed_panel=0;loadout_local_slot=UINT32_MAX;editing_loadout=0;draft_armor=0;}
 content_sync_tick();
 passive_tick();
 if(pending_equip!=HF_ITEM_AR23_LIBERATOR)fallback_from=0;
 if(!on_ship){
  if(fallback_from)pending_equip=0;
  explicit_aux[0]=explicit_aux[1]=0;aux_from[0]=aux_from[1]=0;fallback_from=held_primary=native_budget=0;trace_step=6;
 }else trace_tick();
 if(on_ship&&!editing_loadout)att_tick();
 if(on_ship&&loadout_tick())goto after_equip;
 if((pending_equip||aux_from[0]||aux_from[1]||explicit_aux[0]||explicit_aux[1])&&on_ship){
  HfProfile *profile=hf_global_Profile(content_owner);
  HfFn_PushArmoryLoadout push=hf_fn_PushArmoryLoadout(content_owner);
  uint32_t next=pending_equip,now[3]={0},committed=0;
  int have_now=(fallback_from||aux_from[0]||aux_from[1])&&local_equipment(now);
  int stale=fallback_from&&(!have_now||now[0]!=fallback_from||
   !profile||api->read((uintptr_t)&profile->primary,&committed,4)||committed!=fallback_from||
   !hidden(1,fallback_from)||remote_hold(fallback_from)||mapped_primary(fallback_from));
  if(stale||(next&&hidden(HEF_CONTENT_WEAPON,next))){
   api->log(content_owner,"Content stale equip request cancelled id=%08x source=%08x current=%08x profile=%08x",next,fallback_from,now[0],committed);
   pending_equip=fallback_from=0;
  }else if(profile&&push&&(!next||visible_primary(next))){
   uint32_t prior[3],desired[3];
   if(api->read((uintptr_t)&profile->primary,prior,sizeof prior))goto after_equip;
   memcpy(desired,prior,sizeof desired);
   if(next)desired[0]=next;
   if((aux_from[0]||aux_from[1])&&have_now){
    for(unsigned i=0;i<2;i++){
     uint32_t old=aux_from[i];
     uint32_t mapped=mapped_weapon(old);
     if(old&&old==prior[i+1]&&old==now[i+1]&&(mapped||(hidden(1,old)&&valid_aux_default(i)))){
      desired[i+1]=mapped?mapped:aux_defaults[i];
      api->log(content_owner,"Content default slot=%u old=%08x new=%08x",i+2,old,desired[i+1]);
     }
    }
   }
   for(unsigned i=0;i<2;i++)if(explicit_aux[i]){
    uint32_t id=explicit_aux[i],type=0;void *row=find(id);
    if(row&&!hidden(1,id)&&!api->read((uintptr_t)row+16,&type,4)&&type==i+3)desired[i+1]=id;
    explicit_aux[i]=0;
   }
   aux_from[0]=aux_from[1]=0;
   int aux_changed=desired[1]!=prior[1]||desired[2]!=prior[2];
   if(!next&&!aux_changed)goto after_equip;
   begin_trace(fallback_from||aux_changed?"fallback":"replacement",prior[0],desired[0]);
   pending_equip=fallback_from=0;
   int err=api->write((uintptr_t)&profile->primary,desired,aux_changed?sizeof desired:4);
   /* Native Armory apply (1455B14) marks Profile dirty before the push. */
   uint8_t dirty=1;
   int mark=err?-1:api->write((uintptr_t)profile+0x3c,&dirty,1);
   if(content_debug||err||mark)api->log(content_owner,"Content trace #%u profile write result=%d dirty=%d",trace_seq,err,mark);
   if(!err){
    note_local_edit();trace_loadout("push-enter");
    inside_push=1;push();inside_push=0;
    trace_loadout("push-return");
    protected_primary=0;rebuild();
   }
  }
 }
after_equip:
 {
  FilterWork work=filter_work();
  int ship=api->global&&on_ship;
  int outfit=work.outfit||kit_fallbacks[0].target||kit_fallbacks[1].target||kit_fallbacks[2].target;
  if(ship){
   tick_loadout=0;reading_loadout=1;
   if((picker_open||work.stratagems)&&read_selected()){picker_dirty=1;rebuild();}
   if(work.kits||outfit)kits_tick();
   if(work.gear||editing_loadout||protected_primary||held_primary)equipment_tick();
   reading_loadout=0;tick_loadout=0;
  }
  squad_tick();
  rules_tick();
  if(ship&&outfit)kit_fallback_tick();
 }
 picker_tick();
 operation_cache_tick();
}
static int install_hooks(void){
 game=api->module_base("game.dll",NULL);
 if(!game)return 0;

 if(!equip_next){
  static const uint8_t pin[10]={0x48,0x89,0x5c,0x24,0x18,0x48,0x89,0x74,0x24,0x20};
  uint8_t code[10];
  if(api->read(game+0x13656f0,code,10)||memcmp(code,pin,10))return 0;
  if(api->hook(content_owner,game+0x13656f0,(void*)equip_native,(void**)&equip_next)){
   api->log(content_owner,"Content native equip guard unavailable; filtering initialization deferred");return 0;
  }
  api->log(content_owner,"Content native equip guard ready; inline lookups use complete armory");
 }
 lookup=hf_fn_ArmoryEntryOf(content_owner);
 if(!lookup)return 0;
 static const uint8_t model_pin[]={0x48,0x83,0xec,0x28,0xe8,0x57,0x2c,0xff,0xff,0x8b,0xd0,0x48,0x8b,0x05,0xd6,0x1a};
 uint8_t model_code[sizeof model_pin];
 if(!api->read(game+0x11f4f00,model_code,sizeof model_code)&&!memcmp(model_code,model_pin,sizeof model_pin))
  api->hook(content_owner,game+0x11f4f00,(void*)armory_model,(void**)&armory_model_next);
 static const uint8_t apply_pin[]={0x48,0x89,0x5c,0x24,8,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18};
 uint8_t apply_code[sizeof apply_pin];
 if(api->read(game+0x1455a90,apply_code,sizeof apply_code)||memcmp(apply_code,apply_pin,sizeof apply_code)||
    api->hook(content_owner,game+0x1455a90,(void*)armory_apply,(void**)&armory_apply_next))
  api->log(content_owner,"Content Armory draft hook unavailable; history polling only");
 else api->log(content_owner,"Content Armory draft hook ready");
 if(!install_kits())api->log(content_owner,"Content kit selector hook unavailable");
 install_skins();
 install_missions();
 install_loadout_commit();
 install_loadout_open();
 install_panel_update();
 install_live_slots();
 if(!install_boosters())api->log(content_owner,"Content booster picker hook unavailable");
 if(!install_picker())api->log(content_owner,"Content stratagem picker hooks unavailable");
 weapons_ready=install_weapon_cards();
 if(!weapons_ready)api->log(content_owner,"Weapon presentation unavailable; registry unchanged");
 hooks_ready=1;
 api->log(content_owner,"Content filtering experimental API ready; reopen selection UI after changes");
 return 1;
}
int HefContentInit(const HfApi*a,HfMod*m){
 api=a;content_owner=m;
 const char *folder=a->mod_folder?a->mod_folder(m):NULL;
 char path[1024];int n=folder?snprintf(path,sizeof path,"%s/hef.ini",folder):0;
 content_debug=n>0&&n<(int)sizeof path&&GetPrivateProfileIntA("diagnostics","content",0,path)!=0;
 if(content_debug&&a->subscribe&&hf_on_weapon(m,observe_held,NULL,0))a->log(m,"Content held-item diagnostics unavailable");
 sync_channel=a->subscribe&&a->session&&a->send&&a->global&&a->subscribe(m,HF_ON_MESSAGE,content_message,NULL,0);
 api->log(m,"Content sync channel=%d",sync_channel);
 if(!a->module_base||!a->hook||!a->unhook||!a->write)return 0;
 api->log(m,"Content filtering startup armed; waiting for game code on the shared HEF update");
 return 1;
}
