#undef NDEBUG
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include "../src/content.c"
uint32_t HefContentLocalEntity(void){return 0;}
const char *HefContentLocalize(uint32_t id){return NULL;}
static int rd(uintptr_t p,void*d,size_t n){memcpy(d,(void*)p,n);return 0;}
static int wr(uintptr_t p,const void*d,size_t n){memcpy((void*)p,d,n);return 0;}
static void report(HfMod *m,const char *fmt,...){}
static unsigned char frame[0x8e8d10],items[10][88];
static uint32_t categories[]={2,1,3,2};
int main(void){
 HfApi fake={.read=rd,.write=wr,.log=report};api=&fake;
 att_count=1;att_configs[0]=(AttachmentConfig){.owner=99,.defaults={[2]=103},.added_slots={2,2},.plan={.weapon=123,.slots=12,.count=1,.added={103},.default_optic=103}};
 uint32_t id=123,n=4,pick=103;
 memcpy(frame+16,&id,4);memcpy(frame+28,&pick,4);
 memcpy(frame+60,&n,4);memcpy(frame+0x8e8d08,&n,4);
 uintptr_t b=(uintptr_t)items;memcpy(frame+0x8e8d00,&b,8);
 for(unsigned i=0;i<4;i++){
  uint32_t k=100+i,one=1;uintptr_t s=(uintptr_t)&categories[i],ptr=(uintptr_t)items[i];
  memcpy(items[i]+8,&k,4);memcpy(items[i]+48,&s,8);memcpy(items[i]+56,&one,4);
  if(i<3)memcpy(frame+64+i*24,&ptr,8);
 }
 assert(!att_available(99,123,103,0));
 paint_sorted(frame+64,3,24,game+0x1493700);
 memcpy(&n,frame+60,4);assert(n==3);
 uintptr_t card;memcpy(&card,frame+64+48,8);assert(card==(uintptr_t)items[3]);
 assert(frame[64+48+8]==1&&frame[64+48+9]==1);
 memcpy(&card,frame+64+24,8);assert(card==(uintptr_t)items[2]);
 assert(!frame[64+9]);
 att_configs[0].plan.added[0]=104;
 paint_sorted(frame+64,3,24,game+0x1493700);
 memcpy(&card,frame+64+48,8);assert(card==(uintptr_t)items[3]);
 AttachmentConfig *c=att_configs;
 c->plan.added[0]=103;c->plan.added[1]=100;c->plan.count=2;
 assert(!att_available(98,123,100,0));
 uint32_t rec[37]={123,0,1};
 rec[5]=100;rec[15]=100;rec[16]=777;rec[25]=100;
 assert(!att_repair(c,(uintptr_t)rec));
 assert(att_available(99,123,100,0));
 assert(att_repair(c,(uintptr_t)rec));
 assert(rec[5]==100&&rec[15]==103&&rec[16]==777&&rec[25]==100);
 memcpy(frame+64,&b,8);
 pick=100;memcpy(frame+28,&pick,4);
 paint_sorted(frame+64,3,24,game+0x1493700);
 memcpy(&pick,frame+28,4);assert(pick==103&&frame[64+24+8]==1);
 assert(att_available(99,123,100,1));
 n=4;memcpy(frame+60,&n,4);
 for(unsigned i=0;i<3;i++){
  uintptr_t ptr=(uintptr_t)items[i];memcpy(frame+64+i*24,&ptr,8);
 }
 paint_sorted(frame+64,3,24,game+0x1493700);
 memcpy(&n,frame+60,4);assert(n==3&&frame[64+48+8]==0);
 assert(!att_repair(c,(uintptr_t)rec));
 *c=(AttachmentConfig){.owner=99,.plan={.weapon=123,.slots=0x3fe,.count=6,.added={104,105,106,107,108,109}},
   .defaults={[1]=104,[4]=106,[5]=108},.added_slots={1,1,4,4,5,5}};
 uint32_t pairs[20]={2,103,4,313},slots[10]={1,2,3,4,5};
 assert(att_prepare(c,pairs,slots));
 assert(pairs[1]==103&&pairs[3]==106&&pairs[4]==1&&pairs[5]==104&&pairs[6]==5&&pairs[7]==108);
 AttachmentConfig invalid=*c;
 invalid.defaults[4]=108;assert(!att_prepare(&invalid,pairs,slots));
 invalid=*c;invalid.plan.slots&=~(1u<<1);assert(!att_prepare(&invalid,pairs,slots));
 slots[4]=0;assert(!att_prepare(c,pairs,slots));slots[4]=5;
 uint32_t choices[10]={0,105,103,102,107,109},snapshot[10];
 memcpy(rec+13,choices,40);memcpy(rec+3,choices,40);
 memcpy(frame+20,choices,40);
 for(unsigned i=0;i<6;i++){
  unsigned k=i+4;uint32_t key=k+100,one=1;uintptr_t ptr=(uintptr_t)&c->added_slots[i];
  memcpy(items[k]+8,&key,4);memcpy(items[k]+48,&ptr,8);memcpy(items[k]+56,&one,4);
  assert(att_available(99,123,key,0)==(int)(i%2));
 }
 n=10;memcpy(frame+0x8e8d08,&n,4);
 n=2;memcpy(frame+60,&n,4);
 for(unsigned i=0;i<2;i++){
  uintptr_t ptr=(uintptr_t)items[i+2];
  memcpy(frame+64+24*i,&ptr,8);
 }
 att_cards((uintptr_t)frame,frame+64,2,2,c);
 memcpy(&n,frame+60,4);assert(n==5);
 memcpy(snapshot,frame+20,40);
 assert(snapshot[1]==104&&snapshot[2]==103&&snapshot[3]==102&&snapshot[4]==106&&snapshot[5]==108);
 for(unsigned i=2;i<5;i++)assert(frame[64+24*i+8]==1);
 assert(att_repair(c,(uintptr_t)rec)&&!memcmp(rec+13,snapshot,40)&&!memcmp(rec+3,choices,40));
 assert(!att_repair(c,(uintptr_t)rec));
 puts("PASS: independent grip/muzzle/magazine defaults, simultaneous fallback, slot validation and configuration isolation");
 static uint32_t manager[1024],kits[4][12];
 uintptr_t rows[4];
 for(unsigned i=0;i<4;i++){
  rows[i]=(uintptr_t)kits[i];kits[i][0]=i+1;kits[i][7]=i==2?6:13;kits[i][10]=i==3;
 }
 uintptr_t table=(uintptr_t)rows;
 memcpy(manager,&table,8);manager[2]=4;manager[10]=32;manager[0x8e8/4]=2;
 uint32_t *first=manager+0x96c/4,*second=first+17;
 first[3]=1;second[3]=2;first[15]=second[15]=13;first[14]=13;
 assert(!replace_passive(11,13,17,1)&&!replace_passive(11,13,13,1));
 assert(replace_passive(11,13,6,1));
 assert(APPEND(&cfg,owners));cfg.owners[0]=11;
 ByteImage bytes={0};ContentImage copy={0};
 assert(encode_image(&bytes,&cfg)&&decode_image(&copy,&bytes)&&content_image_valid(&copy));
 assert(copy.n_claims==1&&copy.claims[0].id==13*256+6);
 copy.claims[0].id=13*256+19;assert(!content_image_valid(&copy));
 dispose_image(&copy);free(bytes.data);
 passive_update((uintptr_t)manager);
 assert(kits[0][7]==6&&kits[1][7]==6&&kits[3][7]==13);
 assert(first[15]==6&&second[15]==6&&first[14]==13);
 assert(replace_passive(22,13,5,1)&&effective_passive(13)==6);
 assert(replace_passive(22,13,5,0)&&replace_passive(11,13,6,0));
 passive_update((uintptr_t)manager);
 assert(first[15]==13&&second[15]==13&&kits[0][7]==13&&kits[1][7]==13&&kits[2][7]==6);
 dispose_image(&cfg);
 puts("PASS: passive replacement, two wearers, restore, conflicts, wire round trip and validation");
 puts("PASS: default protection, manual hiding, frame and active template fallback, restoration");
 puts("PASS: slot filtering, added card, selected state, inherited lock, missing child rollback");
}