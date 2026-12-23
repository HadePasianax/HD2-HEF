#include <errno.h>
static void journal_io_error(const char *operation,const char *path,DWORD code)
{
    static char last[128];
    static DWORD previous;
    static ULONGLONG retry;
    ULONGLONG now=GetTickCount64();
    if(!strcmp(last,operation)&&previous==code&&now<retry)return;
    snprintf(last,sizeof last,"%s",operation);previous=code;retry=now+10000;
    hf->log(owner,"Sample storage failure operation=%s path=%s Win32=%lu",operation,path,code);
}
/* Atomic current state plus a bounded diagnostic history. No account replay. */
#define HEF_JOURNAL_LIMIT (256u*1024u)
static char journal_state_path[2048];
static uint64_t journal_serial;
static unsigned journal_loaded,journal_invalid;
static HefSamples journal_previous;

static int journal_append(const char *text,unsigned length)
{
    WIN32_FILE_ATTRIBUTE_DATA a;
    if(GetFileAttributesExA(journal_path,GetFileExInfoStandard,&a)){
        uint64_t size=((uint64_t)a.nFileSizeHigh<<32)|a.nFileSizeLow;
        if(size+length>HEF_JOURNAL_LIMIT){
            char rotated[2080];
            snprintf(rotated,sizeof rotated,"%s.1",journal_path);
            if(!MoveFileExA(journal_path,rotated,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)){journal_io_error("rotate journal",journal_path,GetLastError());return 0;}
        }
    }
    HANDLE f=CreateFileA(journal_path,FILE_APPEND_DATA,FILE_SHARE_READ,NULL,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);
    if(f==INVALID_HANDLE_VALUE){journal_io_error("open journal",journal_path,GetLastError());return 0;}
    DWORD written=0;
    int ok=WriteFile(f,text,length,&written,NULL)&&written==length&&FlushFileBuffers(f);
    if(!ok)journal_io_error("write or flush journal",journal_path,GetLastError());
    CloseHandle(f);return ok;
}
static int journal_save_state(const HefSamples *balance)
{
    if(!journal_state_path[0])return 0;
    char text[1024],temporary[2080];
    int size=snprintf(text,sizeof text,
        "{\"schema\":1,\"balances\":[%u,%u,%u],\"serial\":%llu,\"session\":\"%016llx\",\"previous_session_balances\":[%u,%u,%u],\"observation_only\":false,\"awarded\":[%llu,%llu,%llu],\"credited\":[%llu,%llu,%llu],\"uncredited\":[%llu,%llu,%llu]}\n",
        balance->count[0],balance->count[1],balance->count[2],
        (unsigned long long)journal_serial,(unsigned long long)journal_session,
        journal_previous.count[0],journal_previous.count[1],journal_previous.count[2],
        (unsigned long long)journal_stats.awarded[0],(unsigned long long)journal_stats.awarded[1],(unsigned long long)journal_stats.awarded[2],
        (unsigned long long)journal_stats.credited[0],(unsigned long long)journal_stats.credited[1],(unsigned long long)journal_stats.credited[2],
        (unsigned long long)journal_stats.uncredited[0],(unsigned long long)journal_stats.uncredited[1],(unsigned long long)journal_stats.uncredited[2]);
    snprintf(temporary,sizeof temporary,"%s.tmp",journal_state_path);
    HANDLE f=CreateFileA(temporary,GENERIC_WRITE,0,NULL,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);
    if(f==INVALID_HANDLE_VALUE){journal_io_error("open state temporary",temporary,GetLastError());return 0;}
    DWORD written=0;
    int ok=size>0&&size<(int)sizeof text&&WriteFile(f,text,(DWORD)size,&written,NULL)&&written==(DWORD)size&&FlushFileBuffers(f);
    if(!ok)journal_io_error("write or flush state",temporary,GetLastError());
    CloseHandle(f);
    if(!ok)return 0;
    if(!MoveFileExA(temporary,journal_state_path,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)){
        journal_io_error("replace state",journal_state_path,GetLastError());return 0;
    }
    return 1;
}
static void journal_load_state(void)
{
    FILE *f=fopen(journal_state_path,"rb");
    if(!f){
        if(errno!=ENOENT)journal_io_error("read state",journal_state_path,GetLastError());
        else hf->log(owner,"Sample state first run: %s",journal_state_path);
        return;
    }
    char body[1024];size_t n=fread(body,1,sizeof body-1,f);fclose(f);body[n]=0;
    unsigned a,b,c;unsigned long long serial;
    if(sscanf(body,"{\"schema\":1,\"balances\":[%u,%u,%u],\"serial\":%llu,",&a,&b,&c,&serial)==4&&
        a<=500&&b<=250&&c<=100){
        journal_previous=(HefSamples){{a,b,c}};
        journal_serial=(uint64_t)serial;
        const char *keys[]={"\"awarded\":[","\"credited\":[","\"uncredited\":["};
        uint64_t *totals[]={journal_stats.awarded,journal_stats.credited,journal_stats.uncredited};
        for(unsigned k=0;k<3;k++){
            const char *at=strstr(body,keys[k]);unsigned long long x,y,z;
            if(at&&sscanf(at+strlen(keys[k]),"%llu,%llu,%llu",&x,&y,&z)==3){
                totals[k][0]=x;totals[k][1]=y;totals[k][2]=z;
            }
        }
        journal_loaded=1;
        hf->log(owner,"HEF sample state loaded previous=%u/%u/%u serial=%llu; pending startup restoration",a,b,c,serial);
    }else {journal_invalid=1;hf->log(owner,"HEF sample state unreadable; restoration blocked");}
}

