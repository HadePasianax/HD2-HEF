#include "hef_attachments.h"
typedef struct {uint64_t owner; HefAttachmentPlan plan; uint32_t off,defaults[10],added_slots[HEF_ATTACH_MAX];} AttachmentConfig;
static AttachmentConfig att_configs[128];
static unsigned att_count;
static AttachmentConfig *att_find(uint32_t id){
 for(unsigned i=0;i<att_count;i++)if(att_configs[i].plan.weapon==id)return &att_configs[i];
 return NULL;
}
static int att_slot(uintptr_t item,uint32_t *slot);
static int att_prepare(AttachmentConfig *next,uint32_t pairs[20],const uint32_t slots[10]){
 const HefAttachmentPlan *p=&next->plan;
 unsigned supported=0,managed=0;
 for(unsigned i=0;i<10;i++)if(slots[i]<10)supported|=1u<<slots[i];
 if(next->defaults[0]||next->defaults[3])return 0;
 for(unsigned i=0;i<p->count;i++){
  unsigned s=next->added_slots[i];
  if(!s||s>=10||s==3||!next->defaults[s]||!(p->slots&supported&(1u<<s)))return 0;
  if(p->added[i]==next->defaults[s])managed|=1u<<s;
 }
 for(unsigned s=1;s<10;s++)if(next->defaults[s]){
  if(!(managed&(1u<<s)))return 0;
  unsigned pos=0,empty=20;
  for(;pos<20;pos+=2){
   if(pairs[pos]==s)break;
   if(!pairs[pos]&&empty==20)empty=pos;
  }
  if(pos==20)pos=empty;
  if(pos==20)return 0;
  pairs[pos]=s;pairs[pos+1]=next->defaults[s];
 }
 return 1;
}
static int att_configure_slots(uint64_t owner,const HefAttachmentPlan *p,const uint32_t defaults[10]){
 if(!owner||!p||!defaults||p->size!=sizeof *p||!p->weapon||
    (p->default_optic&&p->default_optic!=defaults[2])||
    p->slots&~0x3feu||!p->count||p->count>HEF_ATTACH_MAX||
    p->excluded_count>HEF_ATTACH_MAX||!api->weapon_entity||!api->component_record)return 0;
 AttachmentConfig next={.owner=owner,.plan=*p};
 memcpy(next.defaults,defaults,sizeof next.defaults);
 AttachmentConfig *cfg=att_find(p->weapon);
 if(cfg&&(cfg->owner!=owner||memcmp(p,&cfg->plan,sizeof *p)||memcmp(defaults,cfg->defaults,sizeof next.defaults)))return 0;
 if(!cfg&&att_count>=128)return 0;
 uint64_t entity=api->weapon_entity(p->weapon);
 if(!entity)return 0;
 HfFn_AttachmentItemById lookup=hf_fn_AttachmentItemById(content_owner);
 if(!lookup)return 0;
 for(unsigned i=0;i<p->count;i++){
  uint32_t id=p->added[i];
  if(!id||!att_slot((uintptr_t)lookup(id),&next.added_slots[i]))return 0;
  for(unsigned j=0;j<i;j++)if(p->added[j]==id)return 0;
 }
 uint32_t stride=0,pairs[20],slots[10];
 uintptr_t record=api->component_record("WeaponCustomizationComponentData",entity,&stride);
 if(!record||stride!=sizeof(HfWeaponCustomization)||api->read(record,pairs,80)||api->read(record+80,slots,40))return 0;
 if(!att_prepare(&next,pairs,slots)||api->write(record,pairs,sizeof pairs))return 0;
 if(cfg)next.off=cfg->off;
 else cfg=&att_configs[att_count++];
 *cfg=next;
 api->log(content_owner,"Attachments configured weapon=%08x added=%u slots=%x",p->weapon,p->count,p->slots);
 for(unsigned i=0;i<p->count;i++){
  unsigned s=next.added_slots[i];
  api->log(content_owner,"Attachments item=%08x slot=%u default=%08x",p->added[i],s,defaults[s]);
 }
 return 1;
}
static int att_configure(uint64_t owner,const HefAttachmentPlan *p){
 if(!p||p->size!=sizeof *p||!p->default_optic)return 0;
 uint32_t defaults[10]={[2]=p->default_optic};
 return att_configure_slots(owner,p,defaults);
}
static int att_available(uint64_t owner,uint32_t weapon,uint32_t id,int enabled){
 AttachmentConfig *cfg=att_find(weapon);
 if(!cfg||cfg->owner!=owner)return 0;
 for(unsigned i=0;i<cfg->plan.count;i++)if(id==cfg->plan.added[i]){
  if(id==cfg->defaults[cfg->added_slots[i]])return 0;
  if(enabled)cfg->off&=~(1u<<i);else cfg->off|=1u<<i;
  return 1;
 }
 return 0;
}
static const HefAttachmentApi attachments={sizeof attachments,HEF_ATTACH_ABI,att_configure,att_available,att_configure_slots};
static const HefAttachmentApi attachments_v1={offsetof(HefAttachmentApi,configure_slots),1,att_configure,att_available,NULL};
HF_MOD_EXPORT const HefAttachmentApi *hef_get_attachment_api(uint32_t abi){
 if(!hooks_ready||!sort_next)return NULL;
 return abi==HEF_ATTACH_ABI?&attachments:abi==1?&attachments_v1:NULL;
}
static int att_slot(uintptr_t item,uint32_t *slot){
 uintptr_t list=0;uint32_t n=0;
 return item&&!api->read(item+48,&list,8)&&list&&!api->read(item+56,&n,4)&&n&&n<=10&&
  !api->read(list,slot,4)&&*slot&&*slot<10;
}
static int att_denied(const AttachmentConfig *c,unsigned slot,uint32_t id){
 unsigned mask=c->off;
 for(unsigned i=0;i<c->plan.count;i++)
  if((mask&(1u<<i))&&c->added_slots[i]==slot&&c->plan.added[i]==id)return 1;
 return 0;
}
static int att_repair(AttachmentConfig *c,uintptr_t record){
 uint32_t header[3],old;
 if(api->read(record,header,12)||header[0]!=c->plan.weapon||header[2]>=3)return 0;
 int changed=0;
 for(unsigned s=1;s<10;s++)if(c->defaults[s]){
  uintptr_t pick=record+12+40*header[2]+4*s;
  if(api->read(pick,&old,4)||!att_denied(c,s,old))continue;
  int err=api->write(pick,&c->defaults[s],4);
  api->log(content_owner,"Attachments fallback weapon=%08x config=%u slot=%u from=%08x default=%08x err=%d",
           header[0],header[2]+1,s,old,c->defaults[s],err);
  changed|=!err;
 }
 return changed;
}
static void att_tick(void){
 static ULONGLONG next;
 if(!att_count||!api->global||inside_push)return;
 ULONGLONG now=GetTickCount64();
 if(now<next)return;
 next=now+500;
 unsigned j=0;
 while(j<att_count&&!att_configs[j].off)j++;
 if(j==att_count)return;
 uintptr_t prog=(uintptr_t)hf_global_Progression(content_owner);
 if(!prog)return;
 HfProfile *profile=hf_global_Profile(content_owner);
 HfFn_PushArmoryLoadout push=hf_fn_PushArmoryLoadout(content_owner);
 uint32_t weapons[2];
 if(!profile||!push||api->read((uintptr_t)&profile->primary,weapons,8))return;
 int changed=0,equipped=0;
 for(unsigned i=0;i<512;i++){
  uintptr_t record=prog+0x178a4ec+0x94*i;
  uint32_t weapon;
  if(api->read(record,&weapon,4))break;
  AttachmentConfig *c=weapon?att_find(weapon):NULL;
  if(c&&att_repair(c,record)){
   changed=1;equipped|=weapon==weapons[0]||weapon==weapons[1];
  }
 }
 if(changed){
  uint8_t dirty=1;
  int err=api->write((uintptr_t)profile+0x3c,&dirty,1);
  if(equipped&&!err){inside_push=1;push();inside_push=0;}
  api->log(content_owner,"Attachments fallback dirty_err=%d push=%d",err,equipped&&!err);
 }
}
/* Reuse only entries owned by this build of the native picker. Its item
   block contains catalogue children that had no matching mastery card. */
