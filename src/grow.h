#pragma once
#include <stdlib.h>
#include <stdint.h>
/* Counts advance only after a successful allocation. All tables are session owned. */
static inline int grow_rows(void **rows,unsigned *capacity,unsigned need,size_t stride,unsigned limit){
 if(need>limit)return 0;
 if(need<=*capacity)return 1;
 unsigned n=*capacity?*capacity:8;
 while(n<need)n=n>limit/2?limit:n*2;
 if(n>limit)n=limit;
 if(n>SIZE_MAX/stride)return 0;
 void *next=realloc(*rows,n*stride);
 if(!next)return 0;
 *rows=next;*capacity=n;return 1;
}