/* Consume only fully parsed journals after an atomic checkpoint succeeds.
   Serial numbers make a retry safe if deletion fails after checkpointing. */
static int journal_recover_file(const char *path)
{
 FILE *f=fopen(path,"rb");
 if(!f)return GetFileAttributesA(path)==INVALID_FILE_ATTRIBUTES;
 if(fseek(f,0,SEEK_END)||ftell(f)>(long)HEF_JOURNAL_LIMIT){fclose(f);return 0;}
 rewind(f);
 char line[1024];
 while(fgets(line,sizeof line,f)){
  unsigned schema,seq,b[3],a[3];unsigned long long session,time;
  char origin[32];
  int fields=sscanf(line,"{\"schema\":%u,\"session\":\"%llx\",\"time\":%llu,\"sequence\":%u,\"origin\":\"%31[^\"]\",\"before\":[%u,%u,%u],\"after\":[%u,%u,%u]}",
   &schema,&session,&time,&seq,origin,&b[0],&b[1],&b[2],&a[0],&a[1],&a[2]);
  if(fields!=11||schema!=1||!strchr(line,'\n')||a[0]>500||a[1]>250||a[2]>100){fclose(f);return 0;}
  if(seq>journal_serial){
   if(!strcmp(origin,"grant")){
    const char *rq=strstr(line,"\"requested\":["),*cr=strstr(line,"\"credited\":[");
    unsigned request[3]={0},credit[3]={0};
    if(rq&&cr&&sscanf(rq+strlen("\"requested\":["),"%u,%u,%u",&request[0],&request[1],&request[2])==3&&
       sscanf(cr+strlen("\"credited\":["),"%u,%u,%u",&credit[0],&credit[1],&credit[2])==3){
      for(unsigned k=0;k<3;k++){
       journal_stats.awarded[k]+=request[k];journal_stats.credited[k]+=credit[k];
       if(request[k]>credit[k])journal_stats.uncredited[k]+=request[k]-credit[k];
      }
    }
   }
   journal_serial=seq;
   journal_previous=(HefSamples){{a[0],a[1],a[2]}};
   journal_loaded=1;
  }
 }
 int ok=!ferror(f);fclose(f);return ok;
}
static int journal_consume(void)
{
 char rotated[2080];snprintf(rotated,sizeof rotated,"%s.1",journal_path);
 /* Keep the files if any record is incomplete or malformed. */
 if(!journal_recover_file(rotated)||!journal_recover_file(journal_path)){
  hf->log(owner,"Sample journal recovery incomplete; journal files retained");return 0;
 }
 if(!journal_loaded)return !journal_invalid;
 if(!journal_save_state(&journal_previous)){
  hf->log(owner,"Sample checkpoint failed; journal files retained");return 0;
 }
 int ok1=DeleteFileA(rotated)||GetLastError()==ERROR_FILE_NOT_FOUND;
 int ok2=DeleteFileA(journal_path)||GetLastError()==ERROR_FILE_NOT_FOUND;
 hf->log(owner,"Sample journal read and checkpointed serial=%llu; cleanup=%d",
  (unsigned long long)journal_serial,ok1&&ok2);
 return 1;
}
