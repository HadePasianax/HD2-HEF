/* Game-thread-only. Local and projected tables have independent lifetimes. */
static ContentImage sync_local,sync_remote;
typedef struct {uint64_t owner;unsigned mode;} SyncPolicy;
static SyncPolicy *policies;static unsigned policy_count,policy_capacity;
static unsigned policy_for(uint64_t owner){
 if(owner)for(unsigned i=0;i<policy_count;i++)if(policies[i].owner==owner)return policies[i].mode;
 return 0;
}
static int sync_active,sync_channel,sync_received,sync_capacity;
static uint32_t sync_role,sync_session_version;
static uint64_t sync_peer,sync_serial,sync_rx_serial,sync_build_serial;
static ULONGLONG sync_due,sync_chunk_due,sync_received_at;
static uint32_t sync_chunk;
typedef struct {uint64_t magic,serial,checksum;} ContentControl;
#define CONTENT_ALIVE UINT64_C(0x484546414c495645)
#define CONTENT_REQUEST UINT64_C(0x4845465245513031)
static uint64_t sync_checksum,sync_rx_checksum,request_after,resend_after;
static int sync_dirty=1,sync_resend,sync_cached,sync_missing;
static void sync_changed(void){sync_dirty=1;sync_due=0;}
static uint64_t content_hash(const void *data,size_t size){
 const unsigned char *p=data;uint64_t h=UINT64_C(14695981039346656037);
 while(size--){h^=*p++;h*=UINT64_C(1099511628211);}return h;
}
static uint32_t content_role(uint32_t *version){
 HfSession s={0};if(api->session)api->session(content_owner,&s);
 if(version)*version=s.version;return s.role;
}
static uint64_t content_host(void){
 HfLocalUser *u=api->global?hf_global_LocalUser(content_owner):NULL;uint64_t host=0;
 if(u)api->read((uintptr_t)&u->host_peer,&host,8);return host;
}
static int content_member(const ContentImage *img,uint64_t owner){
 for(unsigned i=0;i<img->n_owners;i++)if(img->owners[i]==owner)return 1;return 0;
}
/* Reliable, ordered SDK messages. Guests submit whole local matches to
   the host, which publishes the accepted union for the squad. */
#define SQUAD_MAGIC UINT64_C(0x4845465351443034)
typedef struct {uint64_t magic,image;uint32_t host_items[6],count,bytes;uint8_t bits[(LIMIT_equipment_links+7)/8];} SquadPacket;
typedef struct {uint64_t peer,seen;SquadPacket packet;} SquadPeer;
_Static_assert(sizeof(SquadPacket)<=HF_MESSAGE_MAX,"squad message too large");
static uint64_t squad_due,squad_retry;
static SquadPeer squad_peers[3];
static SquadPacket squad_last;
/* One host clock. A slot keeps its place across heartbeats and snapshot
   changes. Sample the host before processing each inbound selection. */
typedef struct {uint32_t id[6];uint64_t order[6];} Picks;
static Picks picks[4];
static uint64_t pick_order;
static void observe_picks(unsigned player,const uint32_t ids[6]){
 for(unsigned j=0;j<6;j++)if(picks[player].id[j]!=ids[j]){
  picks[player].id[j]=ids[j];picks[player].order[j]=++pick_order;
 }
}
static void observe_host(void){
 uint32_t ids[]={equipped_items[0],equipped_items[1],equipped_items[2],condition_armor(),active_kits[1],active_kits[2]};
 observe_picks(0,ids);
}
static void squad_reset(void){
 memset(squad_peers,0,sizeof squad_peers);memset(picks,0,sizeof picks);pick_order=0;
 rebuild();memset(&squad_last,0,sizeof squad_last);squad_due=squad_retry=0;
}
static int squad_enabled(uint64_t owner){
 return (sync_role==HF_SESSION_HOST||(sync_role==HF_SESSION_JOINER&&sync_received&&
         content_member(&sync_remote,owner)))&&(policy_for(owner)==HEF_CONTENT_SYNC_SQUAD);
}
#define SQUAD_HEADER offsetof(SquadPacket,bits)
static uint64_t squad_image(void){return sync_role==HF_SESSION_HOST?sync_checksum:sync_rx_checksum;}
static void mark_match(SquadPacket *p,unsigned key){
 if(!key||key>LIMIT_equipment_links)return;
 unsigned i=(key-1)/8,bit=1u<<((key-1)%8);
 if(!(p->bits[i]&bit)){p->bits[i]|=bit;p->count++;}
 if(p->bytes<=i)p->bytes=i+1;
}
static unsigned squad_key(const EquipmentLink *r){
 int equipment=0;
 for(unsigned i=0;i<r->count;i++)
  if(r->conditions[i].kind==HEF_CONDITION_EQUIPPED||r->conditions[i].kind==HEF_CONDITION_ARMOR)equipment=1;
 if(!equipment)return 0;
 /* Index into the host image, independent of local projection order. */
 return r->wire_index;
}
static int reserved_target(const EquipmentLink *r,const uint32_t weapons[3],const uint32_t kits[3]){
 if(!r->target||r->target==UINT32_MAX)return 0;
 if(r->target_kind==HEF_CONTENT_WEAPON)
  return weapons[0]==r->target||weapons[1]==r->target||weapons[2]==r->target;
 return r->target_kind>=HEF_CONTENT_ARMOR&&r->target_kind<=HEF_CONTENT_CAPE&&
        kits[r->target_kind-HEF_CONTENT_ARMOR]==r->target;
}
static int has_match(const SquadPacket *p,unsigned key){
 return key&&key<=LIMIT_equipment_links&&p->image==squad_image()&&(p->bits[(key-1)/8]&(1u<<((key-1)%8)));
}
/* The last required slot completes the rule. An earlier occupied target
   wins against that rule, regardless of which side supplied it. */
