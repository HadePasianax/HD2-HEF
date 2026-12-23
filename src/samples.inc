/* HellForge v0.5.0-beta native/mod-loader/state_moves.c and ownership.c.
   Offsets relative to this process's Progression. Never follow a player list. */
#define SAMPLE_MOVED (((0x7af7628u-0x2d5a850u+15u)&~15u)+0x6010u)
static const uint32_t sample_mix[3]={0xedf6eaf5,0xb1ed1c41,0xdac0e9db};
static const uint32_t sample_cap[3]={500,250,100};

static int sample_table(uintptr_t base,unsigned limit,HefSamples *out)
{
    uint32_t n,seen=0;
    if(hf->read(base,&n,4)||n<3||n>limit)return 0;
    /* As in ownership.c, both catalogue and inventory must be loaded. */
    uint32_t status[2];
    uintptr_t at=base+4+(184+24+4)*limit+0x64;
    if(hf->read(at,status,sizeof status)||status[0]!=2||status[1]!=2)return 0;
    /* Read bounded batches. The catalogue can change between calls. */
    for(unsigned first=0;first<n;first+=64){
        uint32_t rows[64][46];
        unsigned count=n-first<64?n-first:64;
        if(hf->read(base+4+first*184,rows,count*184))return 0;
        for(unsigned j=0;j<count;j++){
            const uint32_t *r=rows[j];
            for(unsigned k=0;k<3;k++)if(r[1]==sample_mix[k]){
                if((seen&(1u<<k))||r[2]!=r[1]||r[3]!=15||r[44]>sample_cap[k])return 0;
                seen|=1u<<k;
                out->count[k]=r[44];
            }
        }
    }
    return seen==7;
}
static uintptr_t sample_account(HefSamples *out)
{
    if(!hf->global)return 0;
    unsigned state=hf->game_state(owner);
    if(state!=HF_STATE_SHIP && state!=HF_STATE_MISSION)return 0;
    uintptr_t p=(uintptr_t)hf_global_Progression(owner);
    uint32_t login;
    uint8_t pending;
    if(!p||hf->read(p+offsetof(HfProgression,login),&login,4)||login!=12||
       hf->read(p+offsetof(HfProgression,pending_buy),&pending,1)||pending)return 0;
    HefSamples tmp={0};
    unsigned moved=sample_table(p+SAMPLE_MOVED,40960,&tmp);
    if(!moved&&!sample_table(p+0x1ce0,4096,&tmp)){
        static ULONGLONG retry;
        if(GetTickCount64()>=retry){
            uint32_t a=0,b=0;
            hf->read(p+SAMPLE_MOVED,&a,4);
            hf->read(p+0x1ce0,&b,4);
            hf->log(owner,"Local sample catalogue rejected movedCount=%u originalCount=%u (loading, layout, IDs or bounds)",a,b);
            retry=GetTickCount64()+10000;
        }
        return 0;
    }
    *out=tmp;
    return p;
}
/* HellForge relocates the count operand at entry+16. Validate its entire
   reviewed prologue with only that documented displacement changed. */
static HfFn_RemoveItemAmount sample_remove(void)
{
    static HfFn_RemoveItemAmount validated;
    if(validated)return validated;
    HfFn_RemoveItemAmount fn=hf_fn_RemoveItemAmount(owner);
    if(fn)return fn;
    uintptr_t game=(uintptr_t)GetModuleHandleA("game.dll");
    uint8_t actual[20],pin[]={0x85,0xd2,0x0f,0x84,0x91,0,0,0,0x53,0x48,0x83,0xec,0x20,0x44,0x8b,0x91,0,0,0,0};
    uint32_t offset=SAMPLE_MOVED;
    memcpy(pin+16,&offset,4);
    if(!game||hf->read(game+0x136f5e0,actual,sizeof actual)||memcmp(actual,pin,sizeof pin))return NULL;
    hf->log(owner,"Sample removal validated against relocated catalogue prologue");
    validated=(HfFn_RemoveItemAmount)(game+0x136f5e0);
    return validated;
}
static unsigned sample_own_write;
static int samples(unsigned op,unsigned tier,uint32_t value,uint32_t expected,HefSamples *out)
{
    if(!out||tier>=3||op>HEF_SAMPLE_SPEND)return HEF_SAMPLE_RANGE;
    uintptr_t p=sample_account(out);
    if(!p)return HEF_SAMPLE_UNAVAILABLE;
    if(op==HEF_SAMPLE_READ)return HEF_SAMPLE_OK;
    uint32_t old=out->count[tier],cap=sample_cap[tier];
    if(old!=expected)return HEF_SAMPLE_STALE;
    if(value>cap||(op==HEF_SAMPLE_SPEND&&value>old)||(op==HEF_SAMPLE_ADD&&value>cap-old))
        return HEF_SAMPLE_RANGE;
    uint32_t target=op==HEF_SAMPLE_SET?value:op==HEF_SAMPLE_ADD?old+value:old-value;
    if(target==old)return HEF_SAMPLE_OK;
    if(target>old){
        HfFn_AddItemAmount add=hf_fn_AddItemAmount(owner);
        if(!add)return HEF_SAMPLE_UNAVAILABLE;
        ++sample_own_write;
        add((void*)p,sample_mix[tier],target-old,0,NULL,0);
        --sample_own_write;
    }else{
        HfFn_RemoveItemAmount take=sample_remove();
        if(!take)return HEF_SAMPLE_UNAVAILABLE;
        ++sample_own_write;
        take((void*)p,sample_mix[tier],old-target);
        --sample_own_write;
    }
    int verified=sample_account(out)==p&&out->count[tier]==target;
    hf->log(owner,"HEF local samples tier=%u before=%u target=%u verified=%d",tier,old,target,verified);
    return verified?HEF_SAMPLE_OK:HEF_SAMPLE_UNVERIFIED;
}
