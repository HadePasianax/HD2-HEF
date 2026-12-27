#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>
#include <string.h>
#include <stdio.h>
#include "hellforge_mod.h"
#include "hef_content.h"
static const HfApi *api;
static HfMod *owner;
static const HefContentApi *service;
static uint32_t variants[2],replacement_tests[3];
static int replacement_test_enabled[3];
static volatile LONG menu;
static int mode;
static int host_filtering;
static uint32_t last_sync_status=99;
static int outfit_hidden,named_ready,sapper_ready;
static int booster_hidden;
static int missions_hidden,layout_hidden,city_operations_hidden,recon_hidden;
static int live_operation_visibility=1;
static uint32_t city_visibility_mode=HEF_OPERATION_LIVE_VISIBILITY;
static uint32_t regular_operations[8],regular_operation_count;
static uint32_t recon_operations[25],recon_operation_count;
static uint32_t city_operations[25],city_operation_count;
static int skin_hidden[2];
static uint32_t skin_targets[2][32],skin_target_count[2];
static uint32_t sapper_ids[8];
static ULONGLONG next_kit_lookup;
static uint32_t hidden_kits[3];
static int model_ready,aux_models_ready;
#include "lab_models.inc"
static int talon_linked;
static int fire_links;
static int restored;
static ULONGLONG next_discovery;
#define TOKEN 0x484546434c414231ull
#define CITY_TOKEN (TOKEN ^ 0x100ull)
#define RECON_TOKEN (TOKEN ^ 0x200ull)
#include "persistence.inc"
static int last_equipped=-1;
static ULONGLONG equip_settle_until;
#include "lab_ui.inc"
static uint32_t primary(void){
 HfProfile *p=hf_global_Profile(owner);uint32_t id=0;
 if(p)api->read((uintptr_t)&p->primary,&id,4);return id;
}
static void generation_buttons(int screen){
 lab_ui_set(owner,screen,"CityBehavior","Content",city_visibility_mode==HEF_OPERATION_LIVE_VISIBILITY?"City LIVE behavior: invisible":"City LIVE behavior: visible, inaccessible");
 lab_ui_set(owner,screen,"ReconOperations","Content",recon_hidden?"Commando -> regular operations: ON":"Commando -> regular operations: OFF");
 lab_ui_set(owner,screen,"OperationPolicy","Content",live_operation_visibility?"Cache policy: LIVE visibility (retain entries)":"Cache policy: GENERATION ONLY");
 lab_ui_set(owner,screen,"MapLayout","Content",layout_hidden?"Class 3 layout filter: ON":"Class 3 layout filter: OFF");
 lab_ui_set(owner,screen,"CityOperations","Content",city_operations_hidden?"Special city operations filter: ON":"Special city operations filter: OFF");
}
static int discover_operations(uint32_t flag,uint64_t token,uint32_t targets[25],uint32_t *count){
 if(*count)return 1;
 HefOperationInfo ops[25];uint32_t n=service->operation_catalogue(ops,25),found=0,temp[25];
 if(!n||n>25)return 0;
 for(unsigned i=0;i<n;i++)if(ops[i].flags&flag){
  temp[found++]=ops[i].id;
  api->log(owner,"CFL operation target family=%u id=%08x row=%u kind=%u faction=%u icon=%016llx",flag,ops[i].id,ops[i].row,ops[i].kind,ops[i].faction,(unsigned long long)ops[i].icon);
 }
 for(unsigned i=0;i<found;i++)if(!service->set_operation_mode(token,temp[i],live_operation_visibility?(flag==HEF_OPERATION_CITY_PRIMARY?city_visibility_mode:HEF_OPERATION_LIVE_VISIBILITY):HEF_OPERATION_GENERATION_ONLY)){
  for(unsigned j=0;j<i;j++)service->set_operation_mode(token,temp[j],HEF_OPERATION_GENERATION_ONLY);
  return 0;
 }
 memcpy(targets,temp,found*4);*count=found;
 api->log(owner,"CFL operation discovery family=%u targets=%u live=%d",flag,*count,live_operation_visibility);
 return *count>0;
}
static int configure_commando_fallbacks(int enabled){
 if(enabled&&!regular_operation_count){
  HefOperationInfo ops[25];uint32_t n=service->operation_catalogue(ops,25);
  if(!n||n>25)return 0;
  for(unsigned i=0;i<n&&regular_operation_count<8;i++)if(ops[i].faction==3&&ops[i].kind==0&&!(ops[i].flags&(HEF_OPERATION_COMMANDO|HEF_OPERATION_CITY_PRIMARY))){
   regular_operations[regular_operation_count++]=ops[i].id;
   api->log(owner,"CFL regular Automaton fallback id=%08x row=%u difficulty=%u..%u",ops[i].id,ops[i].row,ops[i].minimum_difficulty,ops[i].maximum_difficulty);
  }
  if(!regular_operation_count){api->log(owner,"CFL Commando fallback unavailable: no regular Automaton operation targets");return 0;}
 }
 unsigned changed=0;
 for(;changed<recon_operation_count;changed++)if(!service->set_operation_fallbacks(RECON_TOKEN,recon_operations[changed],regular_operations,enabled?regular_operation_count:0))break;
 if(changed<recon_operation_count){
  for(unsigned i=0;i<changed;i++)service->set_operation_fallbacks(RECON_TOKEN,recon_operations[i],regular_operations,recon_hidden?regular_operation_count:0);
  return 0;
 }
 return 1;
}
static int auto_liberator;
static void fallback_button(int screen){
 lab_ui_set(owner,screen,"Fallback","Text",auto_liberator?"Local squad auto-Liberator ON":"Local squad auto-Liberator OFF");
}
static void choose(HfMod*m,int screen,const char*element,void*u){
 if(!*element){menu=0;return;}
 if(!service){api->log(owner,"Content Lab selection deferred: HEF content API not ready");lab_ui_set(owner,screen,"Selection","Text","Waiting for HEF filtering initialization");return;}
 if(!strcmp(element,"SecondaryReplacement")||!strcmp(element,"ThrowableReplacement")||!strcmp(element,"StratagemReplacement")){
  unsigned i=!strcmp(element,"SecondaryReplacement")?0:!strcmp(element,"ThrowableReplacement")?1:2;
  int enable=!replacement_test_enabled[i];
  if(i<2&&enable&&!aux_models_ready){lab_ui_set(owner,screen,"Selection","Text","Replacement models are not ready. See CFL log.");return;}
  uint32_t bases[]={HF_ITEM_P2_PEACEMAKER,HF_ITEM_G12_HIGH_EXPLOSIVE,HF_STRATAGEM_ORBITAL_PRECISION_STRIKE};
  int revealed=service->hide(TOKEN,i==2?2:1,replacement_tests[i],!enable);
  int ok=revealed&&(i==2?service->replace_stratagem(TOKEN,bases[i],enable?replacement_tests[i]:0):
              service->replace_weapon(TOKEN,bases[i],enable?replacement_tests[i]:0));
  if(!ok)service->hide(TOKEN,i==2?2:1,replacement_tests[i],!replacement_test_enabled[i]);
  if(ok)replacement_test_enabled[i]=enable;
  lab_ui_set(owner,screen,"Selection","Text",ok?"Replacement accepted. Check the equipped slot.":"Replacement refused or unavailable. Check HEF log.");
  api->log(owner,"CFL replacement test kind=%u enabled=%d accepted=%d",i,enable,ok);return;
 }
 if(!strcmp(element,"Fallback")){
  if(service->hold_remote_primary(TOKEN,auto_liberator))auto_liberator=!auto_liberator;
  fallback_button(screen);
  lab_ui_set(owner,screen,"Selection","Text",auto_liberator?"Remote primary conflicts trigger automatic replacement on this machine.":"Keep current primary on remote conflicts until manually changed.");
  return;
 }
 if(!strcmp(element,"SyncPolicy")){
  int next=host_filtering?0:HEF_CONTENT_SYNC_SQUAD;
  int a=service->set_sync_policy(TOKEN,next),b=service->set_sync_policy(CITY_TOKEN,next),c=service->set_sync_policy(RECON_TOKEN,next);
  if(a&&b&&c)host_filtering=next;
  else{service->set_sync_policy(TOKEN,host_filtering);service->set_sync_policy(CITY_TOKEN,host_filtering);service->set_sync_policy(RECON_TOKEN,host_filtering);}
  last_sync_status=99;
  api->log(owner,"CFL synchronization host_controlled=%d accepted=%d",host_filtering,a&&b&&c);
  return;
 }
 if(host_filtering&&service->sync_status(TOKEN)>=2){
  lab_ui_set(owner,screen,"Selection","Text","Host controls filtering. Change rules on the host.");return;
 }
 if(!strcmp(element,"PassiveSwap")){
  int on=service->effective_passive(13)!=6;
  int ok=service->replace_passive(TOKEN,13,6,on);
  api->log(owner,"CFL passive 13 -> 6 enabled=%d accepted=%d",on,ok);
  lab_ui_set(owner,screen,"Selection","Text",!ok?"Passive change refused.":on?"Engineering Kit requested. Reopen Armory and check grenade capacity on drop.":"Advanced Filtration restoration requested. Reopen Armory.");
  return;
 }
 if(!strcmp(element,"WeaponPaint")||!strcmp(element,"VehiclePaint")){
  unsigned index=!strcmp(element,"VehiclePaint");
  uint32_t kind=index?HEF_CONTENT_VEHICLE_SKIN:HEF_CONTENT_WEAPON_SKIN;
  if(!skin_target_count[index]){
   uint32_t count=service->find_skins(kind,index?"Safety Orange":"camo",index?"Pelican":NULL,skin_targets[index],32);
   if(index&&!count)count=service->find_skins(kind,"Safety Orange","Shuttle",skin_targets[index],32);
   if(index&&!count)count=service->find_skins(kind,"Safety Orange","Dropship",skin_targets[index],32);
   if(!count||count>32){
    lab_ui_set(owner,screen,"Selection","Text","Named paints not resolved yet. See CFL log.");
    api->log(owner,"CFL named paint lookup kind=%u matches=%u",kind,count);return;
   }
   skin_target_count[index]=count;
  }
  int next=!skin_hidden[index],ok=1;
  for(unsigned i=0;i<skin_target_count[index];i++){
   uint32_t id=skin_targets[index][i];
   if(!service->hide(TOKEN,kind,id,next))ok=0;
   api->log(owner,"CFL named skin toggle kind=%u id=%08x hidden=%d",kind,id,next);
  }
  if(ok)skin_hidden[index]=next;
  lab_ui_set(owner,screen,"Selection","Text",ok?(next?"Named paints hidden; now open customization":"Named paints restored; now open customization"):"Some paint requests failed; see log");

  return;
 }
 if(!strcmp(element,"MissionRows")){
  HefMissionInfo rows[162];uint32_t count=service->mission_catalogue(rows,162),changed=0;int ok=count>0&&count<=162;
  for(unsigned i=0;i<count&&i<162;i++)if(rows[i].kind==6){
   int accepted=service->hide_mission(TOKEN,rows[i].id,!missions_hidden);
   if(!accepted)ok=0;
   changed++;
   api->log(owner,"CFL Blitz mission claim id=%08x row=%u faction=%u difficulties=%u..%u hide=%d accepted=%d",rows[i].id,rows[i].row,rows[i].faction,rows[i].minimum_difficulty,rows[i].maximum_difficulty,!missions_hidden,accepted);
  }
  if(ok&&changed)missions_hidden=!missions_hidden;
  lab_ui_set(owner,screen,"Selection","Text",ok&&changed?(missions_hidden?"Blitz excluded on new board generation; empty pools fall back":"Blitz restored for new board generation"):"Mission filters unavailable or Blitz rows not ready; see CFL log");return;
 }
 if(!strcmp(element,"CityBehavior")){
  uint32_t next=city_visibility_mode==HEF_OPERATION_LIVE_VISIBILITY?HEF_OPERATION_LIVE_INACCESSIBLE:HEF_OPERATION_LIVE_VISIBILITY;int ok=1;
  for(unsigned i=0;i<city_operation_count;i++)if(!service->set_operation_mode(CITY_TOKEN,city_operations[i],live_operation_visibility?next:HEF_OPERATION_GENERATION_ONLY))ok=0;
  if(ok)city_visibility_mode=next;
  else for(unsigned i=0;i<city_operation_count;i++)service->set_operation_mode(CITY_TOKEN,city_operations[i],live_operation_visibility?city_visibility_mode:HEF_OPERATION_GENERATION_ONLY);
  generation_buttons(screen);api->log(owner,"CFL city behavior mode=%u accepted=%d (mode 2 uses native inactive slots)",city_visibility_mode,ok);
  lab_ui_set(owner,screen,"Selection","Text",ok?(city_visibility_mode==HEF_OPERATION_LIVE_VISIBILITY?"Cities: hide marker and block access":"Cities: native inactive slots requested"):"City policy update failed; previous state restored");return;
 }
 if(!strcmp(element,"OperationPolicy")){
  int next=!live_operation_visibility,ok=1;
  for(unsigned i=0;i<city_operation_count;i++)if(!service->set_operation_mode(CITY_TOKEN,city_operations[i],next?city_visibility_mode:HEF_OPERATION_GENERATION_ONLY))ok=0;
  for(unsigned i=0;i<recon_operation_count;i++)if(!service->set_operation_mode(RECON_TOKEN,recon_operations[i],next))ok=0;
  if(ok)live_operation_visibility=next;
  else{
   for(unsigned i=0;i<city_operation_count;i++)service->set_operation_mode(CITY_TOKEN,city_operations[i],live_operation_visibility?city_visibility_mode:HEF_OPERATION_GENERATION_ONLY);
   for(unsigned i=0;i<recon_operation_count;i++)service->set_operation_mode(RECON_TOKEN,recon_operations[i],live_operation_visibility);
  }
  generation_buttons(screen);
  api->log(owner,"CFL operation cache policy live=%d accepted=%d",live_operation_visibility,ok);
  lab_ui_set(owner,screen,"Selection","Text",ok?(next?"Live: hide/show cached markers and click targets":"Generation only: existing cached entries retained"):"Cache policy change failed; previous policy restored");return;
 }
 if(!strcmp(element,"CityOperations")||!strcmp(element,"ReconOperations")){
  int recon=!strcmp(element,"ReconOperations");
  uint32_t *targets=recon?recon_operations:city_operations,*count=recon?&recon_operation_count:&city_operation_count;
  int *state=recon?&recon_hidden:&city_operations_hidden;uint64_t token=recon?RECON_TOKEN:CITY_TOKEN;
  if(!discover_operations(recon?HEF_OPERATION_COMMANDO:HEF_OPERATION_CITY_PRIMARY,token,targets,count)){
   lab_ui_set(owner,screen,"Selection","Text","No matching templates found. See HEF log.");return;
  }
  int next=!*state;unsigned changed=0;
  if(recon&&!configure_commando_fallbacks(next)){
   lab_ui_set(owner,screen,"Selection","Text","Commando replacement could not be configured; see logs");return;
  }
  for(;changed<*count;changed++)if(!service->hide_operation(token,targets[changed],next))break;
  if(changed!=*count){
   for(unsigned i=0;i<changed;i++)service->hide_operation(token,targets[i],*state);
   if(recon)configure_commando_fallbacks(*state);
   lab_ui_set(owner,screen,"Selection","Text","Operation request failed; previous state restored");return;
  }
  *state=next;generation_buttons(screen);
  api->log(owner,"CFL %s operations hide=%d targets=%u live=%d",recon?"Automaton Commando fallback":"special city",next,*count,live_operation_visibility);
  lab_ui_set(owner,screen,"Selection","Text",recon?(next?(live_operation_visibility?"Commando swap requested. Reopen the map.":"Commando swap on new generation only."):"Commando fallback disabled"):(live_operation_visibility?(next?(city_visibility_mode==HEF_OPERATION_LIVE_INACCESSIBLE?"Cities visible but inaccessible":"City markers hidden; cache retained"):"Cached city markers re-enabled"):"Generation-only policy: existing entries retained"));return;
 }
 if(!strcmp(element,"MapLayout")){
  uint32_t choices[2]={1,2};
  if(!service->set_layout_fallbacks(TOKEN,3,choices,2)){
   lab_ui_set(owner,screen,"Selection","Text","Layout fallback registration failed");return;
  }
  /* Retain city descriptors so disabling the layout filter reveals the cache. */
  discover_operations(HEF_OPERATION_CITY_PRIMARY,CITY_TOKEN,city_operations,&city_operation_count);
  int next=!layout_hidden,ok=service->hide_map_layout(TOKEN,3,next);
  if(ok)layout_hidden=next;generation_buttons(screen);
  api->log(owner,"CFL map layout class=3 hide=%d accepted=%d fallbacks=1,2",next,ok);
  lab_ui_set(owner,screen,"Selection","Text",ok?(next?"Class 3 filtered; try compatible layout 1, then 2":"Class 3 restored; live cached markers may return"):"Map filtering unavailable; see HEF log");return;
 }
 if(!strcmp(element,"Booster")){
  int next=!booster_hidden;
  if(!service->hide(TOKEN,HEF_CONTENT_BOOSTER,HF_BOOSTER_HELLPOD_SPACE_OPTIMIZATION,next)){
   lab_ui_set(owner,screen,"Selection","Text","Booster visibility request failed");return;
  }
  booster_hidden=next;
  lab_ui_set(owner,screen,"Selection","Text",next?"Hellpod Space Optimization hidden; reopen booster picker":"Hellpod Space Optimization restored; reopen booster picker");
  api->log(owner,"CFL Hellpod Space Optimization hide=%d booster=%u",next,HF_BOOSTER_HELLPOD_SPACE_OPTIMIZATION);
  return;
 }
 if(!strcmp(element,"Outfit")){
  if(!named_ready){lab_ui_set(owner,screen,"Selection","Text","Waiting for named kits to resolve");return;}
  for(unsigned i=0;i<3;i++)service->hide(TOKEN,HEF_CONTENT_ARMOR+i,hidden_kits[i],!outfit_hidden);
  outfit_hidden=!outfit_hidden;
  api->log(owner,"CFL outfit hide=%d armor=%u helmet=%u cape=%u; reopen kit selection",outfit_hidden,hidden_kits[0],hidden_kits[1],hidden_kits[2]);return;
 }
 int next=lab_variant_mode(element);
 if(next<0){api->log(owner,"CFL ignored unknown action %s",element);return;}
 /* Reveal the new choice first, so a failed claim cannot empty the group. */
 uint32_t ids[3]={HF_ITEM_SG8P_PUNISHER_PLASMA,variants[0],variants[1]};
 if(!service->hide(TOKEN,1,ids[next],0))return;
 for(int i=0;i<3;i++)if(i!=next&&!service->hide(TOKEN,1,ids[i],1))return;
 if(!service->replace_weapon(TOKEN,ids[0],next?ids[next]:0)){
  lab_ui_set(owner,screen,"Selection","Text","Swap unavailable. Reopen Armory after initialization.");
  api->log(owner,"Content Lab replacement/equip request refused");return;
 }
 int equipped=primary()==ids[mode]||primary()==ids[next];
 mode=next;restored=1;last_equipped=equipped;
 equip_settle_until=GetTickCount64()+2000;
 save_choice(TOKEN,ids[0],next?ids[next]:0,equipped);
 lab_ui_set(owner,screen,"Selection","Text",mode==0?"Standard selected":mode==1?"Variant A selected":"Variant B selected");
 api->log(owner,"Content Lab choice %d; reopen Armory to refresh cards",mode);
}
static void tick(HfMod*m,float dt,void*u){
 static int ready;
 int on_ship=api->game_state(owner)==HF_STATE_SHIP;
 InterlockedExchange(&lab_ui_allowed,on_ship);
 LONG command=InterlockedExchange(&lab_ui_command,0);
 if(menu&&!InterlockedCompareExchange(&lab_ui_allowed,0,0))api->screen_show(owner,lab_screen,0);
 if(command>0&&(unsigned)command<=sizeof lab_button_ids/sizeof lab_button_ids[0]&&InterlockedCompareExchange(&lab_ui_allowed,0,0)){
  api->log(owner,"CFL overlay action %s",lab_button_ids[command-1]);
  choose(owner,lab_screen,lab_button_ids[command-1],NULL);
  generation_buttons(lab_screen);
 }
 if(!model_ready&&api->component_record){
  uint32_t stride=0;
  uintptr_t base=api->component_record("UnitComponentData",HF_ENTITY_SG8P_PUNISHER_PLASMA,&stride);
  uint64_t model=0;
  if(base&&!api->read(base,&model,8)&&model){
   int ok=1;
   for(unsigned i=0;i<2;i++){
    uint64_t entity=api->weapon_entity(variants[i]);
    if(!entity||hf_set(owner,entity,Unit,unit,HF_U64(model)))ok=0;
   }
   if(ok){model_ready=1;api->log(owner,"Content Lab assigned native Punisher Plasma model %llx",(unsigned long long)model);}
  }
 }
 lab_models_tick();
 if(!service&&GetTickCount64()>=next_discovery){
  next_discovery=GetTickCount64()+1000;
  HMODULE modules[512];DWORD bytes=0;
  if(K32EnumProcessModules(GetCurrentProcess(),modules,sizeof modules,&bytes)&&bytes<=sizeof modules)
   for(unsigned i=0;i<bytes/sizeof(HMODULE);i++){
    HefGetContentApi get=(HefGetContentApi)(uintptr_t)GetProcAddress(modules[i],"hef_get_content_api");
    if(get){const HefContentApi *s=get(HEF_CONTENT_ABI);if(s&&s->size>=sizeof(HefContentApi))service=s;break;}
   }
 }
 if(service&&!ready){ready=1;
  for(unsigned i=0;i<3;i++)service->hide(TOKEN,i==2?2:1,replacement_tests[i],1);
  /* Teach HEF the inverse mapping for a copy saved in the previous session.
     Both calls run while hidden, before any picker or network tick. */
  int inverse=service->replace_stratagem(TOKEN,HF_STRATAGEM_ORBITAL_PRECISION_STRIKE,replacement_tests[2])&&
              service->replace_stratagem(TOKEN,HF_STRATAGEM_ORBITAL_PRECISION_STRIKE,0);
  api->log(owner,"CFL initial OPS restoration mapping=%d",inverse);
  auto_liberator=1; /* Normal fallback is enabled unless explicitly paused for diagnosis. */
  fallback_button(lab_screen);
  service->hide(TOKEN,1,variants[0],1);service->hide(TOKEN,1,variants[1],1);api->log(owner,"Content Lab connected to HEF");
  int first=service->link_selected(TOKEN,HF_STRATAGEM_B1_SUPPLY_PACK,HF_STRATAGEM_MLS4X_COMMANDO,1);
  int second=service->link_selected(TOKEN,HF_STRATAGEM_MLS4X_COMMANDO,HF_STRATAGEM_B1_SUPPLY_PACK,1);
  api->log(owner,"Content Lab linked Supply Pack / Commando presentation rules=%d,%d",first,second);if(menu)lab_ui_set(owner,menu,"Selection","Text","Ready. Choose a variant, then reopen Armory");}
 if(service&&model_ready&&!restored&&on_ship){
  uint32_t saved=0;int equipped=0;
  if(load_choice(TOKEN,HF_ITEM_SG8P_PUNISHER_PLASMA,&saved,&equipped)){
   if(saved==0||saved==variants[0]||saved==variants[1]){
    if(service->replace_weapon(TOKEN,HF_ITEM_SG8P_PUNISHER_PLASMA,saved)){
     mode=saved==variants[0]?1:saved==variants[1]?2:0;
     uint32_t ids[3]={HF_ITEM_SG8P_PUNISHER_PLASMA,variants[0],variants[1]};
     for(int i=0;i<3;i++)service->hide(TOKEN,1,ids[i],i!=mode);
     if(equipped&&saved)service->equip_replacement(TOKEN,ids[0]);
     restored=1;last_equipped=equipped;equip_settle_until=GetTickCount64()+2000;
     api->log(owner,"Content Lab restored saved mode %d equipped=%d",mode,equipped);
    }
   }else{restored=1;api->log(owner,"Content Lab ignored unknown saved variant %08x",saved);}
  }else restored=1;
 }
 /* Keep selection changes immediate. Only background preference checks
    and overlay labels need a polling interval. */
 static ULONGLONG preference_due,label_due;
 ULONGLONG now=GetTickCount64();
 if(service&&on_ship&&restored&&now>=equip_settle_until&&now>=preference_due){
  preference_due=now+100;
  if(service->sync_status(TOKEN)<2){
   uint32_t current=primary();
   uint32_t chosen=mode?variants[mode-1]:HF_ITEM_SG8P_PUNISHER_PLASMA;
   int equipped=current==chosen;
   if(current&&equipped!=last_equipped&&save_choice(TOKEN,HF_ITEM_SG8P_PUNISHER_PLASMA,mode?chosen:0,equipped))
    last_equipped=equipped;
  }
 }
 if(service&&!talon_linked&&api->component_record){
  uint32_t stride=0,item=0,kind=0;
  uintptr_t entry=api->component_record("LoadoutEntryComponentData",HF_ENTITY_LAS58_TALON,&stride);
  if(entry&&stride>=8&&!api->read(entry,&item,4)&&!api->read(entry+4,&kind,4)&&item){
   if(kind==3&&service->link_equipped(TOKEN,2,item,HF_ITEM_LAS5_SCYTHE,1)&&
      service->link_equipped(TOKEN,1,HF_ITEM_LAS5_SCYTHE,item,1)){
    talon_linked=1;api->log(owner,"CFL reciprocal links ready: Talon %08x and Scythe %08x",item,HF_ITEM_LAS5_SCYTHE);
   }else if(kind!=3){talon_linked=-1;api->log(owner,"CFL Talon link unavailable: unexpected armory type %u",kind);}
  }
 }
 if(service&&!fire_links){
  int a=service->link_equipped_pair(TOKEN,1,HF_ITEM_FLAM66_TORCHER,2,HF_ITEM_P72_CRISPER,HF_ITEM_G10_INCENDIARY,1);
  int b=service->link_equipped_pair(TOKEN,1,HF_ITEM_FLAM66_TORCHER,3,HF_ITEM_G10_INCENDIARY,HF_ITEM_P72_CRISPER,1);
  int c=service->link_equipped_pair(TOKEN,2,HF_ITEM_P72_CRISPER,3,HF_ITEM_G10_INCENDIARY,HF_ITEM_FLAM66_TORCHER,1);
  if(a&&b&&c){fire_links=1;api->log(owner,"CFL pair rules ready: Torcher+Crisper hide G-10; Torcher+G-10 hide Crisper; Crisper+G-10 hide Torcher");}
 }
 if(service&&(!named_ready||!sapper_ready)&&GetTickCount64()>=next_kit_lookup){
  next_kit_lookup=GetTickCount64()+5000;
  if(!named_ready){
   hidden_kits[0]=service->find_kit(HEF_CONTENT_ARMOR,"Null Cipher");
   hidden_kits[1]=service->find_kit(HEF_CONTENT_HELMET,"Null Cipher");
   hidden_kits[2]=service->find_kit(HEF_CONTENT_CAPE,"Triangulation Veil");
   if(hidden_kits[0]&&hidden_kits[1]&&hidden_kits[2]){
    named_ready=1;api->log(owner,"CFL outfit toggle ready armor=%u helmet=%u cape=%u",hidden_kits[0],hidden_kits[1],hidden_kits[2]);
   }
  }
  if(!sapper_ready){
   unsigned count=service->find_kits(HEF_CONTENT_ARMOR,"Sapper",sapper_ids,8);
   if(!count)count=service->find_kits(HEF_CONTENT_ARMOR,"CPG-48",sapper_ids,8);
   if(count&&count<=8){
    int ok=1;
    for(unsigned i=0;i<count;i++){
     HefContentCondition armor={HEF_CONDITION_ARMOR,0,sapper_ids[i]};
     HefContentCondition weapon={HEF_CONDITION_EQUIPPED,1,HF_ITEM_LAS17_DOUBLEEDGE_SICKLE};
     int a=service->set_rule(TOKEN,9100+2*i,HEF_CONTENT_WEAPON,HF_ITEM_LAS17_DOUBLEEDGE_SICKLE,&armor,1);
     int b=service->set_rule(TOKEN,9101+2*i,HEF_CONTENT_ARMOR,sapper_ids[i],&weapon,1);
     if(!a||!b)ok=0;
     api->log(owner,"CFL Sapper/DES matching armor kit=%u rules=%d,%d",sapper_ids[i],a,b);
    }
    if(ok)sapper_ready=1;
   }else api->log(owner,"CFL Sapper name matches=%u; rules waiting",count);
  }
 }
 if(!menu)label_due=0;
 if(service&&menu&&(command||now>=label_due)){
  label_due=now+100;
  lab_ui_set(owner,menu,"PassiveSwap","Text",service->effective_passive(13)==6?"Advanced Filtration -> Engineering Kit: ON":"Advanced Filtration -> Engineering Kit: OFF");
  uint32_t state=service->sync_status(TOKEN);
  unsigned visible_mode=!service->hidden(1,variants[0])?1:!service->hidden(1,variants[1])?2:0;
  unsigned display_key=state*8+visible_mode;
  if(last_sync_status!=display_key){
   const char *labels[]={"Filtering: local","Squad filtering: first pick wins (host breaks ties)","Filtering: waiting for host snapshot","Squad filtering: synced, first pick wins","Filtering: capacity exceeded; prior state retained"};
   char label[160];
   snprintf(label,sizeof label,"%s | %s",state<5?labels[state]:"Filtering: unknown state",visible_mode==1?"Variant A visible":visible_mode==2?"Variant B visible":"Standard visible");
   lab_ui_set(owner,menu,"SyncState","Text",label);
   api->log(owner,"CFL synchronization status=%u effective_variant=%u",state,visible_mode);last_sync_status=display_key;
  }
 }
}

