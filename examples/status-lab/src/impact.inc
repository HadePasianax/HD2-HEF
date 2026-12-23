/* Reliable SDK 16 mod channel. Only the host consumes actual explosion events.
   Peer identity comes from HellForge. The wire protocol carries no coordinates. */
enum { ARM=1, DISARM, ARMED, CLEARED, PLACED, REFUSED };
typedef struct { uint32_t tag,kind,request; } IceMessage;
#define ICE_TAG 0x31454349u
typedef struct { uint64_t peer,deadline; uint32_t request; } RemoteArm;
static RemoteArm remote[4];
static HfPlayerEvent players[4];

static uint32_t sequence,last_role,last_version;
static ULONGLONG awaiting;
static int net_ready;

static uint64_t peer_id(HfMod *mod,int host_peer)
{
    const HfApi *api=HF_API(mod);
    if(!api->global || !api->read)return 0;
    HfLocalUser *u=hf_global_LocalUser(mod);
    uint64_t peer=0;
    if(u) {
        uintptr_t addr=host_peer?(uintptr_t)&u->host_peer:(uintptr_t)&u->peer;
        if(api->read(addr,&peer,8))return 0;
    }
    return peer;
}

static uint32_t sync_arms(HfMod *mod)
{
    const HfApi *api=HF_API(mod);
    HfSession s={0};
    if(api->session)api->session(mod,&s);
    int mission=api->game_state(mod)==HF_STATE_MISSION;
    if(!mission || last_role!=s.role || last_version!=s.version){

        memset(remote,0,sizeof remote);
        memset(players,0,sizeof players);
        armed_until=awaiting=0;
        last_role=s.role;last_version=s.version;
    }
    ULONGLONG now=GetTickCount64();
    if(armed_until<=now)armed_until=0;
    if(awaiting && now>=awaiting){
        api->log(mod,"G-16 host did not acknowledge request %u",sequence);
        awaiting=armed_until=0;
    }
    for(unsigned i=0;i<4;i++)if(remote[i].deadline<=now)remote[i]=(RemoteArm){0};
    return mission?s.role:UINT32_MAX;
}

static void remember_player(HfMod *mod,const HfPlayerEvent *e,void *user)
{
    if(sync_arms(mod)!=HF_SESSION_HOST || !e->peer || !e->entity)return;
    for(unsigned i=0;i<4;i++)if(players[i].peer==e->peer || !players[i].peer){
        players[i]=*e;return;
    }
}

static int transmit(HfMod *mod,uint64_t to,uint32_t kind,uint32_t request)
{
    IceMessage m={ICE_TAG,kind,request};
    int ok=net_ready && !HF_API(mod)->send(mod,to,&m,sizeof m);
    HF_API(mod)->log(mod,"G-16 channel kind=%u request=%u queued=%d",kind,request,ok);
    return ok;
}

static void ice_message(HfMod *mod,const HfEventInfo *info,void *user)
{
    const HfMessageEvent *e=(const HfMessageEvent*)info;
    IceMessage m;
    if(!net_ready || !e->from || e->from>=HF_TO_HOST || e->bytes!=sizeof m)return;
    memcpy(&m,e->data,sizeof m);
    if(m.tag!=ICE_TAG || !m.request)return;
    uint32_t role=sync_arms(mod);
    if(role==HF_SESSION_JOINER){
        if(e->from!=peer_id(mod,1) || m.request!=sequence || m.kind<ARMED || m.kind>REFUSED)return;
        awaiting=0;
        if(m.kind!=ARMED)armed_until=0;
        HF_API(mod)->log(mod,"G-16 host response request=%u %s",m.request,
            m.kind==ARMED?"armed":m.kind==CLEARED?"disarmed":m.kind==PLACED?"field placed":"refused");
        return;
    }
    if(role!=HF_SESSION_HOST || (m.kind!=ARM && m.kind!=DISARM))return;
    RemoteArm *slot=NULL;
    for(unsigned i=0;i<4;i++){
        if(remote[i].peer==e->from){slot=&remote[i];break;}
        if(!remote[i].peer)slot=&remote[i];
    }
    if(m.kind==DISARM){
        if(slot)*slot=(RemoteArm){0};
        transmit(mod,e->from,CLEARED,m.request);
    }else if(slot && impact_ready && service && frost){
        *slot=(RemoteArm){e->from,GetTickCount64()+30000,m.request};
        if(!transmit(mod,e->from,ARMED,m.request))*slot=(RemoteArm){0};
    }else transmit(mod,e->from,REFUSED,m.request);
}

static void toggle_impact(HfMod *mod)
{
    uint32_t role=sync_arms(mod);
    if(role==HF_SESSION_JOINER){
        if(++sequence==0)++sequence;
        if(!transmit(mod,HF_TO_HOST,armed_until?DISARM:ARM,sequence))return;
        awaiting=GetTickCount64()+5000;
    }else if((role!=HF_SESSION_HOST && role!=HF_SESSION_SOLO) || !impact_ready){
        HF_API(mod)->log(mod,"G-16 needs a mission and host explosion listener");
        return;
    }
    armed_until=armed_until?0:GetTickCount64()+30000;
    HF_API(mod)->log(mod,"Lab G-16 %s %s",role==HF_SESSION_JOINER?"requested":"local",
        armed_until?"arm for 30 seconds":"disarm");
}

static void explosion(HfMod *mod,const HfExplosionEvent *e,void *user)
{
    if(e->type!=HF_EXPLOSION_G16_IMPACT_DETONATION || !service)return;
    uint32_t role=sync_arms(mod);
    if(role!=HF_SESSION_HOST && role!=HF_SESSION_SOLO)return;
    RemoteArm request={0};
    if(role==HF_SESSION_HOST){
        uint64_t peer=e->creditor;
        if(!peer && e->owner)for(unsigned i=0;i<4;i++)
            if(players[i].entity==e->owner)peer=players[i].peer;
        if(!peer){
            HF_API(mod)->log(mod,"G-16 ignored: no thrower attribution for owner=%u",e->owner);
            return;
        }
        for(unsigned i=0;i<4;i++)if(remote[i].peer==peer){
            request=remote[i];remote[i]=(RemoteArm){0};break;
        }
        if(!request.peer && peer!=peer_id(mod,0))return;
    }
    if(!request.peer){
        if(!armed_until)return;
        armed_until=0;
    }
    HF_API(mod)->log(mod,"Lab G-16 owner=%u remote request=%u",e->owner,request.request);
    HefFieldId id=service->place_shared(ice_key,e->position);
    if(request.peer)transmit(mod,request.peer,id?PLACED:REFUSED,request.request);
}
