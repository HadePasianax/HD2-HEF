/* Optional lab: expands the default editor's catalogue in memory at read time.
 * Does not write editor files, replace its DLL, or inspect private C++ objects. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <bcrypt.h>
#include <psapi.h>
#include <mutex>
#include <map>
#include <memory>
#include <set>
#include <vector>
#include "split_catalog.h"
#include "sandbox_overlay.h"
namespace {
const HfApi* host;HfMod* owner;
using SizeFn=BOOL(WINAPI*)(HANDLE,PLARGE_INTEGER);
using ReadFn=BOOL(WINAPI*)(HANDLE,LPVOID,DWORD,LPDWORD,LPOVERLAPPED);
using CloseFn=BOOL(WINAPI*)(HANDLE);
SizeFn originalSize;ReadFn originalRead;CloseFn originalClose;
decltype(HfApi::get_live) originalGet;
decltype(HfApi::set_live) originalSet;
struct Stream {std::shared_ptr<std::string> bytes;size_t at=0;};
std::mutex lock;
std::map<HANDLE,Stream> streams;
std::wstring splitPath;
std::shared_ptr<std::string> splitBytes;
std::vector<editorlab::Record> known;
std::set<std::string> readNoted;
std::map<std::string,HfValue> baselines;
std::string BaselineKey(HfRef ref,const HfField* field){return std::string(field->component)+"/"+std::to_string(ref)+"/"+std::to_string(field->offset)+"/"+std::to_string(field->type);}
void KeepBaseline(HfRef ref,const HfField* field,HfLiveValue* value){
 std::lock_guard<std::mutex> guard(lock);auto found=baselines.find(BaselineKey(ref,field));if(found!=baselines.end())value->base=found->second;
}
bool IsEditor(HfMod* mod){const char* id=host->mod_id(mod);return id&&!strcmp(id,"hellforge.editor");}
std::wstring FinalPath(HANDLE file){
 std::vector<wchar_t> path(32768);DWORD n=GetFinalPathNameByHandleW(file,path.data(),(DWORD)path.size(),FILE_NAME_NORMALIZED);
 return n&&n<32768?std::wstring(path.data(),n):std::wstring();
}
bool Catalogue(HANDLE file){
 std::wstring path=FinalPath(file);const wchar_t* slash=wcsrchr(path.c_str(),L'\\');
 return !_wcsicmp(slash?slash+1:path.c_str(),L"editor-catalog.json");
}
bool OriginalText(const std::wstring& path,std::string* out){
 HANDLE file=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
 if(file==INVALID_HANDLE_VALUE)return false;
 LARGE_INTEGER bytes{};bool ok=originalSize(file,&bytes)&&bytes.QuadPart>0&&bytes.QuadPart<(64<<20);
 if(ok){out->resize((size_t)bytes.QuadPart);DWORD got=0;ok=originalRead(file,&(*out)[0],(DWORD)out->size(),&got,nullptr)&&got==out->size();}
 originalClose(file);return ok;
}
int SavedFile(HANDLE file){
 std::vector<wchar_t> path(32768);DWORD n=GetFinalPathNameByHandleW(file,path.data(),(DWORD)path.size(),FILE_NAME_NORMALIZED);if(!n||n>=32768)return 0;
 std::wstring value=path.data();std::transform(value.begin(),value.end(),value.begin(),towlower);
 const std::wstring mod=L"\\hellforge-editor\\mod-stats.json",stats=L"\\zz.local.stats\\hellforge-stats.json";
 if(value.size()>=mod.size()&&value.compare(value.size()-mod.size(),mod.size(),mod)==0)return 1;
 if(value.size()>=stats.size()&&value.compare(value.size()-stats.size(),stats.size(),stats)==0)return 2;
 return 0;
}
std::vector<editorlab::Record> Records(){
 std::vector<editorlab::Record> result;
 std::vector<HefStatusEntry> statuses(HEF_STATUS_LIMIT+HEF_TEMPLATE_LIMIT);
 unsigned n=HefStatusSnapshot(statuses.data());
 for(unsigned i=0;i<n;++i)
  result.push_back({editorlab::HefKind,statuses[i].id,0,statuses[i].name,"hade.hef",statuses[i].kind});
 for(unsigned i=0;i<4096;i++){
  HfContent c{};c.size=sizeof c;if(!host->content(owner,i,&c))break;
  if((c.kind==HF_KIND_PROJECTILE||c.kind==HF_KIND_DAMAGE)&&c.name&&c.mod)
   result.push_back({c.kind,(uint32_t)c.id,(uint32_t)c.base,c.name,c.mod});
 }
 return result;
}

BOOL WINAPI Size(HANDLE file,PLARGE_INTEGER size){
 if(!size)return originalSize(file,size);
 {std::lock_guard<std::mutex> guard(lock);auto i=streams.find(file);if(i!=streams.end()){size->QuadPart=i->second.bytes->size();return TRUE;}}
 const std::wstring path=FinalPath(file);
 {std::lock_guard<std::mutex> guard(lock);
  if(splitBytes&&!path.empty()&&!_wcsicmp(path.c_str(),splitPath.c_str())){
   LARGE_INTEGER zero{},pos{};if(!SetFilePointerEx(file,zero,&pos,FILE_CURRENT))return originalSize(file,size);
   streams[file]={splitBytes,(size_t)pos.QuadPart};size->QuadPart=splitBytes->size();return TRUE;
  }
 }
 bool catalogue=Catalogue(file);int saved=catalogue?0:SavedFile(file);
 if(catalogue){std::lock_guard<std::mutex> guard(lock);splitPath.clear();splitBytes.reset();}
 if(!catalogue&&!saved)return originalSize(file,size);

 LARGE_INTEGER native{},pos{},zero{};
 if(!originalSize(file,&native)||native.QuadPart<=0||native.QuadPart>=(64<<20)||!SetFilePointerEx(file,zero,&pos,FILE_CURRENT))return originalSize(file,size);
 std::string input((size_t)native.QuadPart,'\0');DWORD got=0;
 bool ok=SetFilePointerEx(file,zero,nullptr,FILE_BEGIN)&&originalRead(file,&input[0],(DWORD)input.size(),&got,nullptr)&&got==input.size();
 SetFilePointerEx(file,pos,nullptr,FILE_BEGIN);
 if(!ok)return originalSize(file,size);
 if(saved){
  std::vector<wchar_t> folder(32768);DWORD n=GetEnvironmentVariableW(L"HELLFORGE_SANDBOX_STATS",folder.data(),(DWORD)folder.size());if(!n||n>=32768)return originalSize(file,size);
  std::string journal,merged;unsigned changes=0;
  if(!hfjson::ReadFile(std::wstring(folder.data())+L"\\changes.json",&journal)||!editorlab::ReplayJournal(input,journal,saved==1,&merged,&changes)||!changes)return originalSize(file,size);
  auto bytes=std::make_shared<std::string>(std::move(merged));
  {std::lock_guard<std::mutex> guard(lock);streams[file]={bytes,(size_t)pos.QuadPart};}
  size->QuadPart=bytes->size();host->log(owner,"HEF EDITOR SAVED OVERLAY: %s replayed %u session change(s), disk unchanged",saved==1?"mod-stats":"Local Stats",changes);return TRUE;
 }
 auto records=Records();editorlab::Expanded info;std::string why,expanded;
 hfjson::Value layout;bool parsed=hfjson::Parse(input,&layout,&why);
 editorlab::SplitExpanded split;
 bool splitLayout=parsed&&layout.Find("files",hfjson::Value::Array);
 std::wstring folder=path.substr(0,path.find_last_of(L"\\/"));
 auto readPart=[&](const std::string& name,std::string* text){return OriginalText(folder+L"\\"+hfjson::Wide(name),text);};
 bool okExpanded=splitLayout?editorlab::ExpandSplit(input,records,readPart,&expanded,&split,&info,&why):editorlab::Expand(input,records,&expanded,&info,&why);
 if(!okExpanded){
  host->log(owner,"HEF EDITOR CATALOG REFUSED: %s; default file passed through",why.c_str());return originalSize(file,size);
 }
 if(!info.projectiles&&!info.damage&&!info.statuses){host->log(owner,"HEF EDITOR CATALOG: no custom entries at snapshot");return originalSize(file,size);}
 auto bytes=std::make_shared<std::string>(std::move(expanded));
 {std::lock_guard<std::mutex> guard(lock);streams[file]={bytes,(size_t)pos.QuadPart};known=records;
  if(splitLayout){splitPath=folder+L"\\"+hfjson::Wide(split.partName);splitBytes=std::make_shared<std::string>(std::move(split.partText));}
  else{splitPath.clear();splitBytes.reset();}}
 size->QuadPart=bytes->size();
 host->log(owner,"HEF EDITOR CATALOG: injected %u status, %u projectile, %u damage entries; disk unchanged",info.statuses,info.projectiles,info.damage);
 return TRUE;
}
BOOL WINAPI Read(HANDLE file,LPVOID buffer,DWORD count,LPDWORD got,LPOVERLAPPED overlap){
 if(!overlap){
  std::lock_guard<std::mutex> guard(lock);auto i=streams.find(file);
  if(i!=streams.end()){
   if(!buffer||!got){SetLastError(ERROR_INVALID_PARAMETER);return FALSE;}
   Stream& s=i->second;size_t n=std::min((size_t)count,s.bytes->size()-std::min(s.at,s.bytes->size()));
   memcpy(buffer,s.bytes->data()+std::min(s.at,s.bytes->size()),n);s.at+=n;*got=(DWORD)n;return TRUE;
  }
 }
 return originalRead(file,buffer,count,got,overlap);
}
BOOL WINAPI Close(HANDLE file){{std::lock_guard<std::mutex> guard(lock);streams.erase(file);}return originalClose(file);}
bool Custom(HfRef ref,const HfField* f){
 if(!f||!f->component)return false;
 std::lock_guard<std::mutex> guard(lock);
 for(const auto& c:known)if(c.id==ref&&((c.kind==HF_KIND_PROJECTILE&&!strcmp(f->component,"ProjectileSettings"))||(c.kind==HF_KIND_DAMAGE&&!strcmp(f->component,"DamageInfo"))))return true;
 return false;
}
int WriteVerified(HfMod* mod,HfRef ref,const HfField* field,const HfValue* value,uint32_t flags){
 HfLiveValue before{},after{};int had=originalGet(mod,ref,field,&before);
 if(!had)return 0; /* Never edit a custom field without a recoverable baseline. */
 HfValue baseline;
 {std::lock_guard<std::mutex> guard(lock);baseline=baselines.emplace(BaselineKey(ref,field),before.base).first->second;}
 before.base=baseline;
 int result=originalSet(mod,ref,field,value,flags);
 int read=result?originalGet(mod,ref,field,&after):0;
 /* A backend reset may have lost its original after a cache/persistence pass.
  * Recover only this field from the baseline captured before its first edit. */
 if(!value&&result&&read&&after.now.number!=baseline.number){
  result=originalSet(mod,ref,field,&baseline,flags&~HF_LIVE_BASE);read=result?originalGet(mod,ref,field,&after):0;
  host->log(owner,"HEF EDITOR BASE RESTORE: %s ID %llu offset %u requested=%.9g accepted=%d readback=%d actual=%.9g",field->component,(unsigned long long)ref,field->offset,baseline.number,result!=0,read!=0,read?after.now.number:0);
 }
 if(read)after.base=baseline;
 host->log(owner,"HEF EDITOR VERIFY: %s ID %llu offset %u action=%s accepted=%d readback=%d before=%.9g after=%.9g base=%.9g requested=%.9g",field->component,(unsigned long long)ref,field->offset,value?"set":"reset",result!=0,read!=0,had?before.now.number:0,read?after.now.number:0,read?after.base.number:0,value?value->number:(had?before.base.number:0));
 return result;
}
int Get(HfMod* mod,HfRef ref,const HfField* f,HfLiveValue* out){
 if(f&&f->component&&(!strcmp(f->component,HEF_STATUS_COMPONENT)||!strcmp(f->component,HEF_FIELD_COMPONENT))){
  int result=IsEditor(mod)?HefStatusGet(ref,f,out):0;
  std::string key="hef/"+std::to_string(ref)+"/"+std::to_string(f->offset);
  bool note;{std::lock_guard<std::mutex> guard(lock);note=readNoted.insert(key).second;}
  if(note)host->log(owner,"HEF status read id=0x%016llx offset=%u %s",(unsigned long long)ref,f->offset,result?"accepted":"refused");
  return result;
 }
 int result=originalGet(mod,ref,f,out);
 if(IsEditor(mod)&&Custom(ref,f)){
  if(result)KeepBaseline(ref,f,out);
  bool note;std::string key=std::string(f->component)+"/"+std::to_string(ref)+"/"+std::to_string(result!=0);
  {std::lock_guard<std::mutex> guard(lock);note=readNoted.insert(key).second;}
  if(note)host->log(owner,"HEF EDITOR READ: %s ID %llu offset %u %s",f->component,(unsigned long long)ref,f->offset,result?"accepted":"REFUSED by HellForge");
 }
 return result;
}
int Set(HfMod* mod,HfRef ref,const HfField* f,const HfValue* v,uint32_t flags){
 if(f&&f->component&&(!strcmp(f->component,HEF_STATUS_COMPONENT)||!strcmp(f->component,HEF_FIELD_COMPONENT))){
  int result=IsEditor(mod)?HefStatusSet(ref,f,v):0;
  host->log(owner,"HEF status %s id=0x%016llx offset=%u value=%.6g %s",v?"edit":"reset",(unsigned long long)ref,f->offset,v?v->number:0.0,result?"accepted":"refused");
  return result;
 }
 bool custom=IsEditor(mod)&&Custom(ref,f);
 int result=custom?WriteVerified(mod,ref,f,v,flags):originalSet(mod,ref,f,v,flags);
 if(IsEditor(mod)&&Custom(ref,f))host->log(owner,"HEF EDITOR WRITE: %s ID %llu offset %u %s%s",f->component,(unsigned long long)ref,f->offset,result?"accepted":"REFUSED by HellForge",v?"":" (reset)");
 return result;
}
}
extern "C" int HefEditorInit(const HfApi* api,HfMod* mod){
 host=api;owner=mod;
 const char* folder=api->mod_folder?api->mod_folder(mod):nullptr;
 if(folder){std::string path=std::string(folder)+"/hef.ini";int n=MultiByteToWideChar(CP_UTF8,0,path.c_str(),-1,nullptr,0);std::vector<wchar_t> wide(n);if(n&&MultiByteToWideChar(CP_UTF8,0,path.c_str(),-1,wide.data(),n)&&!GetPrivateProfileIntW(L"editor",L"enabled",1,wide.data())){api->log(mod,"HEF EDITOR DISABLED by configuration");return 1;}}

 if(!api->hook||!api->content||!api->get_live||!api->set_live)return 0;
 HMODULE kernel=GetModuleHandleW(L"kernel32.dll");if(!kernel)return 0;
 /* Hook through HellForge, with trampolines; all other files/mods pass through. */
 if(api->hook(mod,(uintptr_t)GetProcAddress(kernel,"ReadFile"),(void*)Read,(void**)&originalRead)||
    api->hook(mod,(uintptr_t)GetProcAddress(kernel,"CloseHandle"),(void*)Close,(void**)&originalClose)||
    api->hook(mod,(uintptr_t)api->get_live,(void*)Get,(void**)&originalGet)||
    api->hook(mod,(uintptr_t)api->set_live,(void*)Set,(void**)&originalSet)||
    api->hook(mod,(uintptr_t)GetProcAddress(kernel,"GetFileSizeEx"),(void*)Size,(void**)&originalSize)){
  api->log(mod,"HEF EDITOR DISABLED: a required hook was refused; inspect mod log");return 0;
 }
 api->log(mod,"HEF EDITOR ARMED: default editor DLL unchanged; waiting for editor catalogue index/parts. No interception log means editor initialized too early.");
 return 1;
}
