/* Protocol 3. Little-endian SDK 20 IDs. Owners occur once. Each table
   starts with a u16 row count. Rows contain an owner index and only the
   meaningful fields. No pointers, unused conditions or UI state on wire. */
#define CONTENT_MAGIC UINT64_C(0x484546434f4e5432)
#define CONTENT_CHUNK 984u
#define CONTENT_MAX_BYTES (512u*1024u)
#define CONTENT_PARTS(n) (((n)+CONTENT_CHUNK-1)/CONTENT_CHUNK)
typedef struct {uint64_t magic,serial,checksum;uint32_t version,part,total,size;uint8_t data[CONTENT_CHUNK];} ContentMessage;
#define CONTENT_HEADER offsetof(ContentMessage,data)
_Static_assert(sizeof(ContentMessage)<=HF_MESSAGE_MAX,"message too large");
typedef struct {uint8_t *data;unsigned size,capacity;} ByteImage;
static ByteImage sending,receiving;
static uint64_t incoming_hash,progress_at;
static unsigned received_parts;
static uint8_t received_map[CONTENT_PARTS(CONTENT_MAX_BYTES)];
static int put_bytes(ByteImage *b,const void *data,unsigned n){
 if(n>CONTENT_MAX_BYTES-b->size||!grow_rows((void**)&b->data,&b->capacity,b->size+n,1,CONTENT_MAX_BYTES))return 0;
 memcpy(b->data+b->size,data,n);b->size+=n;return 1;
}
typedef struct {const uint8_t *p;unsigned left;} Reader;
static int take(Reader *r,void *out,unsigned n){
 if(n>r->left)return 0;
 memcpy(out,r->p,n);r->p+=n;r->left-=n;return 1;
}
#define WIRE_Claim 8
#define WIRE_ConditionFlag 4
#define WIRE_Replacement 8
#define WIRE_Link 8
#define WIRE_LiveOperation 8
#define WIRE_EquipmentLink 20
#define WIRE_LayoutFallback 8
#define WIRE_OperationFallback 8
_Static_assert(offsetof(EquipmentLink,conditions)==28&&sizeof(HefContentCondition)==12,"rule wire layout");
#define EXTRA_Claim(r) 0
#define EXTRA_ConditionFlag(r) 0
#define EXTRA_Replacement(r) 0
#define EXTRA_Link(r) 0
#define EXTRA_LiveOperation(r) 0
#define EXTRA_EquipmentLink(r) ((r)->count<=8?(r)->count*12:UINT32_MAX)
#define EXTRA_LayoutFallback(r) ((r)->count<=8?(r)->count*4:UINT32_MAX)
#define EXTRA_OperationFallback(r) EXTRA_LayoutFallback(r)
static int encode_image(ByteImage *out,ContentImage *img){
 out->size=0;
 uint16_t n=img->n_owners;
 if(!put_bytes(out,&n,2))return 0;
 for(unsigned i=0;i<n;i++)if(!put_bytes(out,img->owners+i,8))return 0;
#define PACK_ROWS(t,k,m) do { \
 uint16_t count=img->n_##k;if(!put_bytes(out,&count,2))return 0; \
 for(unsigned i=0;i<count;i++){ \
  const t *row=img->k+i;uint8_t index=0; \
  while(index<n&&img->owners[index]!=row->owner)index++; \
  if(index==n||!put_bytes(out,&index,1)||!put_bytes(out,(const uint8_t*)row+8,WIRE_##t)|| \
     !put_bytes(out,(const uint8_t*)row+8+WIRE_##t,EXTRA_##t(row)))return 0; \
 } }while(0);
 CONTENT_TABLES(PACK_ROWS)
#undef PACK_ROWS
 return 1;
}
static int decode_image(ContentImage *img,const ByteImage *b){
 Reader r={b->data,b->size};uint16_t n;
 if(!take(&r,&n,2)||!RESERVE(img,owners,n))return 0;
 img->n_owners=n;
 for(unsigned i=0;i<n;i++)if(!take(&r,img->owners+i,8)||!img->owners[i])return 0;
#define UNPACK_ROWS(t,k,m) do { \
 uint16_t count;if(!take(&r,&count,2)||!RESERVE(img,k,count))return 0; \
 img->n_##k=count; \
 for(unsigned i=0;i<count;i++){ \
  t *row=img->k+i;uint8_t index;memset(row,0,sizeof *row); \
  if(!take(&r,&index,1)||index>=n||!take(&r,(uint8_t*)row+8,WIRE_##t)|| \
     !take(&r,(uint8_t*)row+8+WIRE_##t,EXTRA_##t(row)))return 0; \
  row->owner=img->owners[index]; \
 } }while(0);
 CONTENT_TABLES(UNPACK_ROWS)
#undef UNPACK_ROWS
 for(unsigned i=0;i<img->n_equipment_links;i++)img->equipment_links[i].wire_index=i+1;
 return !r.left&&content_image_valid(img);
}
