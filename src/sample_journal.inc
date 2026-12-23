#include <stdio.h>
static HfFn_AddItemAmount journal_add_original;
static HfFn_RemoveItemAmount journal_remove_original;
static unsigned journal_add_hook,journal_remove_hook,journal_nested,journal_have;
static HefSampleJournal journal_stats={.size=sizeof(HefSampleJournal),.enabled=1};
static HefSamples journal_last;
static ULONGLONG journal_next;
static char journal_path[2048];
static unsigned journal_path_ready;
static uint64_t journal_session;
static unsigned journal_recovery_ok,journal_restoring;
static uintptr_t startup_account;
static HefSamples startup_baseline;
static ULONGLONG startup_since;
static SRWLOCK journal_lock=SRWLOCK_INIT;
static int journal_flush(void);
static unsigned grant_active,grant_tier,grant_amount,grant_source,grant_mission;
static unsigned mission_active;
static ULONGLONG mission_until;
#include "sample_store.inc"
#include "sample_batch.inc"

static int journal_prepare(void)
{
    if(journal_path_ready)return journal_path[0]!=0;
    char redirected[1536],directory[1792],normalized[1536];
    DWORD length=GetEnvironmentVariableA("LOCALAPPDATA",redirected,sizeof redirected);
    if(!length||length>=sizeof redirected){
        journal_io_error("LOCALAPPDATA missing or too long","LOCALAPPDATA",GetLastError());return 0;
    }
    DWORD full=GetFullPathNameA(redirected,sizeof normalized,normalized,NULL);
    if(!full||full>=sizeof normalized){
        journal_io_error("resolve redirected LOCALAPPDATA",redirected,GetLastError());return 0;
    }
    for(char *p=normalized;*p;p++)if(*p=='/')*p='\\';
    size_t used=strlen(normalized);
    while(used&&normalized[used-1]=='\\')normalized[--used]=0;
    const char *suffix="\\environment\\Local";
    size_t tail=strlen(suffix);
    if(used<tail||_stricmp(normalized+used-tail,suffix)){
        journal_io_error("refused non-HellForge LOCALAPPDATA",normalized,ERROR_ACCESS_DENIED);return 0;
    }
    DWORD a=GetFileAttributesA(normalized);
    if(a==INVALID_FILE_ATTRIBUTES||!(a&FILE_ATTRIBUTE_DIRECTORY)){
        journal_io_error("sandbox Local directory missing",normalized,GetLastError());return 0;
    }
    snprintf(directory,sizeof directory,"%s",normalized);
    const char *parts[]={"/Hade","/HEF"};
    for(unsigned i=0;i<2;i++){
        strcat(directory,parts[i]);
        if(!CreateDirectoryA(directory,NULL)&&GetLastError()!=ERROR_ALREADY_EXISTS){
            journal_io_error("create storage directory",directory,GetLastError());return 0;
        }
    }
    /* SDK 20 exposes no stable active account-profile name. Use an explicit
       storage slot, never infer identity from a peer id or a backend file. */
    char slot[64]="default",config[2048];
    const char *folder=hf->mod_folder?hf->mod_folder(owner):NULL;
    if(folder){
        snprintf(config,sizeof config,"%s/hef.ini",folder);
        GetPrivateProfileStringA("samples","storage_slot","default",slot,sizeof slot,config);
    }
    if(!slot[0])return 0;
    for(const char *p=slot;*p;p++)if(!((*p>='a'&&*p<='z')||(*p>='0'&&*p<='9')||*p=='_'||*p=='-')){
        journal_io_error("invalid storage slot",slot,ERROR_INVALID_NAME);return 0;
    }
    strcat(directory,"/");strcat(directory,slot);
    if(!CreateDirectoryA(directory,NULL)&&GetLastError()!=ERROR_ALREADY_EXISTS){
        journal_io_error("create storage slot",directory,GetLastError());return 0;
    }
    snprintf(journal_path,sizeof journal_path,"%s/sample-journal.jsonl",directory);
    snprintf(journal_state_path,sizeof journal_state_path,"%s/sample-state.json",directory);
    FILETIME time;GetSystemTimeAsFileTime(&time);
    journal_session=((uint64_t)time.dwHighDateTime<<32)|time.dwLowDateTime;
    journal_load_state();
    journal_recovery_ok=journal_consume();
    journal_path_ready=1;
    hf->log(owner,"Sample journal path %s; explicit storage slot; startup restoration pending",journal_path);
    return 1;
}
static void journal_event_unlocked(const char *origin,const HefSamples *before,const HefSamples *after)
{
    if(journal_restoring)return;
    HefSamples prior=*before;before=&prior;
    int changed=memcmp(before,after,sizeof *after)!=0;
    for(unsigned k=0;k<3;k++){
        int delta=(int)after->count[k]-(int)before->count[k];
        if(!strcmp(origin,"native")||!strcmp(origin,"grant")){
            if(delta>0)journal_stats.earned[k]+=(unsigned)delta;
            if(delta<0)journal_stats.spent[k]+=(unsigned)-delta;
        }
    }
    journal_last=*after;journal_have=1;
    memcpy(journal_stats.current,after->count,sizeof after->count);
    if(!changed&&strcmp(origin,"baseline")&&strcmp(origin,"restore")&&!grant_active)return;
    if(!journal_prepare()){journal_stats.storage=0;return;}
    uint32_t requested[3]={0},credit[3]={0};
    if(grant_active){
        requested[grant_tier]=grant_amount;
        credit[grant_tier]=after->count[grant_tier]>before->count[grant_tier]?after->count[grant_tier]-before->count[grant_tier]:0;
        journal_stats.awarded[grant_tier]+=grant_amount;
        journal_stats.credited[grant_tier]+=credit[grant_tier];
        journal_stats.uncredited[grant_tier]+=grant_amount>credit[grant_tier]?grant_amount-credit[grant_tier]:0;
    }
    char line[768];
    FILETIME now;GetSystemTimeAsFileTime(&now);
    int len=snprintf(line,sizeof line,
        "{\"schema\":1,\"session\":\"%016llx\",\"time\":%llu,\"sequence\":%u,\"origin\":\"%s\",\"before\":[%u,%u,%u],\"after\":[%u,%u,%u],\"requested\":[%u,%u,%u],\"credited\":[%u,%u,%u],\"mission_context\":%u,\"native_source\":%u}\n",
        (unsigned long long)journal_session,(unsigned long long)(((uint64_t)now.dwHighDateTime<<32)|now.dwLowDateTime),
        (unsigned)(journal_serial+1),origin,before->count[0],before->count[1],before->count[2],
        after->count[0],after->count[1],after->count[2],requested[0],requested[1],requested[2],credit[0],credit[1],credit[2],grant_active?grant_mission:0,grant_active?grant_source:0);
    int ok=len>0&&len<(int)sizeof line&&journal_queue(line,(unsigned)len);
    if(ok){++journal_serial;++journal_stats.entries;}
    if(!strcmp(origin,"baseline")||!strcmp(origin,"restore"))ok=ok&&journal_flush_unlocked();
    if(!ok)journal_stats.storage=0;
    hf->log(owner,"Sample journal origin=%s delta=%d/%d/%d requested=%u mission_context=%u queued=%d pending=%u",origin,
        (int)after->count[0]-(int)before->count[0],(int)after->count[1]-(int)before->count[1],
        (int)after->count[2]-(int)before->count[2],grant_active?grant_amount:0,grant_active?grant_mission:0,ok,journal_stats.pending);

}
static void journal_event(const char *origin,const HefSamples *before,const HefSamples *after)
{
 AcquireSRWLockExclusive(&journal_lock);
 if(journal_pending_bytes>HEF_PENDING_BYTES-768&&!journal_flush_unlocked()){
  journal_stats.startup=2;
 }else journal_event_unlocked(origin,before,after);
 ReleaseSRWLockExclusive(&journal_lock);
}
static int journal_local(void *account,uint32_t mix,HefSamples *before)
{
    int sample=0;for(unsigned k=0;k<3;k++)sample|=mix==sample_mix[k];
    return sample&&journal_stats.enabled&&journal_stats.startup==1&&!journal_nested&&sample_account(before)==(uintptr_t)account;
}
static void journal_add(void *account,uint32_t mix,uint32_t amount,uint32_t source,const uint8_t *text,int extra)
{
    HefSamples before,after;
    int local=journal_local(account,mix,&before);
    ++journal_nested;
    journal_add_original(account,mix,amount,source,text,extra);
    --journal_nested;
    if(local&&sample_account(&after)==(uintptr_t)account){
        if(!sample_own_write){
            for(unsigned k=0;k<3;k++)if(sample_mix[k]==mix)grant_tier=k;
            grant_active=1;grant_amount=amount;grant_source=source;
            grant_mission=mission_active||GetTickCount64()<mission_until;
        }
        journal_event(sample_own_write?"hef":"grant",&before,&after);
        grant_active=0;
    }
}
static void journal_remove(void *account,uint32_t mix,uint32_t amount)
{
    HefSamples before,after;
    int local=journal_local(account,mix,&before);
    ++journal_nested;
    journal_remove_original(account,mix,amount);
    --journal_nested;
    if(local&&sample_account(&after)==(uintptr_t)account){
        journal_event(sample_own_write?"hef":"native",&before,&after);
        if(sample_own_write)journal_flush();
    }
}
static int journal_pin(uintptr_t address,const void *pin,size_t size)
{
    uint8_t actual[64];
    return address&&size<=sizeof actual&&!hf->read(address,actual,size)&&!memcmp(actual,pin,size);
}
/* Resolve the latest valid snapshot/journal first. Never journal the fresh
   backend balance over it until all tiers have been restored and read back. */
