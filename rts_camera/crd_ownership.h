#ifndef DK2_TOC_CRD_OWNERSHIP_H
#define DK2_TOC_CRD_OWNERSHIP_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

typedef enum { CRD_NONE, CRD_TRACKING, CRD_HIGHLIGHT } CrdMode;

// Regular highlights can run independently from squad tracking; the return
// blend remains director-owned. Tracking itself admits the manual adapter.
static inline CrdMode crd_classify(bool replay,bool tracking,bool highlight,
                                  bool tracked_highlight,bool returning){
    if(!replay)return CRD_NONE;
    if(tracking)return CRD_TRACKING;
    return highlight||tracked_highlight||returning?CRD_HIGHLIGHT:CRD_NONE;
}

// A unique match is evidence; an ambiguous or missing one is not.
static inline size_t crd_find_unique(const unsigned char *code,size_t size,
                                     const char *pattern,const char *mask){
    size_t length=strlen(mask),found=SIZE_MAX;
    if(!length||length>size)return SIZE_MAX;
    for(size_t i=0;i<=size-length;++i){
        size_t j=0;
        for(;j<length;++j)if(mask[j]!='?'&&code[i+j]!=(unsigned char)pattern[j])break;
        if(j!=length)continue;
        if(found!=SIZE_MAX)return SIZE_MAX;
        found=i;
    }
    return found;
}
static inline uintptr_t crd_rip_target(const unsigned char *code,size_t size,uintptr_t base,
                                       size_t match,size_t disp,size_t next){
    if(match==SIZE_MAX||match>size||next>size-match||disp>size-match||
       sizeof(int32_t)>size-match-disp)return 0;
    int32_t relative;
    memcpy(&relative,code+match+disp,sizeof relative);
    return base+match+next+(uintptr_t)(intptr_t)relative;
}
static inline uintptr_t crd_agree(uintptr_t a,uintptr_t b){
    return a&&b&&a!=b?0:a?a:b;
}
#endif
