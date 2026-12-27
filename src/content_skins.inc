
/* Weapon UI handoff list = customize frame +8. Its count is +0x34,
   entries +0x38, each 24 bytes with an item pointer. Item id +8,
   offered slot list +0x30/count +0x38. Paint is slot 3. */
static uint32_t observed_weapon_paint,observed_vehicle_paint;
static int paint_item(uintptr_t item,uint32_t *id){
 uintptr_t slots=0;uint32_t count=0,slot=0;
 return item&&!api->read(item+8,id,4)&&*id&&
 !api->read(item+0x30,&slots,8)&&slots&&!api->read(item+0x38,&count,4)&&count&&count<=10&&
 !api->read(slots,&slot,4)&&slot==3;
}
/* 25480438: 14938DB initializes frame+3C from the allocated item count.
   1493F99 passes the number of populated rows to the final sort. These can
   differ. Only inspect the sorted prefix, before ClShadow or UI handoff. */
static void paint_sorted(void *entries,size_t count,size_t width,uintptr_t compare){
 if(!entries||width!=24||!count||count>127||compare!=game+0x1493700)return;
 uintptr_t frame=(uintptr_t)entries-0x40,block=0;
 uint32_t declared=0,allocated=0;
 if(api->read(frame+0x3c,&declared,4)||declared<count||declared>127)return;
 if(declared!=count){
  if(api->read(frame+0x8e8d08,&allocated,4)||allocated!=declared||
     api->read(frame+0x8e8d00,&block,8)||!block){
   api->log(content_owner,"Content weapon paint inconsistent frame sorted=%u declared=%u allocated=%u",(unsigned)count,declared,allocated);
   return;
  }
 }
 uint8_t original[127*24],rows[127*24]={0};
 if(api->read((uintptr_t)entries,original,count*24))return;
 uint32_t weapon_id=0;
 if(att_count&&!api->read(frame+16,&weapon_id,4)){
  AttachmentConfig *config=att_find(weapon_id);
  if(config){att_cards(frame,original,(unsigned)count,declared,config);return;}
 }
 uint32_t shown=0,paints=0;
 for(unsigned i=0;i<count;i++){
  uintptr_t item=0;uint32_t id=0;
  memcpy(&item,original+i*24,8);
  if(block&&item&&(item<block||item-block>=allocated*0x58u||(item-block)%0x58u)){
   api->log(content_owner,"Content weapon paint row outside current item block, skipped build at row=%u",i);
   return;
  }
  if(paint_item(item,&id)){
   if(!observed_weapon_paint)observed_weapon_paint=id;
   paints++;
   if(hidden(HEF_CONTENT_WEAPON_SKIN,id))continue;
  }
  memcpy(rows+shown++*24,original+i*24,24);
 }
 if(shown<count){
  if(api->write((uintptr_t)entries,rows,count*24))return;
  if(api->write(frame+0x3c,&shown,4)){
   api->write((uintptr_t)entries,original,count*24);return;
  }
 }
 static unsigned reports;
 if(content_debug&&reports++<64)api->log(content_owner,"Content weapon paint declared=%u sorted=%u paints=%u removed=%u",declared,(unsigned)count,paints,(unsigned)count-shown);
}

/* Vehicle collection records retain canonical identity; only the UI-facing
   24-row skin array is filtered. Each skin's identity is at +8. */
