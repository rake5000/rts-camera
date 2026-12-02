#undef NDEBUG
#include "mouse_drag_filter.h"
#include <assert.h>
#include <stdio.h>
static float settle(int fps,float target){MouseDragFilter f={0};for(int i=0;i<fps;i++)mouse_drag_step(&f,target,0,1000,1.0f/fps,false);return f.x;}
int main(void){
 MouseDragFilter small={0},large={0};mouse_drag_step(&small,1,0,1000,.016f,false);mouse_drag_step(&large,200,0,1000,.016f,false);
 assert(small.x>0&&small.x<1);assert(large.x/200>small.x);
 for(int fps=30;fps<=240;fps+=30){assert(fabsf(settle(fps,200)-200)<.001f);}
 MouseDragFilter f={0};for(int i=0;i<12;i++)mouse_drag_step(&f,50,20,1000,1.0f/120,false);
 assert(hypotf(f.x-50,f.y-20)<1.1f);
 // Stops and reversals must not overshoot; alternating 1px input is attenuated.
 mouse_drag_step(&f,-50,-20,1000,.016f,false);assert(f.x>-50&&f.x<50);
 MouseDragFilter jitter={0};float max=0;for(int i=0;i<200;i++){mouse_drag_step(&jitter,i%2?1:-1,0,1000,1.0f/120,false);max=fmaxf(max,fabsf(jitter.x));}assert(max<.3f);
 float old=f.x;mouse_drag_step(&f,10,10,1000,0,false);assert(f.x==old);
 MouseDragFilter replay={0},live={0};
 mouse_drag_step(&replay,200,0,1000,.016f,true);
 mouse_drag_step(&live,200,0,1000,.016f,false);
 assert(replay.x>0&&replay.x<live.x*.25f);
 for(int i=1;i<240;i++)mouse_drag_step(&replay,200,0,1000,1.0f/120,true);
 assert(replay.x<200&&200-replay.x<.1f);
 puts("PASS: drag jitter attenuation, fast-flick response, no overshoot, quick settling and frame-rate convergence");return 0;
}