static void att_cards(uintptr_t frame,uint8_t *source,unsigned count,unsigned declared,AttachmentConfig *cfg){
 const HefAttachmentPlan *p=&cfg->plan;
 uintptr_t block=0,extra[HEF_ATTACH_MAX]={0};
 uint32_t capacity=0,picks[10];
 if(api->read(frame+0x8e8d00,&block,8)||!block||api->read(frame+0x8e8d08,&capacity,4)||
    capacity<count||capacity>1088||api->read(frame+20,picks,40))return;
 for(unsigned i=0;i<capacity;i++){
  uintptr_t ptr=block+88*i;uint32_t id=0;
  if(api->read(ptr+8,&id,4))return;
  for(unsigned k=0;k<p->count;k++)if(id==p->added[k])extra[k]=ptr;
 }
 int reset=0;
 for(unsigned s=1;s<10;s++)if(cfg->defaults[s]&&att_denied(cfg,s,picks[s])){
  picks[s]=cfg->defaults[s];reset=1;
 }
 uint8_t out[64*24]={0};unsigned n=0,inserted=0;
 if(count>64||declared>64)return;
 for(unsigned i=0;i<count;i++){
  uint8_t *row=source+24*i;uintptr_t ptr=0;uint32_t id,slot;
  memcpy(&ptr,row,8);
  if(ptr<block||ptr-block>=88*capacity||(ptr-block)%88||!att_slot(ptr,&slot)||api->read(ptr+8,&id,4))return;
  if(!(p->slots&(1u<<slot))||(slot==3&&hidden(HEF_CONTENT_WEAPON_SKIN,id)))continue;
  int skip=0;
  if(slot==2){
   uint64_t path=0;if(api->read(ptr+32,&path,8))return;
   for(unsigned j=0;j<p->excluded_count;j++)skip|=path==p->excluded_paths[j];
  }
  for(unsigned j=0;j<p->count;j++)skip|=id==p->added[j];
  if(!skip)memcpy(out+24*n++,row,24);
 }
 for(unsigned k=0;k<p->count;k++){
  uint32_t slot=0;
  if(!extra[k]||!att_slot(extra[k],&slot)||slot!=cfg->added_slots[k]){
   api->log(content_owner,"Attachments missing catalogue child weapon=%08x item=%08x block=%u",p->weapon,p->added[k],capacity);return;
  }
  if(cfg->off&(1u<<k))continue;
  if(n>=64||n>=capacity)return;
  uint8_t *row=out+24*n++;
  memcpy(row,&extra[k],8);row[9]=1;
  row[8]=picks[slot]==p->added[k];
  inserted++;
 }
 unsigned size=(n>declared?n:declared)*24;
 uint8_t backup[64*24];
 if(api->read(frame+64,backup,size)||api->write(frame+64,out,size))return;
 if(api->write(frame+60,&n,4)){api->write(frame+64,backup,size);return;}
 if(reset&&api->write(frame+20,picks,sizeof picks)){
  api->write(frame+64,backup,size);api->write(frame+60,&declared,4);return;
 }
 api->log(content_owner,"Attachments list weapon=%08x native=%u allocated=%u shown=%u added=%u grip=%08x optic=%08x muzzle=%08x mag=%08x",p->weapon,count,capacity,n,inserted,picks[1],picks[2],picks[4],picks[5]);
}
