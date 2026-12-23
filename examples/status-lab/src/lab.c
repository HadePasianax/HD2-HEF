#define WIN32_LEAN_AND_MEAN
#include <string.h>
#include "hef_status.h"
#include "hellforge_mod.h"

uint32_t LabLocalEntity(void);
int HefFrostInit(const HfApi*,HfMod*);
int HefFrostApply(uint32_t,float,float);
static int apply_frost(uint32_t entity,float strength,float seconds,void *user){return HefFrostApply(entity,seconds,strength);}
static const HefStatusApi *service;
uint32_t LabLocalEntity(void){return service?service->local_entity():0;}
static HefStatusId grow, shrink, fire, frost;
static uint64_t ice_key,wire_key;
static HfMod *lab_owner;
static int ignite_wire(uint32_t entity,float strength,float seconds,void *user){
    if(!entity || entity!=LabLocalEntity() || !lab_owner)return 0;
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
 if(!original_avatar||entity!=LabLocalEntity()||factor<1||factor>2)return 0;
 speed_entity=entity;speed_factor=factor;
 speed_until=GetTickCount64()+(ULONGLONG)(seconds*1000);
 return 1;
}
static HefStatusId haste;
static unsigned held;
static ULONGLONG armed_until;
static int impact_ready;
static HefFieldId cloud,patch;

static uint64_t area_keys[2];
static int area_status(uint32_t entity,float strength,float seconds,void *user)
{
    const HfApi *api=HF_API(lab_owner);
    uint32_t type=user?HF_STATUS_FIRE:HF_STATUS_STUN_MEDIUM;
    HfSession session={0};
    if(api->session)api->session(lab_owner,&session);
    if(session.role!=HF_SESSION_JOINER)
        return api->apply_status && api->apply_status(lab_owner,entity,type,strength);
    if(entity!=LabLocalEntity())return 0;
    HfFn_QueueStatusRequest queue=hf_fn_QueueStatusRequest(lab_owner);
    HfCombatQueues *q=api->global?hf_global_CombatQueues(lab_owner):NULL;
    uint32_t used;
    if(!queue || !q || api->read((uintptr_t)&q->status_count,&used,4) || used>=4095)return 0;
    queue(NULL,type,entity,strength,entity,0);
    return 1;
}

#include "impact.inc"

static void field_keys(HfMod *mod,unsigned pressed)
{
    if(pressed&128){int ok=service->at_feet(wire_key);HF_API(mod)->log(mod,"Num6 wire request=%d",ok);return;}
    if(pressed&64){toggle_impact(mod);return;}
    int ground=(pressed&32)!=0;
    if(sync_arms(mod)==HF_SESSION_JOINER){
        int sent=service->at_feet(area_keys[ground]);
        HF_API(mod)->log(mod,"Lab area request ground=%d queued=%d",ground,sent);
        return;
    }
    float p[3];
    if (!service->self_position(p)) {
        HF_API(mod)->log(mod,"Lab field unavailable: requires a solo/host mission and a valid local avatar position");
        return;
    }
    HefFieldId *slot=ground?&patch:&cloud;
    if (!service->cancel_field(*slot)) *slot=service->place_shared(area_keys[ground],p);
    else *slot=0;
}
static ULONGLONG retry;
static int waiting, failed;