typedef struct {uintptr_t source;uint8_t header[0x38],rows[24*64];} SkinView;
static SkinView skin_views[16];
static unsigned skin_next;
static int skin_observing=1;
static SkinView* skin_view(uintptr_t collection){
 uint32_t count=0;uintptr_t skins=0;
 if(!collection||api->read(collection+0x30,&count,4)||count>24||
    api->read(collection+0x28,&skins,8)||(!skins&&count))return NULL;
 SkinView *view=NULL;
 for(unsigned i=0;i<16;i++)if(skin_views[i].source==collection){view=&skin_views[i];break;}
 if(!view){view=&skin_views[skin_next++%16];view->source=collection;}
 if(api->read(collection,view->header,sizeof view->header))return NULL;
 uint32_t shown=0;
 for(unsigned i=0;i<count;i++){
  uint8_t row[64];uint32_t id=0;uint64_t path=0;
  if(api->read(skins+i*64,row,64))return NULL;
  memcpy(&id,row+8,4);memcpy(&path,row+0x10,8);
  if(skin_observing&&id&&path&&!observed_vehicle_paint){observed_vehicle_paint=id;api->log(content_owner,"Content skin test vehicle paint=%08x collection=%p",id,(void*)collection);}
  if(id&&path&&hidden(HEF_CONTENT_VEHICLE_SKIN,id))continue;
  memcpy(view->rows+shown++*64,row,64);
 }
 uintptr_t rows=(uintptr_t)view->rows;
 memcpy(view->header+0x28,&rows,8);memcpy(view->header+0x30,&shown,4);
 return view;
}
static void (*vehicle_ui_next)(void*,void*,uint32_t,uint32_t);
static void vehicle_ui(void*ui,void*collection,uint32_t selected,uint32_t flags){
 SkinView *view=skin_view((uintptr_t)collection);
 vehicle_ui_next(ui,view?view->header:collection,selected,flags);
}
static void (*hangar_next)(void*,void*);
static void hangar(void*a,void*b){
 /* MVVM builder resolves the collection from the table itself. Retain
    original records and restore their arrays immediately after the build. */
 struct {uintptr_t row,skins;uint32_t count;} saved[12];
 unsigned used=0;uint32_t count=0,category=0,collection_id=UINT32_MAX;
 if(!api->read((uintptr_t)a+0x98,&category,4)&&category<32)
  api->read(game+0x32f3908+category*4,&collection_id,4);
 if(!api->read(game+0x348e3f8,&count,4)&&count<=12)
  for(unsigned i=0;i<count;i++){
   uintptr_t row=0,skins=0;uint32_t n=0;
   if(api->read(game+0x37c8180+i*8,&row,8)||!row||
      api->read(row+0x28,&skins,8)||api->read(row+0x30,&n,4))continue;
   uint32_t id=UINT32_MAX;api->read(row+8,&id,4);
   skin_observing=id==collection_id;
   SkinView *view=skin_view(row);skin_observing=1;if(!view)continue;
   saved[used].row=row;saved[used].skins=skins;saved[used++].count=n;
   api->write(row+0x28,view->header+0x28,8);
   api->write(row+0x30,view->header+0x30,4);
  }
 hangar_next(a,b);
 while(used--){
  api->write(saved[used].row+0x28,&saved[used].skins,8);
  api->write(saved[used].row+0x30,&saved[used].count,4);
 }
}
static int skin_test_targets(uint32_t out[2]){
 if(!out)return 0;out[0]=observed_weapon_paint;out[1]=observed_vehicle_paint;return 1;
}

static int skin_name_matches(const char *name,const char *fragment){
 if(!name||!fragment||!fragment[0])return 0;
 /* Native display names may contain spaces or hyphens absent in debug names. */
 char normalized[192],wanted[96];unsigned n=0,m=0;
 for(unsigned i=0;name[i]&&i<512&&n<191;i++){
  unsigned char c=(unsigned char)name[i];
  if(c>='A'&&c<='Z')c+=32;
  if((c>='a'&&c<='z')||(c>='0'&&c<='9'))normalized[n++]=(char)c;
 }
 normalized[n]=0;
 for(unsigned i=0;fragment[i]&&i<128&&m<95;i++){
  unsigned char c=(unsigned char)fragment[i];
  if(c>='A'&&c<='Z')c+=32;
  if((c>='a'&&c<='z')||(c>='0'&&c<='9'))wanted[m++]=(char)c;
 }
 wanted[m]=0;return m&&strstr(normalized,wanted)!=NULL;
}
static int debug_name_matches(uintptr_t row,const char *fragment){
 uintptr_t p=0;char text[192];
 if(api->read(row,&p,8)||!p)return 0;
 for(unsigned i=0;i<sizeof text;i++){
  if(api->read(p+i,text+i,1))return 0;
  if(!text[i])return skin_name_matches(text,fragment);
 }
 return 0;
}
static int skin_label_matches(uintptr_t row,uint32_t offset,const char *name){
 uint32_t key=0;
 if(!api->read(row+offset,&key,4)&&key&&skin_name_matches(HefContentLocalize(key),name))return 1;
 return 0;
}
static void skin_match_add(uint32_t id,uint32_t *out,uint32_t capacity,uint32_t *count){
 if(!id)return;
 for(unsigned i=0;i<*count&&i<capacity;i++)if(out[i]==id)return;
 if(*count<capacity)out[*count]=id;(*count)++;
}
/* The SDK pattern documentation identifies 0xD1D0318D as Pelican Forest
   Camo. Collection membership identifies the family without a debug-name guess. */
