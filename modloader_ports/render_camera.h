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
// Diagnostic-only session state. The window thread writes; rendering reads atomically.
static bool shadow_diagnostic_ready;
static volatile LONG shadow_diagnostic_mode,shadow_diagnostic_request;
static _Thread_local LONG shadow_diagnostic_seen,cull_diagnostic_seen;
static int shadow_diagnostic_proj_off=-1;
static bool shadow_diagnostic_matrix;
enum { SHADOW_DIAG_COVERAGE=1, SHADOW_DIAG_CULL=2 };
static LONG shadow_diagnostic_read(volatile LONG *value){
    return InterlockedCompareExchange(value,0,0);
}
enum { RENDER_CAMERA_CAPACITY=2048 };
static _Thread_local _Alignas(16) unsigned char render_shadow_copy[RENDER_CAMERA_CAPACITY];
static _Thread_local _Alignas(16) unsigned char render_cull_copy[RENDER_CAMERA_CAPACITY];
static _Thread_local uintptr_t render_cull_owner;
static uintptr_t render_mission_camera(void){
    uintptr_t client,map;unsigned char freelook=0;
    if(!enabled||!active||!context(&client,&map)||client!=owner||map!=map_owner||
        !read_at(client+freelook_offset,&freelook,1)||freelook)return 0;
    return client+camera_offset;
}
static bool render_camera_matches(uintptr_t camera,uintptr_t mission){
    if(!camera||!mission)return false;
    if(camera==mission)return true;
    float a[3],b[3],av[16],bv[16];
    return read_at(camera+12,a,sizeof a)&&read_at(mission+12,b,sizeof b)&&
        !memcmp(a,b,sizeof a)&&read_at(camera+48,av,sizeof av)&&read_at(mission+48,bv,sizeof bv)&&
        !memcmp(av,bv,sizeof av);
}
static bool shadow_diagnostic_key(WPARAM key){
    if(!shadow_diagnostic_ready||!render_mission_camera())return false;
    if(key==VK_F6||key==VK_F7){
        LONG bit=key==VK_F6?SHADOW_DIAG_COVERAGE:SHADOW_DIAG_CULL;
        LONG mode=shadow_diagnostic_read(&shadow_diagnostic_mode)^bit;
        InterlockedExchange(&shadow_diagnostic_mode,mode);
        api->Log("TOC SHADOW mode coverage=%d cull=%d",(int)!!(mode&SHADOW_DIAG_COVERAGE),(int)!!(mode&SHADOW_DIAG_CULL));
        return true;
    }
    if(key==VK_F8){
        LONG id=InterlockedIncrement(&shadow_diagnostic_request);
        LONG mode=shadow_diagnostic_read(&shadow_diagnostic_mode);
        api->Log("TOC SHADOW capture %ld requested coverage=%d cull=%d",id,
            (int)!!(mode&SHADOW_DIAG_COVERAGE),(int)!!(mode&SHADOW_DIAG_CULL));
        return true;
    }
    return false;
}
static LONG shadow_diagnostic_take(LONG *seen){
    LONG id=shadow_diagnostic_read(&shadow_diagnostic_request);
    if(!id||id==*seen)return 0;
    *seen=id;return id;
}
static void shadow_diagnostic_camera(LONG id,const char *label,uintptr_t camera){
    float pos[3],actual[3],angles[3],near_plane,far_plane,fov;
    if(!camera||!read_at(camera+12,pos,sizeof pos)||!read_at(camera+24,actual,sizeof actual)||
       !read_at(camera+36,angles,sizeof angles)||!read_at(camera+near_plane_offset,&near_plane,4)||
       !read_at(camera+far_plane_offset,&far_plane,4)||!read_at(camera+fov_offset,&fov,4)){
        api->Log("TOC SHADOW %ld %s camera unreadable",id,label);return;
    }
    api->Log("TOC SHADOW %ld %s pos=(%.4f %.4f %.4f) actual=(%.4f %.4f %.4f) angles=(%.3f %.3f %.3f) fov=%.4f near=%.4f far=%.4f",
        id,label,pos[0],pos[1],pos[2],actual[0],actual[1],actual[2],angles[0],angles[1],angles[2],fov,near_plane,far_plane);
}
static void shadow_diagnostic_log_matrix(LONG id,const char *label,uintptr_t addr){
    float v[16];
    if(!addr||!read_at(addr,v,sizeof v)){api->Log("TOC SHADOW %ld %s matrix unavailable",id,label);return;}
    for(int row=0;row<4;row++)
        api->Log("TOC SHADOW %ld %s matrix[%d] %.7g %.7g %.7g %.7g",id,label,row,v[row*4],v[row*4+1],v[row*4+2],v[row*4+3]);
}
static int shadow_camera_pre(DK2ML_Regs *regs,void *user){
    (void)user;regs->scratch[0]=0;
    uintptr_t renderer=(uintptr_t)DK2ML_Arg(regs,0),camera=(uintptr_t)DK2ML_Arg(regs,1);
    uintptr_t mission=render_mission_camera(),light=0;
    if(!mission)return DK2ML_CALL_ORIGINAL;
    LONG mode=shadow_diagnostic_read(&shadow_diagnostic_mode);
    LONG id=shadow_diagnostic_take(&shadow_diagnostic_seen);
    if(id){
        regs->scratch[0]=(uint64_t)id;
        regs->scratch[1]=DK2ML_Arg(regs,2);regs->scratch[2]=DK2ML_Arg(regs,3);
        api->Log("TOC SHADOW %ld fit coverage=%d cull=%d",id,(int)!!(mode&SHADOW_DIAG_COVERAGE),(int)!!(mode&SHADOW_DIAG_CULL));
        shadow_diagnostic_camera(id,"input",camera);
    }
    if(!renderer||!render_camera_matches(camera,mission)){
        if(id)api->Log("TOC SHADOW %ld fallback: renderer/camera mismatch",id);
        return DK2ML_CALL_ORIGINAL;
    }
    if(!read_at(render_directional_light,&light,sizeof light)||!light){
        if(id)api->Log("TOC SHADOW %ld fallback: directional light unavailable",id);
        return DK2ML_CALL_ORIGINAL;
    }
    uintptr_t map=renderer+renderer_map_off;
    int width,height,viewport[4];float depths[2],view[16],fov;RtsVec eye,actual,sun;
    if(!read_at(map+renderer_map_width_off,&width,sizeof width)||width<=0||
        !read_at(map+renderer_map_height_off,&height,sizeof height)||height<=0||
        !read_at(map+renderer_map_depth_off,depths,sizeof depths)||
        !read_at(renderer+renderer_viewport_off,viewport,sizeof viewport)||viewport[2]<=0||viewport[3]<=0||
        !read_at(camera+48,view,sizeof view)||!read_at(camera+12,&eye,sizeof eye)||
        !read_at(camera+24,&actual,sizeof actual)||!rts_vec_valid(actual)||
        !read_at(camera+fov_offset,&fov,sizeof fov)||!read_at(light+light_forward_off,&sun,sizeof sun)){
        if(id)api->Log("TOC SHADOW %ld fallback: map/viewport/camera/light read",id);
        return DK2ML_CALL_ORIGINAL;
    }
    RtsShadowMap bounds={width*.5f,height*.5f,depths[0],depths[1]};RtsShadowRect rect;
    if(id)api->Log("TOC SHADOW %ld map=%dx%d depths=(%.4f %.4f) viewport=%dx%d sun=(%.5f %.5f %.5f)",
        id,width,height,depths[0],depths[1],viewport[2],viewport[3],sun.x,sun.y,sun.z);
    RtsShadowFit fit=rts_shadow_choose_rect(view,eye,fov,(float)viewport[2]/viewport[3],bounds,sun,
        (mode&SHADOW_DIAG_COVERAGE)!=0,&rect);
    if(fit==RTS_SHADOW_NONE||!read_at(camera,render_shadow_copy,render_camera_size)){
        if(id)api->Log("TOC SHADOW %ld fallback: %s",id,fit==RTS_SHADOW_NONE?"invalid shadow map bounds":"camera copy read");
        return DK2ML_CALL_ORIGINAL;
    }
    float hx=rts_shadow_quantize((rect.max_x-rect.min_x)*.5f),hz=rts_shadow_quantize((rect.max_z-rect.min_z)*.5f);
    RtsVec center={(rect.min_x+rect.max_x)*.5f,fmaxf(actual.y,bounds.top+10),(rect.min_z+rect.max_z)*.5f};
    float angles[3]={-90,0,0};
    memcpy(render_shadow_copy+12,&center,sizeof center);memcpy(render_shadow_copy+24,&center,sizeof center);
    memcpy(render_shadow_copy+36,angles,sizeof angles);
    update_view_matrix(render_shadow_copy);
    memcpy(view,render_shadow_copy+48,sizeof view);
    float hr=fabsf(view[0])*hx+fabsf(view[2])*hz,hu=fabsf(view[4])*hx+fabsf(view[6])*hz;
    if(!isfinite(hr)||!isfinite(hu)||hr<=0||hu<=0){
        if(id)api->Log("TOC SHADOW %ld fallback: invalid orthographic extents",id);
        return DK2ML_CALL_ORIGINAL;
    }
    render_ortho(render_shadow_copy,-hr,hr,-hu,hu,1,1000);
    if(id){
        const char *fit_name=fit==RTS_SHADOW_ADAPTIVE?"adaptive":
            fit==RTS_SHADOW_FULL_OVERRIDE?"full-override":"full-fallback";
        api->Log("TOC SHADOW %ld applied fit=%s rect=(%.4f %.4f %.4f %.4f) quantized=(%.4f %.4f) ortho=(%.4f %.4f)",
            id,fit_name,rect.min_x,rect.max_x,rect.min_z,rect.max_z,hx,hz,hr,hu);
        shadow_diagnostic_camera(id,"stand-in",(uintptr_t)render_shadow_copy);
    }
    DK2ML_SetArg(regs,1,(uintptr_t)render_shadow_copy);
    return DK2ML_CALL_ORIGINAL;
}
static void shadow_camera_post(DK2ML_Regs *regs,void *user){
    (void)user;
    LONG id=(LONG)regs->scratch[0];
    if(!id)return;
    uintptr_t output=(uintptr_t)regs->scratch[1];
    shadow_diagnostic_camera(id,"native output",output);
    if(output)shadow_diagnostic_log_matrix(id,"native output view",output+48);
    if(output&&shadow_diagnostic_proj_off>=0)
        shadow_diagnostic_log_matrix(id,"native output projection",output+shadow_diagnostic_proj_off);
    else api->Log("TOC SHADOW %ld native projection field unavailable",id);
    if(shadow_diagnostic_matrix)
        shadow_diagnostic_log_matrix(id,"native shadow transform",(uintptr_t)regs->scratch[2]);
    else api->Log("TOC SHADOW %ld Matrix size unavailable",id);
}
static int cull_camera_pre(DK2ML_Regs *regs,void *user){
    (void)user;regs->scratch[0]=0;
    uintptr_t renderer=(uintptr_t)DK2ML_Arg(regs,0),mission=render_mission_camera();
    if(!mission)return DK2ML_CALL_ORIGINAL;
    LONG mode=shadow_diagnostic_read(&shadow_diagnostic_mode),id=shadow_diagnostic_take(&cull_diagnostic_seen);
    if(!renderer||render_cull_owner){
        if(id)api->Log("TOC SHADOW %ld cull fallback: renderer unavailable/nested",id);
        return DK2ML_CALL_ORIGINAL;
    }
    uintptr_t camera=renderer+renderer_camera_off;
    // Never modify the live mission camera. Upstream BuildRenderLists uses
    // the renderer's copy; restrict the temporary change to that copy.
    if(camera==mission||!render_camera_matches(camera,mission)){
        if(id)api->Log("TOC SHADOW %ld cull fallback: camera mismatch/live camera",id);
        return DK2ML_CALL_ORIGINAL;
    }
    int viewport[4];float fov,far_plane;
    if(!read_at(renderer+renderer_viewport_off,viewport,sizeof viewport)||viewport[2]<=0||viewport[3]<=0||
        !read_at(camera+fov_offset,&fov,sizeof fov)||!isfinite(fov)||fov<=1||fov>=120||
        !read_at(camera+far_plane_offset,&far_plane,sizeof far_plane)||!isfinite(far_plane)||far_plane<=0||
        !read_at(camera,render_cull_copy,render_camera_size)){
        if(id)api->Log("TOC SHADOW %ld cull fallback: viewport/projection/copy read",id);
        return DK2ML_CALL_ORIGINAL;
    }
    render_cull_owner=camera;regs->scratch[0]=camera;
    float wider=rts_cull_diagnostic_fov(fov,(mode&SHADOW_DIAG_CULL)!=0);
    set_projection((void*)camera,(float)viewport[2],(float)viewport[3],wider,1,fmaxf(1000,far_plane));
    if(id)api->Log("TOC SHADOW %ld cull applied fov=%.4f -> %.4f near=1 far=%.4f",id,fov,wider,fmaxf(1000,far_plane));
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
    // New renderer hooks are limited to the exact 114-B image already
    // checked at startup. Other historical builds retain adaptive projection.
    if(!camera_114b)return true;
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
    render_camera_size=camera_size;
    // Optional diagnostic bindings must not gate the existing renderer correction.
    int proj_off=api->GetFieldOffset("Camera","m_matProjection");
    if(!render_field_fits(proj_off,16*sizeof(float),camera_size))
        proj_off=api->GetFieldOffset("Camera","m_matProj");
    if(render_field_fits(proj_off,16*sizeof(float),camera_size))shadow_diagnostic_proj_off=proj_off;
    shadow_diagnostic_matrix=api->GetTypeSize("Matrix")==16*sizeof(float);
    if(api->CreateSafeHook((void*)shadow,shadow_camera_pre,shadow_camera_post,NULL)!=DK2ML_OK||
        api->CreateSafeHook((void*)cull,cull_camera_pre,cull_camera_post,NULL)!=DK2ML_OK||
        api->EnableHook((void*)shadow)!=DK2ML_OK||api->EnableHook((void*)cull)!=DK2ML_OK){
        api->Log("Tactical Orbit Camera: shadow/culling hook registration failed.");return false;
    }
    shadow_diagnostic_ready=true;
    api->Log("TOC SHADOW diagnostic ready: Ctrl+Shift+F6 coverage, F7 culling, F8 capture; both overrides off.");
    api->Log("Tactical Orbit Camera: adaptive shadow/culling ready (114-B); Camera size=%u, renderer camera=%d, viewport=%d, map=%d, shadow RVA=%llx, cull RVA=%llx.",
        camera_size,renderer_camera_off,renderer_viewport_off,renderer_map_off,
        (unsigned long long)(shadow-image),(unsigned long long)(cull-image));
    return true;
}
#endif