static int connect(HfMod *mod)
{
    if (service) return 1;
    if (failed || GetTickCount64() < retry) return 0;
    const HefStatusApi *api = HefFindStatusApi();
    if (!api || !api->place_field || !api->self_position || !api->cancel_field || !api->outline_ground || !api->local_entity || !api->register_field || !api->place_shared || !api->at_feet || !api->destructible || !api->allow_self || !api->request_self) {
        if (!waiting) HF_API(mod)->log(mod, "Waiting for one HEF status ABI 1 provider. Enable HEF 0.1.0.");
        waiting = 1;
        retry = GetTickCount64() + 2000;
        return 0;
    }
    const HefStatusDef up = {sizeof up, HEF_STATUS_SCALE, "hade/lab/grow", 1.5f, 3, 2};
    const HefStatusDef down = {sizeof down, HEF_STATUS_SCALE, "hade/lab/shrink", 0.5f, 3, 2};
    grow = api->register_status(&up);
    shrink = api->register_status(&down);
    const HefStatusDef ignite = {sizeof ignite, HEF_STATUS_FIRE, "hade/lab/fire",100,3,0};
    fire = api->register_status(&ignite);
    const HefStatusDef freeze={sizeof freeze,HEF_STATUS_CUSTOM,"hade/lab/frostbite",0.4f,10,0,apply_frost,NULL};
    frost=api->register_status(&freeze);
    const HefStatusDef fast={sizeof fast,HEF_STATUS_CUSTOM,"hade/lab/mission_haste",1.5f,3,0,apply_haste,NULL};
    haste=api->register_status(&fast);
    lab_owner=mod;
    if(!api->allow_self(grow) || !api->allow_self(shrink) || !api->allow_self(fire) || !api->allow_self(frost))return 0;
    for(unsigned i=0;i<2;i++){
        HefStatusDef effect={sizeof effect,HEF_STATUS_CUSTOM,i?"hade/lab/ground_burn":"hade/lab/ems",100,1,0,area_status,i?mod:NULL};
        HefFieldDef area={sizeof area,i?HEF_GROUND:HEF_HAZARD,HEF_LOCAL_PLAYER|HEF_OTHER_RECEIVERS,0,
            api->register_status(&effect),i?3:5,1,i?8:6,.5f,0};
        area_keys[i]=api->register_field(i?"hade/lab/burning_ground":"hade/lab/stun_cloud",&area,HEF_FEET|HEF_TOGGLE);
        if(!area_keys[i])return 0;
    }
    const HefStatusDef burn={sizeof burn,HEF_STATUS_CUSTOM,"hade/lab/wire_ignite",100,1,0,ignite_wire,NULL};
    HefStatusId wire=api->register_status(&burn);
    HefFieldDef d={sizeof d,HEF_GROUND,HEF_LOCAL_PLAYER|HEF_OTHER_RECEIVERS,0,frost,3,1,8,.5f,0};
    ice_key=api->register_field("hade/lab/ice_patch",&d,HEF_OUTLINE);
    d=(HefFieldDef){sizeof d,HEF_GROUND,HEF_LOCAL_PLAYER,0,wire,2,.65f,0,.25f,0};
    wire_key=api->register_field("hade/lab/fire_wire",&d,HEF_MOVING|HEF_COIL|HEF_FEET);
    if(!api->destructible(wire_key,10,UINT64_C(0x39b5d4247f69783d)))return 0;
    if (!ice_key || !wire_key || !grow || !shrink || !fire || !frost || grow == shrink) {
        failed = 1;
        HF_API(mod)->log(mod, "HEF status registration failed. Check the provider log.");
        return 0;
    }
    service = api;
    HF_API(mod)->log(mod,"Lab Num7 stun cloud, Num8 burning ground, Num9 arm Frostbite on next G-16 for 30s");
    HF_API(mod)->log(mod,"Home / Ignite fire=0x%016llx (hosted mission, can damage player)",(unsigned long long)fire);
    HF_API(mod)->log(mod, "HEF Status Lab ready: PgUp grow=0x%016llx PgDown shrink=0x%016llx",
                     (unsigned long long)grow, (unsigned long long)shrink);
    return 1;
}

/* Each key-down edge starts a status once. Both keys cancel only lab effects. */
static void handle_keys(HfMod *mod, unsigned keys, int focused)
{
    unsigned pressed = keys & ~held;
    held = keys;
    int connected = connect(mod);
    if (!focused || !pressed) return;
    if (pressed&240) {
        if (connected) field_keys(mod,pressed);
        return;
    }
    unsigned state = HF_API(mod)->game_state(mod);
    HF_API(mod)->log(mod, "Input %s, game state=%u, HEF=%s",
                     (keys & 8) ? "frostbite" : (keys & 4) ? "ignite" : keys == 3 ? "cancel" : keys == 1 ? "grow" : "shrink",
                     state, connected ? "ready" : "waiting");
    if (!connected) return;
    if (pressed & 8) {
        if(!service->request_self(frost,0))HF_API(mod)->log(mod,"Frostbite refused, check HEF log");
        return;
    }
    if (pressed & 4) {
        if (!service->request_self(fire,0)) HF_API(mod)->log(mod,"Ignite refused. Check HEF log.");
        return;
    }
    if (keys == 3) {
        HefStatusId id = service->active_self();
        if (id == grow || id == shrink) service->request_self(id,1);
        return;
    }
    if (!service->request_self(keys == 1 ? grow : shrink,0))
        HF_API(mod)->log(mod, "HEF could not apply %s. Check the HEF log.", keys == 1 ? "grow" : "shrink");
}

