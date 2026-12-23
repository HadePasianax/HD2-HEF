/* Ship board on build 25480438. Native 11E3250 takes a single 5C-byte
   slot. Re-run its normal collector on a private copy with the target kind.
   Never force a template via +8 (that path skips native eligibility). */
typedef struct {uint32_t v[23];} BoardSlot;
typedef void (*BuildSlot)(BoardSlot*);
typedef struct {uintptr_t board;uint64_t revision;BoardSlot original,shown;} BoardSwap;
static BoardSwap board_swaps[110];
static _Thread_local uint32_t requested_row_plus_one;
/* Only while rebuilding one private city slot. The native zero-candidate
   exit sets row=-1, mission count=0, active=0. 72BDF4 skips new markers
   and 731E6D retires existing ones before either availability call. */
static _Thread_local int empty_city_pool;
static int city_disabled(uint32_t id,uint32_t row){
 return operation_live_disabled(id)&&!operation_live_hidden(id)&&
        !has_operation_fallback(id)&&city_reference_row(row);
}
static int live_source(uint32_t id,uint64_t owner){
 if(!owner_live(owner,id))return 0;
 for(unsigned i=0;i<cfg.n_claims;i++)if(cfg.claims[i].owner==owner&&cfg.claims[i].kind==11&&cfg.claims[i].id==id)return 1;
 return 0;
}
static int build_replacement(BoardSlot *out,const BoardSlot *in,uint32_t source,BuildSlot generate){
 uint64_t previous=0;
 for(unsigned pass=0;pass<cfg.n_operation_fallbacks;pass++){
  OperationFallback *p=NULL;
  for(unsigned j=0;j<cfg.n_operation_fallbacks;j++){
   OperationFallback *q=cfg.operation_fallbacks+j;
   if(q->source==source&&q->owner>previous&&(!p||q->owner<p->owner)&&live_source(source,q->owner))p=q;
  }
  if(!p)break;
  previous=p->owner;
  for(unsigned j=0;j<p->count;j++){
   uint32_t id=p->targets[j],head[6];
   int row=operation_index(id);
   if(row<0||hidden(11,id)||has_operation_fallback(id)||operation_layout_blocked(row))continue;
   if(api->read(game+OPERATION_TABLE+row*OPERATION_STRIDE,head,sizeof head)||
      head[2]!=in->v[9]||head[3]>(in->v[8]&255)||head[4]<(in->v[8]&255))continue;
   *out=*in;out->v[7]=head[5];
   out->v[13]&=~255u;out->v[14]=UINT32_MAX;out->v[15]=out->v[16]=0;out->v[17]&=~255u;
   requested_row_plus_one=(uint32_t)row+1;
   generate(out);
   requested_row_plus_one=0;
   if((out->v[13]&255)==1&&out->v[14]==(uint32_t)row)return 1;
  }
 }
 return 0;
}
static void reconcile_board(uintptr_t board,uintptr_t war,uint32_t count,int selected,BuildSlot generate){
 for(unsigned i=0;i<110;i++){
  BoardSwap *s=board_swaps+i;
  uintptr_t at=board+i*sizeof(BoardSlot);
  BoardSlot now,next,check;
  if(api->read(at,&now,sizeof now))continue;
  if(s->board&&(s->board!=board||memcmp(&now,&s->shown,sizeof now)))s->board=0;
  if((int)i==selected||now.v[0]!=i||now.v[2])continue;
  int inactive=s->board&&s->shown.v[14]==UINT32_MAX;
  if(!inactive&&((now.v[13]&255)!=1||now.v[14]>=OPERATION_ROWS))continue;
  const BoardSlot *original=s->board?&s->original:&now;
  uint32_t source=0;
  if(api->read(game+OPERATION_TABLE+original->v[14]*OPERATION_STRIDE,&source,4))continue;
  int disable=city_disabled(source,original->v[14]);
  if(inactive||(!s->board&&disable)){
   if(inactive&&disable)continue;
   next=*original;
   if(disable){
    empty_city_pool=1;
    generate(&next);
    empty_city_pool=0;
    if((next.v[13]&255)||next.v[14]!=UINT32_MAX||(next.v[17]&255)||
       memcmp(&next,original,0x34)){
     static unsigned failures;
     if(failures++<8)api->log(content_owner,"CITY_CACHE rejected native result slot=%u",i);
     continue;
    }
   }
   /* Never put the invalid row into a marker. Let its native lifetime
      expire. Restore only the exact inactive snapshot we installed. */
   if(api->read(at,&check,sizeof check)||memcmp(&check,&now,sizeof now))continue;
   if(api->write(at,&next,sizeof next)){
    api->log(content_owner,"CITY_CACHE write failed slot=%u",i);continue;
   }
   if(disable)*s=(BoardSwap){board,generation_revision,now,next};
   else s->board=0;
   if(content_debug)api->log(content_owner,"CITY_CACHE %s planet=%u slot=%u level=%u id=%08x active=%u row=%u",
    disable?"disabled":"restored",next.v[4]&65535,i,next.v[8]&255,source,next.v[13]&255,next.v[14]);
   continue;
  }
  int live=0;
  for(unsigned k=0;k<cfg.n_operation_fallbacks;k++)if(cfg.operation_fallbacks[k].source==source&&live_source(source,cfg.operation_fallbacks[k].owner)){live=1;break;}
  if(!live&&!s->board)continue;
  if(live&&s->board&&s->revision==generation_revision)continue;
  next=*original;
  if(live){
   BoardSlot built;
   if(build_replacement(&built,original,source,generate))next=built;
   else if(!s->board){
    static unsigned failures;
    if(failures++<16)api->log(content_owner,"Content cache no eligible replacement slot=%u source=%08x",i,source);
    continue;
   }
  }
  if(!memcmp(&now,&next,sizeof now)){s->revision=generation_revision;continue;}
  /* Match the native 7328D0 identity including seed and region. A marker
     may not exist yet for a different difficulty. Never change its key. */
  uintptr_t marker=0;int conflict=0;
  for(unsigned k=0;k<count;k++){
   uint32_t d[9];uintptr_t address=war+0x8a810+k*36;
   if(api->read(address,d,sizeof d)){conflict=1;break;}
   if(!d[0]||d[4]!=i||d[1]!=(now.v[4]&65535)||d[2]!=(now.v[6]&255)||d[5]!=now.v[3]||d[8]!=(now.v[8]&255))continue;
   if(marker||d[3]!=now.v[14]){conflict=1;break;}
   marker=address+12;
  }
  if(conflict||api->read(at,&check,sizeof check)||memcmp(&now,&check,sizeof now))continue;
  if(api->write(at,&next,sizeof next)){api->log(content_owner,"Content cache slot write failed slot=%u",i);continue;}
  if(marker&&api->write(marker,&next.v[14],4)){
   int error=api->write(at,&now,sizeof now);
   api->log(content_owner,"Content cache marker write failed slot=%u rollback_error=%d",i,error);continue;
  }
  if(next.v[14]==original->v[14])s->board=0;
  else{
   if(!s->board)s->original=now;
   s->board=board;s->shown=next;s->revision=generation_revision;
  }
  if(content_debug)api->log(content_owner,"Content cached operation %s planet=%u slot=%u level=%u row=%u -> %u marker=%d",s->board?"replaced":"restored",now.v[4]&65535,i,now.v[8]&255,now.v[14],next.v[14],marker!=0);
 }
}
static void operation_cache_tick(void){
 static uint64_t revision;static ULONGLONG due;
 if(!missions_ready||!api->game_state||api->game_state(content_owner)!=HF_STATE_SHIP)return;
 ULONGLONG time=GetTickCount64();
 if(time<due&&revision==generation_revision)return;
 due=time+500;revision=generation_revision;
 int needed=0;
 for(unsigned i=0;i<cfg.n_live_operations;i++)needed|=cfg.live_operations[i].owner&&cfg.live_operations[i].mode==HEF_OPERATION_LIVE_INACCESSIBLE;
 for(unsigned i=0;i<cfg.n_operation_fallbacks;i++)needed|=cfg.operation_fallbacks[i].owner!=0;
 for(unsigned i=0;i<110;i++)needed|=board_swaps[i].board!=0;
 if(!needed)return;
 static const uint8_t pin[]={0x48,0x8b,0xc4,0x48,0x89,0x58,0x18,0x48,0x89,0x70,0x20,0x55,0x57,0x41,0x55,0x41};
 uint8_t bytes[sizeof pin];uintptr_t manager=0,war=0,selection=0;uint32_t count=0;int selected=-1;
 if(api->read(game+0x11e3250,bytes,sizeof bytes)||memcmp(bytes,pin,sizeof pin)){
  static int warned;if(!warned++)api->log(content_owner,"Content cached operation builder signature mismatch");return;
 }
 if(api->read(game+0x347cee8,&manager,8)||!manager||api->read(game+0x3326760,&war,8)||!war||
    api->read(war+0x82430,&count,4)||count>110||api->read(game+0x3326aa0,&selection,8)||!selection||
    api->read(selection+0x55f634,&selected,4))return;
 reconcile_board(manager+0xf7280,war,count,selected,(BuildSlot)(game+0x11e3250));
}
