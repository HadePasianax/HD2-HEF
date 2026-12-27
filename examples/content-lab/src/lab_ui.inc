/* One SDK overlay registration for the entire process. Rendering only queues
   commands; HEF API calls execute on the game-thread update. */
static SRWLOCK lab_ui_lock=SRWLOCK_INIT;
static volatile LONG lab_ui_command,lab_ui_allowed;
static int lab_screen;
static char lab_message[320]="Choose a variant, then reopen Armory.",lab_sync_label[160]="Filtering: local";
static const char *lab_button_ids[]={"SyncPolicy","Standard","VariantA","VariantB","WeaponPaint","VehiclePaint","MissionRows","MapLayout","CityOperations","CityBehavior","ReconOperations","OperationPolicy","Booster","Outfit","Fallback","SecondaryReplacement","ThrowableReplacement","StratagemReplacement","PassiveSwap"};
static char lab_button_labels[19][160]={"Toggle local / host-controlled squad filtering","Enable Standard","Enable Variant A","Enable Variant B","Toggle camo weapon skins","Toggle Safety Orange shuttle pattern","Toggle Blitz mission filtering","Toggle map layout class 3 (generation)","Toggle special city operations","City LIVE behavior: invisible","Commando -> regular operations: OFF","Cache policy: LIVE visibility","Toggle Hellpod Space Optimization","Toggle Null Cipher and Triangulation Veil","Local squad auto-Liberator ON","Toggle Peacemaker replacement","Toggle G-12 replacement","Toggle Precision Strike replacement","Advanced Filtration -> Engineering Kit: OFF"};
static void lab_ui_set(HfMod *m,int screen,const char *name,const char *property,const char *value){
 AcquireSRWLockExclusive(&lab_ui_lock);
 char *target=NULL;size_t capacity=0;
 if(!strcmp(name,"Selection")){target=lab_message;capacity=sizeof lab_message;}
 else if(!strcmp(name,"SyncState")){target=lab_sync_label;capacity=sizeof lab_sync_label;}
 else for(unsigned i=0;i<19;i++)if(!strcmp(name,lab_button_ids[i])){target=lab_button_labels[i];capacity=sizeof lab_button_labels[i];break;}
 if(target){strncpy(target,value,capacity-1);target[capacity-1]=0;}
 ReleaseSRWLockExclusive(&lab_ui_lock);
}
static int lab_can_open(void *user){return InterlockedCompareExchange(&lab_ui_allowed,0,0)!=0;}
static void lab_opened(void *user,int open){InterlockedExchange((volatile LONG*)&menu,open?lab_screen:0);}
static int lab_draw(void *user,const HfDraw *d,const HfInput *input,float dt){
 if(input->closing)return 0;
 char labels[19][160],message[320],sync[160];
 AcquireSRWLockShared(&lab_ui_lock);
 memcpy(labels,lab_button_labels,sizeof labels);memcpy(message,lab_message,sizeof message);memcpy(sync,lab_sync_label,sizeof sync);
 ReleaseSRWLockShared(&lab_ui_lock);
 float left=(d->width-850)/2,right=left+850,top=90;
 d->backdrop(.5f,0,0);
 d->rect(left,top,right,990,HF_RGBA(16,24,32,250),HF_RGBA(70,160,190,255),2);
 d->text(left+24,top+32,"HEF CONTENT FILTERING LAB",27,HF_FACE_TITLE,HF_ALIGN_LEFT,HF_RGBA(255,255,255,255));
 d->text(left+24,top+70,sync,18,HF_FACE_BODY,HF_ALIGN_LEFT,HF_RGBA(100,220,255,255));
 for(unsigned i=0;i<19;i++){
  float y=top+104+i*35;
  int hover=input->x>=left+20&&input->x<=right-20&&input->y>=y&&input->y<y+32;
  d->rect(left+20,y,right-20,y+32,hover?HF_RGBA(50,75,92,255):HF_RGBA(30,43,55,255),HF_RGBA(100,120,130,255),1);
  d->text(left+32,y+16,labels[i],18,HF_FACE_BODY,HF_ALIGN_LEFT,HF_RGBA(255,255,255,255));
  if(hover&&(input->pressed&HF_MOUSE_LEFT))InterlockedCompareExchange(&lab_ui_command,(LONG)i+1,0);
 }
 /* Wrap the feedback into bounded lines instead of drawing over controls. */
 for(unsigned line=0;line<4;line++){
  size_t at=line*76,n=strlen(message);if(at>=n)break;
  char part[77];size_t len=n-at;if(len>76)len=76;memcpy(part,message+at,len);part[len]=0;
  d->text(left+24,top+784+line*24,part,17,HF_FACE_BODY,HF_ALIGN_LEFT,HF_RGBA(255,225,90,255));
 }
 d->text(left+24,970,"F1 or Escape closes this menu",16,HF_FACE_BODY,HF_ALIGN_LEFT,HF_RGBA(170,185,195,255));
 return 1;
}
static int lab_ui_init(void){
 if(lab_screen)return 1;
 HfScreen screen={.size=sizeof screen,.name="HEF Content Filtering Lab",.key=VK_F1,.flags=HF_SCREEN_MODAL,.draw=lab_draw,.opened=lab_opened,.can_open=lab_can_open};
 lab_screen=api->add_screen?api->add_screen(owner,&screen):0;
 api->log(owner,"CFL reusable overlay registration id=%d",lab_screen);
 return lab_screen!=0;
}

static int lab_variant_mode(const char *element){
 return !strcmp(element,"Standard")?0:!strcmp(element,"VariantA")?1:!strcmp(element,"VariantB")?2:-1;
}
