
/* Build 25480438: builder walks booster values 0..20 and passes the enum
   directly as the card key at game.dll+0x18D867C. Ownership/availability
   checks run before insertion. The None entry (0) is always retained. */
static int booster_building;
static void (*booster_builder_next)(void*);
static void booster_build(void*ui){
 if(ui)capture_loadout((void*)((uintptr_t)ui-0xd2850),"booster-open");
 booster_building=1;
 booster_builder_next(ui);
 booster_building=0;
}
static int install_boosters(void){
 if(api->hook(content_owner,game+0x18d8540,(void*)booster_build,(void**)&booster_builder_next))return 0;
 api->log(content_owner,"Content booster picker presentation hook ready");
 return 1;
}
