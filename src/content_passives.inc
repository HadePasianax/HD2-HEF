/* Preserve original IDs per kit, including when a target is also a source.
   Resolve overlapping owners by lowest token, independent of packet order. */
static uint32_t effective_passive(uint32_t source){
 uint64_t winner=0;uint32_t result=source;
 for(unsigned i=0;i<cfg.n_claims;i++){
  Claim c=cfg.claims[i];
  if(c.owner&&c.kind==PASSIVE_CLAIM&&(c.id>>8)==source&&(!winner||c.owner<winner)){
   winner=c.owner;result=c.id&255;
  }
 }
 return result;
}
static int replace_passive(uint64_t owner,uint32_t source,uint32_t target,int enabled){
 if(!owner||!passive_supported(source)||!passive_supported(target)||source==target)return 0;
 content_begin();
 unsigned i=0;
 for(;i<cfg.n_claims;i++){
  Claim *c=cfg.claims+i;
  if(c->owner==owner&&c->kind==PASSIVE_CLAIM&&(c->id>>8)==source)break;
 }
 int ok=1;
 if(enabled){
  if(i==cfg.n_claims&&!APPEND(&cfg,claims))ok=0;
  if(ok)cfg.claims[i]=(Claim){owner,PASSIVE_CLAIM,(source<<8)|target};
 }else if(i<cfg.n_claims&&(cfg.claims[i].id&255)==target){
  cfg.claims[i].owner=0;compact_image(&cfg);
 }
 return content_end(owner)&&ok;
}
typedef struct {uintptr_t row;uint32_t kit,original,last;int seen;} PassiveEdit;
static PassiveEdit passive_edits[2048];
static unsigned passive_n;
static int passive_write(uintptr_t addr,uint32_t old,uint32_t value){
 uint32_t check;
 return !api->read(addr,&check,4)&&check==old&&!api->write(addr,&value,4)&&
        !api->read(addr,&check,4)&&check==value;
}
static void passive_update(uintptr_t m){
 static unsigned last_count,last_errors;
 static uintptr_t last_manager;
 static uint32_t last_map[42];
 unsigned active=0;
 for(unsigned i=0;i<cfg.n_claims;i++)active|=cfg.claims[i].owner&&cfg.claims[i].kind==PASSIVE_CLAIM;
 if(!active&&!passive_n&&!last_count)return;
 uintptr_t table=0;
 uint32_t count,players,limit,index[42],map[42];
 if(!m||api->read(m,&table,8)||!table||api->read(m+8,&count,4)||!count||count>2048||
    api->read(m+40,&limit,4)||!limit||limit>42||api->read(m+48,index,sizeof index)||
    api->read(m+0x8e8,&players,4)||players>4)return;
 if(last_manager!=m){last_manager=m;passive_n=0;}
 for(unsigned i=0;i<42;i++){
  map[i]=effective_passive(i);
  if(map[i]!=i&&(index[i]>=limit||index[map[i]]>=limit))map[i]=i;
 }
 unsigned errors=0,changed=0,applied=0;
 for(unsigned j=0;j<passive_n;j++)passive_edits[j].seen=0;
 for(unsigned i=0;i<count;i++){
  uintptr_t row;uint32_t kit,type,cur;
  if(api->read(table+8*i,&row,8)||!row||api->read(row+40,&type,4)||type||
     api->read(row,&kit,4)||!kit||api->read(row+28,&cur,4)||cur>=42)continue;
  unsigned j=0;
  while(j<passive_n&&(passive_edits[j].row!=row||passive_edits[j].kit!=kit))j++;
  if(j==passive_n){
   if(map[cur]==cur||j>=2048)continue;
   passive_edits[passive_n++]=(PassiveEdit){row,kit,cur,cur,0};
  }
  PassiveEdit *e=passive_edits+j;
  e->seen=1;
  if(cur!=e->last&&cur!=e->original){errors++;continue;}
  uint32_t dest=map[e->original];
  if(cur!=dest){
   if(!passive_write(row+28,cur,dest)){errors++;continue;}
   changed++;
  }
  for(unsigned k=0;k<players;k++){
   uintptr_t rec=m+0x96c+k*0x44;
   uint32_t worn,value;
   if(api->read(rec+12,&worn,4)||worn!=kit||api->read(rec+60,&value,4)||value==dest)continue;
   if(value!=e->original&&value!=e->last)continue;
   if(passive_write(rec+60,value,dest)){
    applied++;
    api->log(content_owner,"Passive applied record=%u kit=%08x %u -> %u",k,kit,value,dest);
   }else{errors++;e->seen=2;}
  }
  if(e->seen==1)e->last=dest;
 }
 unsigned n=0;
 for(unsigned i=0;i<passive_n;i++){
  PassiveEdit e=passive_edits[i];
  if(e.seen&&(e.seen==2||e.last!=e.original||map[e.original]!=e.original))passive_edits[n++]=e;
 }
 passive_n=n;
 if(changed||applied||n!=last_count||errors!=last_errors||memcmp(map,last_map,sizeof map)){
  api->log(content_owner,"Passive scan kits=%u tracked=%u changed=%u applied=%u records=%u errors=%u",count,n,changed,applied,players,errors);
  memcpy(last_map,map,sizeof map);last_count=n;last_errors=errors;
 }
}

static void passive_tick(void){
 static ULONGLONG due;
 ULONGLONG now=GetTickCount64();
 if(now<due||!api->global)return;
 due=now+300;
 if(!passive_n&&!cfg.n_claims)return;
 passive_update((uintptr_t)hf_global_CustomizationManager(content_owner));
}
