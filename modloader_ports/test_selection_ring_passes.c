#undef NDEBUG
#include "rts_camera.c"
#include <assert.h>
#include <stdlib.h>
static void quiet(const char *format,...){(void)format;}
int main(void){
 unsigned char *world=calloc(1,0x1400000),renderer[4096]={0},object[256]={0};assert(world);image=(uintptr_t)world;
 *(uintptr_t*)(world+0xff0e98)=(uintptr_t)renderer;
 uint32_t ids[3]={40,41,42};memcpy(renderer+0x840,ids,sizeof ids);
 static DK2ML_API fake;fake.Log=quiet;api=&fake;active=enabled=fixed_ring_size=true;
 render_origin_offset=24;render_quad_offset=92;render_dirty_offset=16;
 float anchor[3]={3,.05f,7};memcpy(object+24,anchor,12);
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
 *(uint32_t*)(world+0x1378d48)=99;assert(ring_texture_kind((uintptr_t)object)==2);
 *(uint32_t*)(object+8)=ids[0];fixed_ring_size=false;DK2ML_Regs off={0};off.rcx=(uintptr_t)object;letter_quad_pre(&off,NULL);assert(!off.scratch[2]);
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
 initial_pitch=-90;initial_yaw=0;pitch=-60;yaw=70;zoom=8;anchor_x=34;anchor_z=19;
 stock_min_height=20;stock_max_height=120;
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
 zoom=55;anchor_x=41;anchor_z=23;pitch=-90;yaw=90;
 toggle_view_angle();
 assert(active&&!locked_view&&target_yaw==70&&target_zoom==55);
 assert(anchor_x==41&&anchor_z==23&&returning_to_free);
 assert(display_effects_active());
 assert(!owns_locked_camera((uintptr_t)client));
 free(client);
 free(world);return 0;
}