HF_MOD_EXPORT int hellforge_mod_init(const HfApi*a,HfMod*m){
 if(!a||a->version<20||a->size<sizeof(HfApi)||!a->add_screen||!a->screen_show||!a->add_weapon)return 1;
 api=a;owner=m;
 if(!lab_ui_init())return 1;
 HfWeapon w={0};w.size=sizeof w;w.base=HF_ITEM_SG8P_PUNISHER_PLASMA;w.own_all=1;
 w.unit="hade/content_lab/punisher_a";w.designation="SG-8P-A";w.name="Punisher Plasma Variant A";w.description="HEF visibility test copy A.";
 variants[0]=a->add_weapon(m,&w);
 w.unit="hade/content_lab/punisher_b";w.designation="SG-8P-B";w.name="Punisher Plasma Variant B";w.description="HEF visibility test copy B.";
 variants[1]=a->add_weapon(m,&w);
 w.base=HF_ITEM_P2_PEACEMAKER;w.unit="hade/content_lab/peacemaker_copy";w.designation="P-2-T";w.name="Peacemaker Replacement Test";
 replacement_tests[0]=a->add_weapon(m,&w);
 w.base=HF_ITEM_G12_HIGH_EXPLOSIVE;w.unit="hade/content_lab/grenade_copy";w.designation="G-12-T";w.name="Grenade Replacement Test";
 replacement_tests[1]=a->add_weapon(m,&w);
 HfStratagem st={.size=sizeof st,.base=HF_STRATAGEM_ORBITAL_PRECISION_STRIKE,.name="hade/content_lab/precision_copy",.title="Precision Replacement Test"};
 replacement_tests[2]=a->add_stratagem?a->add_stratagem(m,&st):0;
 if(!variants[0]||!variants[1]||!replacement_tests[0]||!replacement_tests[1]||!replacement_tests[2])return 1;
 a->log(m,"Content Lab dev.61 registered copies %u %u; F1 opens menu on ship",variants[0],variants[1]);
 return hf_on_game_thread(m,tick,NULL);
}
