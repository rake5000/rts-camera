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
    // Relative offsets change; the instruction contract need not.
    const unsigned char code[]={0xcc,0xe8,0xfa,0xff,0xff,0xff,0x90,0xcc};
    size_t pos=crd_find_unique(code,sizeof code,"\xe8\x00\x00\x00\x00\x90","x????x");
    assert(pos==1);
    assert(crd_rip_target(code,sizeof code,0x1000,pos,1,5)==0x1000);
    assert(crd_rip_target(code,sizeof code,0x2000,pos,1,5)==0x2000);
    const unsigned char moved[]={0x90,0x90,0xe8,0x09,0,0,0,0x90};
    pos=crd_find_unique(moved,sizeof moved,"\xe8\x00\x00\x00\x00\x90","x????x");
    assert(pos==2&&crd_rip_target(moved,sizeof moved,0x2000,pos,1,5)==0x2010);
    const unsigned char duplicate[]={0xe8,0,0,0,0,0x90,0xe8,0,0,0,0,0x90};
    assert(crd_find_unique(duplicate,sizeof duplicate,"\xe8\x00\x00\x00\x00\x90","x????x")==SIZE_MAX);
    assert(crd_find_unique(code,sizeof code,"\x91","x")==SIZE_MAX);
    assert(crd_rip_target(code,sizeof code,0x1000,SIZE_MAX,1,5)==0);
    assert(crd_rip_target(code,sizeof code,0x1000,7,1,5)==0);
    assert(crd_agree(0x1000,0)==0x1000&&crd_agree(0,0x1000)==0x1000);
    assert(crd_agree(0x1000,0x1000)==0x1000&&crd_agree(0x1000,0x2000)==0);
    return 0;
}
