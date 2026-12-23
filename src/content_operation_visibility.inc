
typedef struct OperationRenderScope {uint32_t slot,planet,level;uintptr_t marker,detail;int inaccessible,city,native_available;struct OperationRenderScope *previous;} OperationRenderScope;
static _Thread_local OperationRenderScope *operation_render_scope;
static int city_capture_kind(OperationRenderScope *s){
 return s&&s->city&&s->native_available>=0?(s->inaccessible?2:!s->native_available):-1;
}
static void city_capture_group(void *group,uint32_t layer,float alpha,const char *phase){
 if(!content_debug)return;
 OperationRenderScope *s=operation_render_scope;
 int category=city_capture_kind(s);
 static uint8_t budget[3][2][6];
 unsigned side=s&&(uintptr_t)group==s->detail;
 unsigned after=!strcmp(phase,"after")?1:!strcmp(phase,"availability")?2:!strcmp(phase,"marker-update")?3:!strcmp(phase,"draw-entry")?4:!strcmp(phase,"draw-exit")?5:0;
 if(category<0||budget[category][side][after]>=3)return;
 budget[category][side][after]++;
 uintptr_t table=0,entries=0;uint32_t count=0,indices[12];
 uint8_t visible=0,dirty=0;float opacity=0;
 api->read((uintptr_t)group+0x5c,&visible,1);api->read((uintptr_t)group+0x75,&dirty,1);api->read((uintptr_t)group+0x70,&opacity,4);
 api->read((uintptr_t)group+0x58,&count,4);
 api->log(content_owner,"CITY_COMPARE category=%d phase=%s planet=%u slot=%u level=%u layer=%u native_available=%d visible=%u dirty=%u group_count=%u input_opacity=%g cached_opacity=%g",category,phase,s->planet,s->slot,s->level,layer,s->native_available,visible,dirty,count,(double)alpha,(double)opacity);
 if(count>12||api->read((uintptr_t)group+0x20,&table,8)||!table||api->read(table,&entries,8)||!entries||api->read((uintptr_t)group+0x28,indices,count*4))return;
 for(unsigned i=0;i<count&&i<4;i++){
  if(indices[i]>=65536)continue;
  uintptr_t record=entries+indices[i]*0x208,definition=0;uint32_t kind=0,key=0,animations=0;
  float values[2]={0};uint8_t record_dirty=0;
  api->read(record+0x20,&definition,8);api->read(record+0x28,&kind,4);
  api->read(record+0xa8,values,8);api->read(record+0x200,&record_dirty,1);
  if(definition){api->read(definition+8,&key,4);api->read(definition+0xd64,&animations,4);}
  api->log(content_owner,"CITY_COMPARE record=%u kind=%u key=%08x values_a8_ac=%g,%g dirty=%u animations=%u",i,kind,key,(double)values[0],(double)values[1],record_dirty,animations);
  for(unsigned j=0;definition&&j<animations&&j<8;j++){
   uint32_t animation=0;uint8_t active=0;
   api->read(definition+0x38c+j*0xfc,&animation,4);api->read(record+0xb0+j*32,&active,1);
   api->log(content_owner,"CITY_COMPARE record=%u animation=%u active=%u",i,animation,active);
  }
 }
}
static unsigned operation_draw_reports;
static uint8_t operation_draw_states[25];
static void (*operation_draw_next)(void*,void*,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t,void*);
static uint8_t (*operation_available_next)(uint64_t,uint32_t,uint32_t,uint32_t,uint8_t);
static int set_operation_mode(uint64_t owner,uint32_t id,uint32_t mode){
 if(!missions_ready||!owner||!id||mode>HEF_OPERATION_LIVE_INACCESSIBLE)return 0;
 unsigned at=cfg.n_live_operations;
 for(unsigned i=0;i<cfg.n_live_operations;i++){
  if(!cfg.live_operations[i].owner&&at==cfg.n_live_operations)at=i;
  if(cfg.live_operations[i].owner==owner&&cfg.live_operations[i].id==id){at=i;break;}
 }
 if(!mode){if(at<cfg.n_live_operations&&cfg.live_operations[at].owner==owner)memset(&cfg.live_operations[at],0,sizeof cfg.live_operations[at]);generation_revision++;return 1;}
 if(at==cfg.n_live_operations&&!APPEND(&cfg,live_operations))return 0;
 cfg.live_operations[at]=(LiveOperation){owner,id,mode};generation_revision++;return 1;
}
static int owner_live(uint64_t owner,uint32_t id){
 for(unsigned i=0;i<cfg.n_live_operations;i++)if(cfg.live_operations[i].owner==owner&&cfg.live_operations[i].id==id)return 1;
 return 0;
}
static int any_live(uint32_t id){
 for(unsigned i=0;i<cfg.n_live_operations;i++)if(cfg.live_operations[i].owner&&cfg.live_operations[i].id==id)return 1;
 return 0;
}
static int operation_generation_hidden(uint32_t id){
 for(unsigned i=0;i<cfg.n_claims;i++)if(cfg.claims[i].owner&&cfg.claims[i].kind==11&&cfg.claims[i].id==id&&!owner_live(cfg.claims[i].owner,id))return 1;
 return 0;
}
static int operation_live_disabled(uint32_t id){
 for(unsigned i=0;i<cfg.n_claims;i++)if(cfg.claims[i].owner&&cfg.claims[i].kind==11&&cfg.claims[i].id==id&&owner_live(cfg.claims[i].owner,id))return 1;
 return 0;
}
static int operation_live_hidden(uint32_t id){
 for(unsigned i=0;i<cfg.n_claims;i++)if(cfg.claims[i].owner&&cfg.claims[i].kind==11&&cfg.claims[i].id==id){
  for(unsigned j=0;j<cfg.n_live_operations;j++)if(cfg.live_operations[j].owner==cfg.claims[i].owner&&cfg.live_operations[j].id==id&&cfg.live_operations[j].mode==HEF_OPERATION_LIVE_VISIBILITY)return 1;
 }
 return 0;
}
/* Ordinary map browsing needs no descriptor lookup without a live
   operation veto or a layout exclusion. Revisit this on policy changes. */
