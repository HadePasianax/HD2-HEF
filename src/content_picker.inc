
/* Presentation-only filtering. Native ownership checks execute unchanged. */
typedef struct {uint32_t key,section,type,order;uint8_t enabled,blocked,pad[2];} Candidate;
typedef int (*Compare)(const void*,const void*);
static void (*sort_next)(void*,size_t,size_t,Compare);
static void (*card_next)(void*,uint32_t,uint32_t,uint8_t,uint8_t);
static HfFn_BuildStratagemPicker picker_next;
static HfFn_CloseStratagemSelector close_next;

static Candidate candidates[4096];
static size_t candidate_count,card_cursor;
static uint8_t picker_omitted[4096],picker_selected[4096];
static int local_history_loadout(uintptr_t *out);
static int picker_ready,picker_open,picker_building,picker_dirty;
static uint8_t *picker_context;
static uint32_t picker_arg;
static void *picker_extra;

static int is_selected(uint32_t);
/* Native candidate evidence is scoped to this local briefing/account. */
static uint8_t eligibility_cache[1174];
static int eligibility_cached;
static uintptr_t eligibility_account;
static void picker_cache_clear(void){
 eligibility_cached=0;eligibility_account=0;memset(eligibility_cache,0,sizeof eligibility_cache);
}
static void picker_cache_capture(void){
 picker_cache_clear();
 if(!api->global||!content_owner)return;
 eligibility_account=(uintptr_t)hf_global_Progression(content_owner);
 if(!eligibility_account)return;
 eligibility_cached=1;
 for(size_t i=0;i<candidate_count;i++){
  Candidate c=candidates[i];if(c.type>=1174)continue;
  eligibility_cache[c.type]=c.blocked?3:c.enabled||is_selected(c.type)?2:1;
 }
}
static uint32_t selected[32],selected_count;
static int is_selected(uint32_t type){
 for(unsigned i=0;i<selected_count;i++)if(selected[i]==type)return 1;
 return 0;
}
static int read_selected(void){
 uint32_t next[32],count=0;
 uintptr_t row=0;
 if(!local_history_loadout(&row)||api->read(row+0x788,&count,4)||count>32)return 0;
 for(unsigned j=0;j<count;j++)if(api->read(row+0x188+j*0x30,&next[j],4))return 0;
 if(count==selected_count&&!memcmp(next,selected,count*4))return 0;
 memcpy(selected,next,count*4);selected_count=count;return 1;
}
static Replacement *stratagem_retired;
static unsigned stratagem_retired_count,stratagem_retired_capacity;
static void retire_stratagem(Replacement old){
 if(!old.owner)return;
 for(unsigned i=0;i<stratagem_retired_count;i++)if(stratagem_retired[i].variant==old.variant){stratagem_retired[i]=old;return;}
 if(!grow_rows((void**)&stratagem_retired,&stratagem_retired_capacity,stratagem_retired_count+1,sizeof old,512))return;
 stratagem_retired[stratagem_retired_count++]=old;
}
static int replace_stratagem(uint64_t who,uint32_t base,uint32_t variant){
 if(!picker_ready||!who||!base||base==variant)return 0;
 unsigned index=cfg.n_stratagem_replacements;
 for(unsigned i=0;i<cfg.n_stratagem_replacements;i++){
  Replacement r=cfg.stratagem_replacements[i];
  if(r.owner&&r.base==base){if(r.owner!=who)return 0;index=i;break;}
 }
 if(!variant){
  if(index<cfg.n_stratagem_replacements){retire_stratagem(cfg.stratagem_replacements[index]);cfg.stratagem_replacements[index].owner=0;}
  compact_image(&cfg);picker_dirty=1;rebuild();return 1;
 }
 /* Require a definition in the native catalogue. Eligibility stays with the builder. */
 if((base>=150&&(!api->stratagem_row||!api->stratagem_row(base)))||
    (variant>=150&&(!api->stratagem_row||!api->stratagem_row(variant))))return 0;
 for(unsigned i=0;i<cfg.n_stratagem_replacements;i++){
  Replacement r=cfg.stratagem_replacements[i];
  if(i!=index&&r.owner&&(r.variant==base||r.base==variant||r.variant==variant))return 0;
 }
 if(index==cfg.n_stratagem_replacements&&!APPEND(&cfg,stratagem_replacements))return 0;
 if(cfg.stratagem_replacements[index].variant!=variant)retire_stratagem(cfg.stratagem_replacements[index]);
 cfg.stratagem_replacements[index]=(Replacement){who,base,variant};
 picker_dirty=1;rebuild();return 1;
}
/* Shared by presentation and live slot replacement. Reason codes are logged
   by the live caller. A native blocked candidate is never overridden. */
