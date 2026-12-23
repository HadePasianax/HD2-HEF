/* Session registry. Only export data, never touch the launcher or its files. */
typedef struct { unsigned id,time; char text[1024]; } WarNews;
typedef struct { unsigned id,planet,item,uses; } WarEffect;
extern int HefPlanetCardText(uint32_t,uint32_t,const char*,const char*,uint64_t);
extern int HefPlanetCard(uint32_t,uint32_t,uint32_t,uint32_t);
enum { WAR_LIMIT=128 };
static WarNews *news_rows;
static unsigned news_count,news_capacity;
static WarEffect war_rows[16];

static int war_export(void)
{
    /* Worst case includes every message byte escaping to two bytes. */
    size_t room=8192u+news_count*2200u;
    char *json=malloc(room);if(!json)return 0;
    size_t pos=0;
#define WAR_PUT(...) do { int k=snprintf(json+pos,room-pos,__VA_ARGS__); if(k<0||(size_t)k>=room-pos){free(json);return 0;}pos+=k; }while(0)
    WAR_PUT("{\"hefLab\":1,\"dispatches\":[");
    int count=0;
    for(unsigned i=0;i<news_count;i++)if(news_rows[i].id){
        WarNews *r=news_rows+i;
        WAR_PUT("%s{\"id\":%u,\"published\":%u,\"message\":\"",count++?",":"",r->id,r->time);
        for(const char *p=r->text;*p;p++){
            if(*p=='\n'){WAR_PUT("\\n");continue;}
            if(*p=='"'||*p=='\\'){WAR_PUT("\\");}
            WAR_PUT("%c",*p);
        }
        WAR_PUT("\"}");
    }
    WAR_PUT("],\"effects\":[");
    count=0;
    for(unsigned i=0;i<16;i++)if(war_rows[i].id){
        WarEffect *r=war_rows+i;
        WAR_PUT("%s{\"id\":%u,\"gameplayEffectId32\":0,\"effectType\":32,\"flags\":0,\"nameHash\":1181673243,"
            "\"descriptionFluffHash\":0,\"descriptionGamePlayLongHash\":1569800370,\"descriptionGamePlayShortHash\":2151089975,"
            "\"valueTypes\":[4,1],\"values\":[%u,%u]}",count++?",":"",r->id,r->item,r->uses);
    }
    WAR_PUT("],\"status\":{\"planetActiveEffects\":[");
    count=0;
    for(unsigned i=0;i<16;i++)if(war_rows[i].id){
        WAR_PUT("%s{\"index\":%u,\"galacticEffectId\":%u}",count++?",":"",war_rows[i].planet,war_rows[i].id);
    }
    WAR_PUT("]}}\n");
#undef WAR_PUT
    extern void HefWarPublish(const char*);
    HefWarPublish(json);free(json);
    hf->log(owner,"Native war registry staged bytes=%u",(unsigned)pos);
    return 1;
}
static int war_dispatch(uint32_t id,uint32_t published,const char *text)
{
    if(id<90000)return 0;
    int slot=-1;
    for(unsigned i=0;i<news_count;i++){
        if(news_rows[i].id==id){slot=i;break;}
        if(!news_rows[i].id)slot=i;
    }
    WarNews next={0};
    if(text){
        if(!*text||strlen(text)>=sizeof next.text||
           !MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text,-1,NULL,0))return 0;
        for(const unsigned char *p=(const unsigned char*)text;*p;p++)if(*p<32&&*p!='\n')return 0;
        next.id=id;next.time=published;strcpy(next.text,text);
    }
    if(slot<0){
        if(!text)return 1;
        if(!grow_rows((void**)&news_rows,&news_capacity,news_count+1,sizeof *news_rows,WAR_LIMIT))return 0;
        slot=news_count++;news_rows[slot]=(WarNews){0};
    }
    WarNews old=news_rows[slot];
    news_rows[slot]=next;
    if(war_export())return 1;
    news_rows[slot]=old;return 0;
}
static int war_stratagem(uint32_t id,uint32_t planet,uint32_t item,uint32_t uses)
{
    if(id<90000||planet>65535||uses>255)return 0;
    int slot=-1;
    for(int i=0;i<16;i++){
        if(war_rows[i].id==id){slot=i;break;}
        if(!war_rows[i].id)slot=i;
    }
    if(slot<0)return 0;
    WarEffect old=war_rows[slot];
    war_rows[slot]=(WarEffect){item?id:0,planet,item,uses};
    if(war_export())return 1;
    war_rows[slot]=old;return 0;
}

