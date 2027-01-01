#ifndef R5K_UPRIGHT_ICONS_H
#define R5K_UPRIGHT_ICONS_H
#include <math.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
// Internal exact-build identifiers, not additional game version numbers.
enum { CAMERA_BUILD_114_A=114, CAMERA_BUILD_114_B=11402, CAMERA_BUILD_116=116 };
static inline unsigned camera_native_variant(uint32_t timestamp,uint32_t image_size) {
    if(timestamp==0x6b0f18c3 && image_size==0x14c6000)return CAMERA_BUILD_114_A;
    if(timestamp==0x6b0fe9fc && image_size==0x14a5000)return CAMERA_BUILD_114_B;
    if(timestamp==0x6b2bada8 && image_size==0x1586000)return CAMERA_BUILD_116;
    return 0;
}
// A-D, wait for clear, and the non-directional hold hand (WAIT_IN_PLACE).
static inline bool upright_gocode(unsigned code) { return code>=1&&code<=6; }
// The call following the waypoint bracket draws the action glyph.
// DK2 1.16 also copies that glyph onto the grenade landing point.
static inline bool upright_action_glyph(uintptr_t return_rva, unsigned version) {
    return (version==112 && return_rva==0x16fecf) ||
           (version==113 && return_rva==0x17a8dd) ||
           (version==CAMERA_BUILD_114_A && return_rva==0x17aa0d) ||
           (version==CAMERA_BUILD_114_B && return_rva==0x16f64b) ||
           (version==CAMERA_BUILD_116 && (return_rva==0x18a863 || return_rva==0x18ab1c));
}
static inline void upright_scale_probe(float degrees, float probe[3]) {
    float angle = degrees * 0.017453292519943295f;
    probe[0] = cosf(angle);
    probe[1] = 0;
    probe[2] = -sinf(angle);
}
#define WORLD_SELECTION_DIAMETER 1.0f
static inline bool matching_endpoint_texture(uint32_t texture,uint32_t endpoint) {
    return texture!=0&&endpoint!=0&&texture==endpoint;
}
static inline bool fixed_ring_texture(uint32_t texture,uint32_t unselected,uint32_t normal,uint32_t highlight) {
    return texture!=0 && ((unselected!=0&&texture==unselected)||(normal!=0&&texture==normal)||(highlight!=0&&texture==highlight));
}
// Read the generated quad edge, not the nominal size (animated frames can override it).
static inline float fixed_ring_edge(const float a[3],const float b[3]) {
    float sum=0;
    for(unsigned i=0;i<3;++i){float delta=b[i]-a[i];sum+=delta*delta;}
    return sqrtf(sum);
}
static inline float fixed_ring_scale(float width,float reference_width) {
    if(!isfinite(width)||!isfinite(reference_width)||width<=0||reference_width<=0)return 1;
    float scale=reference_width/width;
    return isfinite(scale)&&scale>0?scale:1;
}
// Preserve origin, UVs and vertex colors; exclude GUI XY quads sharing these textures.
static inline bool fixed_world_ring(unsigned char quad[96],const float anchor[3],float diameter) {
    float vertices[4][3];
    for(unsigned i=0;i<4;++i) {
        memcpy(vertices[i],quad+i*24,sizeof(vertices[i]));
        for(unsigned axis=0;axis<3;++axis)if(!isfinite(vertices[i][axis]))return false;
        if(fabsf(vertices[i][1]-anchor[1])>0.001f)return false;
    }
    float width=fixed_ring_edge(vertices[0],vertices[1]);
    if(!isfinite(width)||width<0.0001f||!isfinite(diameter)||diameter<=0)return false;
    float scale=fixed_ring_scale(width,diameter);
    for(unsigned i=0;i<4;++i) {
        for(unsigned axis=0;axis<3;++axis)vertices[i][axis]=anchor[axis]+(vertices[i][axis]-anchor[axis])*scale;
        memcpy(quad+i*24,vertices[i],sizeof(vertices[i]));
    }
    return true;
}
// Camera-relative row just in front of the selection ring.
static inline bool upright_status_layout(const float foot[3],float degrees,
    unsigned index,unsigned count,float width,float height,float origin[3],float size[2]) {
    if(count<1||count>5||index>=count||!isfinite(width)||!isfinite(height)||
        width<=0||height<=0)return false;
    float angle=degrees*0.017453292519943295f;
    float lateral=((float)index-((float)count-1)*0.5f)*height*0.75f;
    size[0]=width*0.65f;size[1]=height*0.65f;
    origin[0]=foot[0]+cosf(angle)*lateral+sinf(angle)*0.30f;
    origin[1]=foot[1]+0.05f;
    origin[2]=foot[2]-sinf(angle)*lateral+cosf(angle)*0.30f;
    return true;
}
static inline void upright_position(float position[3], const float anchor[3], float degrees) {
    float radians = degrees * 0.017453292519943295f;
    float x = position[0] - anchor[0], z = position[2] - anchor[2];
    position[0] = anchor[0] + cosf(radians) * x + sinf(radians) * z;
    position[2] = anchor[2] - sinf(radians) * x + cosf(radians) * z;
}
#endif
