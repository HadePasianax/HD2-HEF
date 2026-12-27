#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>
#include "hellforge_mod.h"
#include "hef_attachments.h"
#define OWNER 0xe3a524ad6728ef01ull
static const HfApi *api;
static const HefAttachmentApi *service;
static HefAttachmentPlan plans[3];
static uint32_t defaults[10];
static int ready[3],pressed[4],enabled[4]={1,1,1,1};
static ULONGLONG retry;
static void reload_lab(HfMod *m,HfEvent e,void *user){
 ready[0]=ready[1]=ready[2]=0;retry=0;
}
static void tick(HfMod *m,float dt,void *user){
 if((!ready[0]||!ready[1]||!ready[2])&&GetTickCount64()>=retry){
  ULONGLONG now=GetTickCount64();

  retry=now+1000;
  if(!service){
   HMODULE modules[1024];DWORD n=0;
   if(!K32EnumProcessModules(GetCurrentProcess(),modules,sizeof modules,&n)||n>sizeof modules)return;
   for(unsigned i=0;i<n/sizeof(HMODULE);i++){
    HefGetAttachmentApi get=(HefGetAttachmentApi)(uintptr_t)GetProcAddress(modules[i],"hef_get_attachment_api");
    if(get){service=get(HEF_ATTACH_ABI);break;}
   }
   if(!service||service->size<sizeof *service){service=NULL;return;}
  }
  for(unsigned i=0;i<3;i++)if(!ready[i]){
   ready[i]=i==2?service->configure_slots(OWNER,&plans[i],defaults):service->configure(OWNER,&plans[i]);
   if(i==2&&!ready[i]){
    static int reported;
    if(!reported++){
     HfFn_AttachmentItemById find=hf_fn_AttachmentItemById(m);
     for(unsigned j=0;find&&j<plans[i].count;j++){
      uintptr_t item=(uintptr_t)find(plans[i].added[j]),list=0;
      uint32_t slot=0;
      if(item&&!api->read(item+48,&list,8)&&list)api->read(list,&slot,4);
      api->log(m,"AL-C pending index=%u item=%08x slot=%u",j,plans[i].added[j],slot);
     }
    }
   }
   if(ready[i])api->log(m,"Attachment Lab %c ready weapon=%08x",'A'+i,plans[i].weapon);
  }
 }
 static const unsigned keys[]={VK_F9,VK_F3,VK_F4,VK_F11};
 static const unsigned options[]={2,1,3,5};
 int mods=(GetAsyncKeyState(VK_CONTROL)&0x8000)&&(GetAsyncKeyState(VK_MENU)&0x8000);
 for(unsigned k=0;k<4;k++){
  unsigned i=k?2:1;
  int down=mods&&(GetAsyncKeyState(keys[k])&0x8000);
  if(down&&!pressed[k]&&ready[i]&&api->game_state(m)==HF_STATE_SHIP){
   uint32_t id=plans[i].added[options[k]];
   if(service->available(OWNER,plans[i].weapon,id,!enabled[k])){
    enabled[k]=!enabled[k];api->log(m,"Attachment Lab %c item=%08x available=%d, reopen customization",'A'+i,id,enabled[k]);
   }
  }
  pressed[k]=down;
 }
}
HF_MOD_EXPORT int hellforge_mod_init(const HfApi *a,HfMod *m){
 if(!a||a->version<20||a->size<sizeof *a||!a->add_weapon||!a->add_attachment||!a->copy_field)return 1;
 api=a;
 static const char *names[]={"hade/attlab/a10","hade/attlab/b10","hade/attlab/b2","hade/attlab/b4"};
 static const uint32_t bases[]={0x67E0A480u,0x322A9233u,0xE8C28B34u};
 for(unsigned i=0;i<2;i++){
  HfWeapon w={.size=sizeof w,.own_all=1,.base=i?HF_ITEM_PLAS101_PURIFIER:HF_ITEM_VG70_VARIABLE,
   .unit=i?"hade/attlab/purifier":"hade/attlab/variable",.designation=i?"AL-B":"AL-A",
   .name=i?"Attachment Lab B":"Attachment Lab A",.description="Optics and pattern selection test."};
  HefAttachmentPlan *p=&plans[i];p->size=sizeof *p;p->weapon=a->add_weapon(m,&w);
  if(!p->weapon||hf_copy(m,a->weapon_entity(p->weapon),i?HF_ENTITY_PLAS101_PURIFIER:HF_ENTITY_VG70_VARIABLE,Unit,unit))return 1;
  p->slots=HEF_SLOT_BIT(2)|HEF_SLOT_BIT(3);
  p->excluded_count=2;p->excluded_paths[0]=0x490C9E167B3AAF8Cull;p->excluded_paths[1]=0x2392CED793DD45C0ull;
  p->count=i?3:1;
  for(unsigned j=0;j<p->count;j++){
   HfAttachment def={.size=sizeof def,.base=bases[j],.name=names[i+j],.weapons=&p->weapon,.weapon_count=1};
   if(!(p->added[j]=a->add_attachment(m,&def)))return 1;
  }
  p->default_optic=p->added[0];
 }
 HfWeapon rifle={.size=sizeof rifle,.own_all=1,.base=HF_ITEM_AR23_LIBERATOR,
  .unit="hade/attlab/liberator",.designation="AL-C",.name="Attachment Lab C",
  .description="Underbarrel, muzzle and magazine selection test."};
 HefAttachmentPlan *c=&plans[2];
 c->size=sizeof *c;c->weapon=a->add_weapon(m,&rifle);
 if(!c->weapon||hf_copy(m,a->weapon_entity(c->weapon),HF_ENTITY_AR23_LIBERATOR,Unit,unit))return 1;
 c->slots=0x3fe;
 static const struct {uint32_t base;const char *name,*label;} items[]={
  {0xbf35eff8,"hade/attlab/angled","Lab Angled Grip"},
  {0xcd20c750,"hade/attlab/vertical","Lab Vertical Grip"},
  {0x08d287d1,"hade/attlab/muzzle_a","Lab Muzzle A"},
  {0x0c7d335e,"hade/attlab/muzzle_b","Lab Muzzle B"},
  {0x73ca1b5e,"hade/attlab/mag_a","Lab Magazine A"},
  {0xdf4f1322,"hade/attlab/drum","Lab Drum"}
 };
 for(unsigned j=0;j<sizeof items/sizeof *items;j++){
  HfAttachment def={.size=sizeof def,.base=items[j].base,.name=items[j].name,.name_text=items[j].label,
                    .weapons=&c->weapon,.weapon_count=1};
  if(!(c->added[j]=a->add_attachment(m,&def)))return 1;
  c->count++;
 }
 defaults[HEF_UNDERBARREL]=c->added[0];
 defaults[HEF_MUZZLE]=c->added[2];
 defaults[HEF_MAGAZINE]=c->added[4];
 a->log(m,"Attachment Lab registered A/B/C. Ctrl+Alt+F3/F4/F11 toggle C grip/muzzle/magazine, F9 toggles B optic.");
 return a->on(m,HF_EVENT_ENTITIES_READY,reload_lab,NULL)||hf_on_game_thread(m,tick,NULL);
}
