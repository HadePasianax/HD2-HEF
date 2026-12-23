/* Consumers register identical templates locally. Only the host chooses coordinates. */
typedef struct { uint64_t key; HefFieldDef d,base; char name[96]; unsigned flags,threshold,base_threshold; uint64_t model; } Template;
static Template **templates;
static unsigned template_capacity;
static unsigned template_count;
static int channel;
static uint64_t received,host_seen;
static struct {uint64_t peer,last;uint32_t entity;} avatars[4];
typedef struct {uint64_t magic,key,id;float p[3];uint32_t op;} Packet;
#define FIELD_MAGIC UINT64_C(0x4845464649454c31)
static Template *template_for(uint64_t key){
    for(unsigned i=0;i<template_count;i++)if(templates[i]->key==key)return templates[i];
    return NULL;
}
static uint64_t register_field(const char *name,const HefFieldDef *d,unsigned flags){
    uint64_t key=key_id(name);
    if(!key || !d || d->size<sizeof *d || !d->custom_status || d->native_status ||
       (d->kind!=HEF_GROUND && d->kind!=HEF_HAZARD) || !(d->targets&HEF_LOCAL_PLAYER) || (d->targets&~6u) ||
       (flags&~31u))return 0;
    AcquireSRWLockExclusive(&registry_lock);
    Template *added=NULL;
    if(!template_for(key)&&grow_rows((void**)&templates,&template_capacity,template_count+1,sizeof *templates,HEF_TEMPLATE_LIMIT))
        added=calloc(1,sizeof *added);
    if(!added){ReleaseSRWLockExclusive(&registry_lock);return 0;}
    *added=(Template){.key=key,.d=*d,.base=*d,.flags=flags};
    strcpy(added->name,name);
    templates[template_count++]=added;
    ReleaseSRWLockExclusive(&registry_lock);
    hf->log(owner,"HEF shared field %s id=%llu",name,key);
    return key;
}
static int destructible(uint64_t key,uint32_t force,uint64_t model){
    Template *t=template_for(key);
    if(!t || !force || force>255)return 0;
    t->base_threshold=force;t->threshold=force;t->model=model;return 1;
}
static uint32_t net_role(void){
    HfSession s={0};
    if(hf->session)hf->session(owner,&s);
    return s.role;
}
static void field_send(uint64_t to,Packet *p){
    int ok=channel && hf->send && !hf->send(owner,to,p,sizeof *p);
    hf->log(owner,"HEF field message op=%u id=%llu queued=%d",p->op,p->id,ok);
}
static void send_cancel(Field *f){
    if(f->shared && !f->replica && net_role()==HF_SESSION_HOST){
        Packet p={FIELD_MAGIC,f->shared,f->id,{0},2};
        field_send(HF_TO_ALL,&p);
    }
}
static HefFieldId shared_spawn(Template *t,const float *p,uint64_t remote_id){
    HefFieldDef d=t->d;
    if(remote_id)d.targets=HEF_LOCAL_PLAYER;
    HefFieldId id=place_impl(&d,p,t->threshold!=0);
    if(!id)return 0;
    for(unsigned i=0;i<64;i++)if(fields[i].id==id){
        fields[i].threshold=t->threshold;attach_model(&fields[i],t->model);
        fields[i].shared=t->key;fields[i].flags=t->flags;fields[i].remote=remote_id;
        break;
    }
    if(t->flags&(HEF_OUTLINE|HEF_COIL))outline_ground(id);
    if(!remote_id && net_role()==HF_SESSION_HOST){
        Packet msg={FIELD_MAGIC,t->key,id,{p[0],p[1],p[2]},1};
        field_send(HF_TO_ALL,&msg);
    }
    return id;
}
static HefFieldId place_shared(uint64_t key,const float *p){
    Template *t=template_for(key);
    return t && field_authority()?shared_spawn(t,p,0):0;
}
static int at_feet(uint64_t key){
    Template *t=template_for(key);
    if(!t || !(t->flags&HEF_FEET) || hf->game_state(owner)!=HF_STATE_MISSION)return 0;
    if(net_role()==HF_SESSION_JOINER){
        Packet msg={FIELD_MAGIC,key,0,{0},3};
        return channel && hf->send && !hf->send(owner,HF_TO_HOST,&msg,sizeof msg);
    }
    float p[3];
    return self_position(p) && place_shared(key,p);
}
static void avatar_spawn(HfMod *mod,const HfPlayerEvent *e,void *user){
    if(!e->peer || !e->entity)return;
    for(unsigned i=0;i<4;i++)if(!avatars[i].peer || avatars[i].peer==e->peer){
        avatars[i].peer=e->peer;avatars[i].entity=e->entity;return;
    }
}
static uint64_t *allowed,nonce;
static unsigned allowed_capacity;
static unsigned allowed_count;
static struct {uint64_t key,serial,until;uint32_t avatar,op;} pending_self[8];
static int permitted(uint64_t key){
    for(unsigned i=0;i<allowed_count;i++)if(allowed[i]==key)return 1;
    return 0;
}
static int allow_self(HefStatusId id){
    if(permitted(id))return 1;
    if(!id || !lookup(id) || !grow_rows((void**)&allowed,&allowed_capacity,allowed_count+1,sizeof *allowed,HEF_STATUS_LIMIT))return 0;
    allowed[allowed_count++]=id;
    return 1;
}
static int request_self(HefStatusId id,int cancel){
    if(!permitted(id))return 0;
    if(net_role()!=HF_SESSION_JOINER || hf->game_state(owner)!=HF_STATE_MISSION)
        return cancel?cancel_self(id):apply_self(id);
    if(!channel || !hf->send || !local_entity())return 0;
    Packet msg={FIELD_MAGIC,id,++nonce,{0},cancel?5u:4u};
    unsigned i=nonce%8;
    pending_self[i].key=id;pending_self[i].serial=nonce;
    pending_self[i].until=GetTickCount64()+5000;
    pending_self[i].avatar=local_entity();pending_self[i].op=msg.op;
    int sent=!hf->send(owner,HF_TO_HOST,&msg,sizeof msg);
    if(!sent)pending_self[i].serial=0;
    hf->log(owner,"HEF self request=%llu key=%llu queued=%d",nonce,id,sent);
    return sent;
}
static int from_host(uint64_t sender){
    if(!hf->global || !sender)return 0;
    HfLocalUser *u=hf_global_LocalUser(owner);
    uint64_t peer=0;
    return u && !hf->read((uintptr_t)&u->host_peer,&peer,8) && peer==sender;
}
static void field_message(HfMod *mod,const HfEventInfo *info,void *user){
    const HfMessageEvent *e=(const HfMessageEvent*)info;
    Packet m;
    if(!e->from || e->bytes!=sizeof m || hf->game_state(owner)!=HF_STATE_MISSION)return;
    memcpy(&m,e->data,sizeof m);
    if(m.magic!=FIELD_MAGIC)return;
    if(m.op==4 || m.op==5){
        if(net_role()==HF_SESSION_HOST && permitted(m.key) && m.id){
            m.op+=2;field_send(e->from,&m);
        }
        return;
    }
    if(m.op==6 || m.op==7){
        unsigned i=m.id%8;
        if(net_role()!=HF_SESSION_JOINER || !from_host(e->from) || !m.id ||
           pending_self[i].serial!=m.id || pending_self[i].key!=m.key ||
           pending_self[i].op+2!=m.op || pending_self[i].until<GetTickCount64() ||
           pending_self[i].avatar!=local_entity())return;
        pending_self[i].serial=0;
        int ok=m.op==7?cancel_self(m.key):apply_self(m.key);
        hf->log(owner,"HEF self approved request=%llu applied=%d",m.id,ok);
        return;
    }
    Template *t=template_for(m.key);
    if(m.magic!=FIELD_MAGIC || !t)return;
    if(net_role()==HF_SESSION_HOST && m.op==3 && (t->flags&HEF_FEET)){
        for(unsigned i=0;i<4;i++)if(avatars[i].peer==e->from){
            float p[3];uint64_t now=GetTickCount64();
            if(t->flags&HEF_TOGGLE)for(unsigned j=0;j<64;j++)
                if(fields[j].id && fields[j].requester==e->from && fields[j].shared==t->key){
                    cancel_field(fields[j].id);return;
                }
            if(now-avatars[i].last>=250 && field_mapping() &&
               receiver_position(avatars[i].entity,p)==HEF_PLAYERS){
                avatars[i].last=now;
                HefFieldId id=place_shared(t->key,p);
                if(id)for(unsigned j=0;j<64;j++)if(fields[j].id==id)fields[j].requester=e->from;
            }
            return;
        }
        hf->log(owner,"HEF feet request missing peer avatar");
        return;
    }
    if(net_role()!=HF_SESSION_JOINER || !hf->global || !m.id)return;
    HfLocalUser *u=hf_global_LocalUser(owner);
    uint64_t peer;
    if(!u || hf->read((uintptr_t)&u->host_peer,&peer,8) || peer!=e->from)return;
    if(host_seen!=peer){received=0;host_seen=peer;}
    if(m.op==1 && m.id>received && shared_spawn(t,m.p,m.id))received=m.id;
    if(m.op==2)for(unsigned i=0;i<64;i++)
        if(fields[i].remote==m.id && fields[i].shared==m.key)cancel_field(fields[i].id);
}
