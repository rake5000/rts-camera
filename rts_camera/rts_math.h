#ifndef DK2_RTS_MATH_H
#define DK2_RTS_MATH_H
#include <math.h>
#include <stdbool.h>
#define RTS_MIN_DISTANCE 3.0f
#define RTS_TILT_NEAR_DISTANCE 15.0f
#define RTS_TILT_FAR_DISTANCE 180.0f
#define RTS_MAX_DISTANCE 240.0f
#define RTS_FOV 45.0f
static inline float rts_clamp_zoom(float d){return fminf(RTS_MAX_DISTANCE,fmaxf(RTS_MIN_DISTANCE,d));}
static inline float rts_wheel_zoom(float distance,float steps){
    return rts_clamp_zoom(distance*powf(0.85f,steps));
}
// Adaptive projection policy inspired by Gabriel's MIT-licensed Free Camera
// (gabrweu/doorkickers-freecamera, CameraLimits.cpp and Freecam.cpp).
// See the third-party notice in LICENSE. TOC keeps its own orbit/view update.
// Bounds are {min.x,min.y,min.z,max.x,max.y,max.z}; Y is the zoom range,
// not terrain height.
static inline bool rts_adaptive_clip(const float eye[3],float pitch,float fov,
    float stock_min_height,const float *bounds,float *near_plane,float *far_plane){
    if(!isfinite(*near_plane)||!isfinite(*far_plane)||*near_plane<=0||
        *far_plane<=0||!isfinite(pitch)||pitch < -90.001f||pitch>30.001f||
        !isfinite(fov)||fov<=1||fov>=170||
        !isfinite(eye[0])||!isfinite(eye[1])||!isfinite(eye[2])||eye[1]<0)return false;
    const float h=eye[1];
    // Match Free Camera: keep native near except below native minimum
    // height. Tilt alone must not trigger extra SSAO-affecting reductions.
    float n=*near_plane;
    if(isfinite(stock_min_height)&&stock_min_height>0&&h<stock_min_height)
        n=fminf(n,fmaxf(0.1f,h*0.5f));

    // Keep native far, extending it for elevated/tilted views and map size.
    // Unlike the native camera, TOC can also pan outside map bounds; include
    // the most distant map corner from the actual eye when bounds are valid.
    float diagonal=500.0f,corner=0;
    if(bounds&&isfinite(bounds[0])&&isfinite(bounds[2])&&
        isfinite(bounds[3])&&isfinite(bounds[5])){
        float w=bounds[3]-bounds[0],d=bounds[5]-bounds[2];
        if(w>0&&d>0&&w<100000&&d<100000){
            diagonal=hypotf(w,d);
            float dx=fmaxf(fabsf(eye[0]-bounds[0]),fabsf(eye[0]-bounds[3]));
            float dz=fmaxf(fabsf(eye[2]-bounds[2]),fabsf(eye[2]-bounds[5]));
            corner=hypotf(hypotf(dx,dz),h)+50.0f;
        }
    }
    float needed=fmaxf(h*1.25f+50.0f,diagonal+h*4.0f);
    needed=fmaxf(needed,corner);
    // Native far can be smaller than near at extreme zoom. Repair first,
    // then validate the resulting pair; never pass a reversed range on.
    float f=fmaxf(*far_plane,fmaxf(fminf(needed,20000.0f),n+50.0f));
    if(!isfinite(n)||!isfinite(f)||n<=0||f<=n)return false;
    *near_plane=n;*far_plane=f;return true;
}
static inline float rts_wrap(float a){a=fmodf(a+180,360);if(a<0)a+=360;return a-180;}
static inline float rts_pitch(float distance){
    float tilt_distance=fminf(RTS_TILT_FAR_DISTANCE,fmaxf(RTS_TILT_NEAR_DISTANCE,distance));
    float t=logf(tilt_distance/RTS_TILT_NEAR_DISTANCE)/logf(RTS_TILT_FAR_DISTANCE/RTS_TILT_NEAR_DISTANCE);
    t=t*t*(3-2*t);return -(75+10*t);
}
// Exact integration of exponentially eased velocity keeps travel independent
// of frame rate, including the short acceleration and release tails.
static inline float rts_pan_step_rate(float *velocity,float target,float dt,float rate){
    if(dt<=0)return 0;
    float decay=expf(-rate*dt),difference=*velocity-target;
    float travel=target*dt+difference*(1-decay)/rate;
    *velocity=target+difference*decay;
    return travel;
}
static inline float rts_pan_step(float *velocity,float target,float dt){
    return rts_pan_step_rate(velocity,target,dt,22);
}
static inline float rts_ease(float a,float b,float dt){return a+(b-a)*(1-expf(-12*dt));}
static inline float rts_ease_yaw(float a,float b,float dt){return rts_wrap(a+rts_wrap(b-a)*(1-expf(-12*dt)));}
// Critically damped replay motion starts from its current velocity and
// integrates exactly for a stationary target, independent of frame rate.
static inline float rts_replay_ease(float value,float target,float *velocity,float dt){
    if(dt<=0)return value;
    const float rate=6.0f;
    const float error=value-target, slope=*velocity+rate*error;
    const float decay=expf(-rate*dt), next_error=(error+slope*dt)*decay;
    if(error==0||error*next_error<=0){*velocity=0;return target;}
    *velocity=(*velocity-rate*slope*dt)*decay;
    return target+next_error;
}
static inline float rts_replay_ease_yaw(float value,float target,float *velocity,float dt){
    const float nearby_target=value+rts_wrap(target-value);
    return rts_wrap(rts_replay_ease(value,nearby_target,velocity,dt));
}
// Retargeted turns use a cubic with the incoming speed and zero exit speed.
static inline float rts_turn_travel(float delta,float duration,float initial_speed,
    float t,float *speed){
    float remaining=1-t;
    if(initial_speed!=0){
        *speed=delta/duration*6*t*remaining+initial_speed*remaining*(1-3*t);
        return delta*t*t*(3-2*t)+initial_speed*duration*t*remaining*remaining;
    }
    float blend=t*t*t*(t*(6*t-15)+10);
    *speed=delta/duration*30*t*t*remaining*remaining;
    return delta*blend;
}
static inline float rts_boosted_turn_duration(float delta,float initial_speed,float base_duration){
    // The single-turn quintic peaks at 1.875 times its average speed.
    float speed=fabsf(initial_speed);
    float peak=fmaxf(speed,2.5f*1.875f*45.0f/base_duration);
    if(speed==0)return 1.875f*fabsf(delta)/peak;

    // For the retargeted cubic, v(t) = (1-t)*(speed + slope*t).
    // Solve for the slope whose maximum velocity is the requested peak.
    float slope=2*peak-speed+2*sqrtf(peak*(peak-speed));
    return 6*fabsf(delta)/(slope+3*speed);
}
// The same repeated-key acceleration policy applies to both camera profiles.
static inline float rts_key_turn_duration(float delta,float incoming_speed,bool replay,bool quick,bool extend){
    float base=replay?(quick?1.4f:2.1f):(quick?0.45f:0.75f);
    if(extend)return rts_boosted_turn_duration(delta,incoming_speed,base);
    float duration=base*sqrtf(fmaxf(0.16f,fabsf(delta)/45.0f));
    if(incoming_speed*delta>0)duration=fminf(duration,1.5f*fabsf(delta/incoming_speed));
    return duration;
}
static inline float rts_clamp_pitch(float pitch,float highest){return fminf(highest,fmaxf(-90,pitch));}
// Adopt the rendered native eye and backward view axis without changing framing.
static inline bool rts_adopt_pose(const float eye[3],const float back[3],float fallback_yaw,
    float *x,float *z,float *heading,float *distance,float *pitch){
    for(int i=0;i<3;++i)if(!isfinite(eye[i])||!isfinite(back[i]))return false;
    float length=sqrtf(back[0]*back[0]+back[1]*back[1]+back[2]*back[2]);
    if(!isfinite(length)||length<0.001f||eye[1]<=0||back[1]/length<0.05f)return false;
    *pitch=-asinf(fminf(1,back[1]/length))*57.29577951308232f;
    if(*pitch>-25)return false;
    *distance=eye[1]*length/back[1];
    *x=eye[0]-eye[1]*back[0]/back[1];
    *z=eye[2]-eye[1]*back[2]/back[1];
    *heading=(back[0]*back[0]+back[2]*back[2]>0.00000001f*length*length)?
        rts_wrap(atan2f(back[0],back[2])*57.29577951308232f):rts_wrap(fallback_yaw);
    return isfinite(*x)&&isfinite(*z)&&isfinite(*heading)&&isfinite(*distance);
}
static inline void rts_drag_target(float *yaw,float *tilt_offset,float distance,float dx,float dy,float highest){
    *yaw=rts_wrap(*yaw-dx*0.35f);
    float base=rts_pitch(distance);
    *tilt_offset=rts_clamp_pitch(base+*tilt_offset-dy*0.25f,highest)-base;
}
static inline void rts_pose_tilt(float x,float z,float yaw,float distance,float pitch,float eye[3]){
    float y=yaw*0.017453292519943295f,p=pitch*0.017453292519943295f;
    eye[0]=x+distance*cosf(p)*sinf(y);eye[1]=-distance*sinf(p);eye[2]=z+distance*cosf(p)*cosf(y);
}
static inline void rts_raised_pose(float x,float z,float yaw,float distance,float pitch,
    float pivot_height,float min_height,float eye[3]){
    rts_pose_tilt(x,z,yaw,distance,pitch,eye);
    eye[1]=fmaxf(pivot_height+eye[1],min_height);
}
static inline void rts_pose(float x,float z,float yaw,float distance,float eye[3]){
    rts_pose_tilt(x,z,yaw,distance,rts_pitch(distance),eye);
}
// A native edge-scroll impulse identifies a direction, not TOC's speed.
static inline float rts_edge_axis(float delta){
    return isfinite(delta)?(float)((delta>0)-(delta<0)):0;
}
// A top-edge impulse decreases native Z; TOC forward is positive.
static inline float rts_edge_forward(float native_z_delta){
    return rts_edge_axis(-native_z_delta);
}
// Combining mouse and key pan must not double the speed of either axis.
static inline float rts_pan_axis(float keyboard,float edge){
    return fmaxf(-1.0f,fminf(1.0f,keyboard+edge));
}
static inline void rts_pan(float *x,float *z,float yaw,float forward,float right,float distance){
    float n=sqrtf(forward*forward+right*right);if(n>1){forward/=n;right/=n;}
    float y=yaw*0.017453292519943295f;
    *x+=(-sinf(y)*forward+cosf(y)*right)*distance;
    *z+=(-cosf(y)*forward-sinf(y)*right)*distance;
}
static inline bool rts_ground_hit_with_height(float x,float z,float yaw,float distance,float pitch,float fov,int width,int height,float px,float py,float pivot_height,float min_height,bool bounded,float hit[2]){
    if(width<1||height<1||!isfinite(distance)||distance<0||!isfinite(fov)||fov<=1||fov>=170)return false;
    float eye[3];rts_raised_pose(x,z,yaw,distance,pitch,pivot_height,min_height,eye);
    float y=yaw*0.017453292519943295f,p=pitch*0.017453292519943295f;
    float sy=sinf(y),cy=cosf(y),sp=sinf(p),cp=cosf(p);
    float tan_fov=tanf(fov*0.008726646259971648f);
    float nx=(2*px/width-1)*tan_fov*width/height,ny=(1-2*py/height)*tan_fov;
    float dx=-cp*sy+nx*cy+ny*sp*sy;
    float dy=sp+ny*cp;
    float dz=-cp*cy-nx*sy+ny*sp*cy;
    // Bound the drag projection near the horizon, where ground rays can diverge.
    if(bounded)dy=fminf(fminf(sp,-tan_fov-0.25f)+ny*cp,-0.25f);
    if(dy>=-0.001f)return false;
    float eye_height=eye[1];
    if(bounded)eye_height=fmaxf(eye_height,1.0f);
    float t=-eye_height/dy;hit[0]=eye[0]+dx*t;hit[1]=eye[2]+dz*t;
    return isfinite(hit[0])&&isfinite(hit[1]);
}
static inline bool rts_ground_hit_lens(float x,float z,float yaw,float distance,float pitch,float fov,int width,int height,float px,float py,float hit[2]){
    return rts_ground_hit_with_height(x,z,yaw,distance,pitch,fov,width,height,px,py,0,0,false,hit);
}
static inline bool rts_ground_hit_tilt(float x,float z,float yaw,float distance,float pitch,int width,int height,float px,float py,float hit[2]){
    return rts_ground_hit_lens(x,z,yaw,distance,pitch,RTS_FOV,width,height,px,py,hit);
}
static inline bool rts_ground_hit(float x,float z,float yaw,float distance,int width,int height,float px,float py,float hit[2]){
    return rts_ground_hit_tilt(x,z,yaw,distance,rts_pitch(distance),width,height,px,py,hit);
}
#endif
