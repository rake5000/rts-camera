#ifndef DK2_TOC_AO_TRACE_H
#define DK2_TOC_AO_TRACE_H
#include "../rts_camera/ao_trace_contract.h"
// Validated 116 rendering corrections. Native shader manager and draw
// contracts identify the original passes; no frame capture or readback.
enum { AO_SHADER_CAP=4096, AO_PATH_CAP=160 };
static uintptr_t ao_shader_manager_global,ao_request_manager_116;
static struct {char vertex[AO_PATH_CAP],fragment[AO_PATH_CAP];} ao_paths[AO_SHADER_CAP];
static bool ao_ready;
static _Thread_local struct {
    GLuint programs[AO_SHADER_CAP];
    uint32_t shader_count;
} ao_registry;
static void (APIENTRY *ao_get_program)(GLuint,GLenum,GLint*);
static void (APIENTRY *ao_get_int)(GLuint,GLint,GLint*);
static void (APIENTRY *ao_active_texture)(GLenum);
static void (APIENTRY *ao_get_attachment)(GLenum,GLenum,GLenum,GLint*);
static bool ao_valid_proc(uintptr_t p){return p>3&&p!=(uintptr_t)-1;}
static bool ao_gl_ready(void){
    if(!fog_coverage_proc())return false;
    ao_get_program=(void*)wglGetProcAddress("glGetProgramiv");
    ao_get_int=(void*)wglGetProcAddress("glGetUniformiv");
    ao_active_texture=(void*)wglGetProcAddress("glActiveTexture");
    ao_get_attachment=(void*)wglGetProcAddress("glGetFramebufferAttachmentParameteriv");
    return ao_valid_proc((uintptr_t)ao_get_program)&&
        ao_valid_proc((uintptr_t)ao_get_int)&&ao_valid_proc((uintptr_t)ao_active_texture)&&
        ao_valid_proc((uintptr_t)ao_get_attachment);
}
static void ao_read_path(uintptr_t p,char out[AO_PATH_CAP]){
    out[0]=0;
    if(!p)return;
    if(read_at(p,out,AO_PATH_CAP)){out[AO_PATH_CAP-1]=0;return;}
    for(unsigned i=0;i<AO_PATH_CAP-1;i++){
        if(!read_at(p+i,out+i,1)){out[i]=0;return;}
        if(!out[i])return;
    }
    out[AO_PATH_CAP-1]=0;
}
static int ao_shader_pre(DK2ML_Regs *r,void *u){
    (void)u;r->scratch[0]=r->rcx;r->scratch[1]=r->rdx;r->scratch[2]=r->r8;
    return DK2ML_CALL_ORIGINAL;
}
static void ao_shader_post(DK2ML_Regs *r,void *u){
    (void)u;uintptr_t manager=0;
    if(!read_at(ao_shader_manager_global,&manager,sizeof manager)||manager!=r->scratch[0])return;
    uint32_t handle=(uint32_t)r->rax;
    if(handle>=AO_SHADER_CAP)return;
    ao_read_path((uintptr_t)r->scratch[1],ao_paths[handle].vertex);
    ao_read_path((uintptr_t)r->scratch[2],ao_paths[handle].fragment);
}
// 116 RequestShader receives the manager in RCX. Its verified table/count
// offsets survive, but the old RIP-relative global lookup does not.
static void ao_shader115_post(DK2ML_Regs *r,void *u){
    uintptr_t manager=(uintptr_t)r->scratch[0],table=0,obj=0;
    uint32_t count=0,handle=(uint32_t)r->rax;GLuint program=0;
    if(!manager||!read_at(manager+0x20040,&table,sizeof table)||!table||
       !read_at(manager+0x20048,&count,sizeof count)||handle>=AO_SHADER_CAP||handle>=count||
       !read_at(table+(uintptr_t)handle*sizeof obj,&obj,sizeof obj)||!obj||
       !read_at(obj,&program,sizeof program)||!program)return;
    if(ao_request_manager_116!=manager){
        memset(ao_paths,0,sizeof ao_paths);ao_request_manager_116=manager;
    }
    ao_shader_post(r,u);
}
static void ao_snapshot_programs(void){
    uintptr_t manager=0,table=0,objects[AO_SHADER_CAP];uint32_t count=0;
    ao_registry.shader_count=0;
    memset(ao_registry.programs,0,sizeof ao_registry.programs);
    if(!read_at(ao_shader_manager_global,&manager,sizeof manager)||!manager||
       !read_at(manager+0x20040,&table,sizeof table)||!table||
       !read_at(manager+0x20048,&count,sizeof count))return;
    // The fixed arrays still have a real memory bound, but a larger shader
    // registry must not invalidate every tracked shader below that bound.
    if(count>AO_SHADER_CAP)count=AO_SHADER_CAP;
    if(!read_at(table,objects,count*sizeof objects[0]))return;
    for(uint32_t i=0;i<count;i++)if(objects[i])
        read_at(objects[i],&ao_registry.programs[i],sizeof ao_registry.programs[i]);
    ao_registry.shader_count=count;
}
static int ao_shader_handle(GLuint program){
    for(uint32_t i=0;i<ao_registry.shader_count;i++)if(ao_registry.programs[i]==program&&ao_paths[i].fragment[0])return (int)i;
    return -1;
}
#include "ao_experiments.h"
#include "ao_quality.h"
#include "render_stages.h"
#include "ao_fog_plane.h"
static int ao_game_pre(DK2ML_Regs *r,void *u){
    (void)u;
    r->scratch[0]=r->scratch[1]=0;
    // The outer frame keeps its camera copy until RenderGame returns.
    if(!render_director_renderer&&render_director_begin(r))r->scratch[0]=1;
    if(!ao_ready||ao_experiment.active)return DK2ML_CALL_ORIGINAL;
    uintptr_t renderer=(uintptr_t)DK2ML_Arg(r,0),mission=render_scene_camera(renderer);
    HGLRC context=wglGetCurrentContext();
    if(!renderer||!context||(!mission&&!ao_precision.texture))return DK2ML_CALL_ORIGINAL;
    // Keep ownership-based restoration when the player returns to vanilla.
    if(ao_experiment_begin(context,renderer,mission!=0)){
        r->scratch[1]=1;
        if(capture_render_stages&&mission){
            fog_diagnostics=true;
            toc_stages_begin();
        }
        if(fog_diagnostics&&mission)memset(&fog_probe,0,sizeof fog_probe);
    }
    return DK2ML_CALL_ORIGINAL;
}
static int ao_draw_pre(DK2ML_Regs *r,void *u){
    if(!ao_experiment.active)return DK2ML_CALL_ORIGINAL;
    if(fog_diagnostics&&ao_experiment.correct)fog_probe_draw(r,u!=NULL);
    ao_experiment_draw(r);
    if(ao_quality_replace()||ao_fog_plane_replace(r,u!=NULL))return DK2ML_SKIP_ORIGINAL;
    return DK2ML_CALL_ORIGINAL;
}
static void ao_game_post(DK2ML_Regs *r,void *u){
    (void)u;
    if(r->scratch[1]){
        if(capture_render_stages&&ao_experiment.correct)toc_stages_end();
        if(fog_diagnostics&&ao_experiment.correct)fog_probe_finish();
        ao_experiment_end();
    }
    if(r->scratch[0])render_director_renderer=render_director_camera=0;
}
// Check the native ABI and import contracts consumed by the corrections.
static void *ao115_gl_target(uintptr_t call_rva,uintptr_t slot,const char *name){
    unsigned char call[6];int32_t rel;
    if(!read_at(image+call_rva,call,sizeof call)||call[0]!=0xff||call[1]!=0x15)return NULL;
    memcpy(&rel,call+2,sizeof rel);
    if((intptr_t)call_rva+6+rel!=(intptr_t)slot)return NULL;
    HMODULE gl=GetModuleHandleW(L"opengl32.dll");
    void *target=gl?(void*)GetProcAddress(gl,name):NULL;
    if(!target)return NULL;
    // SymTest maps the game image without resolving its imports.
    if(image==(uintptr_t)GetModuleHandleW(NULL)){
        void *bound=NULL;
        if(!read_at(image+slot,&bound,sizeof bound)||bound!=target)return NULL;
    }
    return target;
}
static void install_ao_rendering(void){
    if(!camera_116||!render_camera_size)return;
    uintptr_t game=(uintptr_t)api->ResolveSymbol("GameRenderer::RenderGame");
    uintptr_t request=(uintptr_t)api->ResolveSymbol("CShaderManager::RequestShader");
    static const unsigned char scene_call[]={0xe8,0xe4,0xa0,0xfb,0xff};
    unsigned char call[sizeof scene_call];
    if(game!=image+0x15ccb0||!render_symbol_in_image(game,true)||
       !read_at(image+0x1a2bc7,call,sizeof call)||memcmp(call,scene_call,sizeof call)||
       api->CreateSafeHook((void*)game,ao_game_pre,ao_game_post,NULL)!=DK2ML_OK||
       api->EnableHook((void*)game)!=DK2ML_OK){
        api->Log("TOC rendering corrections unavailable on 116: scene hook contract");return;
    }
    static const unsigned char table_code[]={0x3b,0x82,0x48,0,0x02,0,0x7d,0x10,0x48,0x8b,0xc8,0x48,0x8b,0x82,0x40,0,0x02,0,0x48,0x8d,0x14,0xc8,0xeb,0x07,0x48,0x8b,0x92,0x40,0,0x02,0};
    unsigned char actual[sizeof table_code];
    // Exact symbol RVAs and table layout; do not compare a shared hook's
    // entry bytes after another plugin has installed its detour.
    if(request!=image+0x1d3c20||!render_symbol_in_image(request,true)||
       !read_at(image+0x15fc58,actual,sizeof actual)||memcmp(actual,table_code,sizeof actual)){
        api->Log("TOC AO rendering corrections unavailable on 116: game/shader registry contract");return;
    }
    void *elements=ao115_gl_target(AO_DEPTH_ELEMENTS_RETURN-6,0x779738,"glDrawElements");
    void *arrays=ao115_gl_target(AO_DEPTH_ARRAYS_RETURN-6,0x7796b0,"glDrawArrays");
    if(!elements||!arrays||elements!=ao115_gl_target(AO_FILTER_ELEMENTS_RETURN-6,0x779738,"glDrawElements")||
       arrays!=ao115_gl_target(AO_FILTER_ARRAYS_RETURN-6,0x7796b0,"glDrawArrays")){
        api->Log("TOC AO rendering corrections unavailable on 116: GL import contract");return;
    }
    ao_shader_manager_global=(uintptr_t)&ao_request_manager_116;
    void *targets[]={(void*)request,elements,arrays};
    DK2ML_PreFn pre[]={ao_shader_pre,ao_draw_pre,ao_draw_pre};
    DK2ML_PostFn post[]={ao_shader115_post,NULL,NULL};
    unsigned created=0,enabled_count=0;
    for(;created<3;created++)
        if(api->CreateSafeHook(targets[created],pre[created],post[created],created==2?(void*)1:NULL)!=DK2ML_OK)break;
    if(created==3){
        for(;enabled_count<3;enabled_count++)
            if(api->EnableHook(targets[enabled_count])!=DK2ML_OK)break;
    }
    if(enabled_count!=3){
        for(unsigned i=0;i<enabled_count;i++)api->DisableHook(targets[i]);
        api->Log("TOC AO rendering corrections unavailable on 116: hook registration created=%u enabled=%u",created,enabled_count);return;
    }
    ao_ready=true;
    api->Log("TOC AO rendering corrections ready (116): pixel blur/composite, R32F depth and analytical height fog.");
}
static void render_plugins_loaded(const DK2ML_Event *event,void *user){
    crd_plugins_loaded(event,user);
    // Register after CRD's initialization. The loader runs pre-hooks in
    // creation order, so TOC receives the final camera argument.
    install_ao_rendering();
}
#endif
