/* Native operation templates: 25 x 0x490. The native collector retains its
   faction, difficulty, ownership and kind checks. Its caller at 0x11E3250
   handles zero candidates with operation=-1 and exits at 0x11E34CD.
   Unlike the mission collector, this pool may safely be empty. */
#define OPERATION_TABLE 0x32fef10u
#define OPERATION_ROWS 25u
#define OPERATION_STRIDE 0x490u
static HfFn_CollectOperationsForDifficulty operations_next;
static int hide_operation(uint64_t owner,uint32_t id,int on){return mission_claim(owner,11,id,on);}
static int city_primary(uintptr_t row,uint32_t faction,uint32_t low,uint32_t high){
 uint8_t head[0x38];uint32_t f=0,min=0,max=0,n=0;uintptr_t layouts=0;
 if(api->read(row,head,sizeof head)||!head[4]||head[0x34]!=1)return 0;
 memcpy(&f,head+8,4);memcpy(&min,head+12,4);memcpy(&max,head+16,4);
 if((f&&f!=faction)||min>high||max<low)return 0;
 if(api->read(row+0x368,&layouts,8)||!layouts||api->read(row+0x370,&n,4)||!n||n>255)return -1;
 uint8_t classes[255];if(api->read(layouts,classes,n))return -1;
 for(unsigned i=0;i<n;i++)if(classes[i]!=3)return -1;
 return 1;
}
static uint32_t operation_flags(uintptr_t operation,uint32_t faction,uint32_t low,uint32_t high){
 uint32_t pairs[32][2];unsigned primary=0;
 if(api->read(operation+0x38,pairs,sizeof pairs))return 0;
 for(unsigned i=0;i<32;i++){
  float weight=0;memcpy(&weight,&pairs[i][1],4);
  if(!pairs[i][0]||!(weight>0))continue;
  int found=0;
  for(unsigned j=0;j<MISSION_ROWS;j++){
   uintptr_t row=game+MISSION_TABLE+j*MISSION_STRIDE;uint32_t id=0;
   if(api->read(row,&id,4))return 0;
   if(id!=pairs[i][0])continue;
   found=1;int city=city_primary(row,faction,low,high);
   if(city<0)return 0;
   if(city>0)primary++;
   break;
  }
  if(!found)return 0; /* unknown weighted row: no inferred classification */
 }
 return primary?HEF_OPERATION_CITY_PRIMARY:0;
}
static int operation_layout_blocked_uncached(uint32_t index){
 if(index>=OPERATION_ROWS||!has_map_claims())return 0;
 uintptr_t at=game+OPERATION_TABLE+index*OPERATION_STRIDE;uint32_t pairs[32][2],primaries=0,operation[6];
 if(api->read(at,operation,sizeof operation)||api->read(at+0x38,pairs,sizeof pairs))return 0;
 for(unsigned i=0;i<32;i++){
  float weight=0;memcpy(&weight,&pairs[i][1],4);if(!pairs[i][0]||!(weight>0))continue;
  for(unsigned j=0;j<MISSION_ROWS;j++){
   uintptr_t row=game+MISSION_TABLE+j*MISSION_STRIDE;uint32_t id=0;uint8_t kind=0;
   if(api->read(row,&id,4))return 0;
   if(id!=pairs[i][0])continue;
   if(api->read(row+0x34,&kind,1))return 0;
   if(kind==1){
    uint32_t bounds[3];uint8_t enabled=0;
    if(api->read(row+8,bounds,sizeof bounds)||api->read(row+4,&enabled,1))return 0;
    if(!enabled||(bounds[0]&&bounds[0]!=operation[2])||bounds[1]>operation[4]||bounds[2]<operation[3])break;
    primaries++;if(!row_layout_blocked(j))return 0;
   }
   break;
  }
 }
 return primaries>0;
}
static int operation_layout_blocked(uint32_t index){
 static struct {uint64_t revision;ULONGLONG until;int blocked;} cache[OPERATION_ROWS];
 if(index>=OPERATION_ROWS||!has_map_claims())return 0;
 ULONGLONG now=GetTickCount64();
 if(cache[index].revision!=generation_revision||now>=cache[index].until){
  cache[index].blocked=operation_layout_blocked_uncached(index);
  cache[index].revision=generation_revision;cache[index].until=now+1000;
 }
 return cache[index].blocked;
}
static int operation_title_commando(uintptr_t operation,uint32_t kind,uint32_t faction){
 /* 0x11F9430 reads the faction-specific family label at +0x10+(faction-2)*4.
    +0xC is the procedural operation name, not its mission-family name. */
 if(faction!=3||kind>=14)return 0;
 uint32_t key=0;api->read(game+0x32e98e0+kind*0xa8+0x14,&key,4);
 const char *label=key?HefContentLocalize(key):NULL;
 int commando=label&&skin_name_matches(label,"commando");
 static uint32_t reported;
 if(!(reported&(1u<<kind))){reported|=1u<<kind;api->log(content_owner,"Content Automaton operation kind=%u faction_label_key=%08x label=%s commando=%d",kind,key,label?label:"(unresolved)",commando);}
 if(commando)return 1;
 uint32_t pairs[32][2];if(api->read(operation+0x38,pairs,sizeof pairs))return 0;
 for(unsigned i=0;i<32;i++){
  float weight=0;memcpy(&weight,&pairs[i][1],4);if(!pairs[i][0]||!(weight>0))continue;
  for(unsigned j=0;j<MISSION_ROWS;j++){
   uintptr_t row=game+MISSION_TABLE+j*MISSION_STRIDE;uint32_t id=0,f=0,title=0;
   if(api->read(row,&id,4))return 0;
   if(id!=pairs[i][0])continue;
   if(api->read(row+8,&f,4)||f!=3||api->read(row+0x340,&title,4))break;
   const char *name=title?HefContentLocalize(title):NULL;
   int matches=name&&(skin_name_matches(name,"commando")||skin_name_matches(name,"acquire evidence")||skin_name_matches(name,"secure black box")||skin_name_matches(name,"extract intel"));
   static uint8_t mission_reported[MISSION_ROWS];
   if(!mission_reported[j]){mission_reported[j]=1;api->log(content_owner,"Content Automaton mission row=%u id=%08x title_key=%08x name=%s commando=%d",j,id,title,name?name:"(unresolved)",matches);}
   if(matches){uint32_t op_id=0;api->read(operation,&op_id,4);api->log(content_owner,"Content Commando mission match operation=%08x mission=%08x row=%u name=%s",op_id,id,j,name);return 1;}
   break;
  }
 }
 return 0;
}
static void release_operation_fallbacks(uint64_t owner);
#include "content_operation_visibility.inc"
static uint32_t operation_catalogue(HefOperationInfo *out,uint32_t capacity){
 if(!out||!capacity||capacity>OPERATION_ROWS||!game)return 0;
 uint32_t total=0;
 for(unsigned i=0;i<OPERATION_ROWS;i++){
  uint8_t head[0x38];uintptr_t at=game+OPERATION_TABLE+i*OPERATION_STRIDE;
  if(api->read(at,head,sizeof head))return 0;
  HefOperationInfo info={.row=i};
  memcpy(&info.id,head,4);memcpy(&info.faction,head+8,4);
  memcpy(&info.minimum_difficulty,head+12,4);memcpy(&info.maximum_difficulty,head+16,4);
  memcpy(&info.kind,head+0x14,4);memcpy(&info.icon,head+0x30,8);
  if(!info.id||!head[4]||!info.minimum_difficulty||info.maximum_difficulty<info.minimum_difficulty)continue;
  info.flags=operation_flags(at,info.faction,info.minimum_difficulty,info.maximum_difficulty);
  if(operation_title_commando(at,info.kind,info.faction))info.flags|=HEF_OPERATION_COMMANDO;
  static uint32_t logged;
  if(content_debug&&info.faction==3&&!(logged&(1u<<i))){
   logged|=1u<<i;
   api->log(content_owner,"Content Automaton template row=%u id=%08x kind=%u flags=%u icon=%016llx",i,info.id,info.kind,info.flags,(unsigned long long)info.icon);
  }
  if(total<capacity)out[total]=info;
  total++;
 }
 return total;
}
static uint32_t filter_operations(uint32_t *rows,uint32_t count,uint32_t difficulty,uint32_t kind,uint32_t faction){
 if(!rows||!count||count>OPERATION_ROWS)return count;
 uint32_t source[OPERATION_ROWS],kept[OPERATION_ROWS],n=0;
 if(api->read((uintptr_t)rows,source,count*4))return count;
 for(unsigned i=0;i<count;i++){
  uint32_t id=0;
  if(source[i]>=OPERATION_ROWS||api->read(game+OPERATION_TABLE+source[i]*OPERATION_STRIDE,&id,4))return count;
  if(!operation_generation_hidden(id)&&(!operation_layout_blocked(source[i])||any_live(id)))kept[n++]=source[i];
 }
 if(n==count)return count;
 if(content_debug&&operation_reports++<64)api->log(content_owner,
  "Content operation filter faction=%u difficulty=%u kind=%u native=%u allowed=%u empty_category=%d",
  faction,difficulty,kind,count,n,n==0);
 if(n&&api->write((uintptr_t)rows,kept,n*4))return count;
 return n;
}
#include "content_operation_fallbacks.inc"
#include "content_operation_cache.inc"
static uint32_t operation_candidates(uint64_t a,uint32_t b,uint32_t c,uint32_t difficulty,uint32_t kind,uint32_t faction,uint64_t g,uint32_t *rows){
 uint32_t count=operations_next(a,b,c,difficulty,kind,faction,g,rows);
 if(empty_city_pool)return 0;
 if(requested_row_plus_one){
  if(rows&&count<=OPERATION_ROWS)for(unsigned i=0;i<count;i++)if(rows[i]==requested_row_plus_one-1){rows[0]=rows[i];return 1;}
  return 0;
 }
 return apply_operation_fallbacks(a,b,c,difficulty,kind,faction,g,rows,count);
}
