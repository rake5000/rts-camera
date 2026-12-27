// Adapted from Gabriel's MIT-licensed Free Camera, src/camera/Shadows.cpp.
// Copyright (c) 2026 gabriel. See LICENSE. Included after TOC camera helpers.
#ifndef DK2_TOC_RENDER_CAMERA_H
#define DK2_TOC_RENDER_CAMERA_H
#include "../rts_camera/shadow_math.h"
typedef void (*ortho_projection_fn)(void*,float,float,float,float,float,float);
static ortho_projection_fn render_ortho;
static uintptr_t render_directional_light;
static int renderer_camera_off,renderer_viewport_off,renderer_map_off;
static int renderer_map_width_off,renderer_map_height_off,renderer_map_depth_off,light_forward_off;
static size_t render_camera_size;
enum { RENDER_CAMERA_CAPACITY=2048 };
static _Thread_local _Alignas(16) unsigned char render_shadow_copy[RENDER_CAMERA_CAPACITY];
static _Thread_local _Alignas(16) unsigned char render_cull_copy[RENDER_CAMERA_CAPACITY];
static _Thread_local uintptr_t render_cull_owner;
static _Thread_local _Alignas(16) unsigned char render_director_copy[RENDER_CAMERA_CAPACITY];
static _Thread_local uintptr_t render_director_renderer,render_director_camera;
static uintptr_t render_mission_camera(void){
    uintptr_t client,map;unsigned char freelook=0;
    if(!enabled||!active||!context(&client,&map)||client!=owner||map!=map_owner||
        !read_at(client+freelook_offset,&freelook,1)||freelook)return 0;
    return client+camera_offset;
}
static uintptr_t render_scene_camera(uintptr_t renderer){
    if(render_director_renderer)
        return renderer==render_director_renderer?render_director_camera:0;
    return render_mission_camera();
}
static bool render_director_begin(DK2ML_Regs *regs){
    uintptr_t renderer=(uintptr_t)DK2ML_Arg(regs,0),current_renderer=0;
    uintptr_t camera=(uintptr_t)DK2ML_Arg(regs,2);
    if(!enabled||!render_camera_size||!renderer||!camera||!regs->stack||
       regs->stack[0]!=image+0x1a2bcc||crd_mode()==CRD_NONE||
       !read_at(image+0x110edd0,&current_renderer,sizeof current_renderer)||renderer!=current_renderer)
        return false;
    uintptr_t mission=render_mission_camera();
    if(mission&&(camera==mission||
       !(crd_flag(crd_highlight)||crd_flag(crd_tracked_highlight)||crd_flag(crd_returning))))return false;
    // CRD can supply a separate highlight camera as arg 2. Keep the shot's
    // view and FOV, and apply TOC clipping to a copy of that exact camera.
    if(!read_at(camera,render_director_copy,render_camera_size))return false;
    render_director_renderer=renderer;
    render_director_camera=camera;
    float eye[3],camera_pitch,fov,native_near,native_far,bounds[6];
    memcpy(eye,render_director_copy+24,sizeof eye);
    memcpy(&camera_pitch,render_director_copy+36,sizeof camera_pitch);
    memcpy(&fov,render_director_copy+fov_offset,sizeof fov);
    memcpy(&native_near,render_director_copy+near_plane_offset,sizeof native_near);
    memcpy(&native_far,render_director_copy+far_plane_offset,sizeof native_far);
    memcpy(bounds,render_director_copy+bounds_offset,sizeof bounds);
    float near_plane=native_near,far_plane=native_far;
    int viewport[4];
    if(rts_adaptive_clip(eye,camera_pitch,fov,bounds[1],bounds,&near_plane,&far_plane)&&
       (near_plane!=native_near||far_plane!=native_far)&&
       read_at((uintptr_t)DK2ML_Arg(regs,1),viewport,sizeof viewport)&&viewport[2]>0&&viewport[3]>0){
        set_projection(render_director_copy,(float)viewport[2],(float)viewport[3],fov,near_plane,far_plane);
        render_director_camera=(uintptr_t)render_director_copy;
        DK2ML_SetArg(regs,2,render_director_camera);
    }
    return true;
}
static bool render_camera_matches(uintptr_t camera,uintptr_t mission){
    if(!camera||!mission)return false;
    if(camera==mission)return true;
    float a[3],b[3],av[16],bv[16];
    return read_at(camera+12,a,sizeof a)&&read_at(mission+12,b,sizeof b)&&
        !memcmp(a,b,sizeof a)&&read_at(camera+48,av,sizeof av)&&read_at(mission+48,bv,sizeof bv)&&
        !memcmp(av,bv,sizeof av);
}
static int shadow_camera_pre(DK2ML_Regs *regs,void *user){
    (void)user;
    uintptr_t renderer=(uintptr_t)DK2ML_Arg(regs,0),camera=(uintptr_t)DK2ML_Arg(regs,1);
    uintptr_t mission=render_scene_camera(renderer),light=0;
    if(!renderer||!render_camera_matches(camera,mission)||
        !read_at(render_directional_light,&light,sizeof light)||!light)return DK2ML_CALL_ORIGINAL;
    uintptr_t map=renderer+renderer_map_off;
    int width,height,viewport[4];float depths[2],view[16],fov;RtsVec eye,actual,sun;
    if(!read_at(map+renderer_map_width_off,&width,sizeof width)||width<=0||
        !read_at(map+renderer_map_height_off,&height,sizeof height)||height<=0||
        !read_at(map+renderer_map_depth_off,depths,sizeof depths)||
        !read_at(renderer+renderer_viewport_off,viewport,sizeof viewport)||viewport[2]<=0||viewport[3]<=0||
        !read_at(camera+48,view,sizeof view)||!read_at(camera+12,&eye,sizeof eye)||
        !read_at(camera+24,&actual,sizeof actual)||!rts_vec_valid(actual)||
        !read_at(camera+fov_offset,&fov,sizeof fov)||!read_at(light+light_forward_off,&sun,sizeof sun))
        return DK2ML_CALL_ORIGINAL;
    RtsShadowMap bounds={width*.5f,height*.5f,depths[0],depths[1]};RtsShadowRect rect;
    if(rts_shadow_choose_rect(view,eye,fov,(float)viewport[2]/viewport[3],bounds,sun,false,&rect)==RTS_SHADOW_NONE||
        !read_at(camera,render_shadow_copy,render_camera_size))return DK2ML_CALL_ORIGINAL;
    float hx=rts_shadow_quantize((rect.max_x-rect.min_x)*.5f),hz=rts_shadow_quantize((rect.max_z-rect.min_z)*.5f);
    RtsVec center={(rect.min_x+rect.max_x)*.5f,fmaxf(actual.y,bounds.top+10),(rect.min_z+rect.max_z)*.5f};
    float angles[3]={-90,0,0};
    memcpy(render_shadow_copy+12,&center,sizeof center);memcpy(render_shadow_copy+24,&center,sizeof center);
    memcpy(render_shadow_copy+36,angles,sizeof angles);
    update_view_matrix(render_shadow_copy);
    memcpy(view,render_shadow_copy+48,sizeof view);
    float hr=fabsf(view[0])*hx+fabsf(view[2])*hz,hu=fabsf(view[4])*hx+fabsf(view[6])*hz;
    if(!isfinite(hr)||!isfinite(hu)||hr<=0||hu<=0)return DK2ML_CALL_ORIGINAL;
    render_ortho(render_shadow_copy,-hr,hr,-hu,hu,1,1000);
    DK2ML_SetArg(regs,1,(uintptr_t)render_shadow_copy);
    return DK2ML_CALL_ORIGINAL;
}
static int cull_camera_pre(DK2ML_Regs *regs,void *user){
    (void)user;regs->scratch[0]=0;
    uintptr_t renderer=(uintptr_t)DK2ML_Arg(regs,0),mission=render_scene_camera(renderer);
    if(!renderer||!mission||render_cull_owner)return DK2ML_CALL_ORIGINAL;
    uintptr_t camera=renderer+renderer_camera_off;
    // Never modify the live mission camera. Upstream BuildRenderLists uses
    // the renderer's copy; restrict the temporary change to that copy.
    if(camera==mission||!render_camera_matches(camera,mission))return DK2ML_CALL_ORIGINAL;
    int viewport[4];float fov,far_plane;
    if(!read_at(renderer+renderer_viewport_off,viewport,sizeof viewport)||viewport[2]<=0||viewport[3]<=0||
        !read_at(camera+fov_offset,&fov,sizeof fov)||!isfinite(fov)||fov<=1||fov>=120||
        !read_at(camera+far_plane_offset,&far_plane,sizeof far_plane)||!isfinite(far_plane)||far_plane<=0||
        !read_at(camera,render_cull_copy,render_camera_size))return DK2ML_CALL_ORIGINAL;
    render_cull_owner=camera;regs->scratch[0]=camera;
    set_projection((void*)camera,(float)viewport[2],(float)viewport[3],rts_cull_fov(fov),1,fmaxf(1000,far_plane));
    return DK2ML_CALL_ORIGINAL;
}
static void cull_camera_post(DK2ML_Regs *regs,void *user){
    (void)user;
    if(regs->scratch[0]&&render_cull_owner==(uintptr_t)regs->scratch[0]){
        write_at(render_cull_owner,render_cull_copy,render_camera_size);
        render_cull_owner=0;
    }
}
static bool render_field_fits(int off,size_t bytes,uint32_t size){
    return off>=0&&bytes<=size&&(size_t)off<=size-bytes;
}
static bool render_symbol_in_image(uintptr_t addr,bool executable){
    MEMORY_BASIC_INFORMATION m;
    if(!addr||!VirtualQuery((void*)addr,&m,sizeof m)||m.Type!=MEM_IMAGE||
        (uintptr_t)m.AllocationBase!=image||m.State!=MEM_COMMIT||(m.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;
    return !executable||(m.Protect&(PAGE_EXECUTE|PAGE_EXECUTE_READ|PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY));
}
static bool install_render_camera(void){
    // Exact 114-B and 116 profiles retain the paired renderer correction.
    // Other historical builds retain adaptive projection.
    if(!(camera_114b||camera_116))return true;
    uintptr_t shadow=(uintptr_t)api->ResolveSymbol("?GetShadowMapCameraParams@GameRenderer@@AEBAXAEBVCamera@@AEAV2@AEAVMatrix@@@Z");
    uintptr_t cull=(uintptr_t)api->ResolveSymbol("?BuildRenderLists@GameRenderer@@AEAAXHHH_N@Z");
    render_ortho=(ortho_projection_fn)api->ResolveSymbol("?SetProjectionOrtho@Camera@@QEAAXMMMMMM@Z");
    render_directional_light=(uintptr_t)api->ResolveSymbol("?g_pDirectionalLight@Light_Client@@2PEBV1@EB");
    uint32_t camera_size=api->GetTypeSize("Camera"),renderer_size=api->GetTypeSize("GameRenderer");
    uint32_t map_size=api->GetTypeSize("GameRenderer::sMap"),entity_size=api->GetTypeSize("Entity_Common");
    renderer_camera_off=api->GetFieldOffset("GameRenderer","m_camera");
    renderer_viewport_off=api->GetFieldOffset("GameRenderer","m_viewport");
    renderer_map_off=api->GetFieldOffset("GameRenderer","m_map");
    renderer_map_width_off=api->GetFieldOffset("GameRenderer::sMap","width");
    renderer_map_height_off=api->GetFieldOffset("GameRenderer::sMap","height");
    renderer_map_depth_off=api->GetFieldOffset("GameRenderer::sMap","depthBounds");
    light_forward_off=api->GetFieldOffset("Entity_Common","m_forward");
    // Upstream uses these exact names and contracts. PDB-derived offsets
    // must fit their reported type sizes; do not guess an RVA or field.
    if(!render_symbol_in_image(shadow,true)||!render_symbol_in_image(cull,true)||
        !render_symbol_in_image((uintptr_t)render_ortho,true)||!render_symbol_in_image(render_directional_light,false)||
        camera_size<targets_offset+8||camera_size>RENDER_CAMERA_CAPACITY||
        !render_field_fits(renderer_camera_off,camera_size,renderer_size)||
        !render_field_fits(renderer_viewport_off,16,renderer_size)||
        !map_size||!render_field_fits(renderer_map_off,map_size,renderer_size)||
        !render_field_fits(renderer_map_width_off,4,map_size)||!render_field_fits(renderer_map_height_off,4,map_size)||
        !render_field_fits(renderer_map_depth_off,8,map_size)||!render_field_fits(light_forward_off,12,entity_size)){
        api->Log("Tactical Orbit Camera: shadow/culling bindings unavailable; retaining adaptive projection only.");
        return true;
    }
    if(camera_116){
        // Complete CALL rel32 instructions from the 116 research. Both
        // render-list paths must target the same scoped pre/post hook.
        static const unsigned char lists1[]={0xe8,0x87,0x37,0xff,0xff};
        static const unsigned char lists2[]={0xe8,0x54,0x37,0xff,0xff};
        static const unsigned char ortho[]={0xe8,0x1e,0x41,0x04,0x00};
        unsigned char actual[5];
        if(shadow!=image+0x17b2d0||cull!=image+0x150df0||
           (uintptr_t)render_ortho!=image+0x1bfa70||render_directional_light!=image+0x10e22f0||
           camera_size!=376||renderer_size!=117376||renderer_camera_off!=0x528||
           renderer_viewport_off!=0x6a0||renderer_map_off!=0x230||renderer_map_width_off!=0||
           renderer_map_height_off!=4||renderer_map_depth_off!=8||light_forward_off!=144||
           !read_at(image+0x15d664,actual,sizeof actual)||memcmp(actual,lists1,sizeof actual)||
           !read_at(image+0x15d697,actual,sizeof actual)||memcmp(actual,lists2,sizeof actual)||
           !read_at(image+0x17b94d,actual,sizeof actual)||memcmp(actual,ortho,sizeof actual)){
            api->Log("Tactical Orbit Camera: 116 shadow/culling contract unavailable; retaining adaptive projection only.");return true;
        }
    }
    render_camera_size=camera_size;
    if(api->CreateSafeHook((void*)shadow,shadow_camera_pre,NULL,NULL)!=DK2ML_OK||
        api->CreateSafeHook((void*)cull,cull_camera_pre,cull_camera_post,NULL)!=DK2ML_OK||
        api->EnableHook((void*)shadow)!=DK2ML_OK||api->EnableHook((void*)cull)!=DK2ML_OK){
        api->Log("Tactical Orbit Camera: shadow/culling hook registration failed.");return false;
    }
    api->Log("Tactical Orbit Camera: adaptive shadow/culling ready (%s); Camera size=%u, renderer camera=%d, viewport=%d, map=%d, shadow RVA=%llx, cull RVA=%llx.",
        camera_116?"116":"114-B",camera_size,renderer_camera_off,renderer_viewport_off,renderer_map_off,
        (unsigned long long)(shadow-image),(unsigned long long)(cull-image));
    return true;
}
#endif