/* Vanilla Plus Megapack 0.2.8 external Mod Bindings Menu ABI v1.
   v1 has no default key argument. Physical shortcuts remain available. */
typedef struct {
    const char *label;
    uint32_t label_id, pad;
    const char *category;
    uint32_t slot, backend;
} BindSpec;
typedef struct { uint32_t backend, slot, reserved[2]; } BindInfo;
typedef struct {
    uint32_t version, size, capacity, pad;
    int32_t (*add)(const char *, const BindSpec *, const char **);
    int32_t (*down)(const char *);
    int32_t (*info)(const char *, BindInfo *);
    uint32_t (*revision)(void);
    int32_t (*ready)(void);
} BindApi;
typedef const BindApi *(*GetBindings)(uint32_t);
static const char *action[] = {"hade.hef_lab.grow", "hade.hef_lab.shrink", "hade.hef_lab.fire", "hade.hef_lab.frostbite","hade.hef_lab.stun_cloud","hade.hef_lab.burning_ground","hade.hef_lab.impact","hade.hef_lab.wire","hade.hef_lab.samples_toggle"};
static const char *label[] = {"Grow", "Shrink", "Ignite", "Frostbite","Stun cloud","Burning ground","Arm G-16 Frostbite","Incendiary wire","Toggle sample admin controls"};
static HMODULE menu;
static ULONGLONG check_at;
static unsigned bound, warned;

static HMODULE find_menu(void)
{
    HMODULE list[1024];
    DWORD bytes = 0;
    if (!K32EnumProcessModules(GetCurrentProcess(),list,sizeof list,&bytes) || bytes > sizeof list) return NULL;
    for (DWORD i=0; i<bytes/sizeof(HMODULE); ++i)
        if (GetProcAddress(list[i],"vpm_mbm_api")) return list[i];
    return NULL;
}

static unsigned menu_input(HfMod *mod)
{
    ULONGLONG now = GetTickCount64();
    if (!menu) {
        if (now < check_at) return 0;
        check_at = now + 3000;
        menu = find_menu();
        if (!menu) {
            if (!(warned & 512)) HF_API(mod)->log(mod,"No Vanilla Plus binding provider yet. Using Page Up/Down.");
            warned |= 512;
            return 0;
        }
        check_at = now;
    }
    HMODULE lease;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,(LPCWSTR)menu,&lease)) {
        menu = NULL; bound = 0; return 0;
    }
    GetBindings get = (GetBindings)(uintptr_t)GetProcAddress(lease, "vpm_mbm_api");
    const BindApi *b = get ? get(1) : NULL;
    unsigned mask = 0;
    if (b && b->version == 1 && b->size >= sizeof(*b) && b->add && b->down &&
        b->info && b->ready && b->ready()) {
        if (now >= check_at) {
            check_at = now + 2000;
            for (unsigned i=0; i<9; ++i) {
                BindInfo info = {0};
                const BindSpec spec = {label[i],0,0,"HEF Status Lab",0,0};
                const char *error = NULL;
                unsigned bit = 1u << i;
                if (!b->info(action[i], &info)) {
                    bound &= ~bit;
                    if (!b->add(action[i],&spec,&error)) {
                        if (!(warned & bit)) HF_API(mod)->log(mod,"Binding %s refused: %s",action[i],error?error:"unknown");
                        warned |= bit;
                        continue;
                    }
                    b->info(action[i],&info);
                }
                if (!(bound & bit)) HF_API(mod)->log(mod, "Registered %s in %s",action[i],
                        info.backend ? "Vanilla Plus overflow (F4)" : "MODS keybinds");
                bound |= bit;
            }
        }
        for (unsigned i=0; i<9; ++i)
            if ((bound & (1u << i)) && b->down(action[i]) > 0) mask |= 1u << i;
    } else {
        if (!get) menu = NULL;
        bound = 0;
        if (!(warned & 1024)) HF_API(mod)->log(mod,"Waiting for Vanilla Plus binding menu readiness");
        warned |= 1024;
    }
    FreeLibrary(lease);
    return mask;
}

#include "samples.inc"

