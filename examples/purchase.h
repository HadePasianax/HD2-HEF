#pragma once
#include "hef_status.h"

/* The caller supplies an explicit user action. Never run this every tick. */
typedef struct { int unlocked, uncertain; } Purchase;
static int purchase(const HefStatusApi *s,Purchase *p){
    if(p->unlocked)return HEF_SAMPLE_OK;
    if(p->uncertain)return HEF_SAMPLE_UNVERIFIED;
    HefSampleJournal j={.size=sizeof j};
    if(!s->sample_journal(&j)||!j.enabled||!j.storage||j.startup!=1)
        return HEF_SAMPLE_UNAVAILABLE;
    HefSamples wallet={0};
    int rc=s->samples(HEF_SAMPLE_READ,HEF_COMMON,0,0,&wallet);
    if(rc!=HEF_SAMPLE_OK)return rc;
    rc=s->samples(HEF_SAMPLE_SPEND,HEF_COMMON,1,wallet.count[HEF_COMMON],&wallet);
    if(rc==HEF_SAMPLE_OK)p->unlocked=1;
    if(rc==HEF_SAMPLE_UNVERIFIED)p->uncertain=1;
    return rc;
}
