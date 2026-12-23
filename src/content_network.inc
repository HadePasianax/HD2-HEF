static void finish_content_message(const HfMessageEvent *e){
 if(!sync_active||sync_role!=HF_SESSION_JOINER||!sync_peer||e->from!=sync_peer||
    e->bytes<CONTENT_HEADER||e->bytes>sizeof(ContentMessage)||content_host()!=e->from)return;
 uint32_t version;
 if(content_role(&version)!=sync_role||version!=sync_session_version)return;
 ContentMessage packet={0};memcpy(&packet,e->data,e->bytes);
 if(packet.magic!=CONTENT_MAGIC||packet.version!=3||!packet.size||packet.size>CONTENT_MAX_BYTES||
    packet.total!=CONTENT_PARTS(packet.size)||packet.part>=packet.total||
    packet.serial<=sync_rx_serial||packet.serial<sync_build_serial)return;
 unsigned offset=packet.part*CONTENT_CHUNK,n=packet.size-offset;if(n>CONTENT_CHUNK)n=CONTENT_CHUNK;
 if(e->bytes!=CONTENT_HEADER+n)return;
 if(packet.serial!=sync_build_serial){
  if(!grow_rows((void**)&receiving.data,&receiving.capacity,packet.size,1,CONTENT_MAX_BYTES))return;
  receiving.size=packet.size;sync_build_serial=packet.serial;incoming_hash=packet.checksum;
  memset(received_map,0,packet.total);received_parts=0;
 }
 if(incoming_hash!=packet.checksum||receiving.size!=packet.size||received_map[packet.part])return;
 memcpy(receiving.data+offset,packet.data,n);received_map[packet.part]=1;
 progress_at=GetTickCount64();
 if(++received_parts!=packet.total)return;
 progress_at=0;
 ContentImage image={0};
 if(content_hash(receiving.data,receiving.size)!=incoming_hash||!decode_image(&image,&receiving)){
  api->log(content_owner,"Content sync rejected invalid snapshot serial=%llu",(unsigned long long)packet.serial);
  dispose_image(&image);sync_missing=1;return;
 }
 int changed=!sync_received||sync_rx_checksum!=incoming_hash;
 if((changed||sync_capacity)&&!content_project(&image)){
  dispose_image(&image);sync_missing=1;return;
 }
 dispose_image(&sync_remote);sync_remote=image;
 sync_received=1;sync_received_at=GetTickCount64();sync_rx_serial=packet.serial;
 sync_rx_checksum=incoming_hash;sync_missing=0;
 if(changed){
  rebuild();squad_due=0;
  content_sync_summary(&sync_remote,"received",packet.serial,receiving.size);
 }
}
static int encode_shared(void){
 ContentImage out={0};int ok=0;
 for(unsigned i=0;i<policy_count;i++){
  if(!APPEND(&out,owners))goto done;
  out.owners[i]=policies[i].owner;
 }
 if(!copy_rows(&out,&cfg,1)||!encode_image(&sending,&out))goto done;
 unsigned index=0;
 for(unsigned i=0;i<cfg.n_equipment_links;i++){
  EquipmentLink *r=cfg.equipment_links+i;
  r->wire_index=policy_for(r->owner)?++index:0;
 }
 uint64_t hash=content_hash(sending.data,sending.size);
 if(!sync_cached||hash!=sync_checksum){
  sync_checksum=hash;sync_resend=1;squad_due=0;rebuild();
  content_sync_summary(&out,"sending",sync_serial+1,sending.size);
 }
 sync_cached=1;sync_dirty=0;ok=1;
done:
 dispose_image(&out);return ok;
}
static void content_sync_tick(void){
 if(!sync_active)return;
 uint32_t version=0,role=content_role(&version);uint64_t peer=role==HF_SESSION_JOINER?content_host():0;
 uint64_t now=GetTickCount64();
 if(role!=sync_role||version!=sync_session_version||peer!=sync_peer){
  if(sync_role==HF_SESSION_JOINER&&role!=HF_SESSION_JOINER)apply_projection(&sync_local);
  else if(sync_role!=HF_SESSION_JOINER&&role==HF_SESSION_JOINER)swap_image(&cfg,&sync_local);
  squad_reset();sync_capacity=0;
  sync_role=role;sync_session_version=version;sync_peer=peer;
  sync_received=0;sync_rx_serial=sync_build_serial=progress_at=0;
  dispose_image(&sync_remote);sync_changed();sync_chunk=0;
  sync_cached=sync_resend=sync_missing=0;resend_after=request_after=0;
  content_project(&sync_remote);
  api->log(content_owner,"Content sync session role=%u version=%u host=%llu",role,version,(unsigned long long)peer);
 }
 if(!sync_channel)return;
 if(role==HF_SESSION_JOINER){
  /* Full configurations can span more than eight seconds. Only new,
     validated chunks extend the transfer grace period. */
  if(progress_at&&now-progress_at<2000)return;
  if(progress_at){sync_missing=1;progress_at=0;}
  if(sync_received&&now-sync_received_at>8000){
   squad_reset();sync_received=0;sync_rx_serial=sync_build_serial=0;
   dispose_image(&sync_remote);content_project(&sync_remote);
   api->log(content_owner,"Content sync host snapshot expired; waiting for host");
  }
  if(peer&&policy_count&&(!sync_received||sync_missing)&&now>=request_after){
   ContentControl req={CONTENT_REQUEST,sync_rx_serial,sync_rx_checksum};
   api->send(content_owner,HF_TO_HOST,&req,sizeof req);request_after=now+2000;
  }
  return;
 }
 if(role!=HF_SESSION_HOST)return;
 if(!sync_chunk){
  if(now<sync_due)return;
  if((sync_dirty||!sync_cached)&&!encode_shared()){
   sync_due=now+2000;api->log(content_owner,"Content snapshot allocation failed");return;
  }
  sync_due=now+2000;
  if(!sync_resend){
   ContentControl alive={CONTENT_ALIVE,sync_serial,sync_checksum};
   api->send(content_owner,HF_TO_ALL,&alive,sizeof alive);return;
  }
  sync_resend=0;sync_serial++;sync_chunk_due=0;
 }
 if(now<sync_chunk_due)return;
 sync_chunk_due=now+125;
 unsigned total=CONTENT_PARTS(sending.size);
 for(unsigned burst=0;burst<4&&sync_chunk<total;burst++){
  ContentMessage packet={.magic=CONTENT_MAGIC,.serial=sync_serial,.checksum=sync_checksum,.version=3,.part=sync_chunk,.total=total,.size=sending.size};
  unsigned offset=sync_chunk*CONTENT_CHUNK,n=sending.size-offset;if(n>CONTENT_CHUNK)n=CONTENT_CHUNK;
  memcpy(packet.data,sending.data+offset,n);
  if(api->send(content_owner,HF_TO_ALL,&packet,CONTENT_HEADER+n)){
   if(!sync_chunk){sync_resend=1;sync_due=sync_chunk_due;}return;
  }
  sync_chunk++;
 }
 if(sync_chunk==total)sync_chunk=0;
}
