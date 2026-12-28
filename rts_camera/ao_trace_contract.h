#ifndef DK2_TOC_AO_TRACE_CONTRACT_H
#define DK2_TOC_AO_TRACE_CONTRACT_H
#include <stdbool.h>
#include <stdint.h>
#include <ctype.h>
#include <string.h>
#include <math.h>
// Exact basename attribution: avoid accidentally treating GOSSAO or
// editor/other compositing passes as the screen-space AO composite.
static inline bool ao_path_is(const char *path,const char *name){
    if(!path||!name)return false;
    const char *base=path;
    for(const char *p=path;*p;p++)if(*p=='/'||*p=='\\')base=p+1;
    while(*base&&*name&&tolower((unsigned char)*base)==tolower((unsigned char)*name)){base++;name++;}
    return !*base&&!*name;
}
// DK2 1.16 uses the same fullscreen quad for blur and final compositing.
// The swizzle shader and tracked input texture distinguish the composite.
enum {
    AO_DEPTH_ELEMENTS_RETURN=0x1ca065u, AO_DEPTH_ARRAYS_RETURN=0x1ca073u,
    AO_FILTER_ELEMENTS_RETURN=0x1cd0fdu, AO_FILTER_ARRAYS_RETURN=0x1cd10du
};
static inline bool ao_depth_caller(uintptr_t caller){
    return caller==AO_DEPTH_ELEMENTS_RETURN||caller==AO_DEPTH_ARRAYS_RETURN;
}
static inline bool ao_filter_caller(uintptr_t caller){
    return caller==AO_FILTER_ELEMENTS_RETURN||caller==AO_FILTER_ARRAYS_RETURN;
}
static inline bool ao_draw_caller(uintptr_t caller){
    return ao_depth_caller(caller)||ao_filter_caller(caller);
}
// Scene color may be the default framebuffer (MSAA) or a native
// offscreen framebuffer (FXAA/None). The caller, shader and exact AO
// texture chain identify the consumer independently of its destination.
static inline bool ao_composite_matches(uintptr_t caller,const char *path,
    unsigned input,unsigned output){
    return ao_filter_caller(caller)&&ao_path_is(path,"swizzle_red_to_alpha.frag")&&
        input!=0&&input==output;
}
// Effective stencil operation of the verified depth-disabled top face.
// GL_ALWAYS means stencil fail never executes; disabled depth testing
// means depth fail never executes. Reference bits outside the write mask
// have no effect. No framebuffer ID is needed.
static inline bool ao115_fog_top_state(unsigned func,unsigned ref,unsigned mask,unsigned dpass){
    return func==0x207u&&mask==0x40u&&(ref&mask)==0x40u&&dpass==0x1e01u;
}
// DK2 submits a triangulated roof through the mesh draw helper.
// Keep the side strip and arbitrary object passes out of the replacement.
enum { AO_ROOF_ELEMENTS=0x1c9c29u, AO_ROOF_ARRAYS=0x1c9c4eu };
static inline bool ao_roof_draw(uintptr_t caller,bool arrays,unsigned mode,unsigned count,unsigned type){
    return caller==(arrays?AO_ROOF_ARRAYS:AO_ROOF_ELEMENTS)&&mode==4&&
        count>=3&&count<=0x7fffffffu&&count%3==0&&(arrays||type==0x1403u);
}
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
// Rectangular reference for regression tests. No near-plane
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
// Compose local roof positions with the native model/view/projection.
// Rows are contiguous as in the game's vec4 * mat4 GLSL convention.
// Above the roof, keep x,y,w but set clip z to zero. This removes near
// clipping. The fragment shader still rejects hits past the original far.
// At or below it, project a sub-millimetre footprint around the eye onto
// the viewport. The native triangles themselves test containment, including
// concave outlines and gaps, without assuming that every room is roofed.
static inline bool ao_roof_clip(const float model[12],const float view[16],const float proj[16],
    float bottom,float clip[16],float *min_inv_w){
    AoFogRays rays;
    if(!isfinite(bottom)||!ao_fog_rays(view,proj,&rays))return false;
    for(int i=0;i<12;i++)if(!isfinite(model[i]))return false;
    if(fabsf(model[4])>1e-5f||fabsf(model[6])>1e-5f||
       fabsf(model[0]*model[10]-model[2]*model[8])<1e-8f||model[7]<bottom)return false;
    memset(clip,0,16*sizeof(float));
    if(rays.eye[1]<=model[7]){
        *min_inv_w=0;
        if(rays.eye[1]<bottom){clip[15]=-1;return true;}
        for(int j=0;j<4;j++){clip[j]=model[j];clip[4+j]=model[8+j];}
        clip[3]-=rays.eye[0];clip[7]-=rays.eye[2];
        clip[15]=.0001f;
    }else{
        *min_inv_w=1.f/rays.far_depth;
        for(int i=0;i<4;i++)if(i!=2)for(int j=0;j<4;j++){
            double sum=0;
            for(int k=0;k<4;k++){
                double v=j==3?view[4*k+3]:0;
                for(int l=0;l<3;l++)v+=(double)view[4*k+l]*model[4*l+j];
                sum+=(double)proj[4*i+k]*v;
            }
            clip[4*i+j]=(float)sum;
        }
    }
    for(int i=0;i<16;i++)if(!isfinite(clip[i]))return false;
    return isfinite(*min_inv_w);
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
static inline unsigned ao_precision_format(unsigned current,bool want,bool owned){
    if(want&&current==0x822au)return 0x822eu; // R16 -> R32F
    if(!want&&owned&&current==0x822eu)return 0x822au;
    return current;
}
#endif