static int marker_filter_active(void){
 static uint64_t revision;
 static int active;
 if(content_debug)return 1;
 if(revision!=generation_revision){
  active=has_map_claims();
  for(unsigned i=0;i<cfg.n_claims&&!active;i++)
   if(cfg.claims[i].owner&&cfg.claims[i].kind==11&&owner_live(cfg.claims[i].owner,cfg.claims[i].id))active=1;
  revision=generation_revision;
 }
 return active;
}
static int city_reference_row(uint32_t row){
 static uint64_t revisions[OPERATION_ROWS];static uint8_t cities[OPERATION_ROWS];
 if(row>=OPERATION_ROWS)return 0;
 if(revisions[row]!=generation_revision){
  uint32_t head[5]={0};
  if(api->read(game+OPERATION_TABLE+row*OPERATION_STRIDE,head,sizeof head))return 0;
  cities[row]=(operation_flags(game+OPERATION_TABLE+row*OPERATION_STRIDE,head[2],head[3],head[4])&HEF_OPERATION_CITY_PRIMARY)!=0;
  revisions[row]=generation_revision;
 }
 return cities[row];
}
static void city_early_capture(uintptr_t caller,uint32_t slot,uint32_t planet,uint32_t level,uint8_t allow_selected,uint8_t native){
 if(!content_debug)return;
 /* This runs before the native-false return and before any HEF veto. */
 unsigned stage=caller==game+0x731ed0?0:caller==game+0x14243b9?1:2;
 static uint8_t events[3][3];
 static ULONGLONG last_capture[3][3];
 if(events[native?0:1][stage]>=3&&events[2][stage]>=3)return;
 uintptr_t war=0;uint32_t count=0;
 if(api->read(game+0x3326760,&war,8)||!war||api->read(war+0x82430,&count,4)||count>4096)return;
 unsigned matched=0;
 for(unsigned i=0;i<count;i++){
  uint32_t d[9],id=0;
  if(api->read(war+0x8a810+i*36,d,sizeof d))return;
  if(!d[0]||d[4]!=slot||d[1]!=planet||d[8]!=level||!city_reference_row(d[3]))continue;
  matched++;
  if(api->read(game+OPERATION_TABLE+d[3]*OPERATION_STRIDE,&id,4))continue;
  int filtered=operation_live_disabled(id)||operation_generation_hidden(id)||operation_layout_blocked(d[3]);
  unsigned category=filtered?2:!native;
  if(events[category][stage]>=3)continue;
  ULONGLONG now=GetTickCount64();
  if(last_capture[category][stage]&&now-last_capture[category][stage]<500)continue;
  last_capture[category][stage]=now;
  events[category][stage]++;
  api->log(content_owner,"CITY_EARLY category=%u caller=%llx stage=%u planet=%u slot=%u level=%u row=%u id=%08x marker_state=%u native_available=%u allow_selected=%u hef_filtered=%d",category,(unsigned long long)(caller-game),stage,planet,slot,level,d[3],id,d[0],native,allow_selected,filtered);
  OperationRenderScope scope={.slot=slot,.planet=planet,.level=level,
   .marker=war+0x83340+i*0x110,.detail=war+0x833b8+i*0x110,.inaccessible=filtered,.city=1,.native_available=native,.previous=operation_render_scope};
  operation_render_scope=&scope;
  const char *phase=stage==0?"marker-update":"availability";
  city_capture_group((void*)scope.marker,105,-1,phase);
  city_capture_group((void*)scope.detail,115,-1,phase);
  operation_render_scope=scope.previous;
 }
 if(!native&&!matched){
  static unsigned misses;
  if(misses++<12)api->log(content_owner,"CITY_EARLY unmatched caller=%llx planet=%u slot=%u level=%u descriptors=%u native_available=0",(unsigned long long)(caller-game),planet,slot,level,count);
 }
}
/* Native 0x148EE7F tests availability before projecting a marker into the
   pointer hit list; 0x732C70/0x732CC0 also route selection checks here.
   Keep native false results. Match the full cached planet/slot/level key,
   not an icon or an operation kind shared by unrelated entries. */
