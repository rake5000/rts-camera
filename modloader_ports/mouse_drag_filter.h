#ifndef R5K_MOUSE_DRAG_FILTER_H
#define R5K_MOUSE_DRAG_FILTER_H
#include "../rts_camera/rts_math.h"
typedef struct {float x,y,vx,vy;} MouseDragFilter;
// Fast following with extra response for large flicks. Normalized screen-space
// distance avoids zoom/tilt-dependent lag; exponential decay avoids frame weighting.
static inline float mouse_drag_rate(float error,float height){
 float fraction=fminf(1,fmaxf(0,error)/fmaxf(1,height*.08f));
 return 35+55*fraction;
}
static inline void mouse_drag_step(MouseDragFilter *f,float x,float y,float height,float dt,bool replay){
 if(!isfinite(x)||!isfinite(y)||!isfinite(dt)||dt<=0)return;
 if(replay){
  f->x=rts_replay_ease(f->x,x,&f->vx,dt);
  f->y=rts_replay_ease(f->y,y,&f->vy,dt);
  return;
 }
 f->vx=f->vy=0;
 float dx=x-f->x,dy=y-f->y,error=hypotf(dx,dy);
 float blend=1-expf(-mouse_drag_rate(error,height)*dt);
 f->x+=dx*blend;f->y+=dy*blend;
}
#endif
