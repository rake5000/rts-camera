#include <assert.h>
#include "crd_ownership.h"

int main(void){
    assert(crd_classify(false,true,true,true,true)==CRD_NONE);
    assert(crd_classify(true,false,false,false,false)==CRD_NONE);
    assert(crd_classify(true,true,false,false,false)==CRD_TRACKING);
    assert(crd_classify(true,true,true,true,true)==CRD_TRACKING);
    assert(crd_classify(true,false,true,false,false)==CRD_HIGHLIGHT);
    assert(crd_classify(true,false,false,true,false)==CRD_HIGHLIGHT);
    assert(crd_classify(true,false,false,false,true)==CRD_HIGHLIGHT);
    const int disabled[6]={0};
    assert(crd_unbound_key(disabled,'Q'));
    assert(crd_unbound_key(disabled,'E'));
    const int reassigned[6]={'Q','E',0,0,'Q',0};
    assert(!crd_unbound_key(reassigned,'Q'));
    assert(!crd_unbound_key(reassigned,'E'));
    assert(crd_unbound_key(reassigned,'W'));
    return 0;
}
