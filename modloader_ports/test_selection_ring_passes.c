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
static int replaying(void){return 1;}
static int not_replaying(void){return 0;}
static DK2ML_Status accept_option(const DK2ML_Option *option){(void)option;return DK2ML_OK;}
static void APIENTRY fake_get_program(GLuint program,GLenum name,GLint *value){
 (void)program;(void)name;(void)value;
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
  // Check actual projected coverage with horizon crossings, yaw,
  // level view, and no ground anywhere in the visible frustum.
  for(int angle=-25;angle<=30;angle++){
   float rad=angle*.01745329252f,sp=sinf(rad),cp=cosf(rad);
   float rotated[16]={0,0,-1,0, sp,cp,0,-10*cp, cp,-sp,0,10*sp, 0,0,0,1};
   assert(fog_fit_plane(rotated,p,0,2,2,&fit)&&fit.viewport&&fit.far_depth);
   for(int i=0;i<4;i++){
    const float *pt=fit.corners[i];
    float w=-cp*pt[0]+sp*(pt[1]-10);
    assert(w>1&&w<100);
    assert(fabsf(-pt[2]/w-((i==0||i==3)?-1.001f:1.001f))<1e-4f);
    assert(fabsf(2*(sp*pt[0]+cp*(pt[1]-10))/w-(i<2?-1.001f:1.001f))<1e-4f);
   }
  }
  float level[16]={1,0,0,0, 0,1,0,-10, 0,0,1,0, 0,0,0,1};
  assert(fog_fit_plane(level,p,0,2,2,&fit)&&fit.viewport&&fit.far_depth);
  assert(fabsf(fit.corners[0][1])<1e-5f&&fit.corners[2][1]>10);
  assert(fog_fit_plane(level,p,-200,2,2,&fit)&&fit.viewport&&fit.far_depth);
  FogExteriorVertex exterior[4];
  for(int i=0;i<4;i++){
   float x=(i==0||i==3)?11.f:-11.f,z=i<2?-20.f:20.f;
   exterior[i]=(FogExteriorVertex){x,-.01f,z,x/15,z/10,0xffffffffu};
  }
  assert(!fog_exterior_fit(exterior,v,p));
  // Ordinary movement can change screen margins. Neither winding
  // nor a sub-viewport corner should replace a depth-valid native quad.
  for(int flip=0;flip<2;flip++){
   FogExteriorVertex shifted[4],original[4];
   for(int i=0;i<4;i++){
    shifted[i]=exterior[i^flip];
    shifted[i].x+=2;
    shifted[i].u=shifted[i].x/15;
   }
   memcpy(original,shifted,sizeof original);
   assert(!fog_exterior_fit(shifted,v,p));
   assert(!memcmp(original,shifted,sizeof original));
  }
  assert(fog_exterior_fit(exterior,level,p));
  // Every corner projects just outside its viewport corner, with
  // positive depth inside the clip range, including the two sky rays.
  for(int i=0;i<4;i++){
   const FogExteriorVertex *q=&exterior[i];
   float w=-q->z;
   assert(w>1&&w<100);
   assert(fabsf(q->x/w-((i==0||i==3)?1.001f:-1.001f))<1e-4f);
   assert(fabsf(2*(q->y-10)/w-(i<2?-1.001f:1.001f))<1e-4f);
   assert(fabsf(q->u-q->x/15)<1e-5f&&fabsf(q->v-q->z/10)<1e-5f);
   assert(q->color==0xffffffffu);
  }
  assert(fabsf(exterior[0].y+.01f)<1e-5f&&exterior[2].y>10);
  assert(!fog_exterior_fit(exterior,level,p));
  memset(v,0,sizeof v);assert(!fog_fit_plane(v,p,0,2,2,&fit));
  unsigned char quad[96]={0};
  for(int i=0;i<4;i++){float pos[3]={(i==0||i==3)?-10:10,-1,i<2?20:-20};memcpy(quad+i*24,pos,12);}
  assert(fog_quad_positions(quad,-1,10,20));
  assert(!fog_quad_positions(quad,-2,10,20));
 }
 unsigned char *world=calloc(1,0x1400000),renderer[4096]={0},object[256]={0};assert(world);image=(uintptr_t)world;
 uint32_t ids[3]={40,41,42};
 static DK2ML_API fake;fake.Log=quiet;api=&fake;active=true;
 assert(!fixed_ring_size);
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
  *(uint32_t*)(world+endpoint) = 99;
  uint32_t waypoint[0x10c / sizeof(uint32_t)] = {0};
  waypoint[0x38 / sizeof(uint32_t)] = 99;
  waypoint[0x3c / sizeof(uint32_t)] = 100;
  uintptr_t resource_slot = native_rva(0x1003ad0,0x1065888,0x10658a8,0x1042b18,0x1117298);
  *(uintptr_t*)(world+resource_slot) = (uintptr_t)waypoint;
  *(int32_t*)(world+resource_slot+sizeof(uintptr_t)) = 1;
  uintptr_t caller = image + native_rva(0x16fecf,0x17a8dd,0x17aa0d,0x16f64b,0x18a863);
  DK2ML_Regs path = {0};
  path.rcx = (uintptr_t)object;
  path.stack = (void*)&caller;
  *(uint32_t*)(object+8) = 100;
  unsigned char *quad = object+92;
  for (int i=0; i<4; ++i) {
   float v[3] = {anchor[0]+((i==0||i==3)?-2:2), anchor[1], anchor[2]+(i<2?-2:2)};
   memcpy(quad+i*24,v,sizeof(v));
  }
  path_end_ring_texture = true;
  object[16] = 1;
  letter_quad_pre(&path,NULL);
  assert(!path.scratch[2] && path.scratch[0]==(uintptr_t)object);
  // RenderPath supplies distinct normal and highlighted endpoint IDs.
  uint32_t textures[4] = {23,24,99,101};
  *(uint32_t*)(world+native_rva(0xfe6f20,0x10306d0,0x10306e0,0x100cf40,0x10e20a4)) = 102;
  PathDraw draws[5] = {0};
  PathBatch batch = {5, draws, 1, 0};
  uint64_t stack[14] = {0};
  stack[13] = (uintptr_t)&batch;
  DK2ML_Regs render = {0};
  render.stack = stack;
  render.r9 = (uintptr_t)textures;
  for (int selected = 0; selected <= 1; ++selected) {
   for (int options = 0; options < 4; ++options) {
    fixed_ring_size = (options & 1) != 0;
    path_end_ring_texture = (options & 2) != 0;
    batch.count = 1;
    draws[0].texture = 99;
    assert(path_batch_pre(&render,NULL)==DK2ML_CALL_ORIGINAL);
    draws[1].texture = textures[2+selected];
    memcpy(draws[1].quad,quad,96);
    draws[2].texture = 100;
    batch.count = 3;
    path_batch_post(&render,NULL);
    assert(draws[0].texture==99 && draws[2].texture==100);
    assert(batch.count==(path_end_ring_texture ? 5 : 3));
    assert(draws[1].texture==(path_end_ring_texture ? ids[selected] : textures[2+selected]));
    if (path_end_ring_texture) assert(draws[3].texture==102 && draws[4].texture==100);
    for (int layer=1; layer<batch.count; ++layer) {
     if (layer==2) continue;
     float a[3], b[3], c[3];
     memcpy(a,draws[layer].quad,12);
     memcpy(b,draws[layer].quad+24,12);
     memcpy(c,draws[layer].quad+48,12);
     float diameter = fixed_ring_size ? WORLD_SELECTION_DIAMETER : 4.0f;
     if (layer>1) diameter *= 0.32f;
     assert(fabsf(fixed_ring_edge(a,b)-diameter)<.0001f);
     for (int axis=0;axis<3;++axis) assert(fabsf((a[axis]+c[axis])*.5f-anchor[axis])<.0001f);
     assert(draws[layer].quad[23]==quad[23]);
    }
   }
  }
  path_end_ring_texture = false;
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
 // Register the defaults through the same path the plugin uses at startup.
 fake.AddOption=accept_option;
 assert(register_camera_keys());
 assert(camera_key_matches(CAMERA_SWITCH_VIEW,VK_CAPITAL));
 assert(reset_shortcut_matches(VK_HOME,false,false,false));
 assert(!reset_shortcut_matches(VK_HOME,false,false,true));
 assert(!reset_shortcut_matches(VK_HOME,true,false,true));
 assert(turn_allowed(true,false,false)&&!turn_allowed(false,true,false));
 assert(!pan_allowed(true)&&hold_keys[orbit.value]==VK_MENU);
 fast_turn.value=1;fine_pan.value=1;orbit.value=0;
 assert(turn_allowed(false,true,false)&&!turn_allowed(true,false,false));
 assert(!turn_allowed(false,true,true)&&pan_allowed(true)&&hold_keys[orbit.value]==VK_SHIFT);
 capture_action=CAMERA_TURN_LEFT;
 capture_tick=GetTickCount64();
 assert(!input_allowed(NULL));
 capture_camera_key(VK_SHIFT);
 assert(capture_action==CAMERA_TURN_LEFT);
 capture_camera_key('E');
 assert(conflict_action==CAMERA_TURN_RIGHT&&camera_key_matches(CAMERA_TURN_LEFT,'Q'));
 capture_camera_key(VK_ESCAPE);
 assert(capture_action==-1&&camera_key_matches(CAMERA_TURN_LEFT,'Q'));
 capture_action=CAMERA_TURN_LEFT;
 capture_camera_key('J');
 assert(capture_action==-1&&camera_key_matches(CAMERA_TURN_LEFT,'J'));
 assert(camera_bindings[CAMERA_TURN_LEFT].selected_key=='J');
 captured_key=0;
 capture_action=CAMERA_PAN_FORWARD;
 capture_tick=GetTickCount64()-251;
 assert(!capturing_key());
 reset_modifier=RESET_MOD_CTRL|RESET_MOD_SHIFT;
 assert(reset_shortcut_matches(VK_HOME,true,true,false));
 assert(!reset_shortcut_matches(VK_HOME,false,false,true));
 assert(!reset_shortcut_matches(VK_END,true,true,false));
 reset_modifier=RESET_MOD_ALT;
 assert(reset_shortcut_matches(VK_HOME,false,false,true));
 assert(!reset_shortcut_matches(VK_HOME,false,false,false));
 reset_modifier=RESET_MOD_NONE;
 assert(reset_shortcut_matches(VK_HOME,false,false,false));
 smooth_replay_camera=false;fixed_ring_size=false;path_end_ring_texture=false;
 for(int i=0;i<CAMERA_HOTKEY_COUNT;++i){
  camera_bindings[i].key=VK_F1+i;
  camera_bindings[i].selected_key=VK_F1+i;
 }
 assert(register_camera_reset());
 reset_camera_options(NULL,NULL);
 assert(fast_turn.value==0&&fine_pan.value==0&&orbit.value==2);
 assert(highest_look_angle==-23.0f&&minimum_camera_height==0.0f&&orbit_pivot_height==1.8f);
 assert(reset_shortcut_matches(VK_HOME,false,false,false));
 assert(smooth_replay_camera&&fixed_ring_size&&path_end_ring_texture);
 for(int i=0;i<CAMERA_HOTKEY_COUNT;++i){
  assert(camera_bindings[i].key==camera_bindings[i].default_key);
  assert(camera_bindings[i].selected_key==camera_bindings[i].default_key);
 }
 // The locked view and return retain the same map anchor and camera owner.
 active=true;owner=(uintptr_t)client;map_owner=123;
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
 // The late RenderGame hook receives CRD's actual shot, which can differ
 // from the live camera. The shot and mission camera stay byte-for-byte intact.
 {
  unsigned char shot[376],saved_shot[376],saved_mission[376];
  unsigned char tracking=0,highlight=1,returning=0;
  memcpy(shot,(void*)mission,sizeof shot);memcpy(saved_mission,(void*)mission,sizeof saved_mission);
  float eye[3]={10,2,15},shot_pitch=-65;
  memcpy(shot+12,eye,sizeof eye);memcpy(shot+24,eye,sizeof eye);
  memcpy(shot+36,&shot_pitch,sizeof shot_pitch);
  fake_projection(shot,1920,1080,25,2,30);
  memcpy(saved_shot,shot,sizeof shot);
  camera_116=true;active=false;fake.IsReplaying=replaying;
  *(uintptr_t*)(world+0x110ede0)=(uintptr_t)client;
  *(uintptr_t*)(world+0x110edd0)=(uintptr_t)renderer;
  crd_tracking=(uintptr_t)&tracking;crd_highlight=(uintptr_t)&highlight;crd_returning=(uintptr_t)&returning;
  ao_ready=true;ao_get_program=fake_get_program;
  ao_experiment.context=test_fog_context();
  ao_experiment.renderer=(uintptr_t)renderer;ao_experiment.correct=true;
  uint64_t scene_stack[6]={image+0x1a2bcc};
  DK2ML_Regs scene={0};scene.rcx=(uintptr_t)renderer;scene.rdx=(uintptr_t)vp;scene.stack=scene_stack;
  for(unsigned phase=0;phase<3;phase++){
   tracking=phase==0;highlight=phase==1;returning=phase==2;
   scene.r8=(uintptr_t)shot;
   assert(ao_game_pre(&scene,NULL)==DK2ML_CALL_ORIGINAL);
   assert(scene.r8==(uintptr_t)render_director_copy&&ao_experiment.active&&ao_experiment.correct);
   assert(render_scene_camera((uintptr_t)renderer)==scene.r8&&!render_scene_camera((uintptr_t)renderer+1));
   float lens,near_clip,far_clip;
   memcpy(&lens,render_director_copy+fov_offset,4);memcpy(&near_clip,render_director_copy+near_plane_offset,4);
   memcpy(&far_clip,render_director_copy+far_plane_offset,4);
   assert(lens==25&&near_clip==1&&far_clip>30);
   assert(!memcmp(render_director_copy+12,shot+12,100));
   memcpy(copy,render_director_copy,sizeof shot);
   cull_camera_pre(&cr,NULL);assert(cr.scratch[0]==(uintptr_t)copy);
   cull_camera_post(&cr,NULL);assert(!memcmp(copy,render_director_copy,sizeof shot));
   ao_game_post(&scene,NULL);
   assert(!render_director_camera&&!ao_experiment.active&&!render_scene_camera((uintptr_t)renderer));
   assert(!memcmp(shot,saved_shot,sizeof shot)&&!memcmp((void*)mission,saved_mission,sizeof saved_mission));
  }
  // Tracking keeps the active TOC camera as the render input. The
  // director's movement handlers run again when TOC is inactive.
  active=true;tracking=1;highlight=returning=0;scene.r8=mission;
  assert(ao_game_pre(&scene,NULL)==DK2ML_CALL_ORIGINAL);
  assert(!scene.scratch[0]&&scene.r8==mission&&ao_experiment.correct&&active);
  assert(!memcmp((void*)mission,saved_mission,sizeof saved_mission));
  ao_game_post(&scene,NULL);
  DK2ML_Regs input={0};input.rax=42;
  assert(crd_skip_camera_work(&input,NULL)==DK2ML_SKIP_ORIGINAL&&input.rax==0);
  active=false;input.rax=42;
  assert(crd_skip_camera_work(&input,NULL)==DK2ML_CALL_ORIGINAL&&input.rax==42);

  struct {uintptr_t head,next,owner;} list={0},nodes[2]={0};
  struct {uintptr_t info;uint32_t mask,id;float hp,origin[3];} units[]={
   {0,1,7,10,{10,9,20}},{0,1,8,10,{14,1,12}}
  };
  int ally=1;units[0].info=units[1].info=(uintptr_t)&ally;
  list.head=(uintptr_t)&list;list.next=(uintptr_t)&nodes[0];
  nodes[0].next=(uintptr_t)&nodes[1];nodes[1].next=list.head;
  nodes[0].owner=(uintptr_t)&units[0];nodes[1].owner=(uintptr_t)&units[1];
  crd_units.list=(uintptr_t)&list;crd_units.ally=ally;
  crd_units.head=0;crd_units.next=8;crd_units.owner=16;
  crd_units.entity_template=0;crd_units.role=0;crd_units.owner_mask=8;
  crd_units.id=12;crd_units.health=16;crd_units.origin=20;
  uintptr_t selection[2]={0};crd_selection=(uintptr_t)selection;
  float x,z;
  assert(crd_pan_target(&x,&z)&&x==12&&z==16);
  uint32_t selected=8;selection[0]=(uintptr_t)&selected;selection[1]=selection[0]+sizeof selected;
  assert(crd_pan_target(&x,&z)&&x==14&&z==12);
  units[1].hp=0;
  assert(!crd_pan_target(&x,&z));
  selection[0]=selection[1]=0;tracking=0;
  assert(!crd_pan_target(&x,&z));
  crd_units.list=crd_selection=0;

  ao_ready=false;ao_get_program=NULL;
  highlight=1;scene.r8=(uintptr_t)shot;scene_stack[0]++;
  ao_game_pre(&scene,NULL);assert(!scene.scratch[0]&&scene.r8==(uintptr_t)shot);
  scene_stack[0]--;fake.IsReplaying=not_replaying;
  ao_game_pre(&scene,NULL);assert(!scene.scratch[0]&&scene.r8==(uintptr_t)shot);
  DK2ML_Regs panel={0};panel.rax=42;
  assert(crd_keep_replay_panel(&panel,NULL)==DK2ML_CALL_ORIGINAL&&panel.rax==42);
  fake.IsReplaying=replaying;
  assert(crd_keep_replay_panel(&panel,NULL)==DK2ML_SKIP_ORIGINAL&&panel.rax==DK2ML_CALL_ORIGINAL);
  crd_tracking=crd_highlight=crd_returning=0;
  ao_game_pre(&scene,NULL);assert(!scene.scratch[0]&&scene.r8==(uintptr_t)shot);
  camera_116=false;active=true;fake.IsReplaying=NULL;
 }
 set_projection=NULL;
 initial_yaw=0;pitch=-60;yaw=70;zoom=8;anchor_x=34;anchor_z=19;
 initial_tilt_offset=tilt_offset=pitch-rts_pitch(zoom);
 stock_min_height=20;
 assert(rts_clamp_zoom(0)==3&&rts_clamp_zoom(60)==60&&rts_clamp_zoom(300)==240);
 target_zoom=300;zoom=280;replay_zoom_velocity=10;enforce_zoom_limits();
 assert(zoom==240&&target_zoom==240&&replay_zoom_velocity==0);
 target_zoom=0;zoom=1;enforce_zoom_limits();assert(zoom==3&&target_zoom==3);
 // Switching views cancels pending zoom without changing the displayed distance.
 zoom=3;target_zoom=42;replay_zoom_velocity=10;initial_tilt_offset=tilt_offset=pitch-rts_pitch(zoom);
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
 assert(target_yaw==90&&target_zoom==3&&saved_yaw==70&&saved_pitch==-60);
 assert(zoom==3&&replay_zoom_velocity==0);
 assert(tilt_offset+rts_pitch(zoom)==-90.0f);
 // Cancelling the turn still leaves the locked camera vertical.
 turn_duration=0;
 assert(camera_prepare(client)&&pitch==-90.0f);
 zoom=240;target_zoom=150;replay_zoom_velocity=-10;
 anchor_x=41;anchor_z=23;pitch=-90;yaw=90;
 toggle_view_angle();
 assert(active&&!locked_view&&target_yaw==70&&target_zoom==240);
 assert(zoom==240&&replay_zoom_velocity==0);
 assert(anchor_x==41&&anchor_z==23&&returning_to_free);
 assert(tilt_offset+rts_pitch(zoom)==-60.0f);
 assert(active);
 assert(!owns_locked_camera((uintptr_t)client));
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
 yaw=0;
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
