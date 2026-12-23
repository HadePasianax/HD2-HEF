static const HefContentApi *filters;
static uint32_t variant, precision;
static int prepared;
#define WEAPONS UINT64_C(0x4845464558000001)
#define RULES   UINT64_C(0x4845464558000002)
#define MAPS    UINT64_C(0x4845464558000003)
#define BASE HF_ITEM_SG8P_PUNISHER_PLASMA
#define OPS HF_STRATAGEM_ORBITAL_PRECISION_STRIKE

static int copies(const HfApi *a,HfMod *m){
    HfWeapon w={.size=sizeof w,.base=BASE,.own_all=1,.unit="hef_examples/damped",
        .designation="SG-8P-D",.name="Damped Plasma",.description="Reduced vertical recoil climb."};
    HfStratagem st={.size=sizeof st,.base=OPS,.name="hef_examples/precision",.title="Training Precision Strike"};
    variant=a->add_weapon(m,&w);
    precision=a->add_stratagem(m,&st);
    return variant&&precision;
}
static int prepare(HfMod *m){
    const HfApi *a=HF_API(m);
    uint32_t stride=0;
    uintptr_t row=a->component_record("UnitComponentData",HF_ENTITY_SG8P_PUNISHER_PLASMA,&stride);
    uint64_t model=0,entity=a->weapon_entity(variant);
    if(!row||!entity||a->read(row,&model,sizeof model)||!model)return 0;
    if(hf_set(m,entity,Unit,unit,HF_U64(model))||
       hf_set(m,entity,WeaponData,recoil_climb_vertical,HF_F32(0)))return 0;
    return filters->hide(WEAPONS,HEF_CONTENT_WEAPON,variant,1)&&
           filters->hide(WEAPONS,HEF_CONTENT_STRATAGEM,precision,1);
}
static int select_copy(int weapon,int on){
    uint32_t base=weapon?BASE:OPS, copy=weapon?variant:precision;
    uint32_t kind=weapon?HEF_CONTENT_WEAPON:HEF_CONTENT_STRATAGEM;
    int (*replace)(uint64_t,uint32_t,uint32_t)=weapon?filters->replace_weapon:filters->replace_stratagem;
    uint32_t show=on?copy:base,hide=on?base:copy;
    if(!filters->hide(WEAPONS,kind,show,0))return 0;
    if(!replace(WEAPONS,base,on?copy:0)){
        filters->hide(WEAPONS,kind,show,1);
        return 0;
    }
    if(!filters->hide(WEAPONS,kind,hide,1)){
        replace(WEAPONS,base,on?0:copy);
        filters->hide(WEAPONS,kind,show,1);
        return 0;
    }
    return 1;
}
static int rules(int on){
    if(!on){
        int ok=filters->remove_rule(RULES,1);
        ok&=filters->hide(RULES,HEF_CONTENT_BOOSTER,HF_BOOSTER_HELLPOD_SPACE_OPTIMIZATION,0);
        ok&=filters->link_selected(RULES,HF_STRATAGEM_B1_SUPPLY_PACK,HF_STRATAGEM_MLS4X_COMMANDO,0);
        return ok;
    }
    HefContentCondition required[]={
        {HEF_CONDITION_EQUIPPED,1,HF_ITEM_FLAM66_TORCHER},
        {HEF_CONDITION_EQUIPPED,2,HF_ITEM_P72_CRISPER}
    };
    if(filters->set_rule(RULES,1,HEF_CONTENT_WEAPON,HF_ITEM_G10_INCENDIARY,required,2)&&
       filters->hide(RULES,HEF_CONTENT_BOOSTER,HF_BOOSTER_HELLPOD_SPACE_OPTIMIZATION,1)&&
       filters->link_selected(RULES,HF_STRATAGEM_B1_SUPPLY_PACK,HF_STRATAGEM_MLS4X_COMMANDO,1))
        return 1;
    rules(0);
    return 0;
}
static int map_filter(int on){
    if(!on){filters->release(MAPS);return 1;}
    const uint32_t layouts[]={1,2};
    HefOperationInfo ops[25];
    uint32_t n=filters->operation_catalogue(ops,25);
    if(!n||n>25)return 0;
    for(unsigned i=0;i<n;i++){
        if(!(ops[i].flags&HEF_OPERATION_COMMANDO))continue;
        uint32_t alternatives[8],count=0;
        for(unsigned j=0;j<n&&count<8;j++){
            if(ops[j].faction!=ops[i].faction||ops[j].flags||
               ops[j].maximum_difficulty<ops[i].minimum_difficulty||
               ops[j].minimum_difficulty>ops[i].maximum_difficulty)continue;
            alternatives[count++]=ops[j].id;
        }
        if(!count)continue;
        if(!filters->set_operation_fallbacks(MAPS,ops[i].id,alternatives,count)||
           !filters->set_operation_mode(MAPS,ops[i].id,HEF_OPERATION_LIVE_VISIBILITY)||
           !filters->hide_operation(MAPS,ops[i].id,1))goto fail;
    }
    if(filters->set_layout_fallbacks(MAPS,3,layouts,2)&&filters->hide_map_layout(MAPS,3,1))return 1;
fail:
    filters->release(MAPS);
    return 0;
}