/* Per-client mission leases. Only CUSTOM status handlers can be bound. */
extern int HefPlanetCardApplies(uint32_t);
typedef struct { uint32_t card,entity; HefStatusId status; float timer; } MissionStatus;
static SRWLOCK mission_guard=SRWLOCK_INIT;
static MissionStatus **mission_statuses;
static unsigned binding_count,binding_capacity;
static void mission_status_stop(MissionStatus *r){
 if(r->entity){
  AcquireSRWLockShared(&registry_lock);
  const Registered *entry=lookup(r->status);
  int (*callback)(uint32_t,float,float,void*)=entry?entry->def.apply:NULL;
  void *user=entry?entry->def.user:NULL;
  ReleaseSRWLockShared(&registry_lock);
  if(callback)callback(r->entity,0,0,user);
  hf->log(owner,"HEF mission status stopped card=%u entity=%u",r->card,r->entity);
 }
 r->entity=0;r->timer=0;
}
static int mission_status_bind(uint32_t card,HefStatusId status){
 if(card<90000)return 0;
 if(status){
  AcquireSRWLockShared(&registry_lock);
  const Registered *r=lookup(status);
  int valid=r&&r->def.kind==HEF_STATUS_CUSTOM&&r->def.apply;
  ReleaseSRWLockShared(&registry_lock);
  if(!valid)return 0;
 }
 MissionStatus *slot=NULL;
 for(unsigned i=0;i<binding_count;i++){
  MissionStatus *row=mission_statuses[i];
  if(row->card==card){slot=row;break;}
  if(!slot&&!row->card)slot=row;
 }
 if(!slot&&!status)return 1;
 AcquireSRWLockExclusive(&mission_guard);
 if(!slot){
  if(!grow_rows((void**)&mission_statuses,&binding_capacity,binding_count+1,sizeof *mission_statuses,WAR_LIMIT)){ReleaseSRWLockExclusive(&mission_guard);return 0;}
  slot=calloc(1,sizeof *slot);if(!slot){ReleaseSRWLockExclusive(&mission_guard);return 0;}
  mission_statuses[binding_count++]=slot;
 }
 MissionStatus prior=*slot;
 *slot=(MissionStatus){status?card:0,0,status,0};
 ReleaseSRWLockExclusive(&mission_guard);
 mission_status_stop(&prior);
 return 1;
}

