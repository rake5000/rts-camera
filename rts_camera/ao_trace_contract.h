#ifndef DK2_TOC_AO_TRACE_CONTRACT_H
#define DK2_TOC_AO_TRACE_CONTRACT_H
#include <stdbool.h>
#include <stdint.h>
#include <ctype.h>
#include <string.h>
// Diagnostic only: a native path is a stronger identifier than a generic
// uniform name. Include the depth producer and likely AO/composite passes.
static inline bool ao_contains(const char *s,const char *word){
    if(!s||!word||!*word)return false;
    for(;*s;s++){
        const char *a=s,*b=word;
        while(*a&&*b&&tolower((unsigned char)*a)==tolower((unsigned char)*b)){a++;b++;}
        if(!*b)return true;
    }
    return false;
}
static inline bool ao_trace_path(const char *s){
    return ao_contains(s,"ssao")||ao_contains(s,"occlusion")||
        ao_contains(s,"linearize_depth")||ao_contains(s,"ambient_occlusion")||
        ao_contains(s,"gtao")||ao_contains(s,"hbao");
}
// Exact 114-B ActualDrawCall return RVA seen between depth linearization
// and both SSAO blur passes. Do not rely on a process-local GL program ID.
static inline bool ao_trace_candidate(uintptr_t caller){
    return caller==0x162875u;
}
static inline int ao_float_components(unsigned type){
    switch(type){
        case 0x1406:return 1; // float
        case 0x8b50:return 2;case 0x8b51:return 3;case 0x8b52:return 4;
        case 0x8b5a:return 4;case 0x8b5b:return 9;case 0x8b5c:return 16;
        default:return 0;
    }
}
static inline int ao_int_components(unsigned type){
    switch(type){
        case 0x1404:case 0x8b56:return 1;
        case 0x8b53:case 0x8b57:return 2;
        case 0x8b54:case 0x8b58:return 3;
        case 0x8b55:case 0x8b59:return 4;
        default:return 0;
    }
}
static inline unsigned ao_sampler_target(unsigned type){
    switch(type){
        case 0x8b5e:case 0x8b62:case 0x8dca:case 0x8dd2:return 0x0de1; // 2D
        case 0x9108:case 0x9109:case 0x910a:return 0x9100; // 2D multisample
        default:return 0;
    }
}
#endif