static int earlier_target(const EquipmentLink *r,unsigned source){
 uint64_t completed=0;
 for(unsigned j=0;j<r->count;j++){
  HefContentCondition c=r->conditions[j];
  unsigned slot=c.kind==HEF_CONDITION_ARMOR?3:c.kind==HEF_CONDITION_EQUIPPED?c.slot-1:6;
  if(slot>=6)continue;
  if(picks[source].id[slot]!=c.id)return source!=0;
  if(picks[source].order[slot]>completed)completed=picks[source].order[slot];
 }
 if(!completed)return 0;
 for(unsigned k=0;k<4;k++){
  if(k==source||(k&&(!squad_peers[k-1].peer||squad_peers[k-1].packet.image!=squad_image())))continue;
  if(!reserved_target(r,picks[k].id,picks[k].id+3))continue;
  for(unsigned j=0;j<6;j++)if((r->target_kind==1?j<3:j==r->target_kind)&&
    picks[k].id[j]==r->target&&picks[k].order[j]<completed)return 1;
 }
 return 0;
}
static int guest_yields(const EquipmentLink *r){
 if(sync_role==HF_SESSION_HOST&&squad_enabled(r->owner)&&squad_key(r)){
  observe_host();return earlier_target(r,0);
 }
 if(sync_role!=HF_SESSION_JOINER||policy_for(r->owner)!=HEF_CONTENT_SYNC_SQUAD||!squad_key(r))return 0;
 /* Avoid stripping an incoming avatar's gear before the first host heartbeat.
    Only defer squad equipment targets, never unrelated local claims. */
 if(r->target_kind!=HEF_CONTENT_WEAPON&&(r->target_kind<HEF_CONTENT_ARMOR||r->target_kind>HEF_CONTENT_CAPE))return 0;
 if(!sync_peer||!sync_received)return 1;
 if(!content_member(&sync_remote,r->owner))return 0;
 for(unsigned i=0;i<3;i++)if(squad_peers[i].peer==sync_peer&&squad_peers[i].packet.image==squad_image()){
  const uint32_t *ids=squad_peers[i].packet.host_items;
  return reserved_target(r,ids,ids+3);
 }
 return 1;
}
static int squad_match(const EquipmentLink *r){
 if(!squad_enabled(r->owner))return 0;
 unsigned key=squad_key(r);if(!key)return 0;
 if(sync_role==HF_SESSION_HOST)observe_host();
 for(unsigned i=0;i<3;i++)if(squad_peers[i].peer&&has_match(&squad_peers[i].packet,key)){
  if(sync_role==HF_SESSION_HOST){if(!earlier_target(r,i+1))return 1;}
  else if(squad_peers[i].peer==sync_peer)return 1;
 }
 return 0;
}
/* When the host reserves the target of a complete guest rule, undo
   one guest condition. Prefer throwable, secondary, primary, then armor.
   Do not displace matching host gear or combine different players' slots. */
