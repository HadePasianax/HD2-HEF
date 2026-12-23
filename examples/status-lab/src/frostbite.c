#define WIN32_LEAN_AND_MEAN
#ifndef FROST_DAMAGE_NAME
#define FROST_DAMAGE_NAME "hade/lab/frostbite_tick"
#endif
#include <windows.h>
#include <math.h>
#include <string.h>
#include <stdio.h>
#include "hellforge_mod.h"

/* Prototype native carrier. All calls and row swaps run on the game thread.
   The gas row is private only during the marked application. The game's
   status updater owns the damage ticks and per-target timer. */
typedef struct {
    uint32_t entity;
    float left, slow, duration;
    int player, hot, added_cold, pending;
    float check_time;
    unsigned checks;
} Frost;
static const HfApi *host;
static HfMod *owner;
static Frost effects[128];
static HfFn_ApplyStatus original;
static HfFn_QueueStatusRequest queue_status;
static HfFn_HasStatus has_status;
static HfFn_RemoveStatus remove_status;
static HfFn_EntityDescriptor describe;
static const float marker=997.125f;
static uint32_t frost_damage;
static int damage_ready;

/* The SDK allocates by copying a donor. Keep the ordinary ballistic element
   rather than inheriting gas metadata. Set the private row once at data load. */
static void setup_damage(HfMod *mod,HfEvent event,void *user)
{
    HfDamageInfo *row=(HfDamageInfo *)host->damage_row(frost_damage);
    damage_ready=0;
    if(!row || row->id!=frost_damage){
        host->log(mod,"Frostbite private damage unavailable");
        return;
    }
    HfDamageInfo profile={.id=frost_damage,.standard_damage=25,.durable_damage=25};
    memcpy(profile._unknown_28,row->_unknown_28,sizeof profile._unknown_28);
    for(unsigned i=0;i<4;i++){
        HfField ap=HF_FIELD_AT(DamageInfo,armor_penetration,i);
        HfLiveValue v={0};
        /* Read penetration numbers alone. No gas damage, flags or status payloads. */
        profile.armor_penetration[i]=(host->get_live && host->get_live(mod,532,&ap,&v) &&
            v.base.type==HF_TYPE_U32 && v.base.number>=0 && v.base.number<=10)?
            (uint32_t)v.base.number:5;
    }
    *row=profile;
    damage_ready=1;
    host->log(mod,"Frostbite damage=%u ballistic donor=%u 25/25 AP=%u/%u/%u/%u",frost_damage,
        HF_DAMAGE_P2_PEACEMAKER,row->armor_penetration[0],row->armor_penetration[1],
        row->armor_penetration[2],row->armor_penetration[3]);
}
static int particle_api_noted;

static void note_particle_api(void)
{
    if(particle_api_noted)return;
    HfEngineApi *engine=hf_global_EngineApi(owner);
    uintptr_t table=0;
    /* ScriptApi's World table, immediately before Application and Unit.
       This diagnostic reads entries only. */
    if(!engine || host->read((uintptr_t)engine+8,&table,8) || !table)return;
    particle_api_noted=1;
    host->log(owner,"Frostbite particle research: World API entries follow");
    for(unsigned i=0;i<32;++i) {
        uintptr_t function=0;
        unsigned char code[32];
        if(host->read(table+8*i,&function,8) || !function ||
           host->read(function,code,sizeof code))continue;
        char hex[97];
        for(unsigned j=0;j<sizeof code;++j)
            snprintf(hex+3*j,4,"%02x ",code[j]);
        host->log(owner,"Frostbite World slot=%u exeRva=0x%llx code=%s",i,
                  (unsigned long long)(function-(uintptr_t)GetModuleHandleW(NULL)),hex);
    }
}

static Frost *find(uint32_t entity)
{
    for (unsigned i=0;i<128;++i)
        if(effects[i].entity==entity)return &effects[i];
    return NULL;
}

/* Use a ticking category without gas presentation for players only.
   Enemy receiver support remains the proven Gas carrier. */
enum { FROST_PLAYER_DOT=24 };
static uint32_t dot_type(const Frost *f)
{
    return f->player ? FROST_PLAYER_DOT : HF_STATUS_GAS;
}

