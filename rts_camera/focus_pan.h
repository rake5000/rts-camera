#pragma once
#include <math.h>
static inline float focus_pan_position(float from,float to,float elapsed,float duration) {
    float t=duration>0?fmaxf(0,fminf(1,elapsed/duration)):1;
    float blend=t*t*t*(t*(6*t-15)+10);
    return from+(to-from)*blend;
}