static uint8_t operation_availability(uintptr_t caller,uint64_t a,uint32_t slot_index,uint32_t planet,uint32_t level,uint8_t allow_selected){
 uint8_t valid=operation_available_next(a,slot_index,planet,level,allow_selected);
 if(!marker_filter_active())return valid;
 city_early_capture(caller,slot_index,planet,level,allow_selected,valid);
 OperationRenderScope *observed=operation_render_scope;
 if(observed&&observed->slot==slot_index&&observed->planet==planet&&observed->level==level)observed->native_available=valid;
 if(!valid)return valid;
 /* The marker renderer uses availability to hide its own UI elements.
    Preserve native eligibility for this exact render key only. Selection
    and pointer hit testing outside the draw call still receive HEF's veto. */
 OperationRenderScope *render=operation_render_scope;
 if(render&&render->slot==slot_index&&render->planet==planet&&render->level==level)return valid;
 uintptr_t war=0;uint32_t count=0,matched=0;
 if(api->read(game+0x3326760,&war,8)||!war||api->read(war+0x82430,&count,4)||count>4096)return valid;
 for(unsigned i=0;i<count;i++){
  uint32_t descriptor[9],id=0;
  if(api->read(war+0x8a810+i*36,descriptor,sizeof descriptor))return valid;
  if(!descriptor[0]||descriptor[1]!=planet||descriptor[4]!=slot_index||descriptor[8]!=level)continue;
  if(descriptor[3]>=OPERATION_ROWS||api->read(game+OPERATION_TABLE+descriptor[3]*OPERATION_STRIDE,&id,4))return valid;
  int layout_blocked=operation_layout_blocked(descriptor[3]);
  if(!operation_live_disabled(id)&&!layout_blocked)return valid;
  /* 731ECB is the existing marker lifetime update, not pointer selection.
     Returning false there transitions the marker to fading/removal (state 2),
     racing the renderer which recreates it. Only this reviewed call site
     may preserve a visible-but-inaccessible marker's native lifetime. */
  if(caller==game+0x731ed0&&!layout_blocked&&operation_live_disabled(id)&&!operation_live_hidden(id)){
   static unsigned preserved;
   if(content_debug&&preserved++<8)api->log(content_owner,"Content inaccessible marker lifetime retained planet=%u slot=%u level=%u",planet,slot_index,level);
   return valid;
  }
  matched++;
 }
 if(matched){
  static unsigned reports;static uint64_t revision;
  if(revision!=generation_revision){revision=generation_revision;reports=0;}
  if(content_debug&&reports++<32)api->log(content_owner,"Content operation interaction suppressed planet=%u slot=%u level=%u matches=%u",planet,slot_index,level,matched);
  return 0;
 }
 return valid;
}
static uint8_t operation_available(uint64_t a,uint32_t slot_index,uint32_t planet,uint32_t level,uint8_t allow_selected){
 return operation_availability((uintptr_t)__builtin_return_address(0),a,slot_index,planet,level,allow_selected);
}
static void release_generation_state(uint64_t owner){
 generation_revision++;release_operation_fallbacks(owner);
 for(unsigned i=0;i<cfg.n_live_operations;i++)if(cfg.live_operations[i].owner==owner)memset(&cfg.live_operations[i],0,sizeof cfg.live_operations[i]);
 for(unsigned i=0;i<cfg.n_layout_fallbacks;i++)if(cfg.layout_fallbacks[i].owner==owner)memset(&cfg.layout_fallbacks[i],0,sizeof cfg.layout_fallbacks[i]);
}
/* The native routine emits operation markers each frame. Availability and
   hit-testing are handled separately above. Retain cached descriptors.
   All nine reviewed arguments are forwarded. */
