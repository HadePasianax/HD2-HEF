#include <psapi.h>
#include "vpm_options.h"
static volatile LONG diagnostics_choice=-1;
static void diagnostics_changed(const char *id,double value,void *user){
 (void)id;(void)user;InterlockedExchange(&diagnostics_choice,value!=0);
}
static void diagnostics_tick(void){
 static ULONGLONG due;static int registered;
 LONG value=InterlockedExchange(&diagnostics_choice,-1);
 if(value>=0){
  content_debug=(int)value;
  api->log(content_owner,"HEF content diagnostics %s via Mod Options",value?"enabled":"disabled");
 }
 if(registered||GetTickCount64()<due)return;
 due=GetTickCount64()+2000;
 HMODULE modules[512];DWORD bytes=0;
 if(!K32EnumProcessModules(GetCurrentProcess(),modules,sizeof modules,&bytes)||bytes>sizeof modules)return;
 for(unsigned i=0;i<bytes/sizeof(HMODULE);i++){
  VpmMomApiFn get=(VpmMomApiFn)(uintptr_t)GetProcAddress(modules[i],"vpm_mom_api");
  if(!get)continue;
  const VpmMomApi *menu=get(1);
  if(!menu||menu->version!=1||menu->size<sizeof *menu||menu->spec_size!=sizeof(VpmMomSpec)||
     !menu->register_option||!menu->get||!menu->on_change)return;
  static VpmMomSpec spec={.type="toggle",.label="Content filtering diagnostics",
   .mod="Helldivers Extension Framework",.mod_id="hade.hef",
   .description="Log equipment replacements, filtering, loadout changes and multiplayer synchronization for troubleshooting.",
   .has_default=1,.default_value=0};
  spec.default_value=content_debug;
  const char *error=NULL;
  if(!menu->register_option("hade.hef.content_diagnostics",&spec,&error)){
   api->log(content_owner,"HEF diagnostics option registration refused: %s",error?error:"unknown");return;
  }
  if(!menu->on_change("hade.hef.content_diagnostics",diagnostics_changed,NULL))return;
  double initial=0;
  if(menu->get("hade.hef.content_diagnostics",&initial))diagnostics_changed(NULL,initial,NULL);
  registered=1;api->log(content_owner,"HEF diagnostics toggle registered in Mod Options");
  break;
 }
}
