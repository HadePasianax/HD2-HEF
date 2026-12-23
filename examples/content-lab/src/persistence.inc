#include <stdio.h>
#include <wchar.h>
static wchar_t choice_path[2048];
static int choice_path_init(void){
 if(choice_path[0])return 1;
 wchar_t local[1800];DWORD n=GetEnvironmentVariableW(L"LOCALAPPDATA",local,1800);
 const wchar_t *suffix=L"\\environment\\Local";size_t length=wcslen(suffix);
 if(!n||n>=1800||n<length||_wcsicmp(local+n-length,suffix))return 0;
 wchar_t folder[2048];
 swprintf(folder,2048,L"%ls\\Hade",local);
 if(!CreateDirectoryW(folder,NULL)&&GetLastError()!=ERROR_ALREADY_EXISTS)return 0;
 swprintf(folder,2048,L"%ls\\Hade\\CFL",local);
 if(!CreateDirectoryW(folder,NULL)&&GetLastError()!=ERROR_ALREADY_EXISTS)return 0;
 swprintf(choice_path,2048,L"%ls\\content-selections.ini",folder);return 1;
}
static void section_name(wchar_t *name,uint64_t who,uint32_t base){
 swprintf(name,64,L"%016llx-%08x",(unsigned long long)who,base);
}
static int save_choice(uint64_t who,uint32_t base,uint32_t variant,int equipped){
 if(!choice_path_init())return 0;
 wchar_t section[64],value[64];section_name(section,who,base);
 swprintf(value,64,L"%u,%u",variant,equipped?1u:0u);
 int ok=WritePrivateProfileStringW(section,L"selection",value,choice_path)!=0;
 if(!ok&&api->log)api->log(owner,"Content choice save failed, error=%lu",GetLastError());
 return ok;
}
static int load_choice(uint64_t who,uint32_t base,uint32_t *variant,int *equipped){
 if(!who||!base||!variant||!equipped||!choice_path_init())return 0;
 wchar_t section[64],value[64],extra;unsigned v,e;section_name(section,who,base);
 int migrated=0;
 if(!GetPrivateProfileStringW(section,L"selection",L"",value,64,choice_path)){
  wchar_t local[1800],legacy[2048];
  DWORD n=GetEnvironmentVariableW(L"LOCALAPPDATA",local,1800);
  if(!n||n>=1800)return 0;
  swprintf(legacy,2048,L"%ls/Hade/HEF/content-selections.ini",local);
  if(!GetPrivateProfileStringW(section,L"selection",L"",value,64,legacy))return 0;
  migrated=1;
 }
 if(swscanf(value,L"%u,%u%lc",&v,&e,&extra)!=2||e>1)return 0;
 *variant=v;*equipped=(int)e;
 if(migrated){
  if(!save_choice(who,base,v,(int)e))return 0;
  if(api->log)api->log(owner,"CFL imported previous HEF variant preference into its own settings");
 }
 return 1;
}