static int skin_collection_has(uintptr_t row,uint32_t wanted){
 uintptr_t skins=0;uint32_t count=0;
 if(api->read(row+0x28,&skins,8)||!skins||api->read(row+0x30,&count,4)||count>24)return 0;
 for(unsigned i=0;i<count;i++){
  uint32_t id=0;if(!api->read(skins+i*64+8,&id,4)&&id==wanted)return 1;
 }
 return 0;
}
static int skin_collection_matches(uintptr_t row,const char *name){
 if(!name||!name[0])return 1;
 if(skin_name_matches(name,"Pelican")||skin_name_matches(name,"Shuttle")||skin_name_matches(name,"Dropship"))
  return skin_collection_has(row,0xD1D0318Du);
 return debug_name_matches(row,name);
}
static uint32_t find_skins(uint32_t kind,const char *name,const char *collection,uint32_t *out,uint32_t capacity){
 if((kind!=7&&kind!=8)||!name||!name[0]||!out||!capacity||capacity>256||!game)return 0;
 uint32_t count=0,total=0;
 if(kind==HEF_CONTENT_WEAPON_SKIN){
  if(api->read(game+0x348da98,&count,4)||count>32)return 0;
  for(unsigned k=0;k<count;k++){
   uintptr_t block=0,items=0;uint32_t n=0;
   if(api->read(game+0x37c5b50+k*8,&block,8)||!block||api->read(block,&items,8)||
      api->read(block+8,&n,4)||n>8192||(!items&&n))continue;
   for(unsigned i=0;i<n;i++){
    uintptr_t row=items+i*0x58;uint32_t id=0;
    if(!paint_item(row,&id))continue;
    if(skin_label_matches(row,0x10,name)||skin_label_matches(row,0x0c,name))
     skin_match_add(id,out,capacity,&total);
   }
  }
 }else{
  if(api->read(game+0x348e3f8,&count,4)||count>12)return 0;
  for(unsigned k=0;k<count;k++){
   uintptr_t row=0,skins=0;uint32_t n=0;
   if(api->read(game+0x37c8180+k*8,&row,8)||!row||
      !skin_collection_matches(row,collection)||
      api->read(row+0x28,&skins,8)||api->read(row+0x30,&n,4)||n>24||(!skins&&n))continue;
   for(unsigned i=0;i<n;i++){
    uintptr_t skin=skins+i*64;uint32_t id=0;uint64_t path=0;
    if(api->read(skin+8,&id,4)||api->read(skin+0x10,&path,8)||!id||!path)continue;
    if(skin_label_matches(skin,0x18,name)||debug_name_matches(skin,name)){
     skin_match_add(id,out,capacity,&total);
     api->log(content_owner,"Content named vehicle paint match id=%08x name=%s",id,name);
    }
   }
  }
 }
 return total;
}
static void install_skins(void){
 int vehicle=api->hook(content_owner,game+0x19e4ef0,(void*)vehicle_ui,(void**)&vehicle_ui_next)==0;
 int mvvm=api->hook(content_owner,game+0x14dc620,(void*)hangar,(void**)&hangar_next)==0;
 api->log(content_owner,"Content skin presentation hooks weapon=pre-UI-sort vehicle=%d hangar=%d",vehicle,mvvm);
}
