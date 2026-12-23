/* Build 25480438. The weapon picker sorts eligible pairs of (row, ordinal)
   at 18D79E2, then emits one card per pair at 18D7C1E. Keys can be
   customization IDs, so resolve by ordinal in the sorted stream, not key.
   Only the menu's temporary pairs may move. No registry or ownership writes. */
typedef struct {uintptr_t row;uint32_t ordinal,pad;} WeaponPair;
typedef struct {
 void *list;
 uint32_t type,ids[256];
 unsigned count,seen,skipped;
} WeaponCards;
static _Thread_local WeaponCards *weapon_cards;
static void (*weapon_builder_next)(void *,uint32_t);
static void weapon_sorted(void *data,size_t n,size_t width,uintptr_t comparator){
 WeaponCards *w=weapon_cards;
 if(!w||!data||width!=sizeof(WeaponPair)||comparator!=game+0x18d72d0||!n||n>256)return;
 WeaponPair *pairs=data;
 for(unsigned i=0;i<n;i++){
  uint32_t type=0;
  if(!pairs[i].row||api->read(pairs[i].row,&w->ids[i],4)||
     api->read(pairs[i].row+16,&type,4)||type!=w->type)return;
 }
 w->count=(unsigned)n;
 for(unsigned j=0;j<cfg.n_replacements;j++){
  Replacement r=cfg.replacements[j];if(!r.owner||hidden(1,r.variant))continue;
  unsigned a=w->count,b=w->count;
  for(unsigned i=0;i<n;i++){
   if(w->ids[i]==r.base)a=i;
   if(w->ids[i]==r.variant)b=i;
  }
  if(a<n&&b<n&&a!=b){
   WeaponPair temp=pairs[a];pairs[a]=pairs[b];pairs[b]=temp;
   w->ids[a]=r.variant;w->ids[b]=r.base;
  }
 }
}
static int skip_weapon_card(void *list){
 WeaponCards *w=weapon_cards;
 if(!w||w->list!=list||w->seen>=w->count)return 0;
 uint32_t id=w->ids[w->seen++];
 unsigned index=w->type==1?0:w->type-2;
 if(id==protected_primary||(id==equipped_items[index]&&remote_weapon(id)))return 0;
 if(!hidden(1,id)){
  int replaced=0;
  for(unsigned j=0;j<cfg.n_replacements;j++)if(cfg.replacements[j].owner&&cfg.replacements[j].base==id)
   for(unsigned i=0;i<w->count;i++)if(w->ids[i]==cfg.replacements[j].variant&&!hidden(1,w->ids[i]))replaced=1;
  if(!replaced)return 0;
 }
 w->skipped++;return 1;
}
static void weapon_build(void *ui,uint32_t type){
 WeaponCards scope={.list=(uint8_t*)ui+0x6d0,.type=type};
 WeaponCards *prior=weapon_cards;
 weapon_cards=(type==1||type==3||type==4)?&scope:NULL;
 weapon_builder_next(ui,type);
 weapon_cards=prior;
 static unsigned reports;
 if(content_debug&&reports++<100)api->log(content_owner,"Content weapon cards type=%u eligible=%u seen=%u skipped=%u revision=%u",type,scope.count,scope.seen,scope.skipped,weapon_revision);
}
static int install_weapon_cards(void){
 static const uint8_t pin[]={0x48,0x89,0x4c,0x24,8,0x53,0x55,0x56,0x57,0x41,0x55,0x41,0x56,0x41,0x57};
 uint8_t code[sizeof pin];
 if(!sort_next||!card_next||api->read(game+0x18d7360,code,sizeof code)||memcmp(code,pin,sizeof pin))return 0;
 if(api->hook(content_owner,game+0x18d7360,(void*)weapon_build,(void**)&weapon_builder_next))return 0;
 api->log(content_owner,"Content weapon card filtering ready, native Armory registry retained");
 return 1;
}
