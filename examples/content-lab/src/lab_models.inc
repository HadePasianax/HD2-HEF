static void lab_models_tick(void){
 if(aux_models_ready||!api->component_record)return;
 const uint64_t bases[]={HF_ENTITY_P2_PEACEMAKER,HF_ENTITY_G12_HIGH_EXPLOSIVE};
 static unsigned warned;
 int ok=1;
 for(unsigned i=0;i<2;i++){
  uint32_t stride=0;uint64_t model=0,current=0;
  uintptr_t row=api->component_record("UnitComponentData",bases[i],&stride);
  uint64_t entity=api->weapon_entity(replacement_tests[i]);
  if(!row||stride<8||api->read(row,&model,8)||!model||!entity){
   if(!(warned&(1u<<i)))api->log(owner,"CFL replacement model waiting slot=%u vanilla=%016llx row=%llx entity=%016llx",i+2,(unsigned long long)bases[i],(unsigned long long)row,(unsigned long long)entity);
   warned|=1u<<i;ok=0;continue;
  }
  row=api->component_record("UnitComponentData",entity,&stride);
  if(!row||stride<8||api->read(row,&current,8)){ok=0;continue;}
  if(current!=model){
   int result=hf_set(owner,entity,Unit,unit,HF_U64(model));
   if(!(warned&(4u<<i))||result)api->log(owner,"CFL replacement model assignment slot=%u model=%016llx result=%d",i+2,(unsigned long long)model,result);
   warned|=4u<<i;
   if(result||api->read(row,&current,8)||current!=model)ok=0;
  }
 }
 if(ok){aux_models_ready=1;api->log(owner,"CFL verified native secondary and throwable models");}
}
