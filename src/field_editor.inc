unsigned HefFieldSnapshot(HefStatusEntry *out){
    for(unsigned i=0;i<template_count;i++){
        out[i].id=templates[i]->key;strcpy(out[i].name,templates[i]->name);
        out[i].kind=templates[i]->d.kind==HEF_GROUND?4:5;
    }
    return template_count;
}
static double field_value(Template *t,int i,int base){
    HefFieldDef *d=base?&t->base:&t->d;
    switch(i){case 0:return d->radius;case 1:return d->half_height;case 2:return d->lifetime;
        case 3:return d->interval;default:return base?t->base_threshold:t->threshold;}
}
static int editor_index(const HfField *f){
    return f && f->type==HF_TYPE_F32 && f->size==4 && f->offset>=4 && f->offset<=20 &&
        !(f->offset%4)?f->offset/4-1:-1;
}
int HefFieldGet(HfRef ref,const HfField *f,HfLiveValue *out){
    int i=editor_index(f);
    if(i<0 || !out)return 0;
    AcquireSRWLockShared(&registry_lock);
    Template *t=template_for(ref);
    if(t)*out=(HfLiveValue){HF_F32(field_value(t,i,0)),HF_F32(field_value(t,i,1)),"hade.hef"};
    ReleaseSRWLockShared(&registry_lock);
    return t?HF_APPLIES_NOW:0;
}
int HefFieldSet(HfRef ref,const HfField *f,const HfValue *v){
    int i=editor_index(f);
    if(i<0 || (v && v->type!=HF_TYPE_F32))return 0;
    AcquireSRWLockExclusive(&registry_lock);
    Template *t=template_for(ref);
    double x=t?(v?v->number:field_value(t,i,1)):0;
    static const double low[]={.01,.01,0,.25,0},high[]={100,10,3600,60,255};
    if(!t || !(x>=low[i] && x<=high[i]) || (i==4 && floor(x)!=x) ||
       (i==2 && x==0 && !t->threshold) || (i==4 && x==0 && !t->d.lifetime)){
        ReleaseSRWLockExclusive(&registry_lock);return 0;
    }
    switch(i){case 0:t->d.radius=(float)x;break;case 1:t->d.half_height=(float)x;break;
        case 2:t->d.lifetime=(float)x;break;case 3:t->d.interval=(float)x;break;default:t->threshold=(unsigned)x;}
    ReleaseSRWLockExclusive(&registry_lock);
    return HF_APPLIES_NOW;
}
