uint32_t ExampleLocalEntity(void);
int HefFrostInit(const HfApi*,HfMod*);
int HefFrostApply(uint32_t,float,float);
static int apply_frost(uint32_t entity,float strength,float seconds,void *user){return HefFrostApply(entity,seconds,strength);}
static const HefStatusApi *service;
uint32_t ExampleLocalEntity(void){return service?service->local_entity():0;}
static HefStatusId grow, frost;
static uint64_t ice_key,wire_key;
static HfMod *lab_owner;
static int ignite_wire(uint32_t entity,float strength,float seconds,void *user){
    if(!entity || entity!=ExampleLocalEntity() || !lab_owner)return 0;
    const HfApi *api=HF_API(lab_owner);
    HfFn_QueueStatusRequest queue=hf_fn_QueueStatusRequest(lab_owner);
    HfCombatQueues *q=api->global?hf_global_CombatQueues(lab_owner):NULL;
    uint32_t used;
    if(!queue || !q || api->read((uintptr_t)&q->status_count,&used,4) || used>=4095)return 0;
    queue(NULL,HF_STATUS_FIRE,entity,strength,entity,0);
    return 1;
}

static HfFn_AvatarSettings original_avatar;
static uint32_t speed_entity;
static float speed_factor=1;
static ULONGLONG speed_until;
static _Thread_local HfAvatar speed_copies[8];
static _Thread_local unsigned speed_copy_index;
static void* speed_settings(void* descriptor){
 void* original=original_avatar(descriptor);
 uint32_t entity=0;
 const HfApi* api=HF_API(lab_owner);
 if(!original||!descriptor||!speed_entity||GetTickCount64()>=speed_until||
    api->game_state(lab_owner)!=HF_STATE_MISSION||
    api->read((uintptr_t)descriptor+8,&entity,4)||entity!=speed_entity)return original;
 HfAvatar* copy=&speed_copies[speed_copy_index++%8];
 if(api->read((uintptr_t)original,copy,sizeof(*copy)))return original;
 // Leave direction, stamina, swimming and dive settings intact.
 float *speeds=&copy->aim;
 for(unsigned i=0;i<10;i++)speeds[i]*=speed_factor;
 return copy;
}
static int apply_haste(uint32_t entity,float factor,float seconds,void* user){
 if(seconds==0){if(speed_entity==entity){speed_entity=0;speed_until=0;}return 1;}
 if(!original_avatar||entity!=ExampleLocalEntity()||factor<1||factor>2)return 0;
 speed_entity=entity;speed_factor=factor;
 speed_until=GetTickCount64()+(ULONGLONG)(seconds*1000);
 return 1;
}
static HefStatusId haste;

static uint64_t cloud;
static void effects_init(const HfApi *api,HfMod *mod) {
    lab_owner=mod;
    HefStatusDef scale={sizeof scale,HEF_STATUS_SCALE,"hef_examples/grow",1.2f,1,2};
    grow=service->register_status(&scale);
    if(grow)service->allow_self(grow);
    if(HefFrostInit(api,mod)){
        HefStatusDef cold={sizeof cold,HEF_STATUS_CUSTOM,"hef_examples/frost",0.4f,10,0,apply_frost,NULL};
        frost=service->register_status(&cold);
        HefFieldDef patch={sizeof patch,HEF_GROUND,HEF_LOCAL_PLAYER|HEF_OTHER_RECEIVERS,0,frost,3,1,8,.5f,0};
        ice_key=service->register_field("hef_examples/ice",&patch,HEF_OUTLINE|HEF_FEET);
    }
    HefStatusDef flame={sizeof flame,HEF_STATUS_CUSTOM,"hef_examples/ignite",100,1,0,ignite_wire,NULL};
    HefFieldDef wire={sizeof wire,HEF_GROUND,HEF_LOCAL_PLAYER,0,service->register_status(&flame),2,.65f,0,.25f,0};
    wire_key=service->register_field("hef_examples/wire",&wire,HEF_MOVING|HEF_COIL|HEF_FEET);
    if(!service->destructible(wire_key,10,UINT64_C(0x39b5d4247f69783d)))wire_key=0;
    if(!hf_hook_AvatarSettings(mod,speed_settings,&original_avatar,0)){
        HefStatusDef speed={sizeof speed,HEF_STATUS_CUSTOM,"hef_examples/haste",1.5f,3,0,apply_haste,NULL};
        haste=service->register_status(&speed);
    }
}
static int stun_cloud(void){
    float p[3];
    HefFieldDef ems={sizeof ems,HEF_HAZARD,HEF_PLAYERS|HEF_OTHER_RECEIVERS,
                     HF_STATUS_STUN_MEDIUM,0,5,0,6,.5f,100};
    if(cloud&&service->cancel_field(cloud)){cloud=0;return 1;}
    if(!service->self_position(p))return 0;
    cloud=service->place_field(&ems,p);
    return cloud!=0;
}
static int bulletin(void){
    static int on;
    if(!service->dispatch(984521,0,on?NULL:"Training: field exercises are open."))return 0;
    on=!on;
    return 1;
}
static int deployment(void){
    static int on;
    const uint32_t card=984522;
    if(!haste)return 0;
    if(on){
        if(!service->planet_card_status(card,0))return 0;
        if(!service->planet_card_text(card,106,NULL,NULL,0))return 0;
    }else{
        if(!service->planet_card_text(card,106,"ACCELERATED DEPLOYMENT",
            "Move 50% faster during missions on Oslo Station.",UINT64_C(0x7293fb8b5dbcd507)))return 0;
        if(!service->planet_card_status(card,haste)){
            service->planet_card_text(card,106,NULL,NULL,0);
            return 0;
        }
    }
    on=!on;
    return 1;
}
