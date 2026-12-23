
static int condition_compare(HefContentCondition a,HefContentCondition b){
 if(a.kind!=b.kind)return a.kind>b.kind?1:-1;
 if(a.slot!=b.slot)return a.slot>b.slot?1:-1;
 return a.id==b.id?0:a.id>b.id?1:-1;
}
static int prepare_conditions(HefContentCondition out[8],const HefContentCondition *in,uint32_t count){
 if(!in||count<1||count>8)return 0;
 for(unsigned i=0;i<count;i++){
  HefContentCondition c=in[i];
  if(!c.id||c.kind<1||c.kind>4)return 0;
  if(c.kind==1?(c.slot<1||c.slot>3):c.slot!=0)return 0;
  for(unsigned j=0;j<i;j++){
   if(!condition_compare(c,out[j]))return 0;
   if(c.kind==1&&out[j].kind==1&&c.slot==out[j].slot)return 0;
  }
  out[i]=c;
 }
 for(unsigned i=1;i<count;i++)for(unsigned j=i;j&&condition_compare(out[j-1],out[j])>0;j--){
  HefContentCondition t=out[j];out[j]=out[j-1];out[j-1]=t;
 }
 return 1;
}
static int store_rule(uint64_t who,uint64_t key,uint32_t kind,uint32_t target,const HefContentCondition *input,uint32_t count,int on){
 HefContentCondition c[8];
 if(!hooks_ready||!who||!target||(kind<1||kind>8)||!prepare_conditions(c,input,count))return 0;
 if(kind==2&&!picker_ready)return 0;
 unsigned free=cfg.n_equipment_links,index=cfg.n_equipment_links;
 for(unsigned i=0;i<cfg.n_equipment_links;i++){
  if(!cfg.equipment_links[i].owner)free=i;
  if(cfg.equipment_links[i].owner==who&&
     (key?cfg.equipment_links[i].key==key:
      !cfg.equipment_links[i].key&&cfg.equipment_links[i].target_kind==kind&&cfg.equipment_links[i].target==target&&
      cfg.equipment_links[i].count==count&&!memcmp(cfg.equipment_links[i].conditions,c,count*sizeof(*c))))index=i;
 }
 if(!on){if(index!=cfg.n_equipment_links)cfg.equipment_links[index].owner=0;}
 else{
  if(index==cfg.n_equipment_links)index=free;
  if(index==cfg.n_equipment_links&&!APPEND(&cfg,equipment_links))return 0;
  cfg.equipment_links[index]=(EquipmentLink){.owner=who,.key=key,.target_kind=kind,.target=target,.count=count};
  memcpy(cfg.equipment_links[index].conditions,c,count*sizeof(*c));
 }
 rebuild();picker_dirty=1;return 1;
}
static int set_rule(uint64_t who,uint64_t key,uint32_t kind,uint32_t target,const HefContentCondition *c,uint32_t count){
 return key&&store_rule(who,key,kind,target,c,count,1);
}
static int remove_rule(uint64_t who,uint64_t key){
 if(!who||!key)return 0;
 for(unsigned i=0;i<cfg.n_equipment_links;i++)if(cfg.equipment_links[i].owner==who&&cfg.equipment_links[i].key==key)cfg.equipment_links[i].owner=0;
 rebuild();picker_dirty=1;return 1;
}
static int set_condition_flag(uint64_t who,uint32_t key,int on){
 if(!hooks_ready||!who||!key)return 0;
 unsigned free=cfg.n_condition_flags;
 for(unsigned i=0;i<cfg.n_condition_flags;i++){
  if(!cfg.condition_flags[i].owner)free=i;
  if(cfg.condition_flags[i].owner==who&&cfg.condition_flags[i].key==key){
   if(!on)cfg.condition_flags[i].owner=0;
   rebuild();picker_dirty=1;return 1;
  }
 }
 if(!on)return 1;
 if(free==cfg.n_condition_flags&&!APPEND(&cfg,condition_flags))return 0;
 cfg.condition_flags[free]=(ConditionFlag){who,key};rebuild();picker_dirty=1;return 1;
}
static int link_equipped(uint64_t who,uint32_t slot,uint32_t item,uint32_t target,int on){
 if(item==target)return 0;
 HefContentCondition c={1,slot,item};
 return store_rule(who,0,1,target,&c,1,on);
}
static int link_equipped_pair(uint64_t who,uint32_t s1,uint32_t i1,uint32_t s2,uint32_t i2,uint32_t target,int on){
 HefContentCondition c[2]={{1,s1,i1},{1,s2,i2}};
 return store_rule(who,0,1,target,c,2,on);
}
static void rules_tick(void){
 if(rule_cache_valid&&inputs_match(rule_inputs,current_inputs()))return;
 compact_image(&cfg);
 static unsigned reports;

 int changed=0;
 for(unsigned i=0;i<cfg.n_equipment_links;i++)if(cfg.equipment_links[i].owner){
  int active=rule_matches(&cfg.equipment_links[i]);
  if(content_debug&&reports<256&&(!cfg.equipment_links[i].reported||active!=cfg.equipment_links[i].last_active)){
   cfg.equipment_links[i].reported=1;reports++;
   api->log(content_owner,"Content rule owner=%llu target=%08x kind=%u active=%d conditions=%u local=%08x/%08x/%08x armor=%u",(unsigned long long)cfg.equipment_links[i].owner,cfg.equipment_links[i].target,cfg.equipment_links[i].target_kind,active,cfg.equipment_links[i].count,equipped_items[0],equipped_items[1],equipped_items[2],condition_armor());
   for(unsigned j=0;j<cfg.equipment_links[i].count;j++){
    HefContentCondition c=cfg.equipment_links[i].conditions[j];
    api->log(content_owner,"Content condition target=%08x kind=%u slot=%u required=%08x",cfg.equipment_links[i].target,c.kind,c.slot,c.id);
   }
  }
  if(active!=cfg.equipment_links[i].last_active){cfg.equipment_links[i].last_active=active;changed=1;}
 }
 if(changed){rebuild();picker_dirty=1;}
 if(!prepare_hidden_cache())return;
 for(unsigned i=0;i<cfg.n_claims;i++)if(cfg.claims[i].owner)cached_hidden(cfg.claims[i].kind,cfg.claims[i].id,1);
 for(unsigned i=0;i<cfg.n_equipment_links;i++)if(cfg.equipment_links[i].owner&&cfg.equipment_links[i].last_active)
  cached_hidden(cfg.equipment_links[i].target_kind,cfg.equipment_links[i].target,1);
 /* Only the four locally equipped condition IDs can yield to a host. */
 for(unsigned i=0;i<3;i++)if(host_conflict(1,equipped_items[i]))cached_hidden(1,equipped_items[i],1);
 if(host_conflict(3,condition_armor()))cached_hidden(3,condition_armor(),1);
 rule_inputs=current_inputs();rule_cache_valid=1;
}
