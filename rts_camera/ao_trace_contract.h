#ifndef DK2_TOC_AO_TRACE_CONTRACT_H
#define DK2_TOC_AO_TRACE_CONTRACT_H
#include <stdbool.h>
#include <stdint.h>
#include <ctype.h>
#include <string.h>
#include <math.h>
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
// The 115 AO return RVA is not established. Classify the observed
// depth-producer -> AO -> blur sequence and independently named AO effects.
// A candidate is evidence to inspect, not proof of shader identity.
typedef enum { AO115_BEFORE_DEPTH,AO115_AFTER_DEPTH,AO115_AFTER_BLUR } Ao115Stage;
static inline bool ao115_candidate(Ao115Stage *stage,const char *vert,const char *frag,
    bool depth_conversion,bool offscreen,bool depth_test){
    bool linear=ao_contains(vert,"linearize_depth")||ao_contains(frag,"linearize_depth");
    bool blur=ao_contains(vert,"ssao_blur")||ao_contains(frag,"ssao_blur");
    bool geometry=ao_contains(vert,"gossao")||ao_contains(frag,"gossao");
    bool named=ao_trace_path(vert)||ao_trace_path(frag);
    if(!offscreen||depth_test)return false;
    if(blur){*stage=AO115_AFTER_BLUR;return false;}
    if(linear||(*stage==AO115_BEFORE_DEPTH&&depth_conversion&&!named)){
        *stage=AO115_AFTER_DEPTH;return false;
    }
    return !geometry&&(named||*stage==AO115_AFTER_DEPTH);
}
// Exact basename attribution: avoid accidentally treating GOSSAO or
// editor/other compositing passes as the screen-space AO composite.
static inline bool ao_path_is(const char *path,const char *name){
    if(!path||!name)return false;
    const char *base=path;
    for(const char *p=path;*p;p++)if(*p=='/'||*p=='\\')base=p+1;
    while(*base&&*name&&tolower((unsigned char)*base)==tolower((unsigned char)*name)){base++;name++;}
    return !*base&&!*name;
}
enum { AO_BYPASS_SSAO=1, AO_HIGH_PRECISION=2, AO_BYPASS_HEIGHT_FOG=4, AO_BYPASS_FOG_STENCIL=8, AO_FOG_DEPTH_CLAMP=16, AO_SMALL_NEAR=32, AO_PIXEL_PASSES=64, AO_WIDE_NORMAL=128 };
static inline bool ao115_composite_matches(uintptr_t caller,const char *path,
    int fb,unsigned input,unsigned output){
    return caller==0x1c4f36u&&ao_path_is(path,"swizzle_red_to_alpha.frag")&&
        fb==0&&input!=0&&input==output;
}
static inline bool ao115_height_fog_matches(uintptr_t caller,const char *path,int fb){
    return caller==0x1c4f36u&&fb==0&&
        (ao_path_is(path,"height_fog.frag")||ao_path_is(path,"height_fog_new.frag"));
}
// Three perspective stencil producer submissions verified on 115.
// Match write mask exactly, not a broad intersection with the fog bits.
static inline bool ao115_fog_writer(uintptr_t caller,const char *vert,const char *frag,
    int fb,bool depth,unsigned func,unsigned ref,unsigned mask,
    unsigned sfail,unsigned dfail,unsigned dpass){
    if(fb!=0||!ao_path_is(vert,"unified.vert")||!ao_path_is(frag,"unified.frag")||
       func!=0x207u||sfail!=0x1e00u||dpass!=0x1e01u)return false;
    if(caller==0x1c20aeu&&depth&&dfail==0x1e00u)
        return (ref==0x10u&&mask==0x10u)||(ref==0u&&mask==0x40u);
    return caller==0x1c1ce2u&&!depth&&ref==0x40u&&mask==0x40u&&dfail==0x1e01u;
}
static inline bool ao_stencil_writer(unsigned mask,unsigned sfail,unsigned dfail,unsigned dpass){
    return (mask&0x50u)&&(sfail!=0x1e00u||dfail!=0x1e00u||dpass!=0x1e00u);
}
// Fog consumer uses GL_EQUAL with ref 0x10 and mask 0x50.
// Track relevant bits separately from the consumer's pass/fail predicate.
static inline unsigned ao_fog_bits(unsigned stencil){return stencil&0x50u;}
static inline bool ao_fog_stencil_pass(unsigned stencil){return ao_fog_bits(stencil)==0x10u;}
// Same-size targets use one-to-one fragment/texel addressing. The
// native bilateral offsets are in normalized texture coordinates.
static inline int ao_pixel_offset(float offset,int extent){
    if(!isfinite(offset)||extent<=0||fabsf(offset*extent)>32.f)return 0;
    return (int)roundf(offset*extent);
}
static inline bool ao_uniform_member(const char *name,const char *member){
    if(!name||!member)return false;
    const char *dot=strrchr(name,'.');
    return !strcmp(dot?dot+1:name,member);
}
static inline bool ao_uniform_range(int offset,int components,int bytes){
    return offset>=0&&components>=2&&components<=4&&bytes>=components*4&&offset<=bytes-components*4;
}
static inline unsigned ao_precision_format(unsigned current,bool want,bool owned){
    if(want&&current==0x822au)return 0x822eu; // R16 -> R32F
    if(!want&&owned&&current==0x822eu)return 0x822au;
    return current;
}
// Match the native linearize_depth.frag equation (normalized eye depth).
static inline float ao_depth_expected(float hardware,const float conversion[4]){
    float d=conversion[2]*hardware+conversion[3];
    return isfinite(hardware)&&hardware>=0&&hardware<=1&&isfinite(d)&&d>0?1.f/d:NAN;
}
// z_to_world.vert uses a row vector times a GLSL matrix; glGetUniformfv
// returns columns in sequence. Corner order is BL, BR, TR, TL.
static inline void ao_fog_world(const float corners[4][3],const float inverse[16],
    const float eye[3],float u,float v,float linear,float out[3]){
    float ray[3];
    for(int k=0;k<3;k++){
        float lo=corners[0][k]+u*(corners[1][k]-corners[0][k]);
        float hi=corners[3][k]+u*(corners[2][k]-corners[3][k]);
        ray[k]=lo+v*(hi-lo);
    }
    for(int k=0;k<3;k++)
        out[k]=eye[k]+linear*(ray[0]*inverse[4*k]+ray[1]*inverse[4*k+1]+ray[2]*inverse[4*k+2]);
}
static inline int ao_probe_pixel(float fraction,int size){
    if(size<=0||!isfinite(fraction))return -1;
    if(fraction<=0)return 0;
    if(fraction>=1)return size-1;
    int p=(int)(fraction*size);return p<size?p:size-1;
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
