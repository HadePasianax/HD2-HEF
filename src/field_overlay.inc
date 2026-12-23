/* Game thread publishes only value copies. Render thread never calls the engine. */
#include <stdio.h>
typedef struct { float c[3],r,h; unsigned coil; } Outline;
typedef struct {
    Outline shapes[64];
    float pose[16], player[3];
    int count,camera,local,within;
} FieldView;
static SRWLOCK view_lock=SRWLOCK_INIT;
static FieldView published;
static int screen_id,visible;
static float vertical_fov=71;

static int project_point(const FieldView *v,const HfDraw *d,float focal,
                         float x,float y,float z,HfPoint *out)
{
    const float *m=v->pose;
    x-=m[12];y-=m[13];z-=m[14];
    float depth=x*m[4]+y*m[5]+z*m[6];
    if (!(depth>0.1f)) return 0;
    out->x=d->width*.5f+focal*(x*m[0]+y*m[1]+z*m[2])/depth;
    out->y=d->height*.5f-focal*(x*m[8]+y*m[9]+z*m[10])/depth;
    return isfinite(out->x) && isfinite(out->y) && fabsf(out->x)<50000 && fabsf(out->y)<50000;
}

static int draw_fields(void *user,const HfDraw *d,const HfInput *input,float dt)
{
    if (input->closing) return 0;
    AcquireSRWLockShared(&view_lock);
    FieldView v=published;
    ReleaseSRWLockShared(&view_lock);
    if (!v.count) return 1;
    const HfColour cyan=HF_RGBA(65,230,255,230),white=HF_RGBA(255,255,255,245);
    float focal=d->height*.5f/tanf(vertical_fov*.00872664626f);
    for(int k=0;v.camera && k<v.count;k++){
        const Outline *s=&v.shapes[k];
        if(s->coil){
            HfPoint prev={0};int last=0;
            for(int i=0;i<=256;i++){
                float a=i*(6.2831853f/256),r=s->r-.13f+.13f*cosf(24*a);
                HfPoint p={0};
                int ok=project_point(&v,d,focal,s->c[0]+r*cosf(a),s->c[1]+r*sinf(a),
                                     s->c[2]+.24f+.22f*sinf(24*a),&p);
                if(ok && last){HfPoint pair[]={prev,p};d->lines(pair,2,HF_RGBA(255,130,36,235),2,0);}
                prev=p;last=ok;
            }
        }
        HfPoint prev[3]={0};
        int last[3]={0};
        for(int i=0;i<=64;i++){
            float a=i*(6.28318530718f/64),x=s->c[0]+s->r*cosf(a),y=s->c[1]+s->r*sinf(a);
            for(int j=0;j<3;j++){
                HfPoint p={0};
                int ok=project_point(&v,d,focal,x,y,s->c[2]+(j-1)*s->h,&p);
                if(ok && last[j]){
                    HfPoint pair[]={prev[j],p};
                    d->lines(pair,2,j==1?white:cyan,j==1?2.5f:1.5f,0);
                }
                prev[j]=p;last[j]=ok;
            }
            if(i && !(i%8) && last[0] && last[2]){
                HfPoint pair[]={prev[0],prev[2]};
                d->lines(pair,2,cyan,1.5f,0);
            }
        }
    }
    const Outline *s=&v.shapes[0];
    char text[144];
    if(v.local) snprintf(text,sizeof text,"%s    XY %.2f / %.1f m    Z %+.2f / ±%.1f m",
        v.within?"INSIDE":"OUTSIDE",hypotf(v.player[0]-s->c[0],v.player[1]-s->c[1]),s->r,
        v.player[2]-s->c[2],s->h);
    else snprintf(text,sizeof text,"HEF    Radius %.1f m    Height %.1f m",s->r,2*s->h);
    float mid=d->width*.5f;
    d->rect(mid-228,142,mid+228,184,HF_RGBA(6,16,25,215),cyan,1);
    d->text(mid,163,text,16,HF_FACE_BODY,HF_ALIGN_CENTRE,v.within?cyan:white);
    return 1;
}
static void publish_fields(void)
{
    FieldView v={0};
    const Field *first=NULL;
    for(unsigned i=0;i<64;i++) {
        Field *f=&fields[i];
        if (!f->id || !f->outline) continue;
        if (!first) first=f;
        Outline *s=&v.shapes[v.count++];
        memcpy(s->c,f->center,12);
        s->coil=f->flags&HEF_COIL;s->r=f->def.radius;s->h=f->def.half_height;
    }
    if (!first && !visible) return;
    if(first){
        static HfFn_MainWorld world_fn;
        if(!world_fn) world_fn=hf_fn_MainWorld(owner);
        uintptr_t w=world_fn?(uintptr_t)world_fn():0;
        v.camera=w && !hf->read(w+0x230920,v.pose,sizeof v.pose);
        for(int j=0;j<3 && v.camera;j++){
            float *row=v.pose+j*4;
            float len=row[0]*row[0]+row[1]*row[1]+row[2]*row[2];
            v.camera=len>.95f && len<1.05f;
        }
        v.local=self_position(v.player);
        v.within=v.local && inside(first,v.player);
    }
    AcquireSRWLockExclusive(&view_lock);
    published=v;
    ReleaseSRWLockExclusive(&view_lock);
    if(visible!=!!first){
        visible=!!first;
        hf->screen_show(owner,screen_id,visible);
        hf->log(owner,"HEF field overlay visible=%d camera=%d player=%d fov=%.1f",visible,v.camera,v.local,vertical_fov);
    }
}
static int outline_ground(HefFieldId id)
{
    if (!id || !hf->size || hf->size<offsetof(HfApi,screen_show)+sizeof(hf->screen_show) ||
        !hf->add_screen || !hf->screen_show) return 0;
    for(unsigned i=0;i<64;i++){
        if(fields[i].id!=id || fields[i].def.kind!=HEF_GROUND) continue;
        if(!screen_id){
            static const HfScreen screen={.size=sizeof screen,.name="HEF ground field",.draw=draw_fields};
            char path[1024];
            const char *folder=hf->mod_folder?hf->mod_folder(owner):NULL;
            if(folder && snprintf(path,sizeof path,"%s/hef.ini",folder)<(int)sizeof path){
                unsigned value=GetPrivateProfileIntA("fields","vertical_fov",71,path);
                if(value>=35 && value<=120)vertical_fov=(float)value;
            }
            screen_id=hf->add_screen(owner,&screen);
            if(!screen_id)return 0;
        }
        fields[i].outline=1;
        return 1;
    }
    return 0;
}
