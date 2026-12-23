/* Included by status.c. One shared receiver snapshot per pulse batch.
   Never retain engine pointers across calls or remove statuses on exit. */
typedef struct {
    HefFieldId id;
    HefFieldDef def;
    float center[3];
    double age, next;
    unsigned pulses, accepted, refused;
    int outline, replica;
    uint64_t shared,remote,requester;
    unsigned flags,threshold,broken,handle;
    void *model,*world;
    uint32_t tracked;
    float last[2];
} Field;
static Field fields[64];
static HefFieldId serial;
static unsigned live_fields;
static HfFn_UnitNodeWorldPosition world_position;

static int field_authority(void)
{
    if (!hf->session || hf->game_state(owner)!=HF_STATE_MISSION) return 0;
    HfSession session={0};
    hf->session(owner,&session);
    return session.role==HF_SESSION_SOLO || session.role==HF_SESSION_HOST;
}

static int field_mapping(void)
{
    if (!descriptor) descriptor=hf_fn_EntityDescriptor(owner);
    if (!resolve) resolve=hf_fn_UnitFromHandle(owner);
    if (!world_position) world_position=hf_fn_UnitNodeWorldPosition(owner);
    return descriptor && resolve && world_position && hf->size>=offsetof(HfApi,global)+sizeof(hf->global) && hf->global;
}
static int point_ok(const float *p)
{
    return p && isfinite(p[0]) && isfinite(p[1]) && isfinite(p[2]);
}
static unsigned receiver_position(uint32_t entity,float out[3])
{
    AvatarRecord row;
    uint8_t *data=descriptor(entity);
    if (!data || hf->read((uintptr_t)data,&row,sizeof row) || row.avatar!=entity ||
        !row.resource || !row.unit || row.unit==UINT32_MAX || !resolve(row.unit)) return 0;
    const float *p=world_position(row.unit,0);
    if (!p || hf->read((uintptr_t)p,out,12) || !point_ok(out)) return 0;
    return row.resource==UINT64_C(0x4D1C334D294DFA97)?HEF_PLAYERS:HEF_OTHER_RECEIVERS;
}
static uint32_t local_entity(void)
{
    AvatarRecord row;
    return current_record(&row)?row.avatar:local_avatar;
}
static int self_position(float out[3])
{
    if (!out || hf->game_state(owner)!=HF_STATE_MISSION || !field_mapping()) return 0;
    uint32_t id=local_entity();
    return id && receiver_position(id,out)==HEF_PLAYERS;
}

static HefFieldId place_impl(const HefFieldDef *d,const float center[3],int persistent);
static HefFieldId place_field(const HefFieldDef *d,const float center[3]){return place_impl(d,center,0);}
static HefFieldId place_impl(const HefFieldDef *d,const float center[3],int persistent)
{
    int replica=!field_authority();
    if (!d || d->size<sizeof *d || !point_ok(center) ||
        (replica && (!hf->session || hf->game_state(owner)!=HF_STATE_MISSION ||
          d->targets!=HEF_LOCAL_PLAYER || (!d->lifetime && !persistent))) ||
        ((d->targets&HEF_LOCAL_PLAYER) && (!d->custom_status || (d->targets&HEF_PLAYERS))) ||
        (d->kind!=HEF_HAZARD && d->kind!=HEF_GROUND) || !d->targets || (d->targets&~7u) ||
        !(d->radius>0 && d->radius<=100) || !(d->interval>=0.25f && d->interval<=60) ||
        !(d->lifetime>=0 && d->lifetime<=3600) ||
        (d->kind==HEF_GROUND && ((!d->lifetime && !persistent) || !(d->half_height>0 && d->half_height<=10))) ||
        (!!d->custom_status==!!d->native_status) || !field_mapping()) return 0;
    if (d->custom_status) {
        AcquireSRWLockShared(&registry_lock);
        Registered *r=lookup(d->custom_status);
        int ok=r && r->def.kind==HEF_STATUS_CUSTOM;
        ReleaseSRWLockShared(&registry_lock);
        if (!ok) return 0;
    } else if (!hf->apply_status || d->native_status>=72 || !(d->buildup>0 && d->buildup<=1000)) return 0;
    for (unsigned i=0;i<64;i++) if (!fields[i].id) {
        Field *f=&fields[i];
        *f=(Field){.id=++serial,.def=*d,.replica=replica};
        memcpy(f->center,center,12);
        ++live_fields;
        hf->log(owner,"HEF field #%llu kind=%u at %.2f %.2f %.2f radius=%.2f life=%.2f interval=%.2f native=%u custom=%llu",
            f->id,d->kind,center[0],center[1],center[2],d->radius,d->lifetime,d->interval,d->native_status,d->custom_status);
        return f->id;
    }
    return 0;
}
#include "field_model.inc"
static void send_cancel(Field *f);
static int cancel_field(HefFieldId id)
{
    if (id) for (unsigned i=0;i<64;i++) if (fields[i].id==id) {
        Field *f=&fields[i];
        hf->log(owner,"HEF field #%llu ended pulses=%u accepted=%u refused=%u",id,f->pulses,f->accepted,f->refused);
        send_cancel(f);detach_model(f);f->id=0;
        --live_fields;
        return 1;
    }
    return 0;
}
static void publish_fields(void);
static void fields_clear(void)
{
    if (live_fields) for (unsigned i=0;i<64;i++) cancel_field(fields[i].id);
    publish_fields();
}

