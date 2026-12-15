#ifndef DK2_TOC_AO_TRACE_H
#define DK2_TOC_AO_TRACE_H
#include "../rts_camera/ao_trace_contract.h"
// Read-only, manually requested one-frame diagnostic. Native shader manager
// layout and RequestShader contract reused from GIBe's verified 114-B selector.
// No pixel reads, framebuffer changes, shader changes, or normal-frame GL queries.
enum { AO_SHADER_CAP=4096, AO_DRAW_CAP=256, AO_PATH_CAP=160 };
static uintptr_t ao_shader_manager_global;
static struct {char vertex[AO_PATH_CAP],fragment[AO_PATH_CAP];uint64_t flags;} ao_paths[AO_SHADER_CAP];
static bool ao_ready;
static volatile LONG ao_pending,ao_sequence;
static _Thread_local struct {
    LONG id;
    uintptr_t renderer,mission;
    unsigned count,draws,overflow,targets;
    bool camera_logged;
    GLuint programs[AO_SHADER_CAP];
    uint32_t shader_count;
    struct {GLuint program;GLint fb;uintptr_t caller;unsigned draws;int handle;bool target;} groups[AO_DRAW_CAP];
} ao_capture;
static void (APIENTRY *ao_get_program)(GLuint,GLenum,GLint*);
static void (APIENTRY *ao_get_active)(GLuint,GLuint,GLsizei,GLsizei*,GLint*,GLenum*,char*);
static void (APIENTRY *ao_get_int)(GLuint,GLint,GLint*);
static void (APIENTRY *ao_active_texture)(GLenum);
static void (APIENTRY *ao_get_attachment)(GLenum,GLenum,GLenum,GLint*);
static bool ao_valid_proc(uintptr_t p){return p>3&&p!=(uintptr_t)-1;}
static bool ao_gl_ready(void){
    if(!fog_coverage_proc())return false;
    ao_get_program=(void*)wglGetProcAddress("glGetProgramiv");
    ao_get_active=(void*)wglGetProcAddress("glGetActiveUniform");
    ao_get_int=(void*)wglGetProcAddress("glGetUniformiv");
    ao_active_texture=(void*)wglGetProcAddress("glActiveTexture");
    ao_get_attachment=(void*)wglGetProcAddress("glGetFramebufferAttachmentParameteriv");
    return ao_valid_proc((uintptr_t)ao_get_program)&&ao_valid_proc((uintptr_t)ao_get_active)&&
        ao_valid_proc((uintptr_t)ao_get_int)&&ao_valid_proc((uintptr_t)ao_active_texture)&&
        ao_valid_proc((uintptr_t)ao_get_attachment);
}
static bool ao_diagnostic_key(WPARAM key){
    if(key!=VK_F8||!ao_ready||!render_mission_camera())return false;
    LONG id=InterlockedIncrement(&ao_sequence);
    InterlockedExchange(&ao_pending,id);
    api->Log("TOC AO capture %ld requested",id);
    return true;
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
    (void)u;r->scratch[0]=r->rcx;r->scratch[1]=r->rdx;r->scratch[2]=r->r8;r->scratch[3]=0;
    read_at((uintptr_t)r->r9,&r->scratch[3],sizeof r->scratch[3]);
    return DK2ML_CALL_ORIGINAL;
}
static void ao_shader_post(DK2ML_Regs *r,void *u){
    (void)u;uintptr_t manager=0;
    if(!read_at(ao_shader_manager_global,&manager,sizeof manager)||manager!=r->scratch[0])return;
    uint32_t handle=(uint32_t)r->rax;
    if(handle>=AO_SHADER_CAP)return;
    ao_read_path((uintptr_t)r->scratch[1],ao_paths[handle].vertex);
    ao_read_path((uintptr_t)r->scratch[2],ao_paths[handle].fragment);
    ao_paths[handle].flags=r->scratch[3];
}
static void ao_snapshot_programs(void){
    uintptr_t manager=0,table=0,objects[AO_SHADER_CAP];uint32_t count=0;
    ao_capture.shader_count=0;
    memset(ao_capture.programs,0,sizeof ao_capture.programs);
    if(!read_at(ao_shader_manager_global,&manager,sizeof manager)||!manager||
       !read_at(manager+0x20040,&table,sizeof table)||!table||
       !read_at(manager+0x20048,&count,sizeof count)||count>AO_SHADER_CAP||
       !read_at(table,objects,count*sizeof objects[0]))return;
    for(uint32_t i=0;i<count;i++)if(objects[i])
        read_at(objects[i],&ao_capture.programs[i],sizeof ao_capture.programs[i]);
    ao_capture.shader_count=count;
}
static int ao_shader_handle(GLuint program){
    for(uint32_t i=0;i<ao_capture.shader_count;i++)if(ao_capture.programs[i]==program&&ao_paths[i].fragment[0])return (int)i;
    return -1;
}
static void ao_matrix(const char *label,const float values[16]){
    for(int row=0;row<4;row++)api->Log("TOC AO %ld %s matrix[%d] %.7g %.7g %.7g %.7g",
        ao_capture.id,label,row,values[row*4],values[row*4+1],values[row*4+2],values[row*4+3]);
}
static void ao_camera(const char *label,uintptr_t camera){
    float pos[3],angles[3],n,f,fov,view[16],projection[16];
    if(!read_at(camera+12,pos,sizeof pos)||!read_at(camera+36,angles,sizeof angles)||
       !read_at(camera+near_plane_offset,&n,4)||!read_at(camera+far_plane_offset,&f,4)||
       !read_at(camera+fov_offset,&fov,4)||!read_at(camera+48,view,sizeof view)||
       !read_at(camera+180,projection,sizeof projection)){
        api->Log("TOC AO %ld %s camera unreadable",ao_capture.id,label);return;
    }
    api->Log("TOC AO %ld %s pos=(%.5f %.5f %.5f) angles=(%.3f %.3f %.3f) fov=%.4f near=%.7g far=%.7g far/near=%.7g",
        ao_capture.id,label,pos[0],pos[1],pos[2],angles[0],angles[1],angles[2],fov,n,f,n>0?f/n:0);
    ao_matrix("view",view);ao_matrix("projection",projection);
}
static void ao_sampler(GLuint program,GLint loc,GLenum type,const char *name){
    GLint unit=-1,max_units=0,prior=0,id=0,width=0,height=0,format=0;
    GLenum target=ao_sampler_target(type);
    ao_get_int(program,loc,&unit);glGetIntegerv(0x8b4d,&max_units);
    if(!target||unit<0||unit>=max_units){api->Log("TOC AO %ld uniform %s sampler unit=%d (unresolved)",ao_capture.id,name,unit);return;}
    glGetIntegerv(0x84e0,&prior);
    ao_active_texture((GLenum)(0x84c0+unit));
    glGetIntegerv(target==GL_TEXTURE_2D?GL_TEXTURE_BINDING_2D:0x9104,&id);
    if(id>0){
        glGetTexLevelParameteriv(target,0,GL_TEXTURE_WIDTH,&width);
        glGetTexLevelParameteriv(target,0,GL_TEXTURE_HEIGHT,&height);
        glGetTexLevelParameteriv(target,0,GL_TEXTURE_INTERNAL_FORMAT,&format);
    }
    ao_active_texture((GLenum)prior);
    api->Log("TOC AO %ld uniform %s sampler unit=%d tex=%d target=0x%x size=%dx%d format=0x%x",
        ao_capture.id,name,unit,id,(unsigned)target,width,height,(unsigned)format);
}
static void ao_uniforms(GLuint program){
    GLint count=0;ao_get_program(program,0x8b86,&count);
    if(count<0||count>512)return;
    // Read each array element at its own location, never into an undersized buffer.
    unsigned emitted=0;
    for(GLint i=0;i<count&&emitted<96;i++){
        char name[192]={0};GLsizei length=0;GLint size=0;GLenum type=0;
        ao_get_active(program,(GLuint)i,sizeof name,&length,&size,&type,name);
        if(length<=0||length>=(GLsizei)sizeof name-1||size<1)continue;
        int nf=ao_float_components(type),ni=ao_int_components(type);
        unsigned target=ao_sampler_target(type);
        if(!nf&&!ni&&!target)continue;
        char *suffix=strrchr(name,'[');bool array=suffix&&!strcmp(suffix,"[0]");
        int limit=array?(size<8?size:8):1;
        for(int j=0;j<limit&&emitted<96;j++){
            char element[224];
            if(array)snprintf(element,sizeof element,"%.*s[%d]",(int)(suffix-name),name,j);
            else snprintf(element,sizeof element,"%s",name);
            GLint loc=fog_get_uniform_location(program,element);
            if(loc<0)continue;
            emitted++;
            if(target){ao_sampler(program,loc,type,element);continue;}
            if(nf){
                GLfloat v[16]={0};fog_get_uniform_fv(program,loc,v);
                for(int k=0;k<nf;k+=4)
                    api->Log("TOC AO %ld uniform %s type=0x%x offset=%d components=%d %.7g %.7g %.7g %.7g",
                        ao_capture.id,element,(unsigned)type,k,nf,v[k],k+1<nf?v[k+1]:0,k+2<nf?v[k+2]:0,k+3<nf?v[k+3]:0);
            }else{
                GLint v[4]={0};ao_get_int(program,loc,v);
                api->Log("TOC AO %ld uniform %s type=0x%x components=%d %d %d %d %d",ao_capture.id,element,(unsigned)type,ni,v[0],v[1],v[2],v[3]);
            }
        }
        if(size>limit)api->Log("TOC AO %ld uniform %s array size=%d captured=%d",ao_capture.id,name,size,limit);
    }
    if(emitted>=96)api->Log("TOC AO %ld uniform capture limit reached",ao_capture.id);
}
static void ao_attachment(GLenum attachment,const char *label){
    GLint type=0,object=0;
    ao_get_attachment(0x8ca9,attachment,0x8cd0,&type);
    if(type)ao_get_attachment(0x8ca9,attachment,0x8cd1,&object);
    api->Log("TOC AO %ld %s attachment=0x%x type=0x%x object=%d",ao_capture.id,label,(unsigned)attachment,(unsigned)type,object);
}
static int ao_game_pre(DK2ML_Regs *r,void *u){
    (void)u;r->scratch[0]=0;
    if(!ao_ready||ao_capture.id||!InterlockedCompareExchange(&ao_pending,0,0))return DK2ML_CALL_ORIGINAL;
    uintptr_t mission=render_mission_camera(),renderer=(uintptr_t)DK2ML_Arg(r,0);
    if(!mission||!renderer||!wglGetCurrentContext())return DK2ML_CALL_ORIGINAL;
    LONG id=InterlockedExchange(&ao_pending,0);
    if(!id)return DK2ML_CALL_ORIGINAL;
    if(!ao_gl_ready()){api->Log("TOC AO %ld GL diagnostic bindings unavailable",id);return DK2ML_CALL_ORIGINAL;}
    ao_capture.id=id;ao_capture.renderer=renderer;ao_capture.mission=mission;
    ao_capture.count=ao_capture.draws=ao_capture.overflow=ao_capture.targets=0;ao_capture.camera_logged=false;
    ao_snapshot_programs();
    r->scratch[0]=(uint64_t)id;
    api->Log("TOC AO %ld begin shaders=%u",id,ao_capture.shader_count);
    ao_camera("mission",mission);
    return DK2ML_CALL_ORIGINAL;
}
static int ao_draw_pre(DK2ML_Regs *r,void *u){
    (void)u;
    if(!ao_capture.id||!wglGetCurrentContext())return DK2ML_CALL_ORIGINAL;
    GLint program=0,fb=0;glGetIntegerv(0x8b8d,&program);glGetIntegerv(0x8ca6,&fb);
    if(program<=0)return DK2ML_CALL_ORIGINAL;
    uintptr_t caller=r->stack?fog_rva(r->stack[0]):0;
    ao_capture.draws++;
    for(unsigned i=0;i<ao_capture.count;i++){
        if(ao_capture.groups[i].program==(GLuint)program&&ao_capture.groups[i].fb==fb&&ao_capture.groups[i].caller==caller){
            ao_capture.groups[i].draws++;return DK2ML_CALL_ORIGINAL;
        }
    }
    if(ao_capture.count>=AO_DRAW_CAP){ao_capture.overflow++;return DK2ML_CALL_ORIGINAL;}
    unsigned i=ao_capture.count++;
    int handle=ao_shader_handle((GLuint)program);
    // A native shader requested/linked after RenderGame entry may not yet be
    // in the snapshot. Refresh only when the program is unrecognized.
    if(handle<0){ao_snapshot_programs();handle=ao_shader_handle((GLuint)program);}
    const char *vert=handle>=0?ao_paths[handle].vertex:"";
    const char *frag=handle>=0?ao_paths[handle].fragment:"";
    bool target=ao_trace_path(vert)||ao_trace_path(frag)||
        fog_get_uniform_location((GLuint)program,"zLinearConversion")>=0;
    ao_capture.groups[i].program=(GLuint)program;ao_capture.groups[i].fb=fb;
    ao_capture.groups[i].caller=caller;ao_capture.groups[i].draws=1;
    ao_capture.groups[i].handle=handle;ao_capture.groups[i].target=target;
    if(!target)return DK2ML_CALL_ORIGINAL;
    ao_capture.targets++;
    uintptr_t renderer_camera=ao_capture.renderer+renderer_camera_off;
    if(!ao_capture.camera_logged){
        ao_capture.camera_logged=true;
        api->Log("TOC AO %ld renderer pose matches mission=%d",ao_capture.id,render_camera_matches(renderer_camera,ao_capture.mission));
        ao_camera("renderer",renderer_camera);
    }
    GLint viewport[4]={0},samples=0,buffer=0,depth_func=0;
    GLdouble range[2]={0};
    glGetIntegerv(GL_VIEWPORT,viewport);glGetIntegerv(0x80a9,&samples);
    glGetIntegerv(GL_DRAW_BUFFER,&buffer);glGetIntegerv(GL_DEPTH_FUNC,&depth_func);
    glGetDoublev(GL_DEPTH_RANGE,range);
    api->Log("TOC AO %ld target program=%d handle=%d caller=0x%llx vertex=%s fragment=%s fb=%d viewport=%d,%d,%d,%d samples=%d depth=%d func=0x%x range=%.7g,%.7g blend=%d",
        ao_capture.id,program,handle,(unsigned long long)caller,vert,frag,fb,
        viewport[0],viewport[1],viewport[2],viewport[3],samples,glIsEnabled(GL_DEPTH_TEST),(unsigned)depth_func,range[0],range[1],glIsEnabled(GL_BLEND));
    if(fb>0){
        if(buffer>=0x8ce0&&buffer<0x8cf0)ao_attachment((GLenum)buffer,"color");
        ao_attachment(0x8d00,"depth");
    }
    ao_uniforms((GLuint)program);
    return DK2ML_CALL_ORIGINAL;
}
static void ao_game_post(DK2ML_Regs *r,void *u){
    (void)u;
    if(!r->scratch[0]||ao_capture.id!=(LONG)r->scratch[0])return;
    for(unsigned i=0;i<ao_capture.count;i++){
        int h=ao_capture.groups[i].handle;
        api->Log("TOC AO %ld group program=%u handle=%d caller=0x%llx fb=%d draws=%u target=%d vertex=%s fragment=%s flags=%llx",
            ao_capture.id,ao_capture.groups[i].program,h,(unsigned long long)ao_capture.groups[i].caller,
            ao_capture.groups[i].fb,ao_capture.groups[i].draws,ao_capture.groups[i].target,
            h>=0?ao_paths[h].vertex:"?",h>=0?ao_paths[h].fragment:"?",
            (unsigned long long)(h>=0?ao_paths[h].flags:0));
    }
    api->Log("TOC AO %ld end draws=%u groups=%u targets=%u overflow=%u",ao_capture.id,ao_capture.draws,ao_capture.count,ao_capture.targets,ao_capture.overflow);
    ao_capture.id=0;
}
static void install_ao_trace(void){
    if(!camera_114b||!render_camera_size)return;
    uintptr_t unified=(uintptr_t)api->ResolveSymbol("GameRenderer::SetUnifiedTextures");
    uintptr_t vol=(uintptr_t)api->ResolveSymbol("GameRenderer::RenderVolumetricHumanFOV");
    uintptr_t request=(uintptr_t)api->ResolveSymbol("CShaderManager::RequestShader");
    uintptr_t game=(uintptr_t)api->ResolveSymbol("GameRenderer::RenderGame");
    uintptr_t draw=(uintptr_t)api->ResolveSymbol("Render::ActualDrawCall");
    static const unsigned char rp[]={0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57};
    static const unsigned char table_code[]={0x48,0x8b,0x05,0x24,0x3a,0xef,0x00,0x85,0xd2,0x78,0x15,0x3b,0x90,0x48,0x00,0x02,0x00,0x7d,0x0d,0x48,0x8b,0x80,0x40,0x00,0x02,0x00,0x48,0x8d,0x14,0xd0,0xeb,0x07,0x48,0x8b,0x90,0x40,0x00,0x02,0x00,0x48,0x8b,0x1a,0x8b,0x0b};
    unsigned char a[sizeof rp],b[sizeof table_code];int32_t rel=0;
    // GIBe may have installed a safe hook first, changing the entry bytes.
    // The verified executable identity and exact RVA still gate RequestShader.
    // Accept the known SDK detour entry only at the verified target.
    if(unified!=image+0x13d380||vol!=unified+0x9f90||request!=image+0x1b21b0||
       game!=unified+0x79d0||!render_symbol_in_image(draw,true)||
       !read_at(request,a,sizeof a)||(memcmp(a,rp,sizeof a)&&a[0]!=0xe9)||
       !read_at(vol+0x4d,b,sizeof b)||memcmp(b,table_code,sizeof b)||
       !read_at(vol+0x50,&rel,sizeof rel)){
        api->Log("TOC AO diagnostics unavailable: native shader/draw contract");return;
    }
    ao_shader_manager_global=vol+0x54+rel;
    if(!render_symbol_in_image(ao_shader_manager_global,false)||
       api->CreateSafeHook((void*)request,ao_shader_pre,ao_shader_post,NULL)!=DK2ML_OK||
       api->CreateSafeHook((void*)game,ao_game_pre,ao_game_post,NULL)!=DK2ML_OK||
       api->CreateSafeHook((void*)draw,ao_draw_pre,NULL,NULL)!=DK2ML_OK||
       api->EnableHook((void*)request)!=DK2ML_OK||api->EnableHook((void*)game)!=DK2ML_OK||
       api->EnableHook((void*)draw)!=DK2ML_OK){
        api->Log("TOC AO diagnostics unavailable: hook registration");return;
    }
    ao_ready=true;
    api->Log("TOC AO diagnostic ready: Ctrl+Shift+F8 captures one frame; shadow overrides removed.");
}
#endif
