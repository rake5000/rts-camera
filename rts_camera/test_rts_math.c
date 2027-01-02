#include "rts_math.h"
#include "shadow_math.h"
#include "ao_trace_contract.h"
#include <assert.h>
#include <stddef.h>
static bool near(float a,float b){return fabsf(a-b)<0.003f;}
int main(void){
    assert(ao_path_is("data/shaders/SSAO_blur.frag","ssao_blur.frag"));
    assert(ao_path_is("data\\shaders\\height_fog.frag","height_fog.frag"));
    assert(!ao_path_is("data/shaders/gossao_blur.frag","ssao_blur.frag"));
    // Framebuffer ID deliberately absent: the same texture chain works
    // for the default and offscreen scene destinations.
    assert(ao_depth_caller(0x1ca065u)&&ao_depth_caller(0x1ca073u));
    assert(!ao_depth_caller(0x1cd0fdu)&&!ao_filter_caller(0x1ca073u));
    assert(ao_filter_caller(0x1cd0fdu)&&ao_filter_caller(0x1cd10du));
    // RenderGame uses the same quad routine for the final swizzle and the blur.
    const uintptr_t composite_callers[]={0x1cd0fdu,0x1cd10du};
    for(size_t i=0;i<sizeof composite_callers/sizeof composite_callers[0];i++){
        uintptr_t caller=composite_callers[i];
        assert(ao_draw_caller(caller)&&ao_filter_caller(caller));
        assert(ao_composite_matches(caller,"data/shaders/swizzle_red_to_alpha.frag",4026,4026));
        assert(!ao_composite_matches(caller,"data/shaders/ssao_blur.frag",4026,4026));
        assert(!ao_composite_matches(caller,"data/shaders/gossao_blur.frag",4026,4026));
        assert(!ao_composite_matches(caller,"data/shaders/swizzle_red_to_alpha.frag",4027,4026));
        assert(!ao_composite_matches(caller,"data/shaders/swizzle_red_to_alpha.frag",0,0));
    }
    assert(!ao_draw_caller(0x1c9c29u));
    assert(!ao_draw_caller(0x1cce8du)&&!ao_draw_caller(0x1cce9au));
    assert(!ao_composite_matches(0x1ca065u,"data/shaders/swizzle_red_to_alpha.frag",4026,4026));
    assert(ao115_fog_top_state(0x207,0x40,0x40,0x1e01));
    assert(ao115_fog_top_state(0x207,0xf0,0x40,0x1e01)); // irrelevant reference bits
    assert(!ao115_fog_top_state(0x202,0x40,0x40,0x1e01));
    assert(!ao115_fog_top_state(0x207,0x40,0xff,0x1e01));
    assert(!ao115_fog_top_state(0x207,0,0x40,0x1e01));
    assert(!ao115_fog_top_state(0x207,0x40,0x40,0x1e00));
    assert(ao_pixel_offset(1.f/3840,3840)==1);
    assert(ao_pixel_offset(-2.f/2161,2161)==-2);
    assert(ao_pixel_offset(NAN,2161)==0);
    assert(ao_pixel_offset(64.f/3840,3840)==64);
    assert(ao_pixel_offset(1,2161)==2161&&ao_pixel_offset(-2,2161)==-2161);
    // Native row-major perspective/view and analytic top-face semantics.
    {
        const float model[12]={1,0,0,-8,0,1,0,2.1f,0,0,1,-4.5f};
        const float bounds[4]={-8,8,-4.5f,4.5f};
        const float proj[16]={2,0,0,0,0,2,0,0,0,0,-1.02f,-2.02f,0,0,-1,0};
        const float view[16]={1,0,0,0,0,0,-1,0,0,1,0,-3,0,0,0,1};
        AoFogRays rays;
        assert(ao_roof_draw(0x1c9c29,false,4,6,0x1403));
        assert(ao_roof_draw(0x1c9c29,false,4,15,0x1403));
        assert(ao_roof_draw(0x1c9c4e,true,4,27,0));
        assert(!ao_roof_draw(0x1ca065,false,5,16,0x1403));
        assert(!ao_roof_draw(0x1c9c29,false,4,5,0x1403));
        assert(!ao_roof_draw(0x1c9c29,false,4,0,0x1403));
        assert(!ao_roof_draw(0x1c9c29,false,4,6,0x1405));
        float clip[16],inv_w;
        assert(ao_roof_clip(model,view,proj,-.25f,clip,&inv_w));
        // Centre at local (8,0,4.5) is 0.9 m in front of the camera.
        assert(fabsf(clip[0]*8+clip[3])<1e-5f&&fabsf(clip[6]*4.5f+clip[7])<1e-5f);
        assert(clip[11]==0&&fabsf(clip[15]-.9f)<1e-5f&&fabsf(inv_w-1.f/101)<1e-5f);
        // Killing Time roof 68: translated and rotated 180 degrees.
        const float roof[12]={-1,0,0,15.625f,0,1,0,2,0,0,-1,8.75f};
        assert(ao_roof_clip(roof,view,proj,-.787f,clip,&inv_w));
        assert(clip[0]==-2&&clip[6]==2&&clip[3]==31.25f&&clip[7]==-17.5f&&clip[15]==1);
        const float level[16]={1,0,0,-4,0,1,0,-1.8f,0,0,1,-2,0,0,0,1};
        assert(ao_roof_clip(roof,level,proj,-.787f,clip,&inv_w)&&inv_w==0);
        assert(clip[0]==-1&&clip[6]==-1&&clip[3]==11.625f&&clip[7]==6.75f);
        assert(clip[15]>0&&clip[15]<.001f);
        assert(ao_roof_clip(roof,level,proj,1.9f,clip,&inv_w)&&clip[15]<0);
        float bad[12]={0};
        assert(!ao_roof_clip(bad,view,proj,-.787f,clip,&inv_w));
        assert(ao_fog_rays(view,proj,&rays)&&fabsf(rays.eye[1]-3)<1e-6f);
        assert(ao_fog_ray_excluded(&rays,bounds,2.1f,-.25f,0,0));
        // Intersection inside the native 1m near plane is still excluded.
        rays.eye[1]=2.2f;assert(ao_fog_ray_excluded(&rays,bounds,2.1f,-.25f,0,0));
        rays.eye[1]=2.1f;assert(ao_fog_ray_excluded(&rays,bounds,2.1f,-.25f,0,0));
        rays.eye[1]=1.8f;assert(ao_fog_ray_excluded(&rays,bounds,2.1f,-.25f,0,0));
        rays.eye[0]=9;assert(!ao_fog_ray_excluded(&rays,bounds,2.1f,-.25f,0,0));
        rays.eye[1]=3;assert(!ao_fog_ray_excluded(&rays,bounds,2.1f,-.25f,0,0));
        rays.eye[0]=0;rays.forward[1]=1;assert(!ao_fog_ray_excluded(&rays,bounds,2.1f,-.25f,0,0));
    }
    assert(ao_precision_format(0x822a,true,false)==0x822e);
    assert(ao_precision_format(0x822e,false,true)==0x822a);
    assert(ao_precision_format(0x822e,false,false)==0x822e);
    assert(ao_precision_format(0x8229,true,false)==0x8229);
    assert(near(rts_pitch(3),-75));assert(near(rts_pitch(9),-75));assert(near(rts_pitch(12),-75));assert(near(rts_pitch(15),-75));assert(near(rts_pitch(180),-85));
    assert(rts_pitch(60)<rts_pitch(30)&&rts_pitch(120)<rts_pitch(60));
    assert(near(rts_pitch(300),-85));
    assert(rts_clamp_zoom(-1)==3&&rts_clamp_zoom(1)==3&&rts_clamp_zoom(999)==240);
    assert(rts_wheel_zoom(3,10)==3&&rts_wheel_zoom(3,-1)>3);
    assert(near(rts_wheel_zoom(30,1),25.5f));
    // Adaptive depth range: normal overhead AO retains native near; near is
    // reduced only below stock height; repair reversed native ranges.
    {
        float small[6]={-20,20,-30,20,110,30};
        float large[6]={-300,20,-400,300,110,400};
        float e[3]={0,46,0},n=37.0438f,f=110;
        assert(rts_adaptive_clip(e,-90,45,20,small,&n,&f));
        assert(near(n,37.0438f)&&f>=hypotf(40,60)+4*46);
        float stable_n=n,stable_f=f;
        assert(rts_adaptive_clip(e,-90,45,20,small,&n,&f));
        assert(n==stable_n&&f==stable_f); // render-entry refresh is idempotent
        e[1]=10;n=37.0438f;f=110;
        assert(rts_adaptive_clip(e,-90,45,20,small,&n,&f)&&near(n,5));
        e[1]=3;n=37;f=110;
        assert(rts_adaptive_clip(e,-90,45,20,small,&n,&f)&&near(n,1.5f));
        rts_pose_tilt(0,0,45,145,-25,e);n=100;f=110;
        assert(rts_adaptive_clip(e,-25,45,20,large,&n,&f));
        assert(n==100&&f>=1000+4*e[1]&&f>145);
        float large_far=f;n=100;f=110;
        assert(rts_adaptive_clip(e,-25,45,20,small,&n,&f)&&f<large_far);
        e[0]=2000;e[2]=0;n=37;f=110;
        assert(rts_adaptive_clip(e,-25,45,20,large,&n,&f)&&f>2300);
        n=37;f=5000;
        assert(rts_adaptive_clip(e,-25,45,20,large,&n,&f)&&f==5000);
        e[0]=0;e[2]=0;n=37;f=110;
        assert(rts_adaptive_clip(e,-25,45,20,NULL,&n,&f)&&f>=500+4*e[1]);
        float bad[6]={NAN,0,0,0,0,0};n=37;f=110;
        assert(rts_adaptive_clip(e,-25,45,20,bad,&n,&f)&&f>=500+4*e[1]);
        e[1]=180;n=170;f=110;
        assert(rts_adaptive_clip(e,-90,45,20,small,&n,&f)&&n==170&&f>180);
        e[1]=10;n=3;f=110;
        assert(rts_adaptive_clip(e,-25,45,20,small,&n,&f)&&n==3);
        e[1]=3;n=3;f=110;
        assert(rts_adaptive_clip(e,-25,45,20,small,&n,&f)&&near(n,1.5f));
        n=37;f=10;
        assert(rts_adaptive_clip(e,0,20,20,small,&n,&f)&&near(n,1.5f)&&f>37);
        e[1]=0;n=37;f=10;
        assert(rts_adaptive_clip(e,30,20,20,small,&n,&f)&&near(n,.1f)&&f>37);
        assert(!rts_adaptive_clip(e,31,20,20,small,&n,&f));
        n=0;f=110;assert(!rts_adaptive_clip(e,-25,45,20,large,&n,&f)&&n==0&&f==110);
    }
    // Shadow fit: intersect the entire map volume, stretch toward the sun,
    // and quantize upward; culling widens only temporarily.
    {
        float view[16]={1,0,0,0,0,0,1,0,0,1,0,0,0,0,0,1};
        RtsShadowMap map={100,100,0,10};RtsShadowRect base,stretched;
        RtsVec e={0,40,0};
        assert(rts_shadow_rect(view,e,45,1.0f,map,(RtsVec){0,-1,0},&base));
        assert(base.min_x<0&&base.max_x>0&&base.max_x<100&&base.max_z<100);
        assert(rts_shadow_rect(view,e,45,1.0f,map,(RtsVec){-1,-1,0},&stretched));
        assert(stretched.max_x>base.max_x&&near(stretched.min_x,base.min_x));
        e.x=1000;assert(!rts_shadow_rect(view,e,45,1.0f,map,(RtsVec){0,-1,0},&base));
        assert(rts_shadow_quantize(11)>=11&&rts_shadow_quantize(11)<14);
        assert(rts_cull_fov(45)>45&&rts_cull_fov(115)<=120);
        // Diagnostics are opt-in and independent: full-map coverage works even
        // where the normal view fit failed, and culling retains normal default.
        RtsShadowRect full;
        assert(rts_shadow_full_rect(map,&full));
        assert(full.min_x==-101&&full.max_x==101&&full.min_z==-101&&full.max_z==101);
        assert(!rts_shadow_full_rect((RtsShadowMap){0,100,0,10},&full));
        assert(!rts_shadow_full_rect((RtsShadowMap){100,100,10,0},&full));
        assert(near(rts_cull_diagnostic_fov(45,false),rts_cull_fov(45)));
        assert(rts_cull_diagnostic_fov(45,true)==120);
        // A view wholly outside the map uses the conservative stand-in,
        // never the original native camera solely because the fit is empty.
        assert(rts_shadow_choose_rect(view,e,45,1,map,(RtsVec){0,-1,0},false,&base)==RTS_SHADOW_FULL_FALLBACK);
        assert(near(base.min_x,full.min_x)&&near(base.max_z,full.max_z));
        assert(rts_shadow_choose_rect(view,e,45,1,map,(RtsVec){0,-1,0},true,&base)==RTS_SHADOW_FULL_OVERRIDE);
        assert(rts_shadow_choose_rect(view,e,45,1,(RtsShadowMap){100,100,10,0},
            (RtsVec){0,-1,0},false,&base)==RTS_SHADOW_NONE);
    }
    {
        // Reconstruct the 1.0.35-dev capture: eye below map top, just
        // outside the west boundary. The original top/bottom-only fit
        // returned false. Side faces must make the adaptive path succeed.
        float y=-69.650f*0.017453292519943295f,p=-36.250f*0.017453292519943295f;
        float sy=sinf(y),cy=cosf(y),sp=sinf(p),cp=cosf(p);
        float view[16]={cy,0,-sy,0,sp*sy,cp,sp*cy,0,cp*sy,-sp,cp*cy,0,0,0,0,1};
        RtsVec e={-12.7817f,2.8885f,-2.6481f},sun={-.78617f,-.61233f,.08360f};
        RtsShadowMap map={12,6,-30.3886f,7.3f};
        RtsShadowRect fit,vertical;
        float aspect=3840.0f/2161;
        assert(rts_shadow_choose_rect(view,e,20,aspect,map,sun,false,&fit)==RTS_SHADOW_ADAPTIVE);
        assert(rts_shadow_rect(view,e,20,aspect,map,(RtsVec){0,-1,0},&vertical));
        float distance=-e.y/sp;
        float gx=e.x-cp*sy*distance,gz=e.z-cp*cy*distance;
        assert(vertical.min_x<gx&&vertical.max_x>gx&&vertical.min_z<gz&&vertical.max_z>gz);
        assert(fit.min_x<=vertical.min_x&&fit.max_x>=vertical.max_x&&
               fit.min_z<=vertical.min_z&&fit.max_z>=vertical.max_z);
        assert(fit.min_x>=-13.001f&&fit.max_x<=13.001f&&fit.min_z>=-7.001f&&fit.max_z<=7.001f);
        // Very close view within a large map: remain adaptive, not full-map.
        e=(RtsVec){0,3,0};map=(RtsShadowMap){100,100,0,10};
        assert(rts_shadow_choose_rect(view,e,20,aspect,map,sun,false,&fit)==RTS_SHADOW_ADAPTIVE);
        assert(fit.min_x>-50&&fit.max_x<50&&fit.min_z>-50&&fit.max_z<50);
    }
    {
        // A narrow pyramid inside a tall map reaches only its far side.
        // Its near-cap corners must contribute to the footprint as well.
        float view[16]={0,0,1,0,0,1,0,0,1,0,0,0,0,0,0,1};
        RtsShadowRect fit;
        assert(rts_shadow_rect(view,(RtsVec){0,0,0},20,1,(RtsShadowMap){100,100,-100,100},
            (RtsVec){0,-1,0},&fit));
        // +X is the back axis here. Visible points are on the -X side.
        assert(near(fit.min_x,-101)&&near(fit.max_x,.99f));
        assert(fit.min_z<0&&fit.max_z>0&&fit.max_z<25);
        float upward[16]={1,0,0,0,0,.8660254f,.5f,0,0,-.5f,.8660254f,0,0,0,0,1};
        assert(rts_shadow_rect(upward,(RtsVec){0,0,0},20,1,(RtsShadowMap){100,100,-100,100},
            (RtsVec){0,-1,0},&fit));
        assert(fit.min_z < -99&&fit.max_z<2);
    }
    float eye[3];rts_pose(10,20,90,60,eye);
    assert(near(sqrtf((eye[0]-10)*(eye[0]-10)+eye[1]*eye[1]+(eye[2]-20)*(eye[2]-20)),60));
    assert(near(eye[2],20));
    // Screen center must hit the same anchor at every zoom and heading.
    for(int yaw=-180;yaw<=180;yaw+=45)for(int zoom=3;zoom<=300;zoom+=3){
        float hit[2];assert(rts_ground_hit(10,20,(float)yaw,(float)zoom,1920,1080,960,540,hit));
        assert(near(hit[0],10)&&near(hit[1],20));
    }
    // Ground panning changes X/Z, never camera height at a fixed zoom.
    float x=10,z=20,old_height=eye[1];rts_pan(&x,&z,90,1,0,5);
    assert(near(x,5)&&near(z,20));rts_pose(x,z,90,60,eye);assert(near(eye[1],old_height));
    x=z=0;rts_pan(&x,&z,0,1,1,10);assert(near(sqrtf(x*x+z*z),10));
    // Stock edge impulses use positive X for right, negative Z for forward.
    assert(rts_edge_axis(0)==0&&rts_edge_axis(NAN)==0&&rts_edge_axis(INFINITY)==0);
    assert(rts_edge_axis(.01f)==1&&rts_edge_axis(-4)==-1);
    assert(rts_edge_forward(-.01f)==1&&rts_edge_forward(4)==-1&&rts_edge_forward(0)==0&&rts_edge_forward(NAN)==0);
    assert(rts_pan_axis(1,1)==1&&rts_pan_axis(-1,-1)==-1&&rts_pan_axis(1,-1)==0);
    for(int angle=-180;angle<=180;angle+=45){
        float edge_x=0,edge_z=0,key_x=0,key_z=0;
        rts_pan(&edge_x,&edge_z,(float)angle,rts_edge_forward(-2.5f),rts_edge_axis(.5f),10);
        rts_pan(&key_x,&key_z,(float)angle,1,1,10);
        assert(near(edge_x,key_x)&&near(edge_z,key_z)&&near(hypotf(edge_x,edge_z),10));
        edge_x=edge_z=key_x=key_z=0;
        rts_pan(&edge_x,&edge_z,(float)angle,rts_edge_forward(.1f),rts_edge_axis(-1),10);
        rts_pan(&key_x,&key_z,(float)angle,-1,-1,10);
        assert(near(edge_x,key_x)&&near(edge_z,key_z));
    }
    // Grab-drag a ground point: after moving the anchor, the same world point
    // should lie under the moved cursor, including at a nonzero camera yaw.
    float held[2],moved[2],again[2];x=10;z=20;
    assert(rts_ground_hit(x,z,75,65,1920,1080,700,500,held));
    assert(rts_ground_hit(x,z,75,65,1920,1080,900,600,moved));
    x+=held[0]-moved[0];z+=held[1]-moved[1];
    assert(rts_ground_hit(x,z,75,65,1920,1080,900,600,again));
    assert(near(held[0],again[0])&&near(held[1],again[1]));
    float low=100,high=100;
    for(int i=0;i<15;++i)low=rts_ease(low,20,1.0f/30);
    for(int i=0;i<60;++i)high=rts_ease(high,20,1.0f/120);
    assert(near(low,high));assert(rts_ease_yaw(170,-170,0.02f)>170);
    float replay30=0,replay120=0,replay_v30=0,replay_v120=0;
    for(int i=0;i<15;++i)replay30=rts_replay_ease(replay30,20,&replay_v30,1.0f/30);
    for(int i=0;i<60;++i)replay120=rts_replay_ease(replay120,20,&replay_v120,1.0f/120);
    assert(near(replay30,replay120)&&near(replay_v30,replay_v120));
    assert(replay30>0&&replay30<low);
    float yaw_velocity=0;
    assert(rts_replay_ease_yaw(170,-170,&yaw_velocity,0.02f)>170&&yaw_velocity>0);
    assert(!rts_ground_hit(0,0,0,60,0,1080,0,0,held));
    // Manual pitch shares the same center/ray model used by ground dragging.
    for(int heading=-180;heading<=180;heading+=45)for(int angle=-85;angle<=-25;angle+=15){
        assert(rts_ground_hit_tilt(10,20,(float)heading,60,(float)angle,1920,1080,960,540,held));
        assert(near(held[0],10)&&near(held[1],20));
    }
    float ya=0,yb=0,ta=0,tb=0;
    for(int i=0;i<10;++i)rts_drag_target(&ya,&ta,60,1,1,5);
    rts_drag_target(&yb,&tb,60,10,10,5);
    assert(near(ya,yb)&&near(ta,tb));
    assert(near(ya,-3.5f)&&near(ta,-2.5f));
    assert(rts_clamp_pitch(-100,5)==-90&&rts_clamp_pitch(10,5)==5);
    float heading=0;for(int i=0;i<8;++i)heading=rts_wrap(heading+45);
    assert(near(heading,0));
    assert(near(rts_wrap(170+45),-145));
    // Acceleration and release travel must agree across frame rates.
    float v30=0,v120=0,d30=0,d120=0;
    for(int i=0;i<15;++i)d30+=rts_pan_step(&v30,20,1.0f/30);
    for(int i=0;i<60;++i)d120+=rts_pan_step(&v120,20,1.0f/120);
    assert(near(v30,v120)&&near(d30,d120));
    assert(v30>19&&v30<20&&d30>0&&d30<10);
    for(int i=0;i<30;++i)d30+=rts_pan_step(&v30,0,1.0f/30);
    for(int i=0;i<120;++i)d120+=rts_pan_step(&v120,0,1.0f/120);
    assert(near(v30,0)&&near(v120,0)&&near(d30,d120)&&near(d30,10));
    float reversing=20;rts_pan_step(&reversing,-20,0.05f);
    assert(reversing<20&&reversing>-20);
    assert(rts_pan_step(&reversing,0,0)==0);
    float responsive=0;rts_pan_step(&responsive,20,0.14f);
    assert(responsive>19&&responsive<20);
    rts_pan_step(&responsive,0,0.14f);assert(responsive<1);
    // Native-to-RTS handoff must reconstruct the same eye, anchor and pitch,
    // including exact overhead views and native distances outside our zoom range.
    for(int angle=-90;angle<=-30;angle+=15)for(int heading=-180;heading<180;heading+=45){
        float native_eye[3],back[3],ax,az,adopted_yaw,distance,adopted_pitch,reconstructed[3];
        rts_pose_tilt(10,20,(float)heading,200,(float)angle,native_eye);
        back[0]=(native_eye[0]-10)/200;back[1]=native_eye[1]/200;back[2]=(native_eye[2]-20)/200;
        assert(rts_adopt_pose(native_eye,back,(float)heading,&ax,&az,&adopted_yaw,&distance,&adopted_pitch));
        assert(near(ax,10)&&near(az,20)&&near(distance,200)&&near(adopted_pitch,(float)angle));
        rts_pose_tilt(ax,az,adopted_yaw,distance,adopted_pitch,reconstructed);
        for(int axis=0;axis<3;++axis)assert(near(native_eye[axis],reconstructed[axis]));
        float offset=adopted_pitch-rts_pitch(distance);
        assert(near(rts_clamp_pitch(rts_pitch(distance)+offset,5),adopted_pitch));
    }
    // Picking uses the inherited native lens, including away from screen center.
    float narrow[2],wide[2];
    assert(rts_ground_hit_lens(10,20,0,40,-90,20,1920,1080,1200,540,narrow));
    assert(rts_ground_hit_lens(10,20,0,40,-90,45,1920,1080,1200,540,wide));
    float expected_x=40*tanf(20*0.008726646259971648f)*(2*1200.0f/1920-1)*1920/1080;
    assert(near(narrow[0]-10,expected_x)&&near(narrow[1],20));
    assert(wide[0]>narrow[0]);
    float bad_eye[3]={0,0,0},bad_back[3]={0,0,1},ax,az,ay,ad,ap;
    assert(!rts_adopt_pose(bad_eye,bad_back,0,&ax,&az,&ay,&ad,&ap));
    assert(!rts_ground_hit_lens(0,0,0,40,-90,NAN,1920,1080,960,540,narrow));
    assert(rts_ground_hit_with_height(0,0,0,40,5,45,1920,1080,960,400,2,2,true,narrow));
    assert(rts_ground_hit_with_height(0,0,0,40,5,45,1920,1080,960,680,2,2,true,wide));
    assert(!near(narrow[1],wide[1]));
    float raised_eye[3];
    rts_raised_pose(0,0,0,40,-30,2,2,raised_eye);
    assert(near(raised_eye[1],22));
    rts_raised_pose(0,0,0,40,0,2,0,raised_eye);
    assert(near(raised_eye[1],2));
    rts_raised_pose(0,0,0,40,5,2,2,raised_eye);
    assert(near(raised_eye[1],2));
    assert(rts_ground_hit_with_height(0,0,0,0,0,45,1920,1080,960,540,0,0,true,narrow));
    // Extend a turn halfway through, crossing the yaw wrap boundary.
    float incoming;
    float first=rts_turn_travel(45,0.75f,0,0.5f,&incoming);
    float delta=90-first, speed;
    assert(near(rts_turn_travel(delta,0.9f,incoming,0,&speed),0));
    assert(near(speed,incoming));
    float last=0;
    for(int frame=1;frame<=100;++frame){
        float travel=rts_turn_travel(delta,0.9f,incoming,frame/100.0f,&speed);
        assert(travel>=last&&speed>=0);
        last=travel;
    }
    assert(near(rts_wrap(170+first+last),-100)&&near(speed,0));
    // Both profiles retain their single-press timing and use the same
    // continuous, 2.5x single-turn peak speed on same-direction extensions.
    const float bases[2][2]={{0.75f,0.45f},{2.1f,1.4f}};
    for(int replay=0;replay<2;++replay)for(int quick=0;quick<2;++quick){
        float base=bases[replay][quick];
        assert(near(rts_key_turn_duration(45,0,replay,quick,false),base));
        assert(near(rts_key_turn_duration(-45,0,replay,quick,false),base));
        for(int direction=-1;direction<=1;direction+=2){
            float prefix=rts_turn_travel(direction*45,base,0,0.5f,&incoming);
            float distance=direction*90-prefix;
            float duration=rts_key_turn_duration(distance,incoming,replay,quick,true);
            assert(duration<rts_key_turn_duration(distance,incoming,replay,quick,false));
            assert(near(rts_turn_travel(distance,duration,incoming,0,&speed),0)&&near(speed,incoming));
            float peak=0,last=0;
            for(int frame=0;frame<=1000;++frame){
                float travel=rts_turn_travel(distance,duration,incoming,frame/1000.0f,&speed);
                assert(direction*speed>=0&&direction*(travel-last)>=-0.003f);
                last=travel;peak=fmaxf(peak,fabsf(speed));
            }
            assert(near(peak,2.5f*1.875f*45/base)&&near(speed,0)&&near(prefix+last,direction*90));
            assert(near(rts_key_turn_duration(-direction*45,incoming,replay,quick,false),base));
        }
    }
    return 0;
}