static void apply_hook(void *receivers,uint32_t entity,uint32_t type,
                       uint32_t r9,float buildup,uint32_t s6,uint64_t s7)
{
    Frost *f=find(entity);
    int dot=type==FROST_PLAYER_DOT || type==HF_STATUS_GAS;
    if(buildup==marker && (dot || type==51 || type==HF_STATUS_FLAMER_SLOWED) &&
       (!f || (dot && (type!=dot_type(f) || !f->pending))))return;
    if(f && f->player && f->hot && type==50)return;
    if(f && type==51 && buildup!=marker)f->added_cold=0;
    if(!f || (!dot && type!=51 && type!=HF_STATUS_FLAMER_SLOWED) || buildup!=marker) {
        original(receivers,entity,type,r9,buildup,s6,s7);
        return;
    }
    if(dot) {
        note_particle_api();
        f->pending=0;
    }
    uintptr_t game=(uintptr_t)GetModuleHandleW(L"game.dll"), prior=0;
    uintptr_t cell=game+0x37C5C50+8*type;
    static _Alignas(16) unsigned char row[152];
    if(!game || host->read(cell,&prior,8) || !prior ||
       host->read(prior,row,sizeof row)) {
        host->log(owner,"Frostbite native carrier row unavailable for entity=%u",entity);
        f->left=0;
        return;
    }
    uint32_t id;memcpy(&id,row,4);
    if(id!=type){f->left=0;return;}
    float remaining=f->left>0?f->left:0.1f;
    memcpy(row+0x28,&remaining,4);
    float strength=f->slow;
    if(type==HF_STATUS_FLAMER_SLOWED)memcpy(row+0x24,&strength,4);
    uint32_t flags;memcpy(&flags,row+0x64,4);
    if(dot)flags&=~8u;
    if(type==HF_STATUS_FLAMER_SLOWED)flags|=8u;
    memcpy(row+0x64,&flags,4);
    if(dot)memcpy(row+0x2C,&frost_damage,4);
    uintptr_t replacement=(uintptr_t)row;
    if(host->write(cell,&replacement,8)){f->left=0;return;}
    original(receivers,entity,type,r9,100,s6,s7);
    int restored=host->write(cell,&prior,8)==0;
    host->log(owner,"Frostbite native application entity=%u player=%d type=%u slow=%.2f seconds=%.2f rowRestored=%d",
              entity,f->player,type,strength,f->duration,restored);
    if(!restored) {
        /* Keep the private row alive if the host refuses restoration. */
        static unsigned char retained[152];
        memcpy(retained,row,152);
        replacement=(uintptr_t)retained;
        host->write(cell,&replacement,8);
        host->log(owner,"Frostbite ERROR: native row pointer restoration failed");
    }
}

static void remove_if_active(void*,uint32_t,uint32_t);

extern uint32_t LabLocalEntity(void);
int HefFrostApply(uint32_t entity,float seconds,float slow)
{
    if(!damage_ready || !original || host->game_state(owner)!=HF_STATE_MISSION ||
       !(seconds>=0.1f && seconds<=60) || !(slow>=0 && slow<=0.9f)) {
        if(host)host->log(owner,"Frostbite refused: native hook, mission or parameters unavailable");
        return 0;
    }
    HfSession session={0};
    if(!host->session)return 0;
    host->session(owner,&session);
    if(session.role==HF_SESSION_JOINER && entity!=LabLocalEntity())return 0;
    if(!queue_status)queue_status=hf_fn_QueueStatusRequest(owner);
    if(!describe)describe=hf_fn_EntityDescriptor(owner);
    if(!has_status)has_status=hf_fn_HasStatus(owner);
    if(!remove_status)remove_status=hf_fn_RemoveStatus(owner);
    void *receivers=hf_global_StatusReceivers(owner);
    if(!queue_status || !describe || !has_status || !remove_status || !receivers) {
        host->log(owner,"Frostbite mappings queue=%d descriptor=%d has=%d remove=%d receivers=%d",
                  !!queue_status,!!describe,!!has_status,!!remove_status,!!receivers);
        return 0;
    }
    uint8_t *descriptor=describe(entity);
    uint64_t resource=0;
    uint32_t actual=0;
    if(!descriptor || host->read((uintptr_t)descriptor,&resource,8) ||
       host->read((uintptr_t)descriptor+8,&actual,4) || actual!=entity)return 0;
    HfCombatQueues *queues=hf_global_CombatQueues(owner);
    uint32_t queued;
    if(!queues || host->read((uintptr_t)&queues->status_count,&queued,4) || queued>=4093)return 0;
    Frost *f=find(entity);
    /* Repeated exposure refreshes the deadline without resetting native DOT
       progress or duplicating queued carriers on every field pulse. */
    if(f && f->left>0 && f->slow==slow && f->duration==seconds) {
        f->left=seconds;
        return 1;
    }
    if(!f)for(unsigned i=0;i<128;++i)if(!effects[i].entity){f=&effects[i];break;}
    if(!f)return 0;
    int player=resource==UINT64_C(0x4D1C334D294DFA97);
    if(player && !f->entity && has_status(receivers,entity,FROST_PLAYER_DOT)) {
        host->log(owner,"Frostbite skipped: player %u already has Pure Damage",entity);
        return 0;
    }
    int was_hot=f->hot || (player && has_status(receivers,entity,50));
    int own_cold=f->added_cold;
    *f=(Frost){entity,seconds,slow,seconds,player,was_hot,own_cold,1};
    if(player && was_hot)remove_if_active(receivers,entity,50);
    else if(player && !has_status(receivers,entity,51)) {
        f->added_cold=1;
        queue_status(NULL,51,entity,marker,entity,0);
    }
    queue_status(NULL,HF_STATUS_FLAMER_SLOWED,entity,marker,entity,0);
    queue_status(NULL,dot_type(f),entity,marker,entity,0);
    return 1;
}

