/* Catalogue augmentation for the unchanged editor. No on-disk editor writes. */
#pragma once
#include <algorithm>
#include <stdint.h>
#include <set>
#include <string>
#include <vector>
#include "json.h"
#include "hellforge_mod.h"
#include "status_editor.h"
namespace editorlab {
using hfjson::Value;
constexpr uint32_t HefKind = 0x484546u;
struct Record {uint32_t kind;uint64_t id;uint32_t base;std::string name,mod;uint32_t effectKind=1;};
struct Expanded {unsigned projectiles=0,damage=0,statuses=0;};
static Value StatusPage(const Record& rec){
 const std::string ref=std::to_string(rec.id), key="hef/status/"+rec.name;
 const auto str=Value::MakeString;
 Value page;page.kind=Value::Object;
 page.At("id")=str(key);
 page.At("category")=str(rec.effectKind==4?"hef_ground":rec.effectKind==5?"hef_environment":"statuses");
 page.At("name")=str(rec.name);
 const bool ground=rec.effectKind>=4;
 const bool fire=rec.effectKind==2;
 const bool custom=rec.effectKind==3;
 page.At("subtitle")=str(ground?"HEF | Ground and environment":custom?"HEF | Custom status":fire?"HEF | Native fire":"HEF | Local scale");
 page.At("search")=str("hef status scale "+rec.name+" "+ref);
 Value section;section.kind=Value::Object;
 section.At("title")=str(ground?"Ground and environment":custom?"Custom status":fire?"Fire":"Local scale");
 section.At("key")=str(key+"|scale");
 section.At("flat")=Value::MakeBool(true);
 Value part;part.kind=Value::Object;
 part.At("title")=str(ground?"Field settings":custom?"Custom status":fire?"Fire":"Local scale");
 part.At("key")=str(key+"|scale|values");
 Value& rows=part.At("rows");rows.kind=Value::Array;
 const char* groundLabels[]={"Radius","Half-height","Lifetime (0 persistent)","Pulse interval","Demolition threshold (0 disabled)"};
 const double groundLow[]={.01,.01,0,.25,0},groundHigh[]={100,10,3600,60,255};
 const char* labels[]={"Target scale","Ramp time per direction","Hold time"};
 const char* keys[]={"scale","ramp_seconds","hold_seconds"};
 const double low[]={0.5,0.1,0};
 for(int i=0;i<(ground?5:fire?1:custom?2:3);++i){
  Value row;row.kind=Value::Object;
  row.At("label")=str(ground?groundLabels[i]:custom?(i?"Duration":"Strength"):fire?"Fire buildup":labels[i]);
  row.At("cat")=str("mod:hade.hef");
  row.At("target")=str(rec.name);
  row.At("key")=str(ground?std::string("field.")+std::to_string(i):std::string("status.")+keys[i]);
  row.At("component")=str(ground?HEF_FIELD_COMPONENT:HEF_STATUS_COMPONENT);
  row.At("ref")=str(ref);
  row.At("offset")=Value::MakeNumber(4*(i+1),true);
  row.At("type")=str("f32");
  row.At("size")=Value::MakeNumber(4,true);
  row.At("min")=Value::MakeNumber(ground?groundLow[i]:fire?1:custom?(i?0.1:0):low[i],false);
  row.At("max")=Value::MakeNumber(ground?groundHigh[i]:fire?1000:custom?(i?60:1000):i?60:1.5,false);
  row.At("unit")=str(ground?(i<2?"m":i<4?"s":""):fire?"":i?"s":"x");
  row.At("link")=str(key+"|"+(ground?std::to_string(i):keys[i]));
  row.At("applies")=str("now");
  row.At("note")=str(ground?"HEF field. Changes apply on next placement.":"HEF local effect. Changes take effect on the next activation.");
  rows.items.push_back(std::move(row));
 }
 section.At("subs").kind=Value::Array;
 section.At("subs").items.push_back(std::move(part));
 page.At("page").kind=Value::Array;
 page.At("page").items.push_back(std::move(section));
 return page;
}
static std::string DisplayName(std::string name){
 size_t at;while((at=name.find("/library/"))!=std::string::npos)name.erase(at,8);
 return name;
}
/* Retain the original document verbatim. Pretty-printing the whole 50 MB
 * catalogue can exceed the stock editor's 64 MiB read limit. */
static size_t ObjectsClose(const std::string& text){
 unsigned depth=0;bool quoted=false,escape=false;size_t begin=0;
 for(size_t i=0;i<text.size();i++){
  char c=text[i];
  if(quoted){
   if(escape){escape=false;continue;}if(c=='\\'){escape=true;continue;}
   if(c=='"'){
    quoted=false;
    if(depth==1&&text.substr(begin,i-begin)=="objects"){
     size_t j=i+1;while(j<text.size()&&isspace((unsigned char)text[j]))j++;
     if(j>=text.size()||text[j++]!=':')continue;
     while(j<text.size()&&isspace((unsigned char)text[j]))j++;
     if(j>=text.size()||text[j]!='[')continue;
     unsigned arrays=1;bool q=false,e=false;
     for(j++;j<text.size();j++){
      char k=text[j];if(q){if(e)e=false;else if(k=='\\')e=true;else if(k=='"')q=false;continue;}
      if(k=='"')q=true;else if(k=='[')arrays++;else if(k==']'&&!--arrays)return j;
     }
     return std::string::npos;
    }
   }
   continue;
  }
  if(c=='"'){quoted=true;begin=i+1;}else if(c=='{'||c=='[')depth++;else if(c=='}'||c==']')depth--;
 }
 return std::string::npos;
}
static Value* Array(Value& v,const char* name){Value* p=v.Find(name);return p&&p->kind==Value::Array?p:nullptr;}
static uint64_t Ref(const Value& row){std::string s=row.GetString("ref");return strtoull(s.c_str(),nullptr,s.rfind("0x",0)==0?16:10);}
static const Value* Template(const Value& objects,const char* category,const char* component,uint32_t base){
 const Value* fallback=nullptr;
 for(const Value& o:objects.items){
  if(o.GetString("category")!=category)continue;
  const Value* page=o.Find("page",Value::Array);if(!page)continue;
  for(const Value& section:page->items){const Value* subs=section.Find("subs",Value::Array);if(!subs)continue;
   for(const Value& part:subs->items){const Value* rows=part.Find("rows",Value::Array);if(!rows)continue;
    for(const Value& row:rows->items)if(row.GetString("component")==component){if(!fallback)fallback=&o;if(Ref(row)==base)return &o;}
   }
  }
 }
 return fallback;
}
static Value CopyRecord(const Value& source,const Record& rec,const char* component,const char* category,uint32_t ref){
 Value o=source;std::string stable=rec.mod+":"+rec.name;
 o.At("id")=Value::MakeString("editor-lab/"+stable);
 o.At("name")=Value::MakeString(DisplayName(rec.name));
 o.At("category")=Value::MakeString(category);o.At("subtitle")=Value::MakeString("Custom: "+rec.mod);
 o.At("search")=Value::MakeString(rec.name+" "+rec.mod+" custom "+std::to_string(rec.id));
 if(auto page=Array(o,"page"))for(Value& section:page->items){
  section.At("key")=Value::MakeString("editor-lab/"+stable+"|"+section.GetString("key"));
  if(auto subs=Array(section,"subs"))for(Value& part:subs->items){
   part.At("key")=Value::MakeString("editor-lab/"+stable+"|"+part.GetString("key"));
   if(auto rows=Array(part,"rows")){
    std::vector<Value> kept;std::set<unsigned> offsets;
    for(Value row:rows->items){
     unsigned offset=(unsigned)row.GetNumber("offset");
     if(row.GetString("component")!=component||offset==0||row.Find("stat",Value::Array)||!offsets.insert(offset).second)continue;
     row.At("cat")=Value::MakeString("mod:"+rec.mod);
     row.At("target")=Value::MakeString(rec.name);
     row.At("key")=Value::MakeString(std::string(component)+"."+std::to_string(offset));
     row.At("ref")=Value::MakeString(std::to_string(ref));
     row.At("link")=Value::MakeString(std::string(component)+"::"+std::to_string(ref)+":"+std::to_string(offset));
     row.At("shared")=Value::MakeBool(true);
     row.At("note")=Value::MakeString("Actual custom record; edits use the default editor's normal live-edit API.");
     for(const char* key:{"also","alsoIf","alsoAmmo","hd2r","hd2rKind","hd2rAs","pick","fires","slots","slot","choice","options","values","exclude","mountSlot"})row.Erase(key);
     if(!strcmp(component,"ProjectileSettings")&&(offset==offsetof(HfProjectileSettings,impact_explosion)||offset==offsetof(HfProjectileSettings,expiry_explosion)))row.At("pick")=Value::MakeString("explosion");
     kept.push_back(std::move(row));
    }
    rows->items=std::move(kept);
   }
  }
 }
 return o;
}
static void FieldCategories(Value& root){
 Value& categories=root.At("categories");
 if(categories.kind!=Value::Array)return;
 const char* ids[]={"hef_ground","hef_environment"};
 const char* labels[]={"Ground Effects","Environmental Hazards"};
 std::string group="EFFECTS";
 for(const auto& c:categories.items)if(c.GetString("id")=="statuses")group=c.GetString("group");
 for(int i=0;i<2;i++){
  bool found=false;for(const auto& c:categories.items)if(c.GetString("id")==ids[i])found=true;
  if(found)continue;
  Value entry;entry.kind=Value::Object;
  entry.At("id")=Value::MakeString(ids[i]);
  entry.At("label")=Value::MakeString(labels[i]);
  entry.At("group")=Value::MakeString(group);
  size_t position=categories.items.size();
 for(size_t j=0;j<categories.items.size();j++)
  if(categories.items[j].GetString("id")==(i?"hef_ground":"statuses")){position=j+1;break;}
 categories.items.insert(categories.items.begin()+position,std::move(entry));
 }
}
static bool Expand(const std::string& text,const std::vector<Record>& records,std::string* output,Expanded* info,std::string* why){
 Value root;if(!hfjson::Parse(text,&root,why))return false;
 if(root.GetNumber("format")!=1||root.GetString("build")!="25480438"){*why="catalogue format/build not reviewed";return false;}
 Value* objects=Array(root,"objects");if(!objects){*why="objects missing";return false;}
 FieldCategories(root);
 std::vector<Value> additions;std::set<std::string> names;
 for(const Record& r:records){
  if(!r.id||r.name.empty()||r.mod.empty()||!names.insert(r.mod+":"+r.name).second)continue;
  if(r.kind==HefKind){
   additions.push_back(StatusPage(r));++info->statuses;
   continue;
  }
  bool projectile=r.kind==HF_KIND_PROJECTILE;if(!projectile&&r.kind!=HF_KIND_DAMAGE)continue;
  const char* cat=projectile?"projectiles":"damage";const char* component=projectile?"ProjectileSettings":"DamageInfo";
  if(const Value* source=Template(*objects,cat,component,r.base)){
   additions.push_back(CopyRecord(*source,r,component,cat,(uint32_t)r.id));
   if(projectile)info->projectiles++;else info->damage++;
  }
 }
 size_t close=ObjectsClose(text);if(close==std::string::npos){*why="objects array span not found";return false;}
 std::string extra;
 for(const Value& value:additions){if(!extra.empty()||!objects->items.empty())extra+=",";extra+=hfjson::Write(value);}
 *output=text;output->insert(close,extra);
 if(output->size()>=(64u<<20)){*why="expanded catalogue exceeds the editor's 64 MiB limit";return false;}
 return true;
}
}
