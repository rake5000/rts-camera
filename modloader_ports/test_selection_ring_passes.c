#undef NDEBUG
// Mock only the GL queries used by the fog draw hook; no real GL context
// or framebuffer is required for this regression.
#include <windows.h>
#include <GL/gl.h>
#include <stdint.h>
static GLint test_fog_fb;
static GLenum test_fog_depth=GL_GEQUAL;
static HGLRC test_fog_context(void){return (HGLRC)(uintptr_t)1;}
static GLboolean test_fog_enabled(GLenum cap){
 return cap==GL_DEPTH_TEST||cap==GL_STENCIL_TEST||cap==GL_BLEND;
}
static void test_fog_get_int(GLenum name,GLint *out){
 switch(name){
 case 0x8ca6:*out=test_fog_fb;break;
 case GL_DEPTH_FUNC:*out=(GLint)test_fog_depth;break;
 case GL_STENCIL_FUNC:*out=GL_EQUAL;break;
 case GL_STENCIL_REF:*out=0;break;
 case GL_STENCIL_VALUE_MASK:*out=0xf;break;
 case GL_BLEND_SRC:*out=GL_DST_COLOR;break;
 case GL_BLEND_DST:*out=GL_SRC_COLOR;break;
 default:*out=0;break;
 }
}
static void test_fog_get_bool(GLenum name,GLboolean *out){(void)name;*out=GL_FALSE;}
#define wglGetCurrentContext test_fog_context
#define glIsEnabled test_fog_enabled
#define glGetIntegerv test_fog_get_int
#define glGetBooleanv test_fog_get_bool
#include "rts_camera.c"
#undef wglGetCurrentContext
#undef glIsEnabled
#undef glGetIntegerv
#undef glGetBooleanv
#include <assert.h>
#include <stdlib.h>
static void quiet(const char *format,...){(void)format;}
static const void *marker_test_texture(const void *manager,unsigned slot){
 return slot>=1&&slot<=3?(const unsigned char *)manager+(slot-1)*608:NULL;
}
static void fake_projection(void *camera,float w,float h,float fov,float n,float f){
 (void)w;(void)h;
 memcpy((unsigned char*)camera+fov_offset,&fov,4);
 memcpy((unsigned char*)camera+near_plane_offset,&n,4);
 memcpy((unsigned char*)camera+far_plane_offset,&f,4);
}
int main(void){
 // Only the final multiplicative fog draw inside an owned TOC volume
 // qualifies; the two stencil-construction draws must remain untouched.
 assert(fog_fix_target(true,0x147bae,0,6));
 assert(!fog_fix_target(false,0x147bae,0,6));
 assert(!fog_fix_target(true,0x147229,0,6));
 assert(!fog_fix_target(true,0x1472b8,0,6));
 assert(!fog_fix_target(true,0x147bae,1,6));
 assert(!fog_fix_target(true,0x147bae,0,3));
 assert(fog_fix_target_116(true,0x160442,1));
 assert(!fog_fix_target_116(false,0x160442,1));
 assert(!fog_fix_target_116(true,0x160442,0));
 assert(!fog_fix_target_116(true,0x15ab6e,1));
 assert(!fog_fix_target_116(true,0x1c5120,1));
 assert(!fog_fix_target_116(true,0x147bae,1));
 assert(fog_fix_state_matches(true,false,true,true,GL_GEQUAL,GL_EQUAL,0,0xf,GL_DST_COLOR,GL_SRC_COLOR));
 assert(!fog_fix_state_matches(false,false,true,true,GL_GEQUAL,GL_EQUAL,0,0xf,GL_DST_COLOR,GL_SRC_COLOR));
 assert(!fog_fix_state_matches(true,true,true,true,GL_GEQUAL,GL_EQUAL,0,0xf,GL_DST_COLOR,GL_SRC_COLOR));
 assert(!fog_fix_state_matches(true,false,false,true,GL_GEQUAL,GL_EQUAL,0,0xf,GL_DST_COLOR,GL_SRC_COLOR));
 assert(!fog_fix_state_matches(true,false,true,true,GL_GEQUAL,GL_EQUAL,1,0xf,GL_DST_COLOR,GL_SRC_COLOR));
 assert(!fog_fix_state_matches(true,false,true,true,GL_LESS,GL_EQUAL,0,0xf,GL_DST_COLOR,GL_SRC_COLOR));
 assert(!fog_fix_state_matches(true,false,true,true,GL_GEQUAL,GL_EQUAL,0,0xf,GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA));
 // World plane fit in row-vector GLSL convention: camera at Y=10,
 // looking straight down, horizontal/vertical tangents 1/.5.
 {
  float v[16]={1,0,0,0, 0,0,1,0, 0,1,0,-10, 0,0,0,1};
  float p[16]={1,0,0,0, 0,2,0,0, 0,0,-101.f/99,-200.f/99, 0,0,-1,0};
  FogCoverage fit;
  assert(fog_fit_plane(v,p,0,2,2,&fit));
  assert(fit.min_x<=-10&&fit.max_x>=10&&fit.min_z<=-5&&fit.max_z>=5&&!fit.far_depth);
  assert(fog_fit_plane(v,p,0,20,20,&fit)&&fit.min_x==-20&&fit.max_x==20);
  assert(fog_fit_plane(v,p,-200,2,2,&fit)&&fit.far_depth);
  float far_p[16];fog_far_depth_projection(p,far_p);
  for(int i=0;i<4;i++)assert(far_p[i]==p[i]&&far_p[4+i]==p[4+i]&&far_p[12+i]==p[12+i]&&far_p[8+i]==p[12+i]*.99999f);
  // Rotated 90 degrees around Y, tilted 30 degrees from overhead.
  float c=.8660254f,s=.5f;
  float tilted[16]={0,0,1,0, c,-s,0,10*s, s,c,0,-10*c, 0,0,0,1};
  assert(fog_fit_plane(tilted,p,0,2,2,&fit));
  assert(fit.min_x < -10&&fit.max_x>=2&&fit.min_z < -10&&fit.max_z>10&&!fit.far_depth);
  // A near-horizontal view has an upward corner ray: keep native quad.
  c=.3122499f;s=.95f;
  float shallow[16]={0,0,1,0, c,-s,0,10*s, s,c,0,-10*c, 0,0,0,1};
  assert(!fog_fit_plane(shallow,p,0,2,2,&fit));
  memset(v,0,sizeof v);assert(!fog_fit_plane(v,p,0,2,2,&fit));
  unsigned char quad[96]={0};
  for(int i=0;i<4;i++){float pos[3]={(i==0||i==3)?-10:10,-1,i<2?20:-20};memcpy(quad+i*24,pos,12);}
  assert(fog_quad_positions(quad,-1,10,20));
  assert(!fog_quad_positions(quad,-2,10,20));
 }
 unsigned char *world=calloc(1,0x1400000),renderer[4096]={0},object[256]={0};assert(world);image=(uintptr_t)world;
 uint32_t ids[3]={40,41,42};
 static DK2ML_API fake;fake.Log=quiet;api=&fake;active=enabled=true;
 // Exercise the real pre/post transaction with default and non-default
 // scene framebuffer IDs. Geometry, draw state and caller stay identical.
 {
  unsigned char scene[0x640]={0},quad[96],original[96],desc[104]={0};
  memset(quad,0xa5,sizeof quad);
  int size[2]={4,4};
  float v[16]={1,0,0,0, 0,0,1,0, 0,1,0,-10, 0,0,0,1};
  float p[16]={1,0,0,0, 0,2,0,0, 0,0,-101.f/99,-200.f/99, 0,0,-1,0};
  memcpy(scene+0x230,size,sizeof size);
  memcpy(scene+0x558,v,sizeof v);memcpy(scene+0x5dc,p,sizeof p);
  for(int i=0;i<4;i++){float pos[3]={(i==0||i==3)?-2:2,0,i<2?2:-2};memcpy(quad+i*24,pos,12);}
  memcpy(original,quad,sizeof quad);
  uintptr_t pos=(uintptr_t)quad;
  uint32_t count=3,type=6,components=3,stride=24;
  memcpy(desc,&count,4);memcpy(desc+8,&pos,8);memcpy(desc+20,&type,4);
  memcpy(desc+24,&components,4);memcpy(desc+32,&stride,4);
  uint64_t stack[6]={image+0x147bae,0,0,0,0,6};
  DK2ML_Regs draw={0};draw.stack=stack;draw.r8=(uintptr_t)desc;
  fog_coverage_ready=true;fog_coverage_renderer=(uintptr_t)scene;
  GLint targets[]={0,7,23};
  for(unsigned profile=0;profile<2;profile++){
   camera_116=profile==1;
   stack[0]=image+(camera_116?0x160442:0x147bae);
   draw.rcx=camera_116?pos:0;
   draw.r8=camera_116?0:(uintptr_t)desc;
   for(unsigned i=0;i<sizeof targets/sizeof targets[0];i++){
   test_fog_fb=targets[i];
   assert(fog_coverage_pre(&draw,NULL)==DK2ML_CALL_ORIGINAL);
   assert(draw.scratch[0]==pos&&fog_coverage_save.vertices==pos);
   float corner[3];memcpy(corner,quad,sizeof corner);
   assert(corner[0]<=-10&&corner[1]==0&&corner[2]>=5);
   for(int j=0;j<4;j++)assert(!memcmp(quad+j*24+12,original+j*24+12,12));
   fog_coverage_post(&draw,NULL);
   assert(!memcmp(quad,original,sizeof quad)&&!fog_coverage_save.vertices);
   }
  test_fog_depth=GL_LESS;
  assert(fog_coverage_pre(&draw,NULL)==DK2ML_CALL_ORIGINAL&&!draw.scratch[0]);
  assert(!memcmp(quad,original,sizeof quad));
  test_fog_depth=GL_GEQUAL;test_fog_fb=0;
  fog_coverage_renderer=0;
  assert(fog_coverage_pre(&draw,NULL)==DK2ML_CALL_ORIGINAL&&!draw.scratch[0]);
  fog_coverage_renderer=(uintptr_t)scene;
  stack[0]=image+(camera_116?0x15ab6e:0x147229);
  assert(fog_coverage_pre(&draw,NULL)==DK2ML_CALL_ORIGINAL&&!draw.scratch[0]);
  assert(!memcmp(quad,original,sizeof quad));
  }
  camera_116=false;fog_coverage_renderer=0;
  fog_coverage_ready=false;fog_coverage_reported=false;fog_coverage_fallback_reported=false;
 }
 render_origin_offset=24;render_quad_offset=92;render_dirty_offset=16;
 float anchor[3]={3,.05f,7};memcpy(object+24,anchor,12);
 for(unsigned variant=112;variant<=116;++variant){
  // 115 is the historical B fixture index; 116 is the game 116 fixture.
  camera_113=variant>=113;camera_114=variant==114||variant==115;camera_114b=variant==115;camera_116=variant==116;
  fixed_ring_size=true;
  uintptr_t renderer_slot=camera_116?0x110edd0:camera_114b?0x1039c50:camera_114?0x105d3f0:camera_113?0x105d3e0:0xff0e98;
  uintptr_t endpoint=camera_116?0x1118e18:camera_114b?0x1044a08:camera_114?0x1067438:camera_113?0x1067418:0x1378d48;
  *(uintptr_t*)(world+renderer_slot)=(uintptr_t)renderer;
  memcpy(renderer+((camera_114||camera_116)?0x88c:camera_113?0x888:0x840),ids,sizeof ids);
  *(uint32_t*)(world+endpoint)=0;
  // Exercise the actual pre/post render hook for all three native ring textures.
  for(int state=0;state<3;++state)for(int width=1;width<=12;++width){
   *(uint32_t*)(object+8)=ids[state];unsigned char *quad=object+92;
   for(int i=0;i<4;++i){float v[3]={anchor[0]+((i==0||i==3)?-.5f:.5f)*width,anchor[1],anchor[2]+(i<2?-.5f:.5f)*width};memcpy(quad+i*24,v,12);memset(quad+i*24+12,0xa7,12);}
   DK2ML_Regs regs={0};regs.rcx=(uintptr_t)object;
   assert(letter_quad_pre(&regs,NULL)==DK2ML_CALL_ORIGINAL);assert(regs.scratch[2]==1&&object[16]==1);
   letter_quad_post(&regs,NULL);float a[3],b[3];memcpy(a,quad,12);memcpy(b,quad+24,12);
   assert(fabsf(fixed_ring_edge(a,b)-WORLD_SELECTION_DIAMETER)<.0001f);
   for(int i=0;i<4;++i){float v[3];memcpy(v,quad+i*24,12);assert(v[1]==anchor[1]);for(int j=12;j<24;++j)assert(quad[i*24+j]==0xa7);}
  }
  *(uint32_t*)(object+8)=99;assert(!ring_texture_kind((uintptr_t)object));
  *(uint32_t*)(world+endpoint)=99;assert(ring_texture_kind((uintptr_t)object)==2);
  *(uint32_t*)(object+8)=ids[0];fixed_ring_size=false;DK2ML_Regs off={0};off.rcx=(uintptr_t)object;letter_quad_pre(&off,NULL);assert(!off.scratch[2]);
 }
 camera_113=camera_114=camera_114b=camera_116=false;
 puts("PASS: actual ring classifier and render hooks fix unselected/selected/highlight textures at multiple native scales; preserve anchor, UV/color, endpoint and disabled behavior");
 // The editor can share the running state and map with normal gameplay.
 unsigned char *client=calloc(1,0x108000);assert(client);
 editor_slot=image+0x7e5ee0;
 *(uintptr_t*)(world+0xff0ea8)=(uintptr_t)client;
 *(uint32_t*)(client+0x7e208)=8;
 *(uintptr_t*)(client+0x28)=123;
 uintptr_t current=0,map=0;
 assert(context(&current,&map)&&current==(uintptr_t)client&&map==123);
 *(uintptr_t*)editor_slot=1;
 assert(!context(&current,&map));
 active=drag_settling=contact_pan=swallowed_middle=swallowed['Q']=true;
 DK2ML_Regs editor_message={0};
 assert(window_pre(&editor_message,NULL)==DK2ML_CALL_ORIGINAL);
 assert(!active&&!drag_settling&&!contact_pan&&!swallowed_middle&&!swallowed['Q']);
 *(uintptr_t*)editor_slot=0;
 assert(context(&current,&map));
 // The locked view and return retain the same map anchor and camera owner.
 assert(camera_toggle_key==VK_CAPITAL);
 active=true;owner=(uintptr_t)client;map_owner=123;
 // The native RenderSceneUI path draws these meshes individually.
 {
  unsigned char objects[3][176]={0},templates[3][608]={0},originals[3][176];
  strcpy((char*)templates[0],"data/models/fx/token_diamond.khm");
  strcpy((char*)templates[0]+196,"data/textures/gui_ingame/token_reinforcements_enemy.dds");
  strcpy((char*)templates[1],"data/models/fx/token_diamond_outline.khm");
  strcpy((char*)templates[1]+196,"data/textures/gui_ingame/zone_objective.dds");
  strcpy((char*)templates[2],"data/models/fx/token_diamond.khm");
  strcpy((char*)templates[2]+196,"data/textures/gui_ingame/other_icon.dds");
  float tr[12]={2,0,0,17,0,1.5f,0,2.006f,0,0,3,23};
  for(unsigned i=0;i<3;++i){
   memset(objects[i],0xa7,sizeof objects[i]);
   uintptr_t source=(uintptr_t)templates[i];
   memcpy(objects[i]+160,&source,8);memcpy(objects[i]+56,tr,sizeof tr);
  }
  memcpy(originals,objects,sizeof objects);
  marker_template_offset=160;marker_model_offset=0;marker_diffuse_offset=196;
  marker_transform_offset=56;marker_camera_offset=256;marker_view_offset=48;
  marker_get_texture=NULL;
  // Generated UI objects without a source template still expose the mesh
  // index count and the texture actually submitted to the shader.
  {
   unsigned char geometry[3][288]={0},textures[3][608]={0},fallback[3][176]={0};
   uintptr_t manager=(uintptr_t)textures;
   strcpy((char*)textures[0]+88,"data/textures/gui_ingame/token_reinforcements_enemy.dds");
   strcpy((char*)textures[1]+88,"data/textures/gui_ingame/zone_objective.dds");
   strcpy((char*)textures[2]+88,"data/textures/gui_ingame/unrelated.dds");
   marker_texture_manager_slot=(uintptr_t)&manager;marker_get_texture=marker_test_texture;
   marker_texture_offset=40;marker_geometry_offset=0;marker_element_offset=284;marker_texture_name_offset=88;
   for(unsigned i=0;i<3;i++){
    uintptr_t mesh=(uintptr_t)geometry[i];uint32_t slot=i+1,count=i==0?6:24;
    memcpy(fallback[i],&mesh,8);memcpy(fallback[i]+40,&slot,4);memcpy(geometry[i]+284,&count,4);
   }
   assert(marker_object_kind((uintptr_t)fallback[0])==1);
   assert(marker_object_kind((uintptr_t)fallback[1])==2);
   assert(marker_object_kind((uintptr_t)fallback[2])==0);
   uint32_t wrong=12;memcpy(geometry[1]+284,&wrong,4);
   assert(marker_object_kind((uintptr_t)fallback[1])==0);
   marker_get_texture=NULL;marker_texture_manager_slot=0;
  }
  for(int heading=45;heading<360;heading+=45){
   float a=heading*0.017453292519943295f;
   float view[16]={cosf(a),0,-sinf(a),0};
   memcpy(renderer+marker_camera_offset+marker_view_offset,view,sizeof view);
   for(unsigned i=0;i<3;++i){
    DK2ML_Regs reg={0};reg.rcx=(uintptr_t)renderer;reg.rdx=(uintptr_t)objects[i];
    marker_draw_pre(&reg,NULL);
    if(i<2){
     assert(reg.scratch[0]);
     float out[12];memcpy(out,objects[i]+56,sizeof out);
     assert(fabsf(out[0]-2*cosf(a))<.0001f&&fabsf(out[8]+2*sinf(a))<.0001f);
     assert(out[3]==tr[3]&&out[7]==tr[7]&&out[11]==tr[11]);
     assert(!memcmp(objects[i],originals[i],56));
     assert(!memcmp(objects[i]+104,originals[i]+104,72));
    }else assert(!reg.scratch[0]&&!memcmp(objects[i],originals[i],176));
    marker_draw_post(&reg,NULL);
    assert(!reg.scratch[0]&&!memcmp(objects,originals,sizeof objects));
    keep_icons_upright=false;marker_draw_pre(&reg,NULL);
    assert(!reg.scratch[0]&&!memcmp(objects,originals,sizeof objects));
    marker_draw_post(&reg,NULL);keep_icons_upright=true;
   }
  }
 }
 puts("PASS: native reinforcement marker body and outline rotate only for the direct draw, restore all original bytes, and respect Keep icons upright");
 // Exercise the real projection pre-hook, including a reversed native
 // range, and confirm unrelated projection calls cannot inherit it.
 uintptr_t mission=(uintptr_t)client+camera_offset;
 float bounds[6]={-20,20,-30,20,110,30};
 memcpy((void*)(mission+bounds_offset),bounds,sizeof bounds);
 camera_fov=45;pitch=-90;zoom=180;
 uint64_t projection_stack[8]={0};DK2ML_Regs pr={0};pr.stack=projection_stack;
 pr.rcx=mission;DK2ML_SetArgFloat(&pr,4,170);DK2ML_SetArgFloat(&pr,5,110);
 projection_update_client=0;projection_seen=false;
 projection_pre(&pr,NULL);
 assert(!projection_seen&&DK2ML_ArgFloat(&pr,5)==110);
 projection_update_client=(uintptr_t)client;pr.rcx=mission+8;
 projection_pre(&pr,NULL);
 assert(!projection_seen&&DK2ML_ArgFloat(&pr,5)==110);
 pr.rcx=mission;projection_pre(&pr,NULL);
 assert(projection_seen&&DK2ML_ArgFloat(&pr,4)==170&&DK2ML_ArgFloat(&pr,5)>180);
 assert(projection_near==170&&projection_far==DK2ML_ArgFloat(&pr,5));
 projection_update_client=0;projection_seen=false;
 // A matching renderer copy gets a wider culling lens, then its complete
 // original bytes back. A nested call cannot replace the saved camera.
 renderer_camera_off=256;renderer_viewport_off=32;render_camera_size=376;
 near_plane_offset=144;far_plane_offset=148;set_projection=fake_projection;
 memset(renderer,0,sizeof renderer);
 int vp[4]={0,0,1920,1080};memcpy(renderer+renderer_viewport_off,vp,sizeof vp);
 fake_projection((void*)mission,1920,1080,45,170,800);
 unsigned char *copy=renderer+renderer_camera_off,original[376];
 memcpy(copy,(void*)mission,sizeof original);memcpy(original,copy,sizeof original);
 DK2ML_Regs cr={0};cr.rcx=(uintptr_t)renderer;
 cull_camera_pre(&cr,NULL);
 float wider;memcpy(&wider,copy+fov_offset,4);
 assert(cr.scratch[0]==(uintptr_t)copy&&wider>45&&render_cull_owner==(uintptr_t)copy);
 DK2ML_Regs nested={0};nested.rcx=(uintptr_t)renderer;cull_camera_pre(&nested,NULL);
 assert(!nested.scratch[0]);cull_camera_post(&nested,NULL);
 assert(render_cull_owner==(uintptr_t)copy);
 cull_camera_post(&cr,NULL);assert(!render_cull_owner&&!memcmp(original,copy,sizeof original));
 copy[12]^=1;cr.scratch[0]=0;cull_camera_pre(&cr,NULL);assert(!cr.scratch[0]);
 set_projection=NULL;
 initial_yaw=0;pitch=-60;yaw=70;zoom=8;anchor_x=34;anchor_z=19;
 initial_tilt_offset=tilt_offset=pitch-rts_pitch(zoom);
 stock_min_height=20;stock_max_height=120;
 assert(free_zoom_min==10&&free_zoom_max==145);
 assert(clamp_camera_zoom(3)==10&&clamp_camera_zoom(180)==145&&camera_max_zoom()==145);
 assert(clamp_camera_zoom(60)==60);
 free_zoom_min=1;free_zoom_max=999;normalize_free_zoom_limits(true);
 assert(free_zoom_min==3&&free_zoom_max==180&&clamp_camera_zoom(1)==3&&camera_max_zoom()==180);
 free_zoom_min=100;free_zoom_max=90;normalize_free_zoom_limits(true);
 assert(free_zoom_min==100&&free_zoom_max==100);
 free_zoom_max=40;normalize_free_zoom_limits(false);
 assert(free_zoom_min==40&&free_zoom_max==40);
 free_zoom_min=45;free_zoom_max=90;
 target_zoom=180;zoom=120;replay_zoom_velocity=10;enforce_free_zoom();
 assert(zoom==90&&target_zoom==90&&replay_zoom_velocity==0);
 target_zoom=3;zoom=8;enforce_free_zoom();assert(zoom==45&&target_zoom==45);
 // Start from a native-like close distance to exercise the locked handoff.
 zoom=8;initial_tilt_offset=tilt_offset=pitch-rts_pitch(zoom);
 toggle_view_angle();
 assert(active&&locked_view&&anchor_x==34&&anchor_z==19);
 assert(owns_locked_camera((uintptr_t)client));
 assert(!owns_locked_camera((uintptr_t)client+1));
 *(uintptr_t*)(client+0x28)=456;
 assert(!owns_locked_camera((uintptr_t)client));
 *(uintptr_t*)(client+0x28)=123;
 *(uintptr_t*)editor_slot=1;
 assert(!owns_locked_camera((uintptr_t)client));
 *(uintptr_t*)editor_slot=0;
 assert(target_yaw==90&&target_zoom==20&&saved_yaw==70&&saved_pitch==-60);
 assert(clamp_stock_zoom(55)==55&&clamp_stock_zoom(160)==120);
 assert(clamp_camera_zoom(3)==20&&clamp_camera_zoom(180)==120&&camera_max_zoom()==120);
 enforce_free_zoom();assert(zoom==8&&target_zoom==20);
 assert(tilt_offset+rts_pitch(zoom)==-90.0f);
 // A cancelled transition still leaves the locked camera vertical.
 assert(camera_prepare(client)&&pitch==-90.0f);
 zoom=55;anchor_x=41;anchor_z=23;pitch=-90;yaw=90;
 toggle_view_angle();
 assert(active&&!locked_view&&target_yaw==70&&target_zoom==55);
 assert(anchor_x==41&&anchor_z==23&&returning_to_free);
 assert(tilt_offset+rts_pitch(zoom)==-60.0f);
 assert(display_effects_active());
 assert(!owns_locked_camera((uintptr_t)client));
 // A live limit edit cancels adaptive framing and bounds the current pose.
 contact_pan=contact_framing=true;free_zoom_max=50;free_zoom_changed(NULL,&free_zoom_max);
 assert(!contact_pan&&!contact_framing&&zoom==50&&target_zoom==50&&camera_max_zoom()==50);
 free_zoom_max=90;
 // The 1.13 camera fields moved. Writing a pose must leave the nearby
 // shake and final movement flags untouched.
 camera_113=true;beauty_offset=252;targets_offset=352;
 unsigned char pose[376];
 memset(pose,0xa5,sizeof pose);
 put_pose((uintptr_t)pose);
 assert(pose[248]==0xa5&&pose[252]==0&&pose[372]==0xa5);
 for(unsigned i=352;i<360;i++)assert(pose[i]==0);
 assert(pose[348]==0xa5&&pose[360]==0xa5);
 *(uintptr_t*)(world+0x105d3f0)=(uintptr_t)client;
 assert(context(&current,&map)&&current==(uintptr_t)client&&map==123);
 // The 1.14 layout remains the recovered 1.13 layout but global slots differ.
 camera_114=true;editor_slot=image+0x82f6a0;
 *(uintptr_t*)(world+0x105d400)=(uintptr_t)client;
 assert(context(&current,&map)&&current==(uintptr_t)client&&map==123);
 memset(pose,0xa5,sizeof pose);put_pose((uintptr_t)pose);
 assert(pose[248]==0xa5&&pose[252]==0&&pose[372]==0xa5);
 for(unsigned i=352;i<360;i++)assert(pose[i]==0);
 assert(pose[348]==0xa5&&pose[360]==0xa5);
 // 114-B uses different slots but the same field layout.
 camera_114b=true;editor_slot=image+0x80bf00;
 *(uintptr_t*)(world+0x1039c60)=(uintptr_t)client;
 assert(context(&current,&map)&&current==(uintptr_t)client&&map==123);
 *(uintptr_t*)editor_slot=1;assert(!context(&current,&map));*(uintptr_t*)editor_slot=0;
 memset(pose,0xa5,sizeof pose);put_pose((uintptr_t)pose);
 assert(pose[248]==0xa5&&pose[252]==0&&pose[372]==0xa5);
 for(unsigned i=352;i<360;i++)assert(pose[i]==0);
 assert(pose[348]==0xa5&&pose[360]==0xa5);
 // 116 retains the same camera pose/layout with its own global slots.
 camera_114=camera_114b=false;camera_116=true;editor_slot=image+0x8e1060;
 *(uintptr_t*)(world+0x110ede0)=(uintptr_t)client;
 assert(context(&current,&map)&&current==(uintptr_t)client&&map==123);
 *(uintptr_t*)editor_slot=1;assert(!context(&current,&map));*(uintptr_t*)editor_slot=0;
 memset(pose,0xa5,sizeof pose);put_pose((uintptr_t)pose);
 assert(pose[248]==0xa5&&pose[252]==0&&pose[372]==0xa5);
 for(unsigned i=352;i<360;i++)assert(pose[i]==0);
 assert(pose[348]==0xa5&&pose[360]==0xa5);
 camera_116=false;
 // Exercise actual status and deployment hooks, including B's changed count
 // register. The other register deliberately contains a misleading count.
 status_render.valid=true;status_render.foot[0]=3;status_render.foot[1]=0;status_render.foot[2]=7;
 yaw=0;status_at_feet=true;keep_icons_upright=true;
 for(unsigned variant=112;variant<=115;++variant){
  camera_113=variant>=113;camera_114=variant>=114;camera_114b=variant==115;
  const uintptr_t status_sites[]={0x16a862,0x176db7,0x176ee7,0x16a2d6};
  const uintptr_t deploy_sites[]={0x11eed2,0x1265c4,0x126b66,0x11dc5b};
  uintptr_t caller=image+status_sites[variant-112];DK2ML_Regs regs={0};regs.stack=(void*)&caller;regs.r15=1;
  bool use_rdi=variant==113||variant==114;regs.rdi=use_rdi?3:99;regs.rsi=use_rdi?99:3;
  float initial_size[2]={.4f,.4f};memcpy(object+68,initial_size,8);memcpy(object+24,anchor,12);
  prepare_trooper_status(&regs,(uintptr_t)object);
  float new_size[2],new_origin[3];memcpy(new_size,object+68,8);memcpy(new_origin,object+24,12);
  assert(fabsf(new_size[0]-.26f)<.0001f&&fabsf(new_origin[0]-3)<.0001f&&fabsf(new_origin[2]-7.3f)<.0001f);
  caller++;memcpy(object+68,initial_size,8);prepare_trooper_status(&regs,(uintptr_t)object);
  assert(!memcmp(object+68,initial_size,8));
  float original_probe[3]={1,0,0};caller=image+deploy_sites[variant-112];regs.r8=(uintptr_t)original_probe;yaw=90;
  assert(deployment_scale_pre(&regs,NULL)==DK2ML_CALL_ORIGINAL);
  assert(regs.r8==(uintptr_t)deployment_scale_probe&&fabsf(deployment_scale_probe[0])<.0001f&&fabsf(deployment_scale_probe[2]+1)<.0001f);
  caller++;regs.r8=(uintptr_t)original_probe;deployment_scale_pre(&regs,NULL);assert(regs.r8==(uintptr_t)original_probe);
  yaw=0;
 }
 // Old caller sites must never activate the 116 corrections.
 camera_114=camera_114b=false;camera_116=true;
 uintptr_t caller=image+0x16a2d6;DK2ML_Regs regs={0};regs.stack=(void*)&caller;regs.r15=1;regs.rsi=3;
 float initial_size[2]={.4f,.4f};memcpy(object+68,initial_size,8);
 prepare_trooper_status(&regs,(uintptr_t)object);assert(!memcmp(object+68,initial_size,8));
 caller=image+0x11dc5b;float probe[3]={1,0,0};regs.r8=(uintptr_t)probe;
 assert(deployment_scale_pre(&regs,NULL)==DK2ML_CALL_ORIGINAL&&regs.r8==(uintptr_t)probe);
 regs.rdi=3;regs.rsi=99;yaw=90;
 caller=image+0x18540c;prepare_trooper_status(&regs,(uintptr_t)object);
 float size115[2];memcpy(size115,object+68,8);assert(fabsf(size115[0]-.26f)<.0001f);
 regs.rdx=(uintptr_t)probe;
 caller=image+0x12ef42;deployment_scale_pre(&regs,NULL);assert(regs.rdx==(uintptr_t)probe);
 caller=image+0x12f842;deployment_scale_pre(&regs,NULL);assert(regs.rdx==(uintptr_t)probe);
 caller=image+0x132e84;deployment_scale_pre(&regs,NULL);
 assert(regs.rdx==(uintptr_t)deployment_scale_probe&&regs.r8==(uintptr_t)probe);
 assert(fabsf(deployment_scale_probe[2]+1)<.0001f);
 puts("PASS: five status-row and deployment contracts");
 free(client);
 free(world);return 0;
}