static void war_test_key(HfMod *mod,int focused,int down){
 static int held,active;
 int pressed=focused&&down&&!held;held=down;
 if(!pressed)return;
 const HfApi *api=HF_API(mod);
 if(api->game_state(mod)!=HF_STATE_SHIP||!service||!service->planet_card_text||!service->dispatch){
  api->log(mod,"Ctrl+Alt+F7 test unavailable: requires ship and ready HEF");return;
 }
 int a=service->planet_card_text(93203,UINT32_MAX,active?NULL:"HEF EFFECT TEST",
     "Visual mission effect test. No gameplay modifiers are applied.",0x7293fb8b5dbcd507ULL);
 int b=a&&service->dispatch(93204,0,active?NULL:
     "<i=3>HEF DISPATCH TEST</i>\nStatus Lab registered this dispatch and an empty mission effect.");
 if(a&&b)active=!active;
 else if(a)service->planet_card_text(93203,UINT32_MAX,active?"HEF EFFECT TEST":NULL,
     "Visual mission effect test. No gameplay modifiers are applied.",0x7293fb8b5dbcd507ULL);
 api->log(mod,"Ctrl+Alt+F7 dispatch/effect test active=%d card=%d dispatch=%d. Reopen Z/C to refresh.",active,a,b);
}
static void lab_tick(HfMod *mod, float dt, void *user)
{
    sync_arms(mod);
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    static int auto_registered;
    if(!auto_registered&&service&&haste&&service->planet_card_text&&service->planet_card_status){
        int a=service->planet_card_text(93201,106,"ACCELERATED DEPLOYMENT",
            "Helldivers move 50% faster during missions on Oslo Station.",0x7293fb8b5dbcd507ULL);
        int b=a&&service->planet_card_status(93201,haste);
        if(a&&b){auto_registered=1;HF_API(mod)->log(mod,"Oslo Station mission effect registered automatically planet=106");}
    }
    war_test_key(mod,pid==GetCurrentProcessId(),
        (GetAsyncKeyState(VK_CONTROL)&0x8000)&&(GetAsyncKeyState(VK_MENU)&0x8000)&&
        (GetAsyncKeyState(VK_F7)&0x8000));
    unsigned menu_keys=menu_input(mod);
    sample_keys(mod,pid==GetCurrentProcessId(),(menu_keys&256)!=0);
    unsigned keys = (GetAsyncKeyState(VK_PRIOR) & 0x8000 ? 1u : 0u) |
                    (GetAsyncKeyState(VK_NEXT) & 0x8000 ? 2u : 0u) |
                    (GetAsyncKeyState(VK_HOME) & 0x8000 ? 4u : 0u) |
                    (GetAsyncKeyState(VK_END) & 0x8000 ? 8u : 0u) |
                    (GetAsyncKeyState(VK_NUMPAD7) & 0x8000 ? 16u : 0u) |
                    (GetAsyncKeyState(VK_NUMPAD8) & 0x8000 ? 32u : 0u) |
                    (GetAsyncKeyState(VK_NUMPAD9) & 0x8000 ? 64u : 0u) |
                    (GetAsyncKeyState(VK_NUMPAD6) & 0x8000 ? 128u : 0u);
    handle_keys(mod, keys | (menu_keys&255), pid == GetCurrentProcessId());
}

HF_MOD_EXPORT int hellforge_mod_init(const HfApi *api, HfMod *mod)
{
    if (!api || !mod || api->version < 20 ||
        api->size < offsetof(HfApi, game_state) + sizeof(api->game_state) ||
        !api->build_id || !api->log || !api->game_state || !api->on_game_thread) return 1;
    const char *build = api->build_id();
    if (!build || strcmp(build, HF_MAPPINGS_BUILD)) return 1;
    if (hf_on_game_thread(mod, lab_tick, NULL)) return 1;
    impact_ready=api->subscribe && !hf_on_explosion(mod,explosion,NULL,0);
    net_ready=api->size>=offsetof(HfApi,send)+sizeof(api->send) && api->send && api->session &&
        api->subscribe && api->subscribe(mod,HF_ON_MESSAGE,ice_message,NULL,0);
    if(net_ready)hf_on_player_spawn(mod,remember_player,NULL,0);
    api->log(mod,"G-16 host request channel=%d explosion listener=%d",net_ready,impact_ready);
    /* HEF loads first by ID. The editor reads its catalogue before frame one. */
    if(!HefFrostInit(api,mod))api->log(mod,"Frostbite initialization unavailable");
    lab_owner=mod;
    int hook=api->hook_function?hf_hook_AvatarSettings(mod,speed_settings,&original_avatar,0):1;
    api->log(mod,"Mission haste AvatarSettings hook=%d",hook==0);
    connect(mod);
    return 0;
}
