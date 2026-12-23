/* Optional visual only. Never register a vanilla hazard or modify its resources. */
static void attach_model(Field *f,uint64_t resource){
    if(!resource)return;
    HfFn_CanGetResource loaded=hf_fn_CanGetResource(owner);
    HfFn_MainWorld world=hf_fn_MainWorld(owner);
    HfFn_WorldSpawnUnit spawn=hf_fn_WorldSpawnUnit(owner);
    if(!loaded || !world || !spawn || !hf_fn_WorldDestroyUnit(owner) ||
       !loaded(UINT64_C(0xe0a48d0be9a7453f),resource) || !(f->world=world())){
        hf->log(owner,"HEF field #%llu model unavailable, retaining outline",f->id);
        return;
    }
    float pose[16]={1,0,0,0,0,1,0,0,0,0,1,0,f->center[0],f->center[1],f->center[2],1};
    if(resource==UINT64_C(0x39b5d4247f69783d))pose[14]+=.53f;
    uint64_t name=0;
    void *u=spawn(f->world,&resource,&name,pose,0,0,1,0);
    if(u && !hf->read((uintptr_t)u+8,&f->handle,4) && resolve(f->handle)==u)f->model=u;
    HfFn_UnitSetUnitVisibility show=hf_fn_UnitSetUnitVisibility(owner);
    if(f->model && show)show(f->handle,1,1);
    hf->log(owner,"HEF field #%llu model verified=%d show=%d z=%.2f",f->id,!!f->model,!!show,pose[14]);
}
static void detach_model(Field *f){
    if(!f->model || hf->game_state(owner)!=HF_STATE_MISSION)return;
    HfFn_MainWorld world=hf_fn_MainWorld(owner);
    HfFn_WorldDestroyUnit destroy=hf_fn_WorldDestroyUnit(owner);
    if(world && destroy && world()==f->world && resolve(f->handle)==f->model)
        destroy(f->world,f->model);
    f->model=NULL;
}
static void field_blast(HfMod *mod,const HfExplosionEvent *e,void *user){
    if(!live_fields || !hf->get_live || !field_authority() || !point_ok(e->position))return;
    unsigned i=0;
    while(i<64 && (!fields[i].id || !fields[i].threshold))i++;
    if(i==64)return;
    HfField damage=HF_FIELD(ExplosionSettings,damage),inner=HF_FIELD(ExplosionSettings,inner_radius),
            outer=HF_FIELD(ExplosionSettings,outer_radius),demo=HF_FIELD(DamageInfo,demolition);
    HfLiveValue d={0},a={0},b={0},force={0};
    if(!hf->get_live(mod,e->type,&damage,&d) || !(d.now.number>0 && d.now.number<=UINT32_MAX) ||
       !hf->get_live(mod,(uint32_t)d.now.number,&demo,&force) ||
       !hf->get_live(mod,e->type,&inner,&a) || !hf->get_live(mod,e->type,&outer,&b))return;
    for(;i<64;i++){
        Field *f=&fields[i];
        if(!f->id || !f->threshold || f->replica)continue;
        double x=fmax(0,hypot(e->position[0]-f->center[0],e->position[1]-f->center[1])-f->def.radius);
        double z=fmax(0,fabs(e->position[2]-f->center[2])-f->def.half_height);
        double distance=hypot(x,z),power=force.now.number;
        if(distance>a.now.number){
            if(distance>=b.now.number)continue;
            power*=(b.now.number-distance)/(b.now.number-a.now.number);
        }
        hf->log(mod,"HEF field #%llu blast=%u effective force=%.2f threshold=%u",f->id,e->type,power,f->threshold);
        if(power>=f->threshold)f->broken=1; /* defer removal to the next game update */
    }
}