static void operation_draw(void *panel,void *surface,uint32_t index,uint32_t d,uint32_t e,uint32_t f,uint32_t g,uint32_t h,void *i){
 uintptr_t war=0;uint32_t count=0,row=0,id=0;
 if(!marker_filter_active()){operation_draw_next(panel,surface,index,d,e,f,g,h,i);return;}
 OperationRenderScope scope={0};int render_scoped=0;
 if(!api->read(game+0x3326760,&war,8)&&war&&
    !api->read(war+0x82430,&count,4)&&count<=4096&&index<count&&
    !api->read(war+0x8a81c+index*36,&row,4)&&row<OPERATION_ROWS&&
    !api->read(game+OPERATION_TABLE+row*OPERATION_STRIDE,&id,4)){
  int disabled=operation_live_hidden(id)||operation_layout_blocked(row);
  uint8_t state=disabled?1:2;
  if(operation_draw_states[row]!=state){
   operation_draw_states[row]=state;
   if(content_debug&&operation_draw_reports++<64)api->log(content_owner,"Content cached operation id=%08x row=%u visible=%d cache_retained=1",id,row,!disabled);
  }
  if(disabled)return;
  uint32_t descriptor[9];
  if(!api->read(war+0x8a810+index*36,descriptor,sizeof descriptor)){
   scope=(OperationRenderScope){.slot=descriptor[4],.planet=descriptor[1],.level=descriptor[8],
    .marker=war+0x83340+index*0x110,.detail=war+0x833b8+index*0x110,
    .inaccessible=operation_live_disabled(id)&&!operation_live_hidden(id),.previous=operation_render_scope};
   scope.city=content_debug&&city_reference_row(row);
   scope.native_available=-1;
   operation_render_scope=&scope;render_scoped=1;
  }
 }
 operation_draw_next(panel,surface,index,d,e,f,g,h,i);
 if(render_scoped){
  city_capture_group((void*)scope.marker,105,-1,"draw-exit");
  city_capture_group((void*)scope.detail,115,-1,"draw-exit");
  operation_render_scope=scope.previous;
 }
}