static int journal_startup(const HefSamples *current,uintptr_t account,ULONGLONG now)
{
 if(journal_stats.startup==1)return 1;
 if(journal_stats.startup==2)return 0;
 if(!journal_prepare())return 0;
 if(!journal_recovery_ok){
  journal_stats.startup=2;hf->log(owner,"Sample startup blocked: recovery failed; saved files retained");return 0;
 }
 if(startup_account!=account||memcmp(&startup_baseline,current,sizeof *current)){
  startup_account=account;startup_baseline=*current;startup_since=now;return 0;
 }
 if(now-startup_since<2000)return 0;
 HefSamples target=journal_loaded?journal_previous:*current,after=*current;
 /* Preflight every function required, before changing any tier. */
 for(unsigned k=0;k<3;k++){
  if(target.count[k]>current->count[k]&&!hf_fn_AddItemAmount(owner))return 0;
  if(target.count[k]<current->count[k]&&!sample_remove())return 0;
 }
 journal_restoring=1;
 int ok=1;
 for(unsigned k=0;k<3;k++){
  if(!sample_account(&after)||samples(HEF_SAMPLE_SET,k,target.count[k],after.count[k],&after)!=1){ok=0;break;}
 }
 journal_restoring=0;
 if(!ok||sample_account(&after)!=account||memcmp(&after,&target,sizeof target)){
  journal_stats.startup=2;
  hf->log(owner,"Sample restoration failed; edits blocked and saved target retained");return 0;
 }
 journal_event(journal_loaded?"restore":"baseline",current,&after);
 if(!journal_stats.storage){
  journal_stats.startup=2;
  hf->log(owner,"Sample startup checkpoint failed; edits blocked");return 0;
 }
 journal_stats.startup=1;
 hf->log(owner,"Sample startup READY restored=%u/%u/%u from native=%u/%u/%u",
  after.count[0],after.count[1],after.count[2],current->count[0],current->count[1],current->count[2]);
 return 1;
}
static int samples_guarded(unsigned op,unsigned tier,uint32_t value,uint32_t expected,HefSamples *out)
{
 if(op!=HEF_SAMPLE_READ&&(!journal_stats.enabled||journal_stats.startup!=1))return HEF_SAMPLE_UNAVAILABLE;
 HefSamples before;
 int had_before=op!=HEF_SAMPLE_READ&&sample_account(&before)!=0;
 int result=samples(op,tier,value,expected,out);
 if(result==1&&had_before&&memcmp(&journal_last,out,sizeof *out))journal_event("hef",&before,out);
 if(result==1&&op==HEF_SAMPLE_SPEND)journal_flush();
 return result;
}
static int sample_enable(int enabled)
{
 if(enabled!=0&&enabled!=1)return 0;
 if(!enabled&&journal_stats.pending&&!journal_flush())return 0;
 journal_stats.enabled=(unsigned)enabled;
 journal_next=0;
 hf->log(owner,"Sample subsystem %s; existing native balances are not reverted",enabled?"enabled":"disabled");
 return 1;
}
static void sample_journal_tick(void)
{
    if(!journal_stats.enabled)return;
    ULONGLONG now=GetTickCount64();
    unsigned state=hf->game_state(owner);
    if(state==HF_STATE_MISSION)mission_active=1;
    else if(mission_active){mission_active=0;mission_until=now+60000;}
    if(now<journal_next)return;journal_next=now+1000;
    if(journal_stats.pending&&now-journal_last_flush>=10000)journal_flush();
    HefSamples current;
    uintptr_t account=sample_account(&current);
    if(!account){journal_have=0;if(journal_stats.startup==0)startup_since=0;return;}
    if(hf->hook){
        uintptr_t game=(uintptr_t)GetModuleHandleA("game.dll");
        static const uint8_t addpin[]={0x44,0x89,0x44,0x24,0x18,0x48,0x89,0x4c,0x24,0x08,0x53,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x48,0x81,0xec,0xd8,0,0,0,0x45,0x33,0xe4,0x45,0x8b,0xe9,0x41,0x8b,0xf8,0x8b,0xf2,0x4c,0x8b,0xf1,0x81,0xfa,0x50,0xc8,0x84,0x35,0x0f};
        if(!journal_add_hook&&game&&journal_pin(game+0x136ef80,addpin,sizeof addpin))
            journal_add_hook=!hf->hook(owner,game+0x136ef80,(void*)journal_add,(void**)&journal_add_original);
        if(!journal_remove_hook){
            HfFn_RemoveItemAmount fn=sample_remove();
            if(fn)journal_remove_hook=!hf->hook(owner,(uintptr_t)fn,(void*)journal_remove,(void**)&journal_remove_original);
        }
    }
    journal_stats.add_hook=journal_add_hook;journal_stats.remove_hook=journal_remove_hook;
    if(!journal_startup(&current,account,now))return;
    /* Startup may have changed all three tiers. Discard the pre-restore read
       before comparing live inventory with the journal's restored baseline. */
    if(sample_account(&current)!=account)return;
    if(!journal_have)journal_event("baseline",&current,&current);
    else if(!journal_stats.storage)journal_event("baseline",&current,&current);
    else if(memcmp(&journal_last,&current,sizeof current))journal_event("unattributed",&journal_last,&current);
}
static int sample_journal_info(HefSampleJournal *out)
{
    if(!out||out->size<sizeof *out)return 0;
    *out=journal_stats;return 1;
}