static int stratagem_eligible(uint32_t target,int require_candidate,int *reason){
 *reason=0;
 if(hidden(2,target)){*reason=1;return 0;}
 int found=0;
 for(unsigned i=0;i<candidate_count;i++){
  Candidate c=candidates[i];if(c.type!=target)continue;found=1;
  if(c.blocked){*reason=2;return 0;}
  if(c.enabled||is_selected(target))return 1;
  break;
 }
 if(!found&&!picker_open&&eligibility_cached){
  uintptr_t account=api->global?(uintptr_t)hf_global_Progression(content_owner):0;
  if(account!=eligibility_account)picker_cache_clear();
  else if(target<1174){
   uint8_t evidence=eligibility_cache[target];
   if(evidence==3){*reason=2;return 0;}
   if(evidence==2)return 1;
   if(!evidence){*reason=3;return 0;}
  }
 }
 if(require_candidate&&!found){*reason=3;return 0;}
 if(!api->function||!api->global||!content_owner){*reason=4;return 0;}
 HfFn_StratagemAvailable available=hf_fn_StratagemAvailable(content_owner);
 HfProgression *account=hf_global_Progression(content_owner);
 if(available&&account&&available(account,target))return 1;
 *reason=5;return 0;
}
static int replacement_candidate_available(Replacement r){
 int reason;return stratagem_eligible(r.variant,1,&reason);
}
static int stratagem_replaced(uint32_t type){
 for(unsigned j=0;j<cfg.n_stratagem_replacements;j++){
  Replacement r=cfg.stratagem_replacements[j];
  if(r.owner&&r.base==type&&replacement_candidate_available(r))return 1;
 }
 return 0;
}
static int retired_stratagem_hidden(uint32_t type){
 if(!hidden(2,type))return 0;
 for(unsigned i=0;i<stratagem_retired_count;i++){
  Replacement r=stratagem_retired[i];if(r.variant!=type)continue;
  uint32_t target=r.base;
  for(unsigned j=0;j<cfg.n_stratagem_replacements;j++)
   if(cfg.stratagem_replacements[j].owner==r.owner&&cfg.stratagem_replacements[j].base==r.base)target=cfg.stratagem_replacements[j].variant;
  Replacement restored={r.owner,type,target};
  if(target!=type&&replacement_candidate_available(restored))return 1;
 }
 return 0;
}
static int filtered_type(uint32_t type){
 if(retired_stratagem_hidden(type))return 1;
 if(stratagem_replaced(type))return 1;
 if(is_selected(type))return 0;
 if(hidden(HEF_CONTENT_STRATAGEM,type))return 1;
 for(unsigned i=0;i<cfg.n_links;i++)if(cfg.links[i].owner&&cfg.links[i].hidden==type&&is_selected(cfg.links[i].selected))return 1;
 return 0;
}
#include "content_weapon_cards.inc"
static void paint_sorted(void*,size_t,size_t,uintptr_t);
static void picker_sort(void*data,size_t count,size_t width,Compare compare){
 sort_next(data,count,width,compare);
 weapon_sorted(data,count,width,(uintptr_t)compare);
 paint_sorted(data,count,width,(uintptr_t)compare);
 if(kit_building&&width==16&&count<=256){memcpy(kit_candidates,data,count*16);kit_candidate_count=count;}
 if(picker_building&&width==sizeof(Candidate)&&count<=4096&&(uintptr_t)compare==game+0x18d86e0){
  memcpy(candidates,data,count*width);candidate_count=count;card_cursor=0;picker_cache_capture();
  for(unsigned j=0;j<cfg.n_stratagem_replacements;j++){
   Replacement r=cfg.stratagem_replacements[j];if(!r.owner)continue;
   size_t a=count,b=count;
   for(size_t i=0;i<count;i++){if(candidates[i].type==r.base)a=i;if(candidates[i].type==r.variant)b=i;}
   if(a<count&&b<count&&candidates[a].section==candidates[b].section&&replacement_candidate_available(r)){Candidate t=candidates[a];candidates[a]=candidates[b];candidates[b]=t;}
  }
  memcpy(data,candidates,count*width);
  for(size_t i=0;i<count;i++){
   picker_omitted[i]=(uint8_t)filtered_type(candidates[i].type);
   picker_selected[i]=(uint8_t)is_selected(candidates[i].type);
   static unsigned reports;
   if(content_debug&&reports<100)for(unsigned j=0;j<cfg.n_stratagem_replacements;j++){
    Replacement r=cfg.stratagem_replacements[j];
    if(r.owner&&(candidates[i].type==r.base||candidates[i].type==r.variant)){
     reports++;api->log(content_owner,"Content picker replacement base=%u target=%u candidate=%u key=%08x enabled=%u blocked=%u selected=%u omitted=%u",
      r.base,r.variant,candidates[i].type,candidates[i].key,candidates[i].enabled,candidates[i].blocked,picker_selected[i],picker_omitted[i]);
    }
   }
  }
 }
}
static void picker_card(void*list,uint32_t key,uint32_t section,uint8_t enabled,uint8_t blocked){
 if(skip_weapon_card(list))return;
 if(booster_building&&key&&hidden(HEF_CONTENT_BOOSTER,key))return;
 if(kit_building&&kit_card_hidden(key))return;
 if(picker_building&&list==picker_context+0x6d0&&card_cursor<candidate_count){
  /* Build 25480438 emits exactly the sorted stream. Never suppress a
     different card if another hook has changed that order. */
  if(candidates[card_cursor].key!=key){
   api->log(content_owner,"Content picker native order mismatch cursor=%u expected=%08x actual=%08x; retaining native cards",
    (unsigned)card_cursor,candidates[card_cursor].key,key);candidate_count=0;
  }
  else if(picker_omitted[card_cursor++])return;
 }
 card_next(list,key,section,enabled,blocked);
}
static void picker_run(uint8_t*context,uint32_t arg,void*extra){
 picker_context=context;picker_arg=arg;picker_extra=extra;picker_open=1;
 picker_building=1;candidate_count=card_cursor=0;
 picker_next(context,arg,extra);
 picker_building=0;picker_dirty=0;
}
static void picker_build(uint8_t*context,uint32_t arg,void*extra){
 loadout_capture_picker(context,extra);
 if(read_selected())rebuild();
 picker_run(context,arg,extra);
}
static void picker_close(void*ui){
 picker_open=picker_dirty=0;picker_context=NULL;picker_extra=NULL;candidate_count=0;close_next(ui);
}
/* Native enable/disable callbacks already update their own cards. Only
   re-enter the builder when an eligible card actually joins/leaves the list.
   Its second parameter selects a key, not an index (18D8C9C -> 18D1280). */
