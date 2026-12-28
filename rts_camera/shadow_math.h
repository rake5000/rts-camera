#ifndef DK2_RTS_SHADOW_MATH_H
#define DK2_RTS_SHADOW_MATH_H
// Adapted from Gabriel's MIT-licensed Free Camera, src/camera/Shadows.cpp.
// Copyright (c) 2026 gabriel. See LICENSE for the complete MIT notice.
#include <math.h>
#include <stdbool.h>
#include <string.h>
typedef struct {float x,y,z;} RtsVec;
typedef struct {float half_width,half_depth,bottom,top;} RtsShadowMap;
typedef struct {float min_x,max_x,min_z,max_z;} RtsShadowRect;
static inline RtsVec rts_vec_add(RtsVec a,RtsVec b){return (RtsVec){a.x+b.x,a.y+b.y,a.z+b.z};}
static inline RtsVec rts_vec_sub(RtsVec a,RtsVec b){return (RtsVec){a.x-b.x,a.y-b.y,a.z-b.z};}
static inline RtsVec rts_vec_mul(RtsVec a,float s){return (RtsVec){a.x*s,a.y*s,a.z*s};}
static inline float rts_vec_dot(RtsVec a,RtsVec b){return a.x*b.x+a.y*b.y+a.z*b.z;}
static inline bool rts_vec_valid(RtsVec a){return isfinite(a.x)&&isfinite(a.y)&&isfinite(a.z);}
static inline int rts_clip_poly(const RtsVec *in,int count,RtsVec n,RtsVec eye,float offset,RtsVec *out){
    int k=0;
    for(int i=0;i<count;i++){
        RtsVec a=in[i],b=in[(i+1)%count];
        float da=rts_vec_dot(n,rts_vec_sub(a,eye))-offset;
        float db=rts_vec_dot(n,rts_vec_sub(b,eye))-offset;
        if(da>=0)out[k++]=a;
        if((da>=0)!=(db>=0))out[k++]=rts_vec_add(a,rts_vec_mul(rts_vec_sub(b,a),da/(da-db)));
    }
    return k;
}
static inline void rts_shadow_include(RtsShadowRect *r,RtsVec p){
    r->min_x=fminf(r->min_x,p.x);r->max_x=fmaxf(r->max_x,p.x);
    r->min_z=fminf(r->min_z,p.z);r->max_z=fmaxf(r->max_z,p.z);
}
static inline bool rts_shadow_rect(const float view[16],RtsVec eye,float fov,float aspect,
    RtsShadowMap map,RtsVec sun,RtsShadowRect *out){
    if(!rts_vec_valid(eye)||!rts_vec_valid(sun)||!isfinite(fov)||fov<=1||fov>=170||
       !isfinite(aspect)||aspect<=0||!isfinite(map.half_width)||!isfinite(map.half_depth)||
       map.half_width<=0||map.half_depth<=0||!isfinite(map.bottom)||!isfinite(map.top)||map.top<map.bottom)return false;
    RtsVec right={view[0],view[1],view[2]},up={view[4],view[5],view[6]},forward={view[8],view[9],view[10]};
    if(!rts_vec_valid(right)||!rts_vec_valid(up)||!rts_vec_valid(forward))return false;
    // The view matrix stores camera back (+Z). Its Y sign reverses
    // across the horizon, but the viewing direction is always -Z.
    forward=rts_vec_mul(forward,-1);
    float ty=tanf(fov*0.008726646259971648f)*1.05f,tx=ty*aspect;
    if(!isfinite(tx)||!isfinite(ty))return false;
    RtsVec planes[]={rts_vec_sub(rts_vec_mul(forward,tx),right),rts_vec_add(rts_vec_mul(forward,tx),right),
                     rts_vec_sub(rts_vec_mul(forward,ty),up),rts_vec_add(rts_vec_mul(forward,ty),up)};
    RtsShadowRect r={1e30f,-1e30f,1e30f,-1e30f};
    bool any=false;
    const float near_depth=.01f;
    float w=map.half_width,d=map.half_depth;
    // The clipped volume is the map AABB intersected with the forward
    // view pyramid. Top/bottom alone miss valid side-face intersections
    // when the eye is below the map top, especially near map borders.
    RtsVec corners[8];
    for(int i=0;i<8;i++)
        corners[i]=(RtsVec){(i&1)?w:-w,(i&2)?map.top:map.bottom,(i&4)?d:-d};
    static const unsigned char faces[6][4]={
        {0,1,5,4},{2,3,7,6},{0,2,6,4},{1,3,7,5},{0,1,3,2},{4,5,7,6}
    };
    for(int face=0;face<6;face++){
        RtsVec a[16],b[16];
        for(int i=0;i<4;i++)a[i]=corners[faces[face][i]];
        // Convex quad clipped by five planes: at most nine vertices.
        int n=rts_clip_poly(a,4,forward,eye,near_depth,b);
        for(int p=0;p<4&&n;p++){
            n=rts_clip_poly(b,n,planes[p],eye,0,a);
            memcpy(b,a,(size_t)n*sizeof *b);
        }
        for(int i=0;i<n;i++){
            any=true;rts_shadow_include(&r,b[i]);
        }
    }
    // With no far cap, all remaining intersection vertices are the four
    // near-cap corners inside the map. The native camera axes are orthonormal.
    // Include these when the eye is inside the volume; otherwise a narrow
    // view could omit the closest part of the footprint.
    RtsVec near_center=rts_vec_add(eye,rts_vec_mul(forward,near_depth));
    for(int i=0;i<4;i++){
        RtsVec p=rts_vec_add(near_center,rts_vec_add(
            rts_vec_mul(right,near_depth*tx*((i&1)?1:-1)),
            rts_vec_mul(up,near_depth*ty*((i&2)?1:-1))));
        if(p.x>=-w&&p.x<=w&&p.y>=map.bottom&&p.y<=map.top&&p.z>=-d&&p.z<=d){
            any=true;rts_shadow_include(&r,p);
        }
    }
    if(!any)return false;
    if(sun.y<-.1f){
        float t=(map.top-map.bottom)/-sun.y,dx=-sun.x*t,dz=-sun.z*t;
        r.min_x+=fminf(0,dx);r.max_x+=fmaxf(0,dx);
        r.min_z+=fminf(0,dz);r.max_z+=fmaxf(0,dz);
    }
    r.min_x=fmaxf(r.min_x,-map.half_width)-1;r.max_x=fminf(r.max_x,map.half_width)+1;
    r.min_z=fmaxf(r.min_z,-map.half_depth)-1;r.max_z=fminf(r.max_z,map.half_depth)+1;
    if(r.max_x<=r.min_x||r.max_z<=r.min_z)return false;
    *out=r;return true;
}
// Conservative safety fallback and temporary full-map diagnostic override.
static inline bool rts_shadow_full_rect(RtsShadowMap map,RtsShadowRect *out){
    if(!isfinite(map.half_width)||!isfinite(map.half_depth)||map.half_width<=0||map.half_depth<=0||
       !isfinite(map.bottom)||!isfinite(map.top)||map.top<map.bottom)return false;
    *out=(RtsShadowRect){-map.half_width-1,map.half_width+1,-map.half_depth-1,map.half_depth+1};
    return true;
}
typedef enum {
    RTS_SHADOW_NONE,RTS_SHADOW_ADAPTIVE,RTS_SHADOW_FULL_OVERRIDE,RTS_SHADOW_FULL_FALLBACK
} RtsShadowFit;
static inline RtsShadowFit rts_shadow_choose_rect(const float view[16],RtsVec eye,float fov,float aspect,
    RtsShadowMap map,RtsVec sun,bool force_full,RtsShadowRect *out){
    if(!force_full&&rts_shadow_rect(view,eye,fov,aspect,map,sun,out))return RTS_SHADOW_ADAPTIVE;
    if(!rts_shadow_full_rect(map,out))return RTS_SHADOW_NONE;
    return force_full?RTS_SHADOW_FULL_OVERRIDE:RTS_SHADOW_FULL_FALLBACK;
}
static inline float rts_shadow_quantize(float v){return exp2f(ceilf(log2f(fmaxf(v,.5f))*4)/4);}
static inline float rts_cull_fov(float fov){
    return fminf(120,2*atanf(tanf(fov*0.008726646259971648f)*1.5f)*57.29577951308232f);
}
static inline float rts_cull_diagnostic_fov(float fov,bool maximum){
    return maximum?120.0f:rts_cull_fov(fov);
}
#endif
