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
enum { AO_BYPASS_SSAO=1, AO_HIGH_PRECISION=2, AO_PIXEL_BLUR=32, AO_PIXEL_COMPOSITE=64, AO_FOG_ANALYTIC=256 };
// Scene color may be the default framebuffer (MSAA) or a native
// offscreen framebuffer (FXAA/None). The caller, shader and exact AO
// texture chain identify the consumer independently of its destination.
static inline bool ao115_composite_matches(uintptr_t caller,const char *path,
    unsigned input,unsigned output){
    return caller==0x1c4f36u&&ao_path_is(path,"swizzle_red_to_alpha.frag")&&
        input!=0&&input==output;
}
static inline bool ao115_height_fog_matches(uintptr_t caller,const char *path){
    return caller==0x1c4f36u&&
        (ao_path_is(path,"height_fog.frag")||ao_path_is(path,"height_fog_new.frag"));
}
// Effective stencil operation of the verified depth-disabled top face.
// GL_ALWAYS means stencil fail never executes; disabled depth testing
// means depth fail never executes. Reference bits outside the write mask
// have no effect. No framebuffer ID is needed.
static inline bool ao115_fog_top_state(unsigned func,unsigned ref,unsigned mask,unsigned dpass){
    return func==0x207u&&mask==0x40u&&(ref&mask)==0x40u&&dpass==0x1e01u;
}
// Fog consumer uses GL_EQUAL with ref 0x10 and mask 0x50.
// Retained for the final fog-consumer diagnostic.
static inline unsigned ao_fog_bits(unsigned stencil){return stencil&0x50u;}
static inline bool ao_fog_stencil_pass(unsigned stencil){return ao_fog_bits(stencil)==0x10u;}
// The native top-face exclusion draw is a depth-independent map rectangle.
// Camera view/projection are row-major in the native GLSL uniforms.
typedef struct {
    float eye[3],right[3],up[3],forward[3],far_depth;
} AoFogRays;
static inline bool ao_fog_rays(const float v[16],const float p[16],AoFogRays *out){
    for(int i=0;i<16;i++)if(!isfinite(v[i])||!isfinite(p[i]))return false;
    if(p[0]<=0||p[5]<=0||fabsf(p[14]+1)>1e-5f||fabsf(p[15])>1e-5f||
       p[10]>=-1||p[11]>=0)return false;
    out->far_depth=p[11]/(p[10]+1);
    if(!isfinite(out->far_depth)||out->far_depth<=0)return false;
    for(int k=0;k<3;k++){
        out->eye[k]=-(v[k]*v[3]+v[4+k]*v[7]+v[8+k]*v[11]);
        out->right[k]=v[k]/p[0];
        out->up[k]=v[4+k]/p[5];
        out->forward[k]=-v[8+k]+p[2]*out->right[k]+p[6]*out->up[k];
    }
    return true;
}
static inline bool ao_fog_footprint(const float bounds[4],float x,float z){
    return x>=bounds[0]&&x<=bounds[1]&&z>=bounds[2]&&z<=bounds[3];
}
// CPU reference for the replacement fragment shader. No near-plane
// cutoff: a top-face hit between the eye and the near plane still counts.
// If the eye is already inside the map column below the top, no top entry
// is needed. Native side-face depth tests remain responsible for exits.
static inline bool ao_fog_ray_excluded(const AoFogRays *r,const float bounds[4],
    float top,float bottom,float nx,float ny){
    if(r->eye[1]<=top)
        return r->eye[1]>=bottom&&ao_fog_footprint(bounds,r->eye[0],r->eye[2]);
    float ray[3];
    for(int k=0;k<3;k++)ray[k]=r->forward[k]+nx*r->right[k]+ny*r->up[k];
    if(ray[1]>=0)return false;
    float depth=(top-r->eye[1])/ray[1];
    return depth<=r->far_depth&&ao_fog_footprint(bounds,r->eye[0]+depth*ray[0],r->eye[2]+depth*ray[2]);
}
static inline bool ao_fog_top_model(const float model[12],int w,int h){
    if(w<=0||h<=0)return false;
    for(int i=0;i<12;i++)if(!isfinite(model[i]))return false;
    for(int i=0;i<3;i++)for(int j=0;j<3;j++)
        if(fabsf(model[4*i+j]-(i==j?1.f:0.f))>1e-5f)return false;
    return fabsf(model[3]+w*.5f)<.001f&&fabsf(model[11]+h*.5f)<.001f;
}
// Same-size targets use one-to-one fragment/texel addressing. The
// native bilateral offsets are in normalized texture coordinates.
static inline int ao_pixel_offset(float offset,int extent){
    if(!isfinite(offset)||extent<=0)return 0;
    // Sampling clamps to the texture edge. Offsets beyond the extent
    // are equivalent to +/-extent. Bound the integer arithmetic rather
    // than rejecting arbitrary kernel widths above 32 pixels.
    double bound=fmin((double)extent,1073741823.0);
    // Keep the native float multiplication/rounding for ordinary offsets.
    float pixels=offset*extent;
    return (int)round(fmax(-bound,fmin(bound,(double)pixels)));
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