static void picker_refresh(void){
 picker_dirty=0;
 if(!candidate_count||card_cursor!=candidate_count)return;
 int changed=0;size_t clicked=SIZE_MAX;
 uint8_t omit[4096];
 for(size_t i=0;i<candidate_count;i++){
  omit[i]=(uint8_t)filtered_type(candidates[i].type);
  changed|=omit[i]!=picker_omitted[i];
  uint8_t chosen=(uint8_t)is_selected(candidates[i].type);
  if(chosen!=picker_selected[i])clicked=i;
  picker_selected[i]=chosen;
 }
 if(!changed)return;
 uint32_t focus=0;
 uintptr_t list=(uintptr_t)picker_context+0x6d0;
 if(api->read(list+0x92988,&focus,4))focus=0;
 /* The hover key can clear between mouse-up and the loadout echo. */
 size_t anchor=clicked;
 for(size_t i=0;i<candidate_count;i++){
  if(focus&&focus!=UINT32_MAX&&candidates[i].key==focus){anchor=i;break;}
  if(anchor==SIZE_MAX&&candidates[i].key==picker_arg)anchor=i;
 }
 if(anchor==SIZE_MAX)anchor=0;
 uint32_t key=0;size_t best=SIZE_MAX;
 for(size_t i=0;i<candidate_count;i++)if(!omit[i]){
  size_t distance=i>anchor?i-anchor:anchor-i;
  if(distance<=best){best=distance;key=candidates[i].key;}
 }
 if(content_debug)api->log(content_owner,"Picker visibility changed focus=%08x restore=%08x",focus,key);
 picker_run(picker_context,key,picker_extra);
}
static int link_selected(uint64_t who,uint32_t selection,uint32_t target,int on){
 if(!picker_ready||!who||!selection||!target||selection==target)return 0;
 unsigned free=cfg.n_links;
 for(unsigned i=0;i<cfg.n_links;i++){
  if(!cfg.links[i].owner)free=i;
  if(cfg.links[i].owner==who&&cfg.links[i].selected==selection&&cfg.links[i].hidden==target){
   if(!on)cfg.links[i]=cfg.links[--cfg.n_links];picker_dirty=1;return 1;
  }
 }
 if(!on)return 1;
 if(free==cfg.n_links&&!APPEND(&cfg,links))return 0;
 cfg.links[free]=(Link){who,selection,target};picker_dirty=1;return 1;
}
static void picker_tick(void){
 if(!picker_ready||!picker_open||picker_building||!picker_context)return;
 if(api->game_state(content_owner)!=HF_STATE_SHIP){picker_open=0;return;}
 HfMenuStates *menus=hf_global_MenuStates(content_owner);uint32_t presenter=0;
 if(!menus||api->read((uintptr_t)&menus->presenter,&presenter,4)||presenter!=14){picker_open=0;return;}
 if(picker_dirty)picker_refresh();
}
static int install_picker(void){
 /* Install capture and insertion first. They pass through until the builder
    wrapper marks an active picker call. All hooks share HellForge's chains. */
 if(api->hook(content_owner,game+0x20be230,(void*)picker_sort,(void**)&sort_next))return 0;
 if(api->hook(content_owner,game+0x18d43a0,(void*)picker_card,(void**)&card_next))return 0;
 if(hf_hook_CloseStratagemSelector(content_owner,picker_close,&close_next,0))return 0;

 if(api->hook(content_owner,game+0x18d8710,(void*)picker_build,(void**)&picker_next))return 0;
 picker_ready=1;
 api->log(content_owner,"Content picker presentation filters ready; ownership checks untouched");
 return 1;
}
