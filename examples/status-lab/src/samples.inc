#include <stdio.h>
static SRWLOCK sample_ui_lock=SRWLOCK_INIT;
static char sample_banner[256]="Samples: Ctrl+Alt+1/2/3 selects tier; Ctrl+Alt+keypad +/- edits; Ctrl+Alt+0 reads";
static unsigned sample_tier;
static HfMod *sample_mod;
static int sample_screen,sample_controls;

static void sample_feedback(const char *text)
{
    AcquireSRWLockExclusive(&sample_ui_lock);
    snprintf(sample_banner,sizeof sample_banner,"%s",text);
    ReleaseSRWLockExclusive(&sample_ui_lock);
    HF_API(sample_mod)->log(sample_mod,"%s",text);
}
static int sample_draw(void *user,const HfDraw *d,const HfInput *in,float dt)
{
    if(in->closing)return 0;
    char text[256];
    AcquireSRWLockShared(&sample_ui_lock);
    memcpy(text,sample_banner,sizeof text);
    ReleaseSRWLockShared(&sample_ui_lock);
    const float left=20,top=100,padding=12,height=58;
    float size=18;
    float measured=d->text_width?d->text_width(text,size,HF_FACE_BODY):(float)strlen(text)*size*.6f;
    float available=d->width-left*2-padding*2;
    if(available<1)return 1;
    if(measured>available){size*=available/measured;measured=available;}
    float width=measured+padding*2;
    if(width<750 && d->width>=790)width=750;
    d->rect(left,top,left+width,top+height,HF_RGBA(10,15,20,220),HF_RGBA(60,220,230,255),1);
    d->text(left+padding,top+height*.5f,text,size,HF_FACE_BODY,HF_ALIGN_LEFT,HF_RGBA(240,245,245,255));
    return 1;
}
static void sample_setup(HfMod *mod)
{
    sample_mod=mod;
    const HfApi *api=HF_API(mod);
    if(!sample_screen&&api->add_screen&&api->screen_show){
        static const HfScreen s={.size=sizeof s,.name="HEF sample lab",.draw=sample_draw};
        sample_screen=api->add_screen(mod,&s);
        if(sample_screen)api->screen_show(mod,sample_screen,sample_controls);
    }
}
static int sample_edit_ready(void)
{
    if(!sample_controls)return 0;
    HefSampleJournal j={.size=sizeof j};
    if(!service||!service->sample_journal||!service->sample_journal(&j)||j.startup!=1){
        sample_feedback(j.startup==2?"EDITS BLOCKED: startup restoration failed; check HEF log":
          "WAIT: loading/reconciling saved samples before edits");
        return 0;
    }
    return 1;
}
static void sample_result(unsigned op,unsigned value)
{
    if(!sample_edit_ready())return;
    HefSamples wallet={0};
    char text[256];
    int result=service->samples(HEF_SAMPLE_READ,sample_tier,0,0,&wallet);
    HF_API(sample_mod)->log(sample_mod,"Sample edit request op=%u tier=%u requested=%u before=%u",op,sample_tier,value,wallet.count[sample_tier]);
    if(result==HEF_SAMPLE_OK)result=service->samples(op,sample_tier,value,wallet.count[sample_tier],&wallet);
    HF_API(sample_mod)->log(sample_mod,"Sample edit result=%d op=%u tier=%u requested=%u",result,op,sample_tier,value);
    const char *why=result==1?"SAMPLES UPDATED":result==0?"FAILED: inventory or native function unavailable":
        result==-1?"FAILED: cap exceeded or insufficient samples":result==-3?"FAILED: balance changed":"FAILED: write not verified; read again";
    snprintf(text,sizeof text,"%s | Common %u  Rare %u  Super %u",why,wallet.count[0],wallet.count[1],wallet.count[2]);
    sample_feedback(text);
}
static void sample_keys(HfMod *mod,int focused,int menu_toggle)
{
    static unsigned last;
    static int toggle_held;
    sample_mod=mod;
    int toggle=menu_toggle || ((GetAsyncKeyState(VK_F6)&0x8000)&&
        (GetAsyncKeyState(VK_CONTROL)&0x8000)&&(GetAsyncKeyState(VK_MENU)&0x8000));
    int pressed_toggle=focused&&toggle&&!toggle_held;toggle_held=toggle;
    if(pressed_toggle){
        sample_controls=!sample_controls;
        sample_setup(mod);
        if(sample_screen)HF_API(mod)->screen_show(mod,sample_screen,sample_controls);
        HF_API(mod)->log(mod,"Sample administrative controls %s; framework tracking/restoration unchanged",sample_controls?"ON":"OFF");
        if(sample_controls)sample_feedback("Manual sample controls ON. Ctrl+Alt+F6 hides and disables them.");
    }
    unsigned held=0;
    const int keys[]={'0','1','2','3',VK_ADD,VK_SUBTRACT};
    for(unsigned i=0;i<6;i++)if(GetAsyncKeyState(keys[i])&0x8000)held|=1u<<i;
    unsigned pressed=held&~last;last=held;
    if(!sample_controls||!service||!service->samples)return;
    if(!focused||!(GetAsyncKeyState(VK_CONTROL)&0x8000)||!(GetAsyncKeyState(VK_MENU)&0x8000))return;
    if(pressed&14){sample_tier=pressed&2?0:pressed&4?1:2;}
    if(pressed&16)sample_result(HEF_SAMPLE_ADD,1);
    else if(pressed&32)sample_result(HEF_SAMPLE_SPEND,1);
    else if(pressed&15){
        HefSamples w={0};char text[256];
        int ok=service->samples(HEF_SAMPLE_READ,0,0,0,&w);
        snprintf(text,sizeof text,"Samples %s | Common %u Rare %u Super %u | Selected %s",ok==1?"READ":"UNAVAILABLE",w.count[0],w.count[1],w.count[2],sample_tier==0?"COMMON":sample_tier==1?"RARE":"SUPER");
        sample_feedback(text);
        if(service->sample_journal){
            HefSampleJournal j={.size=sizeof j};
            if(service->sample_journal(&j)){
                snprintf(text,sizeof text,"Journal records %u | add hook %u remove hook %u | disk %s | startup %s",
                    j.entries,j.add_hook,j.remove_hook,j.storage?(j.pending?"PENDING":"OK"):"UNAVAILABLE",j.startup==1?"READY":j.startup==2?"BLOCKED":"WAIT");
                sample_feedback(text);
                HF_API(mod)->log(mod,"Sample grants awarded=%llu/%llu/%llu credited=%llu/%llu/%llu uncredited=%llu/%llu/%llu pending=%u (lifetime grant counters)",
                    (unsigned long long)j.awarded[0],(unsigned long long)j.awarded[1],(unsigned long long)j.awarded[2],
                    (unsigned long long)j.credited[0],(unsigned long long)j.credited[1],(unsigned long long)j.credited[2],
                    (unsigned long long)j.uncredited[0],(unsigned long long)j.uncredited[1],(unsigned long long)j.uncredited[2],j.pending);
                HF_API(mod)->log(mod,"Journal native earned=%llu/%llu/%llu spent=%llu/%llu/%llu (this session)",
                    (unsigned long long)j.earned[0],(unsigned long long)j.earned[1],(unsigned long long)j.earned[2],
                    (unsigned long long)j.spent[0],(unsigned long long)j.spent[1],(unsigned long long)j.spent[2]);
            }
        }
    }
}