static void remove_if_active(void *receivers,uint32_t entity,uint32_t type)
{
    if(receivers && has_status(receivers,entity,type))
        remove_status(receivers,entity,type);
}

/* HasStatus can remain true after the native instance list is empty.
   Never force-remove timed carriers. Their rows already contain the remaining lifetime. */
static void tick(HfMod *mod,float dt,void *user)
{
    if(!isfinite(dt) || dt<=0)return;
    int mission=host->game_state(mod)==HF_STATE_MISSION;
    void *receivers=hf_global_StatusReceivers(mod);
    for(unsigned i=0;i<128;++i) {
        Frost *f=&effects[i];
        if(!f->entity)continue;
        uint8_t *descriptor=describe?describe(f->entity):NULL;
        if(!mission || !descriptor) {
            *f=(Frost){0};continue;
        }
        if((f->left-=dt)>0) {
            if(f->hot && receivers && has_status(receivers,f->entity,50))
                remove_status(receivers,f->entity,50);
            f->check_time+=dt;
            if(receivers && f->check_time>=0.25f) {
                f->check_time=0;
                if(f->player && f->checks++%4==0)
                    host->log(owner,"Frostbite player=%u PureDamage=%d Gas=%d Slow=%d remaining=%.2f",
                        f->entity,has_status(receivers,f->entity,FROST_PLAYER_DOT),
                        has_status(receivers,f->entity,HF_STATUS_GAS),
                        has_status(receivers,f->entity,HF_STATUS_FLAMER_SLOWED),f->left);
                if(!f->pending && !has_status(receivers,f->entity,dot_type(f))) {
                    f->pending=1;
                    queue_status(NULL,dot_type(f),f->entity,marker,f->entity,0);
                    host->log(mod,"Frostbite renewed native status entity=%u remaining=%.2f",f->entity,f->left);
                }
                if(!has_status(receivers,f->entity,HF_STATUS_FLAMER_SLOWED))
                    queue_status(NULL,HF_STATUS_FLAMER_SLOWED,f->entity,marker,f->entity,0);
                if(f->added_cold && !has_status(receivers,f->entity,51))
                    queue_status(NULL,51,f->entity,marker,f->entity,0);
            }
            continue;
        }
        if(f->hot)queue_status(NULL,50,f->entity,100,f->entity,0);
        host->log(mod,"Frostbite renewal stopped, native expiry entity=%u",f->entity);
        *f=(Frost){0};
    }
}

/* Event amounts are pre-mitigation and simultaneous DOTs may be unrelated. */
static void trace_dot(HfMod *mod,const HfDamageEvent *event,void *user)
{
    if(event->kind!=2)return;
    Frost *f=find(event->target);
    if(f && f->player)host->log(mod,"DOT during Frostbite entity=%u element=%u before mitigation=%d",
        event->target,event->element,event->amount);
}

int HefFrostInit(const HfApi *api,HfMod *mod)
{
    host=api;owner=mod;
    if(!api->damage_row || !api->on || !api->hook_function || !api->write || !api->global || !api->add_damage)return 0;
    const HfDamage damage={sizeof damage,HF_DAMAGE_P2_PEACEMAKER,FROST_DAMAGE_NAME,1};
    frost_damage=api->add_damage(mod,&damage);
    if(!frost_damage)return 0;
    if(hf_on_projectiles_ready(mod,setup_damage,NULL))return 0;
    if(hf_hook_ApplyStatus(mod,apply_hook,&original,100))return 0;
    if(api->subscribe && hf_on_damage(mod,trace_dot,NULL,0))api->log(mod,"DOT diagnostics unavailable");
    return !hf_on_game_thread(mod,tick,NULL);
}
