#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <cstring>
#include <cstdio>
#include <string>
#include "hellforge_mod.h"
#include "json.h"
#include <vector>
#include <array>
#include <algorithm>
#include <deque>
#include <cmath>
extern "C" int HefMissionCardVisible(uint32_t);
namespace {
const HfApi* host;
HfMod* owner;
unsigned generation;
SRWLOCK guard=SRWLOCK_INIT;
std::string registry="{}";
[[maybe_unused]] bool sandbox(char* directory,size_t capacity){
 char local[1600],base[1600];
 DWORD n=GetEnvironmentVariableA("LOCALAPPDATA",local,sizeof local);
 if(!n||n>=sizeof local)return false;
 n=GetFullPathNameA(local,sizeof base,base,NULL);
 const char suffix[]="\\environment\\Local";
 if(!n||n>=sizeof base||n<sizeof suffix-1||_stricmp(base+n-(sizeof suffix-1),suffix))return false;
 if(snprintf(directory,capacity,"%s\\Hade",base)>=(int)capacity)return false;
 if(!CreateDirectoryA(directory,NULL)&&GetLastError()!=ERROR_ALREADY_EXISTS)return false;
 if(strlen(directory)+5>=capacity)return false;
 strcat(directory,"\\HEF");
 return CreateDirectoryA(directory,NULL)||GetLastError()==ERROR_ALREADY_EXISTS;
}
bool put(HANDLE file,const void* bytes,DWORD length){
 DWORD written=0;return WriteFile(file,bytes,length,&written,NULL)&&written==length;
}
/* Module sections only. Optional read-only static data, never writable data/heap/stack. */
[[maybe_unused]] bool capture(const char* directory,const wchar_t* module,const char* filename,bool readonlyData=false){
 HMODULE handle=GetModuleHandleW(module);if(!handle)return false;
 uintptr_t base=(uintptr_t)handle;
 IMAGE_DOS_HEADER dos={};IMAGE_NT_HEADERS64 nt={};
 if(host->read(base,&dos,sizeof dos)||dos.e_magic!=IMAGE_DOS_SIGNATURE||
    dos.e_lfanew<=0||dos.e_lfanew>1024*1024||
    host->read(base+dos.e_lfanew,&nt,sizeof nt)||nt.Signature!=IMAGE_NT_SIGNATURE||
    nt.OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR64_MAGIC||
    !nt.FileHeader.NumberOfSections||nt.FileHeader.NumberOfSections>96||
    nt.OptionalHeader.SizeOfImage>256u*1024*1024)return false;
 char path[2048],temp[2060];
 snprintf(path,sizeof path,"%s\\%s",directory,filename);
 snprintf(temp,sizeof temp,"%s.tmp",path);
 HANDLE file=CreateFileA(temp,GENERIC_WRITE,0,NULL,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);
 if(file==INVALID_HANDLE_VALUE)return false;
 const char magic[8]={'H','E','F','C','O','D','E','1'};
 bool ok=put(file,magic,8)&&put(file,&base,8)&&put(file,&nt.FileHeader.TimeDateStamp,4);
 uintptr_t table=base+dos.e_lfanew+24+nt.FileHeader.SizeOfOptionalHeader;
 uint64_t total=0;unsigned pages=0,missing=0;
 unsigned char buffer[4096];
 for(unsigned i=0;i<nt.FileHeader.NumberOfSections&&ok;i++){
  IMAGE_SECTION_HEADER section={};
  if(host->read(table+i*sizeof section,&section,sizeof section)){ok=false;break;}
  if(readonlyData){
   if(!(section.Characteristics&IMAGE_SCN_MEM_READ)||
      (section.Characteristics&(IMAGE_SCN_MEM_WRITE|IMAGE_SCN_MEM_EXECUTE))||
      !(section.Characteristics&IMAGE_SCN_CNT_INITIALIZED_DATA))continue;
  }else if(!(section.Characteristics&IMAGE_SCN_MEM_EXECUTE))continue;
  uint32_t start=section.VirtualAddress,length=section.Misc.VirtualSize;
  if(start>=nt.OptionalHeader.SizeOfImage||length>nt.OptionalHeader.SizeOfImage-start||
     total+length>(readonlyData?16u:64u)*1024*1024){ok=false;break;}
  total+=length;
  for(uint32_t offset=0;offset<length&&ok;){
   uint32_t size=length-offset;if(size>sizeof buffer)size=sizeof buffer;
   uint32_t rva=start+offset;
   if(host->read(base+rva,buffer,size)){missing++;offset+=size;continue;}
   ok=put(file,&rva,4)&&put(file,&size,4)&&put(file,buffer,size);
   pages++;offset+=size;
  }
 }
 ok=ok&&FlushFileBuffers(file);CloseHandle(file);
 if(ok)ok=MoveFileExA(temp,path,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
 if(!ok)DeleteFileA(temp);
 host->log(owner,"Native war section capture file=%s ok=%d pages=%u unavailable=%u bytes=%llu timestamp=%u",
   path,ok,pages,missing,(unsigned long long)total,nt.FileHeader.TimeDateStamp);
 return ok;
}

uintptr_t gameBase;
bool layoutVerified;
std::vector<uint32_t> owned;
unsigned appliedGeneration;
ULONGLONG nextUpdate;
ULONGLONG nextVerify;
struct ParsedNews {
 uint32_t id,pad; uint64_t published;
 uint32_t type,pad2; void* tags; uint32_t tagCount,pad3;
 uint32_t length,pad4; const char* text; uint8_t valid; uint8_t tail[7];
};
static_assert(sizeof(ParsedNews)==64,"Native parser record");
using ApplyNews=void(*)(const ParsedNews*,uint32_t,void*);
ApplyNews applyNews;
bool verify(){
 const unsigned char pin[]={0x85,0xd2,0x0f,0x84,0x30,0x02,0x00,0x00};
 unsigned char code[sizeof pin]={};
 if(host->read(gameBase+0x1038750,code,sizeof code)||memcmp(code,pin,sizeof pin))return false;
 // Z reads manager+0x147468 and excludes messages aged >= 0x2a300 seconds.
 unsigned char clockLoad[7]={};
 if(host->read(gameBase+0x19ce4d3,clockLoad,7)||memcmp(clockLoad,"\x48\x8b\x88\x68\x74\x14\x00",7))return false;
 unsigned char witness[7]={};
 if(host->read(gameBase+0x12c92f1,witness,7)||memcmp(witness,"\x4c\x8b\x15",3))return false;
 int32_t displacement;memcpy(&displacement,witness+3,4);
 return 0x12c92f8+(int64_t)displacement==0x347cee8;
}
void updateNews(){
 if(!layoutVerified||GetTickCount64()<nextUpdate)return;
 nextUpdate=GetTickCount64()+1000;
 uintptr_t manager=0;
 uint32_t count=0;
 if(host->read(gameBase+0x347cee8,&manager,8)||!manager||
    host->read(manager+0xc4428,&count,4)||count>16)return;
 uintptr_t store=manager+0xc0120;
 std::array<unsigned char,16*0x430> entries={};
 if(host->read(store+8,entries.data(),entries.size()))return;
 std::string current;unsigned version;
 AcquireSRWLockShared(&guard);current=registry;version=generation;ReleaseSRWLockShared(&guard);
 hfjson::Value parsed;std::string error;
 if(!hfjson::Parse(current,&parsed,&error))return;
 auto list=parsed.Find("dispatches",hfjson::Value::Array);if(!list)return;
 uint64_t now=0;
 if(!list->items.empty()&&host->read(manager+0x147468,&now,sizeof now)){
  host->log(owner,"Native dispatch clock read failed");return;
 }
 // Preserve foreign records. Remove only IDs inserted by this provider.
 const auto before=entries;
 unsigned keep=0;
 for(unsigned i=0;i<count;i++){
  uint32_t id;memcpy(&id,entries.data()+i*0x430,4);
  if(std::find(owned.begin(),owned.end(),id)==owned.end()){
   if(keep!=i)memmove(entries.data()+keep*0x430,entries.data()+i*0x430,0x430);
   keep++;
  }
 }
 // Avoid colliding with an existing native/other-mod record.
 std::vector<ParsedNews> rows;std::vector<std::string> messages;messages.reserve(16);
 for(const auto& row:list->items){
  unsigned id=(unsigned)row.GetNumber("id");bool collision=false;
  for(unsigned i=0;i<keep;i++){uint32_t other;memcpy(&other,entries.data()+i*0x430,4);if(id==other)collision=true;}
  if(collision||rows.size()>=16-keep)continue;
  messages.push_back(row.GetString("message"));
  ParsedNews news={};news.id=id;news.published=(uint64_t)row.GetNumber("published");
  if(!news.published)news.published=now;
  news.length=(uint32_t)messages.back().size();news.text=messages.back().c_str();news.valid=1;rows.push_back(news);
 }
 // Only compare the entries that fit. Waiting dispatches must not cause
 // repeated removal and insertion of visible entries on every ship tick.
 if(version==appliedGeneration&&owned.size()==rows.size()&&count==keep+rows.size()){
  bool same=true;
  for(const auto& row:rows){
   bool match=false;
   for(unsigned i=0;i<count;i++){
    auto entry=before.data()+i*0x430;
    if(!memcmp(entry,&row.id,4)&&!memcmp(entry+16,row.text,row.length+1)){match=true;break;}
   }
   if(!match){same=false;break;}
  }
  if(same)return;
 }
 if(keep<count){
  if((keep&&host->write(store+8,entries.data(),keep*0x430))||host->write(store+0x4308,&keep,4)){
   host->log(owner,"Native dispatch reconciliation refused by memory writer");return;
  }
 }
 // Native update prepends and copies text into the permanent 16-entry store.
 if(!rows.empty())applyNews(rows.data(),(uint32_t)rows.size(),(void*)store);
 owned.clear();for(const auto& row:rows)owned.push_back(row.id);
 appliedGeneration=version;
 uint32_t after=0;
 if(host->read(store+0x4308,&after,4)||after>16||host->read(store+8,entries.data(),entries.size())){
  host->log(owner,"Native dispatch readback failed");return;
 }
 for(const auto& row:rows){
  bool match=false;uint64_t published=0;
  for(unsigned i=0;i<after;i++){
   auto entry=entries.data()+i*0x430;
   if(memcmp(entry,&row.id,4))continue;
   memcpy(&published,entry+8,8);
   match=published==row.published&&!memcmp(entry+16,row.text,row.length+1);break;
  }
  auto age=now>=published?now-published:0;
  host->log(owner,"Native dispatch readback id=%u match=%d clock=%llu published=%llu age=%llu within48h=%d",row.id,match,(unsigned long long)now,(unsigned long long)published,(unsigned long long)age,match&&age<172800);
 }
 host->log(owner,"Native dispatch update generation=%u custom=%u total=%u store=%p",version,(unsigned)rows.size(),after,(void*)store);
}


// The map rebuilds four display groups, then computes spacing and visibility.
// Only the rebuild call site has just reset the row counts. Layout also runs
// for resize and mask changes, which must never append more rows.
struct Card {uint32_t id,planet,title,description;uint64_t icon=0x7293fb8b5dbcd507ULL;};
std::vector<Card> cards;
static Card* cardSlot(uint32_t id,bool create){
 Card* empty=nullptr;
 for(auto& c:cards){
  if(c.id==id)return &c;
  if(!c.id&&!empty)empty=&c;
 }
 if(!create||empty||cards.size()>=128)return empty;
 cards.emplace_back();return &cards.back();
}
struct ModifierView {
 uint32_t reserved[14];
 uint32_t title,description;
 uint64_t icon;
};
static_assert(sizeof(ModifierView)==0x48);
using AppendCard=void(*)(void*,const ModifierView*);
using Layout=void(*)(void*);
AppendCard appendCard;
Layout layout;
bool effectsTraceInstalled;
ULONGLONG nextEffectsAttempt;
volatile LONG panelReady,traceBudget=48;
constexpr unsigned groupOffsets[]={0x110,0xe8c0,0x1d070,0x2b820};
constexpr unsigned groupBits[]={8,1,2,4};
constexpr unsigned countOffset=0xe708;
void populate(void* view){
 auto panel=(uintptr_t)view;
 uint32_t mask=0,planet=0,counts[4]={};
 if(!panel||host->read(panel+0x39fd4,&mask,4)||host->read(panel+0x39fe8,&planet,4)||mask>15)return;
 for(unsigned i=0;i<4;i++)
  if(host->read(panel+groupOffsets[i]+countOffset,counts+i,4)||counts[i]>10)return;
 AcquireSRWLockShared(&guard);auto snapshot=cards;ReleaseSRWLockShared(&guard);
 bool report=InterlockedDecrement(&traceBudget)>=0;
 if(report)host->log(owner,"Effects rebuild planet=%u mask=%x counts=%u/%u/%u/%u",planet,mask,counts[0],counts[1],counts[2],counts[3]);
 if(planet>65535||!mask)return;
 for(const auto& card:snapshot){
  if(!card.id||!HefMissionCardVisible(card.id)||(card.planet!=UINT32_MAX&&card.planet!=planet))continue;
  // Prefer an existing visible group. Never evict native entries.
  unsigned i=4;
  for(unsigned k:{3u,1u,0u,2u})
   if((mask&groupBits[k])&&counts[k]<10&&(i==4||counts[k])){i=k;if(counts[k])break;}
  if(i==4){if(report)host->log(owner,"Effects groups full, skipped card=%u",card.id);break;}
  auto group=panel+groupOffsets[i];
  // Native modifier display overload reads keys at +38/+3c and icon at +40.
  // Zero modifier kind disables numeric substitutions. Use the generic GW icon.
  ModifierView row={{},card.title,card.description,card.icon};
  appendCard((void*)group,&row);
  uint32_t after=0;
  if(host->read(group+countOffset,&after,4))return;
  if(report)host->log(owner,"Effects card=%u planet=%u group=%u rows=%u->%u titleKey=%u",card.id,planet,i,counts[i],after,card.title);
  if(after!=counts[i]+1)return;
  counts[i]=after;
 }
}

// Returned strings remain alive until process exit, including after removal.
// No pointer into a temporary registry snapshot escapes the lookup hook.
std::deque<std::string> cardStrings;
std::vector<std::pair<uint32_t,const char*>> cardText;
uint32_t nextTextKey=0xfef00000;
using Lookup=const char*(*)(uint32_t);
Lookup originalLookup;
using GroupReflow=void(*)(void*);
using SetSize=void(*)(void*,uint64_t);
GroupReflow reflow;
SetSize setSize;
const char* lookupCardText(uint32_t key){
 AcquireSRWLockShared(&guard);
 const char* found=nullptr;
 for(auto& row:cardText)if(row.first==key){found=row.second;break;}
 ReleaseSRWLockShared(&guard);
 return found?found:originalLookup(key);
}
bool bindText(){
 uintptr_t root=0,engine=0,target=0;
 if(host->read(gameBase+0x3326308,&root,8)||!root||
    host->read(root+0x10,&engine,8)||!engine||
    host->read(engine+0x3e8,&target,8)||!target)return false;
 MEMORY_BASIC_INFORMATION page={};
 if(!VirtualQuery((void*)target,&page,sizeof page)||page.Type!=MEM_IMAGE||
    !(page.Protect&(PAGE_EXECUTE|PAGE_EXECUTE_READ|PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY)))return false;
 if(host->hook(owner,target,(void*)lookupCardText,(void**)&originalLookup))return false;
 return true;
}
void fitContent(void* view){
 auto panel=(uintptr_t)view;
 uint32_t mask=0;
 float width=0,total=0;
 if(host->read(panel+0x39fd4,&mask,4)||mask>15||
    host->read(panel+0xc,&width,4)||!std::isfinite(width)||width<=0||width>10000)return;
 for(unsigned i=0;i<4;i++)if(mask&groupBits[i]){
  uintptr_t group=panel+groupOffsets[i];
  uint32_t count=0;
  if(host->read(group+countOffset,&count,4)||count>10)return;
  reflow((void*)group);
  float height=0;
  if(host->read(group+0x10,&height,4)||!std::isfinite(height)||height<0||height>10000)return;
  if(height>0)total+=height+10;
 }
 if(total>0&&total<40000){
  float dimensions[]={width,total+10};
  uint64_t packed;memcpy(&packed,dimensions,8);
  setSize(view,packed);
  static unsigned reports;
  if(reports++<32)host->log(owner,"Effects content bounds width=%.1f height=%.1f",width,total+10);
 }
}
void onLayout(void* view){
 auto caller=(uintptr_t)__builtin_return_address(0)-gameBase;
 static volatile LONG seen;
 if(InterlockedIncrement(&seen)<=6)host->log(owner,"Effects layout caller=game+0x%llx",(unsigned long long)caller);
 if(caller==0x1884163&&host->game_state(owner)==HF_STATE_SHIP)populate(view);
 if(reflow&&setSize)fitContent(view);
 layout(view);
}
bool installEffectTrace(){
 effectsTraceInstalled=true;
 if(!host->hook)return false;
 struct Pin {uintptr_t at;const char* bytes;unsigned n;};
 const Pin pins[]={
  {0x1882f50,"\x48\x89\x5c\x24\x10\x48\x89\x6c\x24\x18",10},
  {0x1447160,"\x48\x89\x5c\x24\x18\x48\x89\x6c\x24\x20",10},
  {0x1882dbd,"\x48\x8b\x05\x44\x35\xaa\x01",7},
  {0x1884520,"\x48\x89\x5c\x24\x08\x48\x89\x6c\x24\x10",10},
  {0x188415e,"\xe8\xbd\x03\x00\x00",5},
  {0x19cf0d2,"\xe8\xf9\x46\xeb\xff",5},
  {0x1882da0,"\x48\x89\x6c\x24\x20\x56\x48\x83\xec\x20\x83\xb9\x08\xe7\x00\x00\x0a",17},
  {0x1882dc4,"\x8b\x4a\x38\x4c\x8b\x40\x10",7},
  {0x1882f27,"\xff\x86\x08\xe7\x00\x00",6},
  {0x1883fa7,"\x48\x8d\x8f\x00\x06\x00\x00\xe8\x6d\xd7\xbb\xff",12}
 };
 for(auto& p:pins){
  unsigned char code[24]={};
  if(host->read(gameBase+p.at,code,p.n)||memcmp(code,p.bytes,p.n)){
   host->log(owner,"Effects panel verification failed at game+0x%llx",(unsigned long long)p.at);return false;
  }
 }
 if(!bindText()){effectsTraceInstalled=false;nextEffectsAttempt=GetTickCount64()+10000;host->log(owner,"Effects text lookup unavailable, retrying after initialization");return false;}
 reflow=(GroupReflow)(gameBase+0x1882f50);
 setSize=(SetSize)(gameBase+0x1447160);
 appendCard=(AppendCard)(gameBase+0x1882da0);
 if(host->hook(owner,gameBase+0x1884520,(void*)onLayout,(void**)&layout)){
  host->log(owner,"Effects panel hook refused");return false;
 }
 InterlockedExchange(&panelReady,1);
 host->log(owner,"Effects layout armed. Awaiting native planet rebuild.");
 return true;
}
void EffectsGameLoaded(HfMod*,HfEvent,void*){
 gameBase=(uintptr_t)GetModuleHandleW(L"game.dll");
 host->log(owner,"Effects game-loaded trace initialization base=%p",(void*)gameBase);
 if(gameBase&&!effectsTraceInstalled)installEffectTrace();
}
void Tick(HfMod*,float,void*){
 if(host->game_state(owner)!=HF_STATE_SHIP)return;
 if(!layoutVerified&&GetTickCount64()>=nextVerify){
  nextVerify=GetTickCount64()+10000;
  gameBase=(uintptr_t)GetModuleHandleW(L"game.dll");
  layoutVerified=gameBase&&verify();
  applyNews=layoutVerified?(ApplyNews)(gameBase+0x1038750):nullptr;
  host->log(owner,"Native dispatch post-load layout verified=%d base=%p",layoutVerified,(void*)gameBase);
 }
 updateNews();
 if(layoutVerified&&!effectsTraceInstalled&&GetTickCount64()>=nextEffectsAttempt)installEffectTrace();
 static bool cHeld;
 DWORD pid=0;GetWindowThreadProcessId(GetForegroundWindow(),&pid);
 bool cDown=pid==GetCurrentProcessId()&&(GetAsyncKeyState('C')&0x8000);
 if(cDown&&!cHeld)host->log(owner,"Effects C key observed. layout armed=%ld",panelReady);
 cHeld=cDown;
}

}
extern "C" void HefWarPublish(const char* json){
 AcquireSRWLockExclusive(&guard);registry=json;generation++;ReleaseSRWLockExclusive(&guard);
 host->log(owner,"Native war generation=%u queued for dispatch reconciliation; visual cards use map rebuild",generation);
}
extern "C" int HefWarInit(const HfApi* api,HfMod* mod){
 host=api;owner=mod;
 // Mod initialization precedes game.dll decoding. Validate in the ship callback.
 api->log(mod,"Native dispatch verification deferred until ship. Effects UI only.");
 int event=api->on?api->on(mod,HF_EVENT_GAME_LOADED,EffectsGameLoaded,NULL):1;
 api->log(mod,"Effects early game-loaded callback registered=%d",event==0);
 int result=hf_on_game_thread(mod,Tick,NULL);
 return result==0;
}

extern "C" int HefPlanetCard(uint32_t id,uint32_t planet,uint32_t title,uint32_t description){
 if(!InterlockedCompareExchange(&panelReady,0,0)||id<90000||
    (planet>65535&&planet!=UINT32_MAX)||(title&&!description))return 0;
 AcquireSRWLockExclusive(&guard);
 Card* slot=cardSlot(id,title!=0);
 if(slot)*slot=title?Card{id,planet,title,description}:Card{};
 ReleaseSRWLockExclusive(&guard);
 if(slot)InterlockedExchange(&traceBudget,48);
 return slot!=nullptr;
}

extern "C" int HefPlanetCardText(uint32_t id,uint32_t planet,const char* title,const char* description,uint64_t icon){
 if(!title)return HefPlanetCard(id,planet,0,0);
 if(!originalLookup||!title[0]||!description||!description[0]||strlen(title)>160||strlen(description)>1024||
    !MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,title,-1,NULL,0)||
    !MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,description,-1,NULL,0)||!icon)return 0;
 if(id<90000||(planet>65535&&planet!=UINT32_MAX))return 0;
 AcquireSRWLockExclusive(&guard);
 Card* slot=cardSlot(id,true);
 if(slot&&slot->id==id&&slot->icon==icon){
  const char *oldTitle=nullptr,*oldDescription=nullptr;
  for(auto& row:cardText){if(row.first==slot->title)oldTitle=row.second;if(row.first==slot->description)oldDescription=row.second;}
  if(oldTitle&&oldDescription&&!strcmp(oldTitle,title)&&!strcmp(oldDescription,description)){
   slot->planet=planet;ReleaseSRWLockExclusive(&guard);return 1;
  }
 }
 if(!slot||cardText.size()>4092){ReleaseSRWLockExclusive(&guard);return 0;}
 uint32_t keys[2];const char* strings[]={title,description};
 for(unsigned i=0;i<2;i++){
  keys[i]=nextTextKey++;
  cardStrings.emplace_back(strings[i]);
  cardText.emplace_back(keys[i],cardStrings.back().c_str());
 }
 *slot=Card{id,planet,keys[0],keys[1],icon};
 ReleaseSRWLockExclusive(&guard);
 InterlockedExchange(&traceBudget,48);
 return 1;
}

extern "C" int HefPlanetCardApplies(uint32_t id){
 if(host->game_state(owner)!=HF_STATE_MISSION)return 0;
 AcquireSRWLockShared(&guard);
 bool found=false;uint32_t planet=0;
 for(auto& row:cards)if(row.id==id){found=true;planet=row.planet;break;}
 ReleaseSRWLockShared(&guard);
 if(!found)return 0;
 if(planet==UINT32_MAX)return 1;
 uintptr_t manager=0;uint32_t current=UINT32_MAX;
 return !host->read(gameBase+0x347cee8,&manager,8)&&manager&&
  !host->read(manager+0x17a29c,&current,4)&&current==planet;
}

extern "C" int HefPlanetCardPresent(uint32_t id){
 AcquireSRWLockShared(&guard);
 bool found=false;
 for(auto& row:cards)if(row.id==id){found=true;break;}
 ReleaseSRWLockShared(&guard);
 return found;
}

extern "C" const char* HefContentLocalize(uint32_t key){return originalLookup?originalLookup(key):nullptr;}
