
static int operation_index(uint32_t id){
 for(unsigned i=0;i<OPERATION_ROWS;i++){
  uint32_t found=0;if(api->read(game+OPERATION_TABLE+i*OPERATION_STRIDE,&found,4))return -1;
  if(found==id)return (int)i;
 }
 return -1;
}
static int set_operation_fallbacks(uint64_t owner,uint32_t source,const uint32_t *targets,uint32_t count){
 if(!missions_ready||!owner||!source||count>8||(count&&!targets))return 0;
 int from=operation_index(source);uint32_t faction=0;
 if(from<0||api->read(game+OPERATION_TABLE+from*OPERATION_STRIDE+8,&faction,4))return 0;
 for(unsigned i=0;i<count;i++){
  if(!targets[i]||targets[i]==source)return 0;
  for(unsigned j=0;j<i;j++)if(targets[j]==targets[i])return 0;
  int to=operation_index(targets[i]);uint32_t target_faction=0;
  if(to<0||api->read(game+OPERATION_TABLE+to*OPERATION_STRIDE+8,&target_faction,4)||target_faction!=faction)return 0;
 }
 unsigned at=cfg.n_operation_fallbacks;
 for(unsigned i=0;i<cfg.n_operation_fallbacks;i++){
  if(!cfg.operation_fallbacks[i].owner&&at==cfg.n_operation_fallbacks)at=i;
  if(cfg.operation_fallbacks[i].owner==owner&&cfg.operation_fallbacks[i].source==source){at=i;break;}
 }
 if(!count){if(at<cfg.n_operation_fallbacks&&cfg.operation_fallbacks[at].owner==owner)memset(&cfg.operation_fallbacks[at],0,sizeof cfg.operation_fallbacks[at]);generation_revision++;return 1;}
 if(at==cfg.n_operation_fallbacks&&!APPEND(&cfg,operation_fallbacks))return 0;
 OperationFallback value={.owner=owner,.source=source,.count=count};memcpy(value.targets,targets,count*4);
 cfg.operation_fallbacks[at]=value;generation_revision++;return 1;
}
static void release_operation_fallbacks(uint64_t owner){
 for(unsigned i=0;i<cfg.n_operation_fallbacks;i++)if(cfg.operation_fallbacks[i].owner==owner)memset(&cfg.operation_fallbacks[i],0,sizeof cfg.operation_fallbacks[i]);
}
static int has_operation_fallback(uint32_t source){
 for(unsigned i=0;i<cfg.n_operation_fallbacks;i++)if(cfg.operation_fallbacks[i].owner&&cfg.operation_fallbacks[i].source==source)return 1;
 return 0;
}
static uint32_t apply_operation_fallbacks(uint64_t a,uint32_t b,uint32_t c,uint32_t difficulty,uint32_t kind,uint32_t faction,uint64_t g,uint32_t *rows,uint32_t count){
 if(!rows||!count||count>OPERATION_ROWS)return count;
 uint32_t original[OPERATION_ROWS],out[OPERATION_ROWS],n=0;
 if(api->read((uintptr_t)rows,original,count*4))return count;
 for(unsigned i=0;i<count;i++){
  uint32_t id=0;
  if(original[i]>=OPERATION_ROWS||api->read(game+OPERATION_TABLE+original[i]*OPERATION_STRIDE,&id,4))return count;
  uint32_t selected=original[i];int configured=has_operation_fallback(id),found=!configured;
  if(configured){
   uint64_t previous=0;
   for(unsigned pass=0;pass<cfg.n_operation_fallbacks&&!found;pass++){
    OperationFallback *policy=NULL;
    for(unsigned j=0;j<cfg.n_operation_fallbacks;j++){
     OperationFallback *p=&cfg.operation_fallbacks[j];
     if(p->owner>previous&&p->source==id&&(!policy||p->owner<policy->owner))policy=p;
    }
    if(!policy)break;previous=policy->owner;
    for(unsigned j=0;j<policy->count&&!found;j++){
     int to=operation_index(policy->targets[j]);uint32_t target_kind=0;
     if(to<0||hidden(11,policy->targets[j])||has_operation_fallback(policy->targets[j])||operation_layout_blocked((uint32_t)to))continue;
     if(api->read(game+OPERATION_TABLE+to*OPERATION_STRIDE+0x14,&target_kind,4))continue;
     uint32_t native[OPERATION_ROWS];
     uint32_t valid=operations_next(a,b,c,difficulty,target_kind,faction,g,native);
     if(valid>OPERATION_ROWS)continue;
     for(unsigned k=0;k<valid;k++)if(native[k]==(uint32_t)to){selected=(uint32_t)to;found=1;break;}
    }
   }
   static unsigned reports;static uint64_t revision;
   if(revision!=generation_revision){revision=generation_revision;reports=0;}
   if((content_debug||!found)&&reports++<64)api->log(content_owner,"Content operation replacement source=%08x source_row=%u target_row=%u faction=%u difficulty=%u valid=%d",id,original[i],found?selected:UINT32_MAX,faction,difficulty,found);
  }
  if(!found)continue; /* no validated replacement: omit the category */
  int duplicate=0;for(unsigned j=0;j<n;j++)duplicate|=out[j]==selected;
  if(!duplicate&&n<OPERATION_ROWS)out[n++]=selected;
 }
 if(n&&api->write((uintptr_t)rows,out,n*4))return count;
 return filter_operations(rows,n,difficulty,kind,faction);
}
