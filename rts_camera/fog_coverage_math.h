#ifndef DK2_TOC_FOG_COVERAGE_MATH_H
#define DK2_TOC_FOG_COVERAGE_MATH_H
#include <math.h>
#include <stdbool.h>
#include <string.h>
/* Native shader uses row vectors and uploads column-major GL arrays.
   Form view*projection in that convention, and invert in double precision. */
static inline bool fog_clip_matrices(const float v[16],const float p[16],double m[4][4],double inv[4][4]){
    double a[4][8]={{0}};
    for(int r=0;r<4;r++){
        for(int c=0;c<4;c++){
            for(int k=0;k<4;k++)a[r][c]+=(double)v[k*4+r]*p[c*4+k];
            if(!isfinite(a[r][c]))return false;
            m[r][c]=a[r][c];
        }
        a[r][r+4]=1;
    }
    for(int c=0;c<4;c++){
        int pivot=c;
        for(int r=c+1;r<4;r++)if(fabs(a[r][c])>fabs(a[pivot][c]))pivot=r;
        if(fabs(a[pivot][c])<1e-12)return false;
        if(pivot!=c)for(int k=0;k<8;k++){double tmp=a[c][k];a[c][k]=a[pivot][k];a[pivot][k]=tmp;}
        double scale=a[c][c];for(int k=0;k<8;k++)a[c][k]/=scale;
        for(int r=0;r<4;r++)if(r!=c){
            double s=a[r][c];for(int k=0;k<8;k++)a[r][k]-=s*a[c][k];
        }
    }
    for(int r=0;r<4;r++)for(int c=0;c<4;c++)inv[r][c]=a[r][c+4];
    return true;
}
static inline bool fog_unproject(const double inv[4][4],double x,double y,double z,double out[3]){
    double v[4]={x,y,z,1},r[4]={0};
    for(int c=0;c<4;c++)for(int k=0;k<4;k++)r[c]+=v[k]*inv[k][c];
    if(!isfinite(r[3])||fabs(r[3])<1e-12)return false;
    for(int i=0;i<3;i++){out[i]=r[i]/r[3];if(!isfinite(out[i]))return false;}
    return true;
}
typedef struct {float min_x,max_x,min_z,max_z;bool far_depth;} FogCoverage;
// A viewport crossing the horizon has no finite four-ray footprint.
// Bound the visible slice by intersecting the plane with the twelve
// frustum edges. Keep the native margins and the native depth projection.
static inline bool fog_fit_visible_slice(const double inv[4][4],float plane,
    float half_x,float half_z,FogCoverage *out){
    double corners[8][3];
    for(int i=0;i<8;i++)
        if(!fog_unproject(inv,(i&1)?1:-1,(i&2)?1:-1,(i&4)?1:-1,corners[i]))return false;
    FogCoverage r={-half_x,half_x,-half_z,half_z,false};
    bool hit=false;
    for(int i=0;i<8;i++)for(int bit=1;bit<=4;bit*=2){
        if(i&bit)continue;
        const double *a=corners[i],*b=corners[i|bit];
        if(a[1]==b[1])continue;
        double t=(plane-a[1])/(b[1]-a[1]);
        if(t<0||t>1)continue;
        double x=a[0]+t*(b[0]-a[0]),z=a[2]+t*(b[2]-a[2]);
        if(!isfinite(x)||!isfinite(z)||fabs(x)>20000||fabs(z)>20000)return false;
        r.min_x=fminf(r.min_x,(float)x-1);r.max_x=fmaxf(r.max_x,(float)x+1);
        r.min_z=fminf(r.min_z,(float)z-1);r.max_z=fmaxf(r.max_z,(float)z+1);
        hit=true;
    }
    if(!hit)return false;
    *out=r;return true;
}
/* Fit the same world-space plane to all four viewport rays. Keep original
   coverage (including map margins) and vertex ordering. A ray reaching past
   the scene clip range needs a pass-local far-depth projection so the
   enlarged plane is not clipped away again. */
static inline bool fog_fit_plane(const float v[16],const float p[16],float plane,
    float half_x,float half_z,FogCoverage *out){
    if(!isfinite(plane)||!isfinite(half_x)||!isfinite(half_z)||half_x<=0||half_z<=0)return false;
    double m[4][4],inv[4][4];
    if(!fog_clip_matrices(v,p,m,inv))return false;
    FogCoverage r={-half_x,half_x,-half_z,half_z,false};
    for(int i=0;i<4;i++){
        double x=(i&1)?1.0:-1.0,y=(i&2)?1.0:-1.0,a[3],b[3];
        if(!fog_unproject(inv,x,y,-1,a)||!fog_unproject(inv,x,y,0,b))return false;
        double dy=b[1]-a[1];
        if(dy>=-1e-8)return fog_fit_visible_slice(inv,plane,half_x,half_z,out);
        double t=(plane-a[1])/dy,wx=a[0]+t*(b[0]-a[0]),wz=a[2]+t*(b[2]-a[2]);
        if(!isfinite(wx)||!isfinite(wz))return false;
        if(fabs(wx)>20000||fabs(wz)>20000)return fog_fit_visible_slice(inv,plane,half_x,half_z,out);
        double w=wx*m[0][3]+plane*m[1][3]+wz*m[2][3]+m[3][3];
        double z=wx*m[0][2]+plane*m[1][2]+wz*m[2][2]+m[3][2];
        if(!isfinite(w)||!isfinite(z)||w<=1e-6)return false;
        if(z/w>=.99999||z/w<=-.99999)r.far_depth=true;
        // A small fixed world margin covers rounding at viewport edges.
        r.min_x=fminf(r.min_x,(float)wx-1);r.max_x=fmaxf(r.max_x,(float)wx+1);
        r.min_z=fminf(r.min_z,(float)wz-1);r.max_z=fmaxf(r.max_z,(float)wz+1);
    }
    *out=r;return true;
}
static inline void fog_far_depth_projection(const float original[16],float out[16]){
    memcpy(out,original,16*sizeof(float));
    // Preserve x/y/w and perspective-correct world-space interpolation.
    // Place only this overlay just inside far depth, retaining GEQUAL and
    // rejecting clear depth=1 pixels. No native camera matrix is changed.
    for(int i=0;i<4;i++)out[8+i]=original[12+i]*.99999f;
}
#endif
