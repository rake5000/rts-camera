#undef NDEBUG
#include "upright_icons.h"
#include "../rts_camera/rts_math.h"
#include <assert.h>
static bool close_to(float a,float b) { return fabsf(a-b)<0.0001f; }
int main(void) {
    for(unsigned code=1;code<=6;++code)assert(upright_gocode(code));
    assert(!upright_gocode(0));assert(!upright_gocode(7));assert(!upright_gocode(UINT32_MAX));
    assert(matching_endpoint_texture(17,17));
    assert(!matching_endpoint_texture(17,18));
    assert(!matching_endpoint_texture(0,0));
    assert(!matching_endpoint_texture(17,0));
    assert(fixed_ring_texture(6,6,7,8));
    assert(WORLD_SELECTION_DIAMETER==1.0f);
    assert(fixed_ring_texture(7,6,7,8));assert(fixed_ring_texture(8,6,7,8));
    assert(!fixed_ring_texture(9,6,7,8));assert(!fixed_ring_texture(0,0,0,0));
    for(int width=1;width<15;++width) {
        unsigned char quad[96],original[96];memset(quad,0xa5,sizeof(quad));
        float anchor[3]={12,.05f,37};
        const float corners[4][3]={{-1,0,-1},{1,0,-1},{1,0,1},{-1,0,1}};
        for(unsigned i=0;i<4;++i) {
            float v[3];for(unsigned axis=0;axis<3;++axis)v[axis]=anchor[axis]+corners[i][axis]*width*.5f;
            memcpy(quad+i*24,v,sizeof(v));
        }
        memcpy(original,quad,96);assert(fixed_world_ring(quad,anchor,1));
        float a[3],b[3];memcpy(a,quad,12);memcpy(b,quad+24,12);
        assert(close_to(fixed_ring_edge(a,b),1));
        for(unsigned i=0;i<4;++i)assert(memcmp(quad+i*24+12,original+i*24+12,12)==0);
        // HUD-style XY geometry must not be treated as a ground ring.
        float y=anchor[1]+1;memcpy(quad+24+4,&y,sizeof(y));
        memcpy(original,quad,96);assert(!fixed_world_ring(quad,anchor,1));assert(memcmp(quad,original,96)==0);
    }
    // Generated animated-frame geometry can differ from the nominal object width.
    for(int heading=0;heading<360;heading+=45)
        for(int frame_width=1;frame_width<=12;++frame_width) {
            float angle=heading*0.017453292519943295f;
            float a[3]={13,.05f,29};
            float b[3]={13+frame_width*cosf(angle),.05f,29-frame_width*sinf(angle)};
            float actual=fixed_ring_edge(a,b),scale=fixed_ring_scale(actual,2);
            for(unsigned axis=0;axis<3;++axis)b[axis]=a[axis]+(b[axis]-a[axis])*scale;
            assert(fabsf(fixed_ring_edge(a,b)-2)<0.00001f);
            assert(b[1]==a[1]);
        }
    // Both native ring passes converge on the same world diameter.
    assert(close_to(2*fixed_ring_scale(2,2),6*fixed_ring_scale(6,2)));
    // The ring occupies the same world diameter despite changes in native UI scale.
    // Projecting that diameter should retain natural perspective and foreshortening.
    for(int variation=1;variation<=12;++variation) {
        float native_width=variation*.25f;
        float scale=fixed_ring_scale(native_width,2);
        assert(close_to(native_width*scale,2));
        for(int depth=3;depth<=180;depth+=3)
            for(int tilt=-90;tilt<=-30;tilt+=15) {
                float p=tilt*0.017453292519943295f;
                assert(close_to(native_width*scale/depth,2.0f/depth));
                assert(close_to(native_width*scale*fabsf(sinf(p))/depth,2*fabsf(sinf(p))/depth));
            }
    }
    assert(fixed_ring_scale(0,2)==1);
    assert(fixed_ring_scale(2,0)==1);
    assert(fixed_ring_scale(NAN,2)==1);
    float foot[3]={12,3,37},origin[3],size[2];
    for(unsigned count=1;count<=5;++count)for(int degrees=0;degrees<360;degrees+=45) {
        float sumx=0,sumz=0;
        for(unsigned index=0;index<count;++index) {
            assert(upright_status_layout(foot,degrees,index,count,0.4f,0.4f,origin,size));
            assert(close_to(origin[1],3.05f));
            assert(close_to(size[0],0.26f)&&close_to(size[1],0.26f));
            float angle=degrees*0.017453292519943295f;
            assert(close_to((origin[0]-12)*sinf(angle)+(origin[2]-37)*cosf(angle),0.30f));
            sumx+=origin[0]-12;sumz+=origin[2]-37;
        }
        float angle=degrees*0.017453292519943295f;
        assert(fabsf(sumx*cosf(angle)-sumz*sinf(angle))<0.0001f);
    }
    assert(!upright_status_layout(foot,0,5,5,.4f,.4f,origin,size));
    assert(!upright_status_layout(foot,0,0,0,.4f,.4f,origin,size));
    for(int degrees=0;degrees<360;degrees+=15) {
        float probe[3];
        upright_scale_probe(degrees,probe);
        float radians=degrees*0.017453292519943295f;
        assert(close_to(probe[0]*cosf(radians)-probe[2]*sinf(radians),1));
        assert(probe[1]==0);
        assert(close_to(probe[0]*probe[0]+probe[2]*probe[2],1));
    }
    assert(upright_action_glyph(0x16fecf, 112));
    assert(upright_action_glyph(0x17a8dd, 113));
    assert(!upright_action_glyph(0x16fecf, 113));
    assert(!upright_action_glyph(0x17a8dd, 112));
    assert(!upright_action_glyph(0x17a74b, 113));
    assert(!upright_action_glyph(0x17ab10, 113));
    const uintptr_t excluded[] = {0x16e033,0x16e1d0,0x16ec1f,0x16ede9,
        0x16f179,0x16f35d,0x16fd29,0,0x16fed0};
    for (unsigned i=0;i<sizeof(excluded)/sizeof(excluded[0]);++i)
        assert(!upright_action_glyph(excluded[i], 112));
    assert(upright_action_glyph(0x17aa0d,114));
    assert(!upright_action_glyph(0x17a87b,114)); // waypoint bracket
    assert(!upright_action_glyph(0x17ac40,114)); // other geometry
    assert(!upright_action_glyph(0x17a8dd,114));
    assert(!upright_action_glyph(0x17aa0d,113));
    assert(!upright_action_glyph(0x17aa0d,116));
    assert(camera_native_variant(0x6b0f18c3,0x14c6000)==CAMERA_BUILD_114_A);
    assert(camera_native_variant(0x6b0fe9fc,0x14a5000)==CAMERA_BUILD_114_B);
    assert(!camera_native_variant(0x6b0fe9fc,0x14c6000));
    assert(!camera_native_variant(0x6b0f18c3,0x14a5000));
    assert(!camera_native_variant(0,0x14a5000));
    assert(camera_native_variant(0x6b2bada8,0x1586000)==CAMERA_BUILD_116);
    assert(!camera_native_variant(0x6b2bada8,0x14a5000));
    assert(!camera_native_variant(0x6b0fe9fc,0x1586000));
    // No 116 action-symbol caller has been classified yet.
    assert(upright_action_glyph(0x18a863,CAMERA_BUILD_116));
    const uintptr_t directional_or_other[]={0x18253c,0x1826ff,0x1831b2,0x18334f,0x1836f0,0x1838b4,0x184127,0x184554};
    for(unsigned i=0;i<sizeof(directional_or_other)/sizeof(*directional_or_other);++i)
        assert(!upright_action_glyph(directional_or_other[i],CAMERA_BUILD_116));
    assert(!upright_action_glyph(0x16f64b,CAMERA_BUILD_116));
    assert(upright_action_glyph(0x16f64b,CAMERA_BUILD_114_B));
    assert(!upright_action_glyph(0x16f4b7,CAMERA_BUILD_114_B));
    assert(!upright_action_glyph(0x16f7c2,CAMERA_BUILD_114_B));
    assert(!upright_action_glyph(0x17aa0d,CAMERA_BUILD_114_B));
    assert(!upright_action_glyph(0x16f64b,CAMERA_BUILD_114_A));
    float anchor[3]={12,2,37};
    for(int heading=0;heading<=360;heading+=45)
        for(int tilt=-90;tilt<=-30;tilt+=15)
            for(int zoom=3;zoom<=180;zoom+=3) {
                float top[3]={12,2,36}, right[3]={13,2,37}, center[3]={12,2,37};
                upright_position(top,anchor,(float)heading);
                upright_position(right,anchor,(float)heading);
                upright_position(center,anchor,(float)heading);
                float y=heading*0.017453292519943295f,p=tilt*0.017453292519943295f;
                float dx=top[0]-anchor[0],dz=top[2]-anchor[2];
                assert(close_to(dx*cosf(y)-dz*sinf(y),0));
                assert((dx*sinf(y)+dz*cosf(y))*sinf(p)>0);
                assert(close_to((right[0]-anchor[0])*cosf(y)-(right[2]-anchor[2])*sinf(y),1));
                assert(close_to(top[1],anchor[1])&&close_to(center[0],anchor[0])&&close_to(center[2],anchor[2]));
                // Native world anchor projects to the same screen location at every zoom.
                float hit[2];
                assert(rts_ground_hit_tilt(anchor[0],anchor[2],heading,zoom,tilt,1920,1080,960,540,hit));
                assert(fabsf(hit[0]-anchor[0])<0.003f&&fabsf(hit[1]-anchor[2])<0.003f);
            }
    assert(upright_native_marker("data/models/fx/token_diamond.khm","data/textures/gui_ingame/token_reinforcements_enemy.dds"));
    assert(upright_native_marker("data\\models\\fx\\TOKEN_DIAMOND.KHM","token_reinforcements_friendly.dds"));
    assert(upright_native_marker("token_diamond_outline.khm","zone_objective.dds"));
    assert(!upright_native_marker("token_diamond.khm","another_icon.dds"));
    assert(!upright_native_marker("different_model.khm","token_reinforcements_enemy.dds"));
    assert(!upright_native_marker("token_diamond_outline.khm","different_texture.dds"));
    for(int original=0;original<360;original+=30)for(int heading=0;heading<360;heading+=15){
        float a=original*0.017453292519943295f,b=heading*0.017453292519943295f;
        float tr[12]={2*cosf(a),0,3*sinf(a),17, 0,1.5f,0,2.006f, -2*sinf(a),0,3*cosf(a),23};
        float view[16]={cosf(b),0,-sinf(b),0};
        (void)upright_marker_matrix(tr,view);
        assert(close_to(tr[0],2*cosf(b))&&close_to(tr[8],-2*sinf(b)));
        assert(close_to(tr[2],3*sinf(b))&&close_to(tr[10],3*cosf(b)));
        assert(tr[3]==17&&tr[7]==2.006f&&tr[11]==23&&tr[5]==1.5f);
        assert(!upright_marker_matrix(tr,view));
    }
    float invalid[12]={1,0,0,3,0,1,0,4,0,0,1,5},original_tr[12],zero_view[16]={0};
    memcpy(original_tr,invalid,sizeof invalid);
    assert(!upright_marker_matrix(invalid,zero_view)&&!memcmp(invalid,original_tr,sizeof invalid));
    return 0;
}