#define MISSION_MAGIC UINT64_C(0x4845464d49533031)
typedef struct {
 uint32_t card,visible;
 uint64_t status;
 float strength,seconds;
 uint32_t active,reserved;
} MissionRow;
enum { MISSION_PER_PART=31 };
typedef struct {uint64_t magic,serial;uint32_t version,count,part,total;MissionRow rows[MISSION_PER_PART];} MissionPacket;
#define MISSION_HEADER offsetof(MissionPacket,rows)
_Static_assert(sizeof(MissionPacket)<=HF_MESSAGE_MAX,"mission packet too large");
typedef struct {MissionRow *rows;unsigned count,capacity;} MissionFrame;
static MissionFrame remote_missions,staging_missions;
static uint64_t mission_host,mission_serial,remote_serial,staging_serial;
static unsigned staging_mask;
static ULONGLONG mission_received,mission_sent;
static int mission_channel;
extern int HefPlanetCardPresent(uint32_t);
static int mission_client(void){return net_role()==HF_SESSION_JOINER;}
static int mission_fresh(void){
 return mission_received&&GetTickCount64()-mission_received<4000;
}
int HefMissionCardVisible(uint32_t card){
 if(!mission_client())return 1;
 int visible=1;
 AcquireSRWLockShared(&mission_guard);
 for(unsigned i=0;i<binding_count;i++)if(mission_statuses[i]->card==card){
  visible=0;
  if(mission_fresh())for(unsigned j=0;j<remote_missions.count;j++){
   MissionRow *row=remote_missions.rows+j;
   if(row->card==card&&row->status==mission_statuses[i]->status){visible=row->visible!=0;break;}
  }
  break;
 }
 ReleaseSRWLockShared(&mission_guard);
 return visible;
}
static void mission_message(HfMod *mod,const HfEventInfo *info,void *user){
 const HfMessageEvent *e=(const HfMessageEvent*)info;
 if(e->bytes<MISSION_HEADER||e->bytes>sizeof(MissionPacket))return;
 MissionPacket packet={0};memcpy(&packet,e->data,e->bytes);
 if(packet.magic!=MISSION_MAGIC||packet.version!=2||packet.total>WAR_LIMIT||!packet.serial||
    !mission_client()||!from_host(e->from))return;
 unsigned parts=packet.total?(packet.total+MISSION_PER_PART-1)/MISSION_PER_PART:1;
 if(packet.part>=parts)return;
 unsigned at=packet.part*MISSION_PER_PART,n=packet.total-at;
 if(n>MISSION_PER_PART)n=MISSION_PER_PART;
 if(packet.count!=n||e->bytes!=MISSION_HEADER+n*sizeof(MissionRow))return;
 if(mission_host!=e->from){
  mission_host=e->from;remote_serial=mission_received=staging_serial=0;
 }
 if(packet.serial<=remote_serial||packet.serial<staging_serial)return;
 if(packet.serial!=staging_serial){
  if(!grow_rows((void**)&staging_missions.rows,&staging_missions.capacity,packet.total,sizeof(MissionRow),WAR_LIMIT))return;
  staging_missions.count=packet.total;staging_serial=packet.serial;staging_mask=0;
 }
 if(packet.total!=staging_missions.count||(staging_mask&(1u<<packet.part)))return;
 for(unsigned i=0;i<n;i++){
  MissionRow *r=packet.rows+i;
  if(r->card<90000||!r->status||r->visible>1||r->active>r->visible||
     !isfinite(r->strength)||r->strength<0||r->strength>1000||
     !isfinite(r->seconds)||r->seconds<.1f||r->seconds>60)return;
  staging_missions.rows[at+i]=*r;
 }
 staging_mask|=1u<<packet.part;
 if(staging_mask!=(1u<<parts)-1)return;
 for(unsigned i=0;i<packet.total;i++)for(unsigned j=0;j<i;j++)
  if(staging_missions.rows[i].card==staging_missions.rows[j].card)return;
 AcquireSRWLockExclusive(&mission_guard);
 MissionFrame old=remote_missions;remote_missions=staging_missions;staging_missions=old;
 remote_serial=packet.serial;mission_received=GetTickCount64();
 ReleaseSRWLockExclusive(&mission_guard);
}
static void mission_broadcast(uint32_t role){
 if(role!=HF_SESSION_HOST||!mission_channel||!hf->send)return;
 ULONGLONG now=GetTickCount64();
 if(mission_sent&&now-mission_sent<1000)return;
 mission_sent=now;
 static MissionFrame frame;
 static int had_rows;
 if(!grow_rows((void**)&frame.rows,&frame.capacity,binding_count,sizeof(MissionRow),WAR_LIMIT))return;
 frame.count=0;
 for(unsigned i=0;i<binding_count;i++){
  MissionStatus *r=mission_statuses[i];
  if(!r->card||!HefPlanetCardPresent(r->card))continue;
  AcquireSRWLockShared(&registry_lock);
  const Registered *entry=lookup(r->status);
  if(entry&&entry->def.kind==HEF_STATUS_CUSTOM){
   frame.rows[frame.count++]=(MissionRow){r->card,1,r->status,
       (float)entry->settings[0],(float)entry->settings[1],HefPlanetCardApplies(r->card)!=0,0};
  }
  ReleaseSRWLockShared(&registry_lock);
 }
 if(!frame.count&&!had_rows)return;
 MissionPacket packet={.magic=MISSION_MAGIC,.serial=++mission_serial,.version=2,.total=frame.count};
 unsigned at=0;
 do{
  packet.count=frame.count-at;if(packet.count>MISSION_PER_PART)packet.count=MISSION_PER_PART;
  if(packet.count)memcpy(packet.rows,frame.rows+at,packet.count*sizeof(MissionRow));
  if(hf->send(owner,HF_TO_ALL,&packet,MISSION_HEADER+packet.count*sizeof(MissionRow)))return;
  packet.part++;at+=packet.count;
 }while(at<frame.count);
 had_rows=frame.count!=0;
}
static void mission_status_tick(float dt){
 uint32_t role=net_role();
 if(role!=HF_SESSION_JOINER){mission_received=0;mission_host=0;remote_serial=staging_serial=0;}
 else if(mission_host&&!from_host(mission_host)){mission_received=0;remote_serial=staging_serial=0;mission_host=0;}
 mission_broadcast(role);
 unsigned first=0;
 while(first<binding_count&&!mission_statuses[first]->card)first++;
 if(first==binding_count)return; /* No local bindings. Keep host removals above. */
 uint32_t entity=hf->game_state(owner)==HF_STATE_MISSION?local_entity():0;
 for(unsigned i=first;i<binding_count;i++){
  MissionStatus *r=mission_statuses[i];
  if(!r->card)continue;
  int applies=entity&&HefPlanetCardApplies(r->card);
  const MissionRow *remote=NULL;
  if(role==HF_SESSION_JOINER){
   applies=0;
   if(entity&&mission_fresh())for(unsigned j=0;j<remote_missions.count;j++){
    const MissionRow *row=remote_missions.rows+j;
    if(row->card==r->card&&row->status==r->status&&row->active){remote=row;applies=1;break;}
   }
  }
  if(r->entity&&(!applies||r->entity!=entity))mission_status_stop(r);
  if(!applies)continue;
  r->timer-=dt;
  if(r->timer>0)continue;
  r->timer=1;
  int ok=0;
  if(remote){
   AcquireSRWLockShared(&registry_lock);
   const Registered *entry=lookup(r->status);
   int (*handler)(uint32_t,float,float,void*)=entry?entry->def.apply:NULL;
   void *context=entry?entry->def.user:NULL;
   ReleaseSRWLockShared(&registry_lock);
   ok=handler&&handler(entity,remote->strength,remote->seconds,context);
  }else ok=apply_target(r->status,entity);
  if(ok){
   if(!r->entity)hf->log(owner,"HEF mission status active card=%u entity=%u authority=%s",r->card,entity,remote?"host":"local");
   r->entity=entity;
  }
 }
}
