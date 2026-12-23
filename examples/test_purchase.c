#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include "purchase.h"
static unsigned debits;
static int ready,reply;
static int journal(HefSampleJournal *j){
    assert(j->size==sizeof *j);
    j->startup=ready;j->enabled=j->storage=1;return 1;
}
static int samples(unsigned op,unsigned tier,uint32_t amount,uint32_t expected,HefSamples *w){
    assert(tier==HEF_COMMON);
    if(op==HEF_SAMPLE_READ){w->count[tier]=9;return HEF_SAMPLE_OK;}
    assert(op==HEF_SAMPLE_SPEND&&amount==1&&expected==9);
    debits++;
    return reply;
}
int main(void){
    HefStatusApi s={.sample_journal=journal,.samples=samples};
    Purchase pass={0};
    assert(!purchase(&s,&pass)&&!debits);
    ready=1;reply=HEF_SAMPLE_STALE;
    assert(purchase(&s,&pass)==HEF_SAMPLE_STALE&&!pass.unlocked);
    reply=HEF_SAMPLE_OK;
    assert(purchase(&s,&pass)==1&&purchase(&s,&pass)==1&&debits==2);
    pass=(Purchase){0};reply=HEF_SAMPLE_UNVERIFIED;
    assert(purchase(&s,&pass)==HEF_SAMPLE_UNVERIFIED&&!pass.unlocked);
    assert(purchase(&s,&pass)==HEF_SAMPLE_UNVERIFIED&&debits==3);
    puts("PASS startup guard, stale quote, single debit and ambiguous result");
    return 0;
}
