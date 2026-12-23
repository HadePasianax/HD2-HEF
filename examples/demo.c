#define WIN32_LEAN_AND_MEAN
#include <string.h>
#include "hellforge_mod.h"
#include "hef_discovery.h"
#ifdef ENABLE_SAMPLE_SPEND
#include "purchase.h"
#endif
#include "effects.inc"
#include "filters.inc"

static int action(HfMod *m,unsigned key,int ship){
    static int weapon,strike,linked,maps;
    const HfApi *a=HF_API(m);
    if(key==1)return grow&&service->request_self(grow,0);
    if(!ship){
        if(key==2)return ice_key&&service->at_feet(ice_key);
        if(key==3)return wire_key&&service->at_feet(wire_key);
        if(key==4)return stun_cloud();
        return 0;
    }
    if(key==2)return bulletin();
    if(key==3)return deployment();
    if(key==4){
        HefSamples w={0};
        int rc=service->samples(HEF_SAMPLE_READ,HEF_COMMON,0,0,&w);
        a->log(m,"Local samples result=%d common=%u rare=%u super=%u",rc,w.count[0],w.count[1],w.count[2]);
        return rc==HEF_SAMPLE_OK;
    }
    if(!prepared)return 0;
    if(key==5){
#ifdef ENABLE_SAMPLE_SPEND
        static Purchase pass;
        if(!weapon){
            int rc=purchase(service,&pass);
            a->log(m,"Session pass result=%d",rc);
            if(rc!=HEF_SAMPLE_OK)return 0;
        }
#endif
        if(!select_copy(1,!weapon))return 0;
        weapon=!weapon;
    }else if(key==6){
        if(!select_copy(0,!strike))return 0;
        strike=!strike;
    }else if(key==7){
        if(!rules(!linked))return 0;
        linked=!linked;
    }else if(key==8){
        if(!map_filter(!maps))return 0;
        maps=!maps;
    }else if(key==9){
        static int shared;
        if(!filters->set_sync_policy(RULES,shared?HEF_CONTENT_SYNC_LOCAL:HEF_CONTENT_SYNC_SQUAD))return 0;
        shared=!shared;
        a->log(m,"Rule sync status=%u",filters->sync_status(RULES));
    }else return 0;
    return 1;
}

static void tick(HfMod *m,float dt,void *user){
    const HfApi *a=HF_API(m);
    int state=a->game_state(m), ship=state==HF_STATE_SHIP;
    static ULONGLONG retry;
    if(ship&&!prepared&&GetTickCount64()>=retry){
        retry=GetTickCount64()+1000;
        prepared=prepare(m);
        if(prepared)a->log(m,"Training copies ready");
    }
    static unsigned held;
    DWORD pid=0;
    GetWindowThreadProcessId(GetForegroundWindow(),&pid);
    if(pid!=GetCurrentProcessId()||!(GetAsyncKeyState(VK_CONTROL)&0x8000)||
       !(GetAsyncKeyState(VK_SHIFT)&0x8000)){held=0;return;}
    unsigned keys=0;
    for(unsigned i=1;i<=9;i++)if(GetAsyncKeyState('0'+i)&0x8000)keys|=1u<<i;
    unsigned pressed=keys&~held;held=keys;
    if(!ship&&state!=HF_STATE_MISSION)return;
    for(unsigned i=1;i<=9;i++)if(pressed&(1u<<i))
        a->log(m,"HEF example %u accepted=%d",i,action(m,i,ship));
}

HF_MOD_EXPORT int hellforge_mod_init(const HfApi *api,HfMod *mod){
    if(!api||!mod||api->size<sizeof *api||api->version<20||!api->build_id||
       strcmp(api->build_id(),HF_MAPPINGS_BUILD)||!api->add_weapon||!api->add_stratagem||
       !api->weapon_entity||!api->component_record||!api->on_game_thread)return 1;
    service=HefFindStatusApi();
    filters=HefFindContentApi();
    if(!service||!filters||!copies(api,mod))return 1;
    if(hf_on_game_thread(mod,tick,NULL))return 1;
    effects_init(api,mod);
    return 0;
}
