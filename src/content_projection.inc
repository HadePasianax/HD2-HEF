/* The host edits cfg directly. Only guests keep a separate local view. */
static void swap_image(ContentImage *a,ContentImage *b){
 ContentImage tmp=*a;*a=*b;*b=tmp;
}
static int copy_rows(ContentImage *dst,ContentImage *src,int shared){
#define COPY_ROWS(t,k,m) for(unsigned i=0;i<src->n_##k;i++){ \
 t *row=src->k+i; \
 if(!row->owner||!!policy_for(row->owner)!=shared)continue; \
 if(!APPEND(dst,k))return 0; \
 dst->k[dst->n_##k-1]=*row; \
}
 CONTENT_TABLES(COPY_ROWS)
#undef COPY_ROWS
 return 1;
}
static int content_compose(ContentImage *out,ContentImage *remote){
 if(!copy_rows(out,&sync_local,0)||!copy_rows(out,remote,1))return 0;
 for(unsigned i=0;i<out->n_replacements;i++)
  for(unsigned j=0;j<i;j++)if(out->replacements[j].base==out->replacements[i].base)return 0;
 for(unsigned i=0;i<out->n_stratagem_replacements;i++)
  for(unsigned j=0;j<i;j++)if(out->stratagem_replacements[j].base==out->stratagem_replacements[i].base)return 0;
 return 1;
}
static void apply_projection(ContentImage *next){
 ContentImage previous=cfg;
 cfg=*next;*next=(ContentImage){0};
 HfProfile *p=api->global?hf_global_Profile(content_owner):NULL;uint32_t equipped[3]={0};
 if(p&&api->game_state(content_owner)==HF_STATE_SHIP&&!api->read((uintptr_t)&p->primary,equipped,sizeof equipped)){
  for(unsigned i=0;i<previous.n_replacements;i++)if(previous.replacements[i].owner){
   Replacement old=previous.replacements[i];uint32_t target=old.base;
   for(unsigned j=0;j<cfg.n_replacements;j++)if(cfg.replacements[j].owner==old.owner&&cfg.replacements[j].base==old.base)target=cfg.replacements[j].variant;
   if(target!=old.variant){
    retire_variant(old);
    for(unsigned slot=0;slot<3;slot++)if(equipped[slot]==old.variant||equipped[slot]==old.base){
     if(!slot)pending_equip=target;else explicit_aux[slot-1]=target;
    }
   }
  }
  for(unsigned i=0;i<cfg.n_replacements;i++)if(cfg.replacements[i].owner)
   for(unsigned slot=0;slot<3;slot++)if(cfg.replacements[i].base==equipped[slot]){
    if(!slot)pending_equip=cfg.replacements[i].variant;else explicit_aux[slot-1]=cfg.replacements[i].variant;
   }
 }
 for(unsigned i=0;i<previous.n_stratagem_replacements;i++){
  Replacement old=previous.stratagem_replacements[i];int retained=0;
  for(unsigned j=0;j<cfg.n_stratagem_replacements;j++)if(cfg.stratagem_replacements[j].owner==old.owner&&cfg.stratagem_replacements[j].base==old.base&&cfg.stratagem_replacements[j].variant==old.variant)retained=1;
  if(!retained)retire_stratagem(old);
 }
 dispose_image(&previous);generation_revision++;picker_dirty=1;rebuild();
}
static int content_project(ContentImage *remote){
 if(sync_role!=HF_SESSION_JOINER)return 1;
 ContentImage next={0};
 if(!content_compose(&next,remote)){
  dispose_image(&next);
  if(!sync_capacity)api->log(content_owner,"Content sync capacity refused; effective state retained");
  sync_capacity=1;return 0;
 }
 apply_projection(&next);sync_capacity=0;return 1;
}
static void content_begin(void){
 if(sync_active&&sync_role==HF_SESSION_JOINER){swap_image(&cfg,&sync_local);rule_cache_valid=0;}
}
static int content_end(uint64_t who){
 if(!sync_active)return 1;
 if(sync_role==HF_SESSION_JOINER){
  swap_image(&cfg,&sync_local);
  /* Staged edits to a host-controlled owner never change the effective view. */
  if(policy_for(who))return 1;
  return content_project(&sync_remote);
 }
 if(policy_for(who))sync_changed();
 return 1;
}
static uint32_t content_sync_status(uint64_t owner){
 if(!policy_for(owner))return 0;
 if(sync_capacity)return 4;
 if(content_role(NULL)!=HF_SESSION_JOINER)return 1;
 return sync_received&&content_member(&sync_remote,owner)?3:2;
}
static int content_sync_policy(uint64_t owner,uint32_t policy){
 if(!owner||policy>HEF_CONTENT_SYNC_SQUAD||(!sync_channel&&policy))return 0;
 if(policy_for(owner)==policy)return 1;
 unsigned at=0;while(at<policy_count&&policies[at].owner!=owner)at++;
 int add=at==policy_count;
 if(add&&!grow_rows((void**)&policies,&policy_capacity,at+1,sizeof *policies,LIMIT_owners))return 0;
 if(!sync_active){
  sync_active=1;sync_role=content_role(&sync_session_version);
  sync_peer=sync_role==HF_SESSION_JOINER?content_host():0;
  if(sync_role==HF_SESSION_JOINER)swap_image(&cfg,&sync_local);
 }
 if(add)policies[policy_count++]=(SyncPolicy){owner,0};
 unsigned old=policies[at].mode;
 policies[at].mode=policy;
 if(!content_project(&sync_remote)){
  policies[at].mode=old;if(add)policy_count--;return 0;
 }
 if(!policy)policies[at]=policies[--policy_count];
 sync_changed();rebuild();
 api->log(content_owner,"Content sync policy owner=%llu policy=%u role=%u",(unsigned long long)owner,policy,sync_role);
 return 1;
}
static int content_image_valid(const ContentImage *in){
 for(unsigned i=0;i<in->n_owners;i++){
  if(!in->owners[i])return 0;
  for(unsigned j=0;j<i;j++)if(in->owners[j]==in->owners[i])return 0;
 }
#define CHECK_OWNER(t,k,m) if(in->n_##k>m)return 0; \
 for(unsigned i=0;i<in->n_##k;i++)if(!content_member(in,in->k[i].owner))return 0;
 CONTENT_TABLES(CHECK_OWNER)
#undef CHECK_OWNER
 for(unsigned i=0;i<in->n_claims;i++){
  Claim c=in->claims[i];if(!c.id||!c.kind||c.kind>PASSIVE_CLAIM||(c.kind==PASSIVE_CLAIM&&!passive_valid(c.id))||(c.kind==10&&c.id>255))return 0;
 }
 for(unsigned i=0;i<in->n_condition_flags;i++)if(!in->condition_flags[i].key)return 0;
 for(unsigned i=0;i<in->n_equipment_links;i++){
  const EquipmentLink *r=in->equipment_links+i;HefContentCondition tmp[8];
  if(!r->target||r->target_kind<1||r->target_kind>8||!prepare_conditions(tmp,r->conditions,r->count))return 0;
 }
 for(unsigned i=0;i<in->n_replacements;i++){
  Replacement p=in->replacements[i];if(!p.base||!p.variant||p.base==p.variant)return 0;
 }
 for(unsigned i=0;i<in->n_stratagem_replacements;i++){
  Replacement p=in->stratagem_replacements[i];
  if(!p.base||!p.variant||p.base==p.variant)return 0;
  for(unsigned j=0;j<i;j++)if(in->stratagem_replacements[j].base==p.base)return 0;
 }
 for(unsigned i=0;i<in->n_links;i++){
  Link l=in->links[i];if(!l.selected||!l.hidden||l.selected==l.hidden)return 0;
 }
 for(unsigned i=0;i<in->n_live_operations;i++){
  LiveOperation o=in->live_operations[i];if(!o.id||o.mode>2)return 0;
 }
 for(unsigned i=0;i<in->n_layout_fallbacks;i++){
  const LayoutFallback *l=in->layout_fallbacks+i;
  if(!l->source||l->source>255||!l->count||l->count>8)return 0;
  for(unsigned j=0;j<l->count;j++)if(!l->choices[j]||l->choices[j]>255)return 0;
 }
 for(unsigned i=0;i<in->n_operation_fallbacks;i++){
  const OperationFallback *o=in->operation_fallbacks+i;
  if(!o->source||!o->count||o->count>8)return 0;
  for(unsigned j=0;j<o->count;j++)if(!o->targets[j]||o->targets[j]==o->source)return 0;
 }
 return 1;
}
static void content_sync_summary(const ContentImage *image,const char *side,uint64_t serial,unsigned bytes){
 api->log(content_owner,"Content sync %s serial=%llu bytes=%u claims=%u rules=%u replacements=%u links=%u",side,(unsigned long long)serial,bytes,image->n_claims,image->n_equipment_links,image->n_replacements,image->n_links);
}
#include "content_wire.inc"
