#ifndef DK2_TOC_CRD_OWNERSHIP_H
#define DK2_TOC_CRD_OWNERSHIP_H
#include <stdbool.h>

typedef enum { CRD_NONE, CRD_TRACKING, CRD_HIGHLIGHT } CrdMode;

// Regular highlights can run independently from squad tracking; the return
// blend remains director-owned. Tracking itself admits the manual adapter.
static inline CrdMode crd_classify(bool replay,bool tracking,bool highlight,
                                  bool tracked_highlight,bool returning){
    if(!replay)return CRD_NONE;
    if(tracking)return CRD_TRACKING;
    return highlight||tracked_highlight||returning?CRD_HIGHLIGHT:CRD_NONE;
}

// CRD polls real held keys as well as messages. Do not double-apply a key
// the player already assigned in CRD (even to another camera action).
static inline bool crd_unbound_key(const int bindings[6],int key){
    for(int i=0;i<6;++i)if(bindings[i]==key)return false;
    return true;
}
#endif