static int host_conflict(uint32_t kind,uint32_t id){
 if(sync_role!=HF_SESSION_JOINER||!sync_received||!sync_peer||!id||
    (kind!=1&&kind!=3))return 0;
 if(kind==1&&id!=equipped_items[0]&&id!=equipped_items[1]&&id!=equipped_items[2])return 0;
 if(kind==3&&id!=condition_armor())return 0;
 const uint32_t *host=NULL;
 for(unsigned i=0;i<3;i++)if(squad_peers[i].peer==sync_peer&&squad_peers[i].packet.image==squad_image())host=squad_peers[i].packet.host_items;
 if(!host)return 0;
 for(unsigned i=0;i<cfg.n_equipment_links;i++){
  EquipmentLink *r=cfg.equipment_links+i;
  if(!r->owner||!squad_enabled(r->owner)||!reserved_target(r,host,host+3)||!local_rule_matches(r))continue;
  unsigned best=0;uint32_t chosen=0;
  for(unsigned j=0;j<r->count;j++){
   HefContentCondition c=r->conditions[j];
   unsigned rank=c.kind==HEF_CONDITION_EQUIPPED?c.slot+1:c.kind==HEF_CONDITION_ARMOR?1:0;
   if(rank>best&&host[rank==1?3:c.slot-1]!=c.id){best=rank;chosen=c.id;}
  }
  if(best&&chosen==id&&kind==(best==1?3u:1u))return 1;
 }
 return 0;
}
static void squad_receive(const HfMessageEvent *e){
 if(sync_role==HF_SESSION_JOINER&&e->from!=sync_peer)return;
 if(!sync_active||!e->from||e->bytes<SQUAD_HEADER||e->bytes>sizeof(SquadPacket)||sync_role==HF_SESSION_SOLO)return;
 SquadPacket p={0};memcpy(&p,e->data,e->bytes);
 if(p.magic!=SQUAD_MAGIC||p.bytes>sizeof p.bits||p.bytes+SQUAD_HEADER!=e->bytes||p.image!=squad_image())return;
 unsigned matches=0;
 for(unsigned i=0;i<p.bytes;i++)matches+=__builtin_popcount(p.bits[i]);
 if(matches!=p.count)return;
 unsigned free=3;uint64_t now=GetTickCount64();
 for(unsigned i=0;i<3;i++){
  if(squad_peers[i].peer==e->from){free=i;break;}
  if(!squad_peers[i].peer||now-squad_peers[i].seen>3500)free=i;
 }
 if(free==3)return;
 SquadPeer *peer=&squad_peers[free];
 if(peer->peer!=e->from||memcmp(&peer->packet,&p,sizeof p)){
  if(sync_role==HF_SESSION_HOST){
   observe_host();
   if(peer->peer!=e->from)memset(&picks[free+1],0,sizeof(Picks));
   observe_picks(free+1,p.host_items);squad_due=0;
  }
  rebuild();
 }
 if(memcmp(&peer->packet,&p,sizeof p))api->log(content_owner,"Content squad peer slot=%u matches=%u",free,(unsigned)p.count);
 if(sync_role==HF_SESSION_JOINER&&e->from==sync_peer&&
    (peer->peer!=sync_peer||memcmp(peer->packet.host_items,p.host_items,sizeof p.host_items)))
  api->log(content_owner,"Content host reservations weapons=%08x/%08x/%08x kits=%u/%u/%u",
   p.host_items[0],p.host_items[1],p.host_items[2],p.host_items[3],p.host_items[4],p.host_items[5]);
 *peer=(SquadPeer){e->from,now,p};
}
static void squad_tick(void){
 if(!sync_active||!sync_channel||sync_role==HF_SESSION_SOLO)return;
 uint64_t now=GetTickCount64();
 for(unsigned i=0;i<3;i++)if(squad_peers[i].peer&&now-squad_peers[i].seen>3500){
  memset(&picks[i+1],0,sizeof(Picks));squad_due=0;rebuild();memset(&squad_peers[i],0,sizeof squad_peers[i]);
  api->log(content_owner,"Content squad peer slot=%u expired",i);
 }
 static int participating_last;
 static RuleInputs last_inputs;
 static uint32_t last_kits[3];
 if(now<squad_retry)return;
 if(sync_role==HF_SESSION_HOST)observe_host();
 RuleInputs inputs=current_inputs();
 if(squad_due&&inputs_match(last_inputs,inputs)&&!memcmp(last_kits,active_kits,sizeof last_kits)){
  if(now<squad_due||!participating_last)return;
  squad_retry=now+100;
  if(!api->send(content_owner,sync_role==HF_SESSION_HOST?HF_TO_ALL:HF_TO_HOST,&squad_last,SQUAD_HEADER+squad_last.bytes))squad_due=now+1000;
  return;
 }
 last_inputs=inputs;memcpy(last_kits,active_kits,sizeof last_kits);
 SquadPacket p={.magic=SQUAD_MAGIC,.image=squad_image()};int participating=0;
 for(unsigned i=0;i<cfg.n_equipment_links;i++){
  EquipmentLink *r=cfg.equipment_links+i;
  if(!r->owner||!squad_enabled(r->owner))continue;
  participating=1;
  /* Clients submit only their own matches. The host broadcasts the
     resolved union; no peer ever rebroadcasts that union as a local pick. */
  if(sync_role==HF_SESSION_HOST){
   if(!(local_rule_matches(r)&&!guest_yields(r))&&!squad_match(r))continue;
  }else if(!local_rule_matches(r))continue;
  unsigned key=squad_key(r);mark_match(&p,key);
 }
 participating_last=participating;
 if(participating){
  memcpy(p.host_items,equipped_items,sizeof equipped_items);
  memcpy(p.host_items+3,active_kits,sizeof active_kits);
  p.host_items[3]=condition_armor();
  if(sync_role==HF_SESSION_HOST)for(unsigned i=0;i<cfg.n_equipment_links;i++){
   EquipmentLink *r=cfg.equipment_links+i;
   if(!r->owner||!squad_enabled(r->owner)||!has_match(&p,squad_key(r)))continue;
   for(unsigned j=0;j<6;j++)if((j<3?1u:j)==r->target_kind&&p.host_items[j]==r->target)p.host_items[j]=0;
  }
 }
 if(!participating&&!squad_last.count&&!memcmp(squad_last.host_items,p.host_items,sizeof p.host_items)){squad_due=now+1000;return;}
 int changed=memcmp(&p,&squad_last,sizeof p)!=0;
 if(!changed&&now<squad_due)return;
 squad_retry=now+100;
 if(api->send(content_owner,sync_role==HF_SESSION_HOST?HF_TO_ALL:HF_TO_HOST,&p,SQUAD_HEADER+p.bytes)){squad_due=0;return;}
 if(changed)api->log(content_owner,"Content squad local matches=%u",(unsigned)p.count);
 squad_last=p;squad_due=now+1000;
}
#include "content_projection.inc"
#include "content_network.inc"
static void content_message(HfMod *m,const HfEventInfo *info,void *user){
 const HfMessageEvent *e=(const HfMessageEvent*)info;
 if(sync_active&&sync_channel&&e->bytes==sizeof(ContentControl)&&e->from){
  ContentControl c;memcpy(&c,e->data,sizeof c);
  uint64_t now=GetTickCount64();uint32_t version;
  if(content_role(&version)!=sync_role||version!=sync_session_version)return;
  if(c.magic==CONTENT_REQUEST&&sync_role==HF_SESSION_HOST&&now>=resend_after){
   /* Coalesce simultaneous joins without interrupting an in-flight image. */
   sync_resend=1;resend_after=now+1500;sync_due=0;
  }else if(c.magic==CONTENT_ALIVE&&sync_role==HF_SESSION_JOINER&&
           e->from==sync_peer&&e->from==content_host()&&c.serial>=sync_rx_serial){
   if(sync_received&&c.serial==sync_rx_serial&&c.checksum==sync_rx_checksum)
    sync_received_at=now;
   else sync_missing=1;
  }
  return;
 }
 uint64_t magic=0;if(e->bytes>=8)memcpy(&magic,e->data,8);
 if(magic==SQUAD_MAGIC){squad_receive(e);return;}
 finish_content_message(e);
}
static int synced_hide(uint64_t who,uint32_t kind,uint32_t id,int on){
 uint32_t pending=pending_equip;content_begin();int ok=hide(who,kind,id,on);
 if(sync_active&&sync_role==HF_SESSION_JOINER&&policy_for(who))pending_equip=pending;
 return content_end(who)&&ok;
}
static int synced_replace_stratagem(uint64_t who,uint32_t base,uint32_t variant){
 content_begin();int ok=replace_stratagem(who,base,variant);return content_end(who)&&ok;
}
static int synced_replace_weapon(uint64_t who,uint32_t base,uint32_t variant){
 uint32_t pending=pending_equip,aux[2]={explicit_aux[0],explicit_aux[1]};content_begin();int ok=replace_weapon(who,base,variant);
 if(sync_active&&sync_role==HF_SESSION_JOINER&&policy_for(who)){pending_equip=pending;memcpy(explicit_aux,aux,sizeof aux);}
 return content_end(who)&&ok;
}
static int synced_link_selected(uint64_t who,uint32_t selected,uint32_t target,int on){
 uint32_t pending=pending_equip;content_begin();int ok=link_selected(who,selected,target,on);
 if(sync_active&&sync_role==HF_SESSION_JOINER&&policy_for(who))pending_equip=pending;
 return content_end(who)&&ok;
}
static int synced_link_equipped(uint64_t who,uint32_t slot,uint32_t item,uint32_t target,int on){
 uint32_t pending=pending_equip;content_begin();int ok=link_equipped(who,slot,item,target,on);
 if(sync_active&&sync_role==HF_SESSION_JOINER&&policy_for(who))pending_equip=pending;
 return content_end(who)&&ok;
}
static int synced_link_equipped_pair(uint64_t who,uint32_t s1,uint32_t i1,uint32_t s2,uint32_t i2,uint32_t target,int on){
 uint32_t pending=pending_equip;content_begin();int ok=link_equipped_pair(who,s1,i1,s2,i2,target,on);
 if(sync_active&&sync_role==HF_SESSION_JOINER&&policy_for(who))pending_equip=pending;
 return content_end(who)&&ok;
}
static int synced_set_rule(uint64_t who,uint64_t key,uint32_t kind,uint32_t target,const HefContentCondition *c,uint32_t count){
 uint32_t pending=pending_equip;content_begin();int ok=set_rule(who,key,kind,target,c,count);
 if(sync_active&&sync_role==HF_SESSION_JOINER&&policy_for(who))pending_equip=pending;
 return content_end(who)&&ok;
}
static int synced_remove_rule(uint64_t who,uint64_t key){
 uint32_t pending=pending_equip;content_begin();int ok=remove_rule(who,key);
 if(sync_active&&sync_role==HF_SESSION_JOINER&&policy_for(who))pending_equip=pending;
 return content_end(who)&&ok;
}
static int synced_set_condition_flag(uint64_t who,uint32_t key,int on){
 uint32_t pending=pending_equip;content_begin();int ok=set_condition_flag(who,key,on);
 if(sync_active&&sync_role==HF_SESSION_JOINER&&policy_for(who))pending_equip=pending;
 return content_end(who)&&ok;
}
static int synced_hide_mission(uint64_t who,uint32_t id,int on){
 uint32_t pending=pending_equip;content_begin();int ok=hide_mission(who,id,on);
 if(sync_active&&sync_role==HF_SESSION_JOINER&&policy_for(who))pending_equip=pending;
 return content_end(who)&&ok;
}
static int synced_hide_layout(uint64_t who,uint32_t id,int on){
 uint32_t pending=pending_equip;content_begin();int ok=hide_layout(who,id,on);
 if(sync_active&&sync_role==HF_SESSION_JOINER&&policy_for(who))pending_equip=pending;
 return content_end(who)&&ok;
}
static int synced_hide_operation(uint64_t who,uint32_t id,int on){
 uint32_t pending=pending_equip;content_begin();int ok=hide_operation(who,id,on);
 if(sync_active&&sync_role==HF_SESSION_JOINER&&policy_for(who))pending_equip=pending;
 return content_end(who)&&ok;
}
static int synced_set_operation_mode(uint64_t who,uint32_t id,uint32_t mode){
 uint32_t pending=pending_equip;content_begin();int ok=set_operation_mode(who,id,mode);
 if(sync_active&&sync_role==HF_SESSION_JOINER&&policy_for(who))pending_equip=pending;
 return content_end(who)&&ok;
}
static int synced_set_layout_fallbacks(uint64_t who,uint32_t source,const uint32_t *items,uint32_t count){
 uint32_t pending=pending_equip;content_begin();int ok=set_layout_fallbacks(who,source,items,count);
 if(sync_active&&sync_role==HF_SESSION_JOINER&&policy_for(who))pending_equip=pending;
 return content_end(who)&&ok;
}
static int synced_set_operation_fallbacks(uint64_t who,uint32_t source,const uint32_t *items,uint32_t count){
 uint32_t pending=pending_equip;content_begin();int ok=set_operation_fallbacks(who,source,items,count);
 if(sync_active&&sync_role==HF_SESSION_JOINER&&policy_for(who))pending_equip=pending;
 return content_end(who)&&ok;
}
static void synced_release(uint64_t who){
 content_begin();release(who);content_end(who);
 content_sync_policy(who,HEF_CONTENT_SYNC_LOCAL);
}
static int synced_equip_replacement(uint64_t who,uint32_t base){
 if(sync_active&&sync_role==HF_SESSION_JOINER&&policy_for(who)&&content_sync_status(who)!=3)return 0;
 return equip_replacement(who,base);
}
