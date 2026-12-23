
static int set_layout_fallbacks(uint64_t owner,uint32_t source,const uint32_t *choices,uint32_t count){
 if(!missions_ready||!owner||!source||source>255||count>8||(count&&!choices))return 0;
 for(unsigned i=0;i<count;i++){
  if(!choices[i]||choices[i]>255||choices[i]==source)return 0;
  for(unsigned j=0;j<i;j++)if(choices[j]==choices[i])return 0;
 }
 unsigned at=cfg.n_layout_fallbacks;
 for(unsigned i=0;i<cfg.n_layout_fallbacks;i++){
  if(!cfg.layout_fallbacks[i].owner&&at==cfg.n_layout_fallbacks)at=i;
  if(cfg.layout_fallbacks[i].owner==owner&&cfg.layout_fallbacks[i].source==source){at=i;break;}
 }
 if(!count){if(at<cfg.n_layout_fallbacks&&cfg.layout_fallbacks[at].owner==owner)memset(&cfg.layout_fallbacks[at],0,sizeof cfg.layout_fallbacks[at]);generation_revision++;return 1;}
 if(at==cfg.n_layout_fallbacks&&!APPEND(&cfg,layout_fallbacks))return 0;
 LayoutFallback value={.owner=owner,.source=source,.count=count};memcpy(value.choices,choices,count*4);
 cfg.layout_fallbacks[at]=value;generation_revision++;map_reports=mission_reports=operation_reports=0;return 1;
}
/* Native objective definitions contain 8 layout classes at +0x98. A zero
   first byte means unrestricted. For a broadened row, every positively
   weighted main/step objective must permit the fallback class. This is
   deliberately conservative: optional objectives keep native layout gating. */
static int row_objectives_allow(uintptr_t row,uint8_t layout){
 uint32_t entries[32][6];unsigned required=0;
 if(api->read(row+0x40,entries,sizeof entries))return 0;
 for(unsigned i=0;i<32;i++){
  float weight=0;memcpy(&weight,&entries[i][1],4);
  if(!entries[i][0]||!(weight>0)||entries[i][3]>1)continue;
  int found=0;
  for(unsigned j=0;j<153;j++){
   uintptr_t def=game+0x32ef870+j*0xa0;uint32_t id=0;
   if(api->read(def,&id,4))return 0;
   if(id!=entries[i][0])continue;
   uint8_t classes[8];if(api->read(def+0x98,classes,8))return 0;
   int permits=!classes[0];
   for(unsigned k=0;k<8&&classes[k];k++)permits|=classes[k]==layout;
   if(!permits)return 0;
   found=1;break;
  }
  if(!found)return 0;
  required++;
 }
 return required>0;
}
static int fallback_compatible(const uint8_t *input,uint32_t count,uint8_t target){
 if(!input||!count||count>255)return 0;
 uint8_t classes[255];if(api->read((uintptr_t)input,classes,count))return 0;
 if(!classes[0])return 1;
 for(unsigned i=0;i<count;i++)if(classes[i]==target)return 1;
 /* Layout-list pointers are shared by native rows. Without an exact row
    context, require all enabled rows using this list to support broadening. */
 unsigned matches=0;
 for(unsigned i=0;i<MISSION_ROWS;i++){
  uintptr_t row=game+MISSION_TABLE+i*MISSION_STRIDE,list=0;uint32_t n=0;uint8_t enabled=0;
  if(api->read(row+0x368,&list,8)||api->read(row+0x370,&n,4)||api->read(row+4,&enabled,1))return 0;
  if(!enabled||list!=(uintptr_t)input||n!=count)continue;
  if(!row_objectives_allow(row,target))return 0;
  matches++;
 }
 return matches>0;
}
static uint32_t fallback_layouts(const uint8_t *input,uint32_t count,uint8_t out[255]){
 uint8_t classes[255];if(!input||!count||count>255||api->read((uintptr_t)input,classes,count))return 0;
 uint64_t previous=0;uint32_t n=0;
 /* Stable owner order keeps independent consumers deterministic. */
 for(unsigned pass=0;pass<cfg.n_layout_fallbacks;pass++){
  uint64_t owner=UINT64_MAX;int found=0;
  for(unsigned i=0;i<cfg.n_layout_fallbacks;i++)if(cfg.layout_fallbacks[i].owner>previous&&cfg.layout_fallbacks[i].owner<=owner){owner=cfg.layout_fallbacks[i].owner;found=1;}
  if(!found)break;
  for(unsigned i=0;i<cfg.n_layout_fallbacks;i++){
   LayoutFallback *p=&cfg.layout_fallbacks[i];if(p->owner!=owner||!hidden(10,p->source))continue;
   int source=!classes[0];for(unsigned j=0;j<count;j++)source|=classes[j]==p->source;
   if(!source)continue;
   for(unsigned j=0;j<p->count;j++){
    uint8_t target=(uint8_t)p->choices[j];
    if(hidden(10,target)||!fallback_compatible(input,count,target))continue;
    int duplicate=0;for(unsigned k=0;k<n;k++)duplicate|=out[k]==target;
    if(!duplicate)out[n++]=target;
   }
  }
  previous=owner;
 }
 return n;
}
static uint32_t effective_layouts(const uint8_t *input,uint32_t count,uint8_t out[255]){
 uint32_t n=allowed_layouts(input,count,out);if(n)return n;
 return fallback_layouts(input,count,out);
}