typedef struct { uint32_t entity,index; } ReceiverPair;
static ReceiverPair pairs[65536];
static unsigned snapshot(uint32_t *empty)
{
    /* SDK 20 StatusReceivers map, build 25480438. */
    struct { uintptr_t entries; uint32_t capacity, sentinel; } map;
    uintptr_t base=(uintptr_t)hf_global_StatusReceivers(owner);
    if (!base || hf->read(base+0x12c0,&map,sizeof map) || !map.entries ||
        !map.capacity || map.capacity>65536 ||
        hf->read(map.entries,pairs,map.capacity*sizeof pairs[0])) return 0;
    *empty=map.sentinel;
    return map.capacity;
}
static int inside(const Field *f,const float p[3])
{
    float x=p[0]-f->center[0],y=p[1]-f->center[1],z=p[2]-f->center[2];
    float d=x*x+y*y;
    if (f->def.kind==HEF_HAZARD) d+=z*z;
    else if (fabsf(z)>f->def.half_height) return 0;
    return d<=f->def.radius*f->def.radius;
}
#include "field_overlay.inc"
#include "field_net.inc"

static void fields_tick(float dt)
{
    if (!live_fields) { if(visible) publish_fields(); return; }
    if (hf->game_state(owner)!=HF_STATE_MISSION) { fields_clear(); return; }
    int replica=!field_authority();
    if (!isfinite(dt) || dt<=0) return;
    HefFieldId due[64]={0};
    unsigned n=0, slots[64];
    for (unsigned i=0;i<64;i++) {
        Field *f=&fields[i];
        if (!f->id) continue;
        if(f->broken || f->replica!=replica){cancel_field(f->id);continue;}
        f->age+=dt;
        if (f->def.lifetime && f->age>=f->def.lifetime) { cancel_field(f->id); continue; }
        if (f->age<f->next) continue;
        f->next=f->age+f->def.interval;
        due[i]=f->id;
        slots[n++]=i;
        ++f->pulses;
    }
    publish_fields();
    if (!n) return;
    int need_map=0;
    for(unsigned j=0;j<n;j++){
        unsigned i=slots[j]; Field *f=&fields[i];
        if(f->id!=due[i])continue;
        if(f->def.targets&3u)need_map=1;
        if(!(f->def.targets&HEF_LOCAL_PLAYER))continue;
        float p[3];uint32_t id=local_entity();
        if(!id || receiver_position(id,p)!=HEF_PLAYERS){f->tracked=0;continue;}
        if(f->flags&HEF_MOVING){
            float dist=hypotf(p[0]-f->last[0],p[1]-f->last[1]);
            int moved=f->tracked==id && dist>0.04f && dist<4;
            f->last[0]=p[0];f->last[1]=p[1];f->tracked=id;
            if(!moved)continue;
        }
        if(inside(f,p)){
            int ok=apply_target(f->def.custom_status,id);
            if(f->id==due[i]){
                if(ok)++f->accepted;else ++f->refused;
            }
        }
    }
    uint32_t empty=0;
    unsigned capacity=need_map?snapshot(&empty):0, located=0;
    for (unsigned k=0;k<capacity;k++) {
        uint32_t id=pairs[k].entity;
        if (!id || id==empty || id==UINT32_MAX || pairs[k].index>=capacity) continue;
        float p[3];
        unsigned category=receiver_position(id,p);
        if (!category) continue;
        ++located;
        for (unsigned j=0;j<n;j++) {
            unsigned i=slots[j];
            Field *f=&fields[i];
            if (f->id!=due[i] || !(category&f->def.targets) || !inside(f,p)) continue;
            int ok=f->def.custom_status ? apply_target(f->def.custom_status,id) :
                hf->apply_status(owner,id,f->def.native_status,f->def.buildup);
            /* A consumer can cancel and replace the field while handling a pulse. */
            if (f->id!=due[i]) continue;
            if (ok && (f->def.custom_status || ok!=HF_ACT_WAITING)) ++f->accepted; else ++f->refused;
        }
    }
    for (unsigned j=0;j<n;j++) {
        Field *f=&fields[slots[j]];
        if (f->id==due[slots[j]] && (f->pulses==1 || !(f->pulses%20)))
            hf->log(owner,"HEF field #%llu map=%u located=%u pulses=%u accepted=%u refused=%u",
                f->id,capacity,located,f->pulses,f->accepted,f->refused);
    }
}
