#ifndef DK2_TOC_AO_TRACE_H
#define DK2_TOC_AO_TRACE_H
#include "../rts_camera/ao_trace_contract.h"
#include <stdlib.h>
// Manual one-frame diagnostic plus opt-in 115 rendering experiments.
// Native shader manager layout and draw contracts reused from GIBe.
// Analytical fog top-face candidate defaults on for 115. Other overrides off.
enum { AO_SHADER_CAP=4096, AO_DRAW_CAP=256, AO_PATH_CAP=160 };
static uintptr_t ao_shader_manager_global,ao_request_manager_115;
static struct {char vertex[AO_PATH_CAP],fragment[AO_PATH_CAP];uint64_t flags;} ao_paths[AO_SHADER_CAP];
static bool ao_ready;
static volatile LONG ao_pending,ao_sequence,ao_experiment_revision;
static volatile LONG ao_experiment_mode=AO_FOG_ANALYTIC;
static _Thread_local struct {
    LONG id;
    uintptr_t renderer,mission;
    unsigned count,draws,overflow,targets;
    unsigned candidates;
    Ao115Stage stage115;
    GLuint programs[AO_SHADER_CAP];
    uint32_t shader_count;
    struct {GLuint program;GLint fb;uintptr_t caller;unsigned draws;int handle;bool target,candidate;unsigned first,last;} groups[AO_DRAW_CAP];
} ao_capture;
static void (APIENTRY *ao_get_program)(GLuint,GLenum,GLint*);
static void (APIENTRY *ao_get_active)(GLuint,GLuint,GLsizei,GLsizei*,GLint*,GLenum*,char*);
static void (APIENTRY *ao_get_int)(GLuint,GLint,GLint*);
static void (APIENTRY *ao_active_texture)(GLenum);
static void (APIENTRY *ao_get_attachment)(GLenum,GLenum,GLenum,GLint*);
// Optional inspection of driver-retained shader objects and uniform blocks.
static void (APIENTRY *ao_get_attached)(GLuint,GLsizei,GLsizei*,GLuint*);
static void (APIENTRY *ao_get_shader)(GLuint,GLenum,GLint*);
static void (APIENTRY *ao_get_source)(GLuint,GLsizei,GLsizei*,char*);
static void (APIENTRY *ao_get_block)(GLuint,GLuint,GLenum,GLint*);
static void (APIENTRY *ao_get_block_name)(GLuint,GLuint,GLsizei,GLsizei*,char*);
static void (APIENTRY *ao_get_indexed)(GLenum,GLuint,GLint*);
static void (APIENTRY *ao_get_indexed64)(GLenum,GLuint,int64_t*);
static void (APIENTRY *ao_get_buffer_bytes)(GLuint,intptr_t,intptr_t,void*);
static bool ao_valid_proc(uintptr_t p){return p>3&&p!=(uintptr_t)-1;}
static bool ao_gl_ready(void){
    if(!fog_coverage_proc())return false;
    ao_get_program=(void*)wglGetProcAddress("glGetProgramiv");
    ao_get_active=(void*)wglGetProcAddress("glGetActiveUniform");
    ao_get_int=(void*)wglGetProcAddress("glGetUniformiv");
    ao_active_texture=(void*)wglGetProcAddress("glActiveTexture");
    ao_get_attachment=(void*)wglGetProcAddress("glGetFramebufferAttachmentParameteriv");
    ao_get_attached=(void*)wglGetProcAddress("glGetAttachedShaders");
    ao_get_shader=(void*)wglGetProcAddress("glGetShaderiv");
    ao_get_source=(void*)wglGetProcAddress("glGetShaderSource");
    ao_get_block=(void*)wglGetProcAddress("glGetActiveUniformBlockiv");
    ao_get_block_name=(void*)wglGetProcAddress("glGetActiveUniformBlockName");
    ao_get_indexed=(void*)wglGetProcAddress("glGetIntegeri_v");
    ao_get_indexed64=(void*)wglGetProcAddress("glGetInteger64i_v");
    ao_get_buffer_bytes=(void*)wglGetProcAddress("glGetNamedBufferSubData");
    return ao_valid_proc((uintptr_t)ao_get_program)&&ao_valid_proc((uintptr_t)ao_get_active)&&
        ao_valid_proc((uintptr_t)ao_get_int)&&ao_valid_proc((uintptr_t)ao_active_texture)&&
        ao_valid_proc((uintptr_t)ao_get_attachment);
}
static bool ao_near_requested(void){
    return camera_115&&(InterlockedCompareExchange(&ao_experiment_mode,0,0)&AO_SMALL_NEAR)!=0;
}
static bool ao_diagnostic_key(WPARAM key){
    if(!ao_ready||!render_mission_camera())return false;
    if(camera_115&&(key==VK_F2||key==VK_F3||key==VK_F4||key==VK_F5||key==VK_F6||key==VK_F7||key==VK_F9||key==VK_F10||key==VK_F11)){
        LONG bit=key==VK_F2?AO_SMALL_NEAR:key==VK_F3?AO_FOG_DEPTH_CLAMP:key==VK_F4?AO_BYPASS_FOG_STENCIL:key==VK_F5?AO_BYPASS_SSAO:key==VK_F6?AO_HIGH_PRECISION:key==VK_F7?AO_BYPASS_HEIGHT_FOG:key==VK_F9?AO_PIXEL_PASSES:key==VK_F10?AO_WIDE_NORMAL:AO_FOG_ANALYTIC;
        LONG mode=InterlockedCompareExchange(&ao_experiment_mode,0,0)^bit;
        InterlockedExchange(&ao_experiment_mode,mode);
        InterlockedIncrement(&ao_experiment_revision);
        api->Log("TOC AO experiments: bypass-ssao=%d high-precision=%d bypass-height-fog=%d bypass-fog-stencil=%d small-near=%d fog-depth-clamp=%d pixel-passes=%d wide-normal=%d analytic-fog=%d",
            (int)!!(mode&AO_BYPASS_SSAO),(int)!!(mode&AO_HIGH_PRECISION),(int)!!(mode&AO_BYPASS_HEIGHT_FOG),(int)!!(mode&AO_BYPASS_FOG_STENCIL),
            (int)!!(mode&AO_SMALL_NEAR),(int)!!(mode&AO_FOG_DEPTH_CLAMP),(int)!!(mode&AO_PIXEL_PASSES),(int)!!(mode&AO_WIDE_NORMAL),(int)!!(mode&AO_FOG_ANALYTIC));
        return true;
    }
    if(key!=VK_F8)return false;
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
// 115 RequestShader receives the manager in RCX. Its verified table/count
// offsets survive, but the old RIP-relative global lookup does not.
static void ao_shader115_post(DK2ML_Regs *r,void *u){
    uintptr_t manager=(uintptr_t)r->scratch[0],table=0,obj=0;
    uint32_t count=0,handle=(uint32_t)r->rax;GLuint program=0;
    if(!manager||!read_at(manager+0x20040,&table,sizeof table)||!table||
       !read_at(manager+0x20048,&count,sizeof count)||count>AO_SHADER_CAP||handle>=count||
       !read_at(table+(uintptr_t)handle*sizeof obj,&obj,sizeof obj)||!obj||
       !read_at(obj,&program,sizeof program)||!program)return;
    if(ao_request_manager_115!=manager){
        memset(ao_paths,0,sizeof ao_paths);ao_request_manager_115=manager;
    }
    ao_shader_post(r,u);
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
#include "ao_experiments.h"
#include "ao_depth_probe.h"
#include "ao_color_probe.h"
static void ao_matrix(const char *label,const float values[16]);
#include "ao_coverage_probe.h"
#include "ao_quality.h"
#include "ao_stencil_probe.h"
#include "ao_fog_plane.h"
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
    char label_view[64],label_projection[64];
    snprintf(label_view,sizeof label_view,"%s view",label);
    snprintf(label_projection,sizeof label_projection,"%s projection",label);
    ao_matrix(label_view,view);ao_matrix(label_projection,projection);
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
// Read source only when the GL driver still retains the linked shaders.
// Bounded chunks preserve source text without oversized Modloader lines.
static void ao_shader_sources(GLuint program){
    GLint count=0;ao_get_program(program,0x8b85,&count); // GL_ATTACHED_SHADERS
    api->Log("TOC AO %ld candidate program=%u attached-shaders=%d",ao_capture.id,program,count);
    if(count<=0||count>16||!ao_valid_proc((uintptr_t)ao_get_attached)||
       !ao_valid_proc((uintptr_t)ao_get_shader)||!ao_valid_proc((uintptr_t)ao_get_source)){
        api->Log("TOC AO %ld candidate source unavailable (detached shaders or missing GL bindings)",ao_capture.id);return;
    }
    GLuint shaders[16]={0};GLsizei n=0;ao_get_attached(program,16,&n,shaders);
    for(GLsizei i=0;i<n&&i<16;i++){
        GLint type=0,length=0;ao_get_shader(shaders[i],0x8b4f,&type);
        ao_get_shader(shaders[i],0x8b88,&length);
        if(length<=1||length>65536){
            api->Log("TOC AO %ld shader=%u type=0x%x source unavailable length=%d",ao_capture.id,shaders[i],(unsigned)type,length);continue;
        }
        char *source=malloc((size_t)length);
        if(!source)continue;
        GLsizei written=0;ao_get_source(shaders[i],length,&written,source);
        api->Log("TOC AO %ld shader=%u type=0x%x source-bytes=%d",ao_capture.id,shaders[i],(unsigned)type,written);
        if(written>0&&written<length){
            for(GLsizei start=0;start<written;){
                GLsizei end=start;
                while(end<written&&end-start<360&&source[end]!='\n'&&source[end]!='\r')end++;
                api->Log("TOC AO %ld source shader=%u offset=%d %.*s",ao_capture.id,shaders[i],start,(int)(end-start),source+start);
                if(end<written&&(source[end]=='\n'||source[end]=='\r')){
                    char newline=source[end++];
                    if(newline=='\r'&&end<written&&source[end]=='\n')end++;
                }
                start=end;
            }
        }
        free(source);
    }
}
// Some AO implementations place all reconstruction parameters in UBOs,
// rather than ordinary uniforms. Read bound ranges without changing bindings.
static void ao_uniform_blocks(GLuint program){
    GLint count=0;ao_get_program(program,0x8a36,&count);
    api->Log("TOC AO %ld candidate uniform-blocks=%d",ao_capture.id,count);
    if(count<=0||count>32||!ao_valid_proc((uintptr_t)ao_get_block)||
       !ao_valid_proc((uintptr_t)ao_get_block_name))return;
    for(GLint i=0;i<count;i++){
        char name[192]={0};GLsizei written=0;GLint binding=-1,bytes=0;
        ao_get_block_name(program,(GLuint)i,sizeof name,&written,name);
        ao_get_block(program,(GLuint)i,0x8a3f,&binding);
        ao_get_block(program,(GLuint)i,0x8a40,&bytes);
        GLint buffer=0,max_bindings=0;int64_t start=0,size=0;
        glGetIntegerv(0x8a2f,&max_bindings);
        if(binding>=0&&binding<max_bindings&&ao_valid_proc((uintptr_t)ao_get_indexed)&&
           ao_valid_proc((uintptr_t)ao_get_indexed64)){
            ao_get_indexed(0x8a28,(GLuint)binding,&buffer);
            ao_get_indexed64(0x8a29,(GLuint)binding,&start);
            ao_get_indexed64(0x8a2a,(GLuint)binding,&size);
        }
        api->Log("TOC AO %ld block %s binding=%d bytes=%d buffer=%d start=%lld range=%lld",
            ao_capture.id,name,binding,bytes,buffer,(long long)start,(long long)size);
        if(buffer<=0||start<0||bytes<=0||bytes>4096||size<bytes||
           start>INTPTR_MAX-bytes||!ao_valid_proc((uintptr_t)ao_get_buffer_bytes))continue;
        unsigned char data[4096]={0};
        ao_get_buffer_bytes((GLuint)buffer,(intptr_t)start,(intptr_t)bytes,data);
        // Emit raw 32-bit words as well as float interpretations for
        // comparison; block layout must be established before interpretation.
        for(int off=0;off+4<=bytes;off+=4){
            uint32_t bits;float value;memcpy(&bits,data+off,4);memcpy(&value,data+off,4);
            api->Log("TOC AO %ld block %s offset=%d bits=%08x float=%.9g",
                ao_capture.id,name,off,(unsigned)bits,(double)value);
        }
    }
}
static void ao_attachment(GLenum attachment,const char *label){
    GLint type=0,object=0;
    ao_get_attachment(0x8ca9,attachment,0x8cd0,&type);
    if(type)ao_get_attachment(0x8ca9,attachment,0x8cd1,&object);
    api->Log("TOC AO %ld %s attachment=0x%x type=0x%x object=%d",ao_capture.id,label,(unsigned)attachment,(unsigned)type,object);
}
static int ao_game_pre(DK2ML_Regs *r,void *u){
    (void)u;r->scratch[0]=r->scratch[1]=0;
    if(!ao_ready||ao_capture.id||ao_experiment.active)return DK2ML_CALL_ORIGINAL;
    LONG mode=camera_115?InterlockedCompareExchange(&ao_experiment_mode,0,0):0;
    LONG pending=InterlockedCompareExchange(&ao_pending,0,0);
    if(!mode&&!pending&&!ao_precision.texture)return DK2ML_CALL_ORIGINAL;
    uintptr_t mission=render_mission_camera(),renderer=(uintptr_t)DK2ML_Arg(r,0);
    HGLRC context=wglGetCurrentContext();
    if(!renderer||!context||(!mission&&!ao_precision.texture))return DK2ML_CALL_ORIGINAL;
    if(!mission)mode=0; // restore an upgraded depth target even after handing the camera back
    if(camera_115&&(mode||ao_precision.texture)&&ao_experiment_begin(context,renderer,mode))
        r->scratch[1]=1;
    if(!pending||!mission)return DK2ML_CALL_ORIGINAL;
    LONG id=InterlockedExchange(&ao_pending,0);
    if(!id)return DK2ML_CALL_ORIGINAL;
    if(!ao_gl_ready()){api->Log("TOC AO %ld GL diagnostic bindings unavailable",id);return DK2ML_CALL_ORIGINAL;}
    ao_capture.id=id;ao_capture.renderer=renderer;ao_capture.mission=mission;
    ao_capture.count=ao_capture.draws=ao_capture.overflow=ao_capture.targets=ao_capture.candidates=0;
    ao_capture.stage115=AO115_BEFORE_DEPTH;
    if(camera_115){ao_probe_begin();ao_coverage_begin();ao_stencil_begin();}
    ao_snapshot_programs();
    r->scratch[0]=(uint64_t)id;
    api->Log("TOC AO %ld begin build=%s shaders=%u experiment-mode=%ld",id,camera_115?"115":"114-B",ao_capture.shader_count,mode);
    ao_camera("mission",mission);
    return DK2ML_CALL_ORIGINAL;
}
static int ao_trace_draw_pre(DK2ML_Regs *r,void *u){
    (void)u;
    if(!ao_capture.id||!wglGetCurrentContext())return DK2ML_CALL_ORIGINAL;
    uintptr_t caller=r->stack?fog_rva(r->stack[0]):0;
    // On 115 the actual GL exports are shared with GIBe and other code.
    // Count only submissions directly from the exact game image.
    if(camera_115&&(!caller||caller>=0x155d000u))return DK2ML_CALL_ORIGINAL;
    GLint program=0,fb=0;glGetIntegerv(0x8b8d,&program);glGetIntegerv(0x8ca6,&fb);
    if(program<=0)return DK2ML_CALL_ORIGINAL;
    ao_capture.draws++;
    // Use an already classified group for repeated draws within the same
    // phase, but permit a later candidate with the same program and caller.
    int handle=ao_shader_handle((GLuint)program);
    // A native shader requested/linked after RenderGame entry may not yet be
    // in the snapshot. Refresh only when the program is unrecognized.
    if(handle<0){ao_snapshot_programs();handle=ao_shader_handle((GLuint)program);}
    const char *vert=handle>=0?ao_paths[handle].vertex:"";
    const char *frag=handle>=0?ao_paths[handle].fragment:"";
    bool depth=fog_get_uniform_location((GLuint)program,"zLinearConversion")>=0;
    bool candidate=camera_115?ao115_candidate(&ao_capture.stage115,vert,frag,depth,fb>0,glIsEnabled(GL_DEPTH_TEST)!=0):
        ao_trace_candidate(caller);
    bool composite=ao_path_is(frag,"swizzle_red_to_alpha.frag");
    bool height_fog=ao_path_is(frag,"height_fog.frag")||ao_path_is(frag,"height_fog_new.frag");
    bool target=candidate||ao_trace_path(vert)||ao_trace_path(frag)||depth||composite||height_fog;
    for(unsigned i=0;i<ao_capture.count;i++){
        if(ao_capture.groups[i].program==(GLuint)program&&ao_capture.groups[i].fb==fb&&
           ao_capture.groups[i].caller==caller&&ao_capture.groups[i].candidate==candidate){
            ao_capture.groups[i].draws++;ao_capture.groups[i].last=ao_capture.draws;
            return DK2ML_CALL_ORIGINAL;
        }
    }
    if(ao_capture.count>=AO_DRAW_CAP){ao_capture.overflow++;return DK2ML_CALL_ORIGINAL;}
    unsigned i=ao_capture.count++;
    ao_capture.groups[i].program=(GLuint)program;ao_capture.groups[i].fb=fb;
    ao_capture.groups[i].caller=caller;ao_capture.groups[i].draws=1;
    ao_capture.groups[i].handle=handle;ao_capture.groups[i].target=target;
    ao_capture.groups[i].candidate=candidate;
    ao_capture.groups[i].first=ao_capture.groups[i].last=ao_capture.draws;
    if(!target)return DK2ML_CALL_ORIGINAL;
    ao_capture.targets++;
    uintptr_t renderer_camera=ao_capture.renderer+renderer_camera_off;
    if(candidate||depth){
        const char *stage=candidate?"ao-candidate":"depth-linearize";
        api->Log("TOC AO %ld %s renderer pose matches mission=%d",ao_capture.id,stage,render_camera_matches(renderer_camera,ao_capture.mission));
        ao_camera(stage,renderer_camera);
    }
    if(candidate){
        ao_capture.candidates++;
        api->Log("TOC AO %ld %s candidate program=%d caller=0x%llx handle=%d draw=%u stage=%d",
            ao_capture.id,camera_115?"sequence/path":"exact",program,(unsigned long long)caller,handle,
            ao_capture.draws,(int)ao_capture.stage115);
    }
    GLint viewport[4]={0},samples=0,buffer=0,depth_func=0;
    GLdouble range[2]={0};
    glGetIntegerv(GL_VIEWPORT,viewport);glGetIntegerv(0x80a9,&samples);
    glGetIntegerv(GL_DRAW_BUFFER,&buffer);glGetIntegerv(GL_DEPTH_FUNC,&depth_func);
    glGetDoublev(GL_DEPTH_RANGE,range);
    api->Log("TOC AO %ld target program=%d handle=%d caller=0x%llx vertex=%s fragment=%s fb=%d viewport=%d,%d,%d,%d samples=%d depth=%d func=0x%x range=%.7g,%.7g blend=%d",
        ao_capture.id,program,handle,(unsigned long long)caller,vert,frag,fb,
        viewport[0],viewport[1],viewport[2],viewport[3],samples,glIsEnabled(GL_DEPTH_TEST),(unsigned)depth_func,range[0],range[1],glIsEnabled(GL_BLEND));
    if(candidate||depth||composite||height_fog||ao_path_is(frag,"ssao_blur.frag")){
        GLint box[4]={0},func=0,ref=0,mask=0,write_mask=0,fail=0,zfail=0,zpass=0,src=0,dst=0;
        GLboolean color[4]={0},depth_write=0;
        glGetIntegerv(GL_SCISSOR_BOX,box);glGetIntegerv(GL_STENCIL_FUNC,&func);
        glGetIntegerv(GL_STENCIL_REF,&ref);glGetIntegerv(GL_STENCIL_VALUE_MASK,&mask);
        glGetIntegerv(GL_STENCIL_WRITEMASK,&write_mask);glGetIntegerv(GL_STENCIL_FAIL,&fail);
        glGetIntegerv(GL_STENCIL_PASS_DEPTH_FAIL,&zfail);glGetIntegerv(GL_STENCIL_PASS_DEPTH_PASS,&zpass);
        glGetIntegerv(GL_BLEND_SRC,&src);glGetIntegerv(GL_BLEND_DST,&dst);
        glGetBooleanv(GL_COLOR_WRITEMASK,color);glGetBooleanv(GL_DEPTH_WRITEMASK,&depth_write);
        api->Log("TOC AO %ld state program=%d scissor=%d box=%d,%d,%d,%d stencil=%d func=0x%x ref=%d mask=0x%x write=0x%x ops=%x/%x/%x color=%d%d%d%d depth-write=%d blend=%x/%x",
            ao_capture.id,program,glIsEnabled(GL_SCISSOR_TEST),box[0],box[1],box[2],box[3],
            glIsEnabled(GL_STENCIL_TEST),(unsigned)func,ref,(unsigned)mask,(unsigned)write_mask,
            (unsigned)fail,(unsigned)zfail,(unsigned)zpass,color[0],color[1],color[2],color[3],depth_write,(unsigned)src,(unsigned)dst);
    }
    if(fb>0){
        if(buffer>=0x8ce0&&buffer<0x8cf0)ao_attachment((GLenum)buffer,"color");
        ao_attachment(0x8d00,"depth");
    }
    ao_uniforms((GLuint)program);
    if(candidate){
        // Keep full source/block capture once per candidate program per
        // frame, while recording uniforms and camera at every new group.
        bool already=false;
        for(unsigned j=0;j<i;j++)
            if(ao_capture.groups[j].candidate&&ao_capture.groups[j].program==(GLuint)program)already=true;
        if(!already){ao_shader_sources((GLuint)program);ao_uniform_blocks((GLuint)program);}
    }
    return DK2ML_CALL_ORIGINAL;
}
static int ao_draw_pre(DK2ML_Regs *r,void *u){
    r->scratch[0]=r->scratch[1]=r->scratch[2]=r->scratch[3]=0;
    int result=DK2ML_CALL_ORIGINAL;
    if(camera_115&&ao_capture.id)ao_stencil_trace(r);
    if(camera_115&&ao_experiment.active)result=ao_experiment_draw(r);
    ao_trace_draw_pre(r,u); // capture upgraded inputs and even a bypassed draw
    if(camera_115&&ao_capture.id&&ao_probe.ready){
        unsigned pass=ao_probe_draw(r);
        if(pass==AO_COLOR_FOG)ao_stencil_final();
        if(pass&&ao_color_before(pass)){
            // The SDK does not invoke the skipper's own post callback.
            // A skipped pass has identical before/after framebuffer state.
            if(result==DK2ML_SKIP_ORIGINAL)ao_color_after(pass);
            else r->scratch[2]=pass;
        }
    }
    if(result==DK2ML_CALL_ORIGINAL&&camera_115&&ao_experiment.active){
        if(ao_quality_replace()){
            // Our independent draw has completed. The native submission is
            // skipped; the skipper's own post callback will not execute.
            if(r->scratch[2])ao_color_after((unsigned)r->scratch[2]);
            r->scratch[2]=0;
            return DK2ML_SKIP_ORIGINAL;
        }
        if(ao_quality_normal_pre())r->scratch[1]=1;
    }
    if(result==DK2ML_CALL_ORIGINAL&&camera_115&&ao_capture.id&&ao_stencil_before(r,u!=NULL))
        r->scratch[3]|=2;
    if(result==DK2ML_CALL_ORIGINAL&&camera_115&&ao_experiment.active&&ao_fog_plane_replace(r,u!=NULL)){
        if(r->scratch[3]&2)ao_stencil_after();
        return DK2ML_SKIP_ORIGINAL;
    }
    if(result==DK2ML_CALL_ORIGINAL&&camera_115&&ao_experiment.active&&
        (ao_experiment.mode&AO_FOG_DEPTH_CLAMP)&&ao_fog_depth_clamp(r))
        r->scratch[0]=1;
    // Disable only for the verified height-fog draw, after baseline state
    // and stencil readback. The matching post restores it immediately.
    if(result==DK2ML_CALL_ORIGINAL&&camera_115&&ao_experiment.active&&
        (ao_experiment.mode&AO_BYPASS_FOG_STENCIL)&&ao_exp_fog_stencil(r)){
        glDisable(GL_STENCIL_TEST);
        r->scratch[3]|=1;
    }
    return result;
}
static void ao_draw_post(DK2ML_Regs *r,void *u){
    (void)u;
    if(r->scratch[1])ao_quality_normal_post();
    if(r->scratch[0])glDisable(0x864f); // GL_DEPTH_CLAMP
    if(r->scratch[3]&1)glEnable(GL_STENCIL_TEST);
    if(r->scratch[3]&2)ao_stencil_after();
    if(r->scratch[2]&&ao_capture.id)ao_color_after((unsigned)r->scratch[2]);
}
static void ao_game_post(DK2ML_Regs *r,void *u){
    (void)u;
    if(r->scratch[1])ao_experiment_end();
    if(!r->scratch[0]||ao_capture.id!=(LONG)r->scratch[0])return;
    for(unsigned i=0;i<ao_capture.count;i++){
        int h=ao_capture.groups[i].handle;
        api->Log("TOC AO %ld group program=%u handle=%d caller=0x%llx fb=%d draws=%u target=%d candidate=%d first=%u last=%u vertex=%s fragment=%s flags=%llx",
            ao_capture.id,ao_capture.groups[i].program,h,(unsigned long long)ao_capture.groups[i].caller,
            ao_capture.groups[i].fb,ao_capture.groups[i].draws,ao_capture.groups[i].target,
            ao_capture.groups[i].candidate,ao_capture.groups[i].first,ao_capture.groups[i].last,
            h>=0?ao_paths[h].vertex:"?",h>=0?ao_paths[h].fragment:"?",
            (unsigned long long)(h>=0?ao_paths[h].flags:0));
    }
    if(camera_115){ao_probe_end();ao_coverage_end();ao_stencil_end();}
    api->Log("TOC AO %ld end draws=%u groups=%u targets=%u candidates=%u overflow=%u",ao_capture.id,ao_capture.draws,ao_capture.count,ao_capture.targets,ao_capture.candidates,ao_capture.overflow);
    ao_capture.id=0;
}
// 115 binding evidence: GIBe renderer_115.h at 20e4ba816da784a1e395ae868c9079f22bc00c2d.
// TOC already verified the exact mapped 115 PE identity at initialization.
// Check only the ABI and import contracts consumed by this optional trace.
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
static void install_ao_trace_115(void){
    if(!render_camera_size)return;
    uintptr_t game=(uintptr_t)api->ResolveSymbol("GameRenderer::RenderGame");
    uintptr_t request=(uintptr_t)api->ResolveSymbol("CShaderManager::RequestShader");
    static const unsigned char table_code[]={0x3b,0x82,0x48,0,0x02,0,0x7d,0x10,0x48,0x8b,0xc8,0x48,0x8b,0x82,0x40,0,0x02,0,0x48,0x8d,0x14,0xc8,0xeb,0x07,0x48,0x8b,0x92,0x40,0,0x02,0};
    unsigned char actual[sizeof table_code];
    // Exact symbol RVAs and table layout; do not compare a shared hook's
    // entry bytes after another plugin has installed its detour.
    if(game!=image+0x157700||request!=image+0x1cb680||
       !render_symbol_in_image(game,true)||!render_symbol_in_image(request,true)||
       !read_at(image+0x15a718,actual,sizeof actual)||memcmp(actual,table_code,sizeof actual)){
        api->Log("TOC AO diagnostics unavailable on 115: game/shader registry contract");return;
    }
    void *elements=ao115_gl_target(0x185661,0x768778,"glDrawElements");
    void *arrays=ao115_gl_target(0x18566e,0x768780,"glDrawArrays");
    if(!elements||!arrays||elements!=ao115_gl_target(0x16e1eb,0x768778,"glDrawElements")||
       arrays!=ao115_gl_target(0x16e1f8,0x768780,"glDrawArrays")){
        api->Log("TOC AO diagnostics unavailable on 115: GL import contract");return;
    }
    ao_shader_manager_global=(uintptr_t)&ao_request_manager_115;
    void *targets[]={(void*)request,(void*)game,elements,arrays};
    DK2ML_PreFn pre[]={ao_shader_pre,ao_game_pre,ao_draw_pre,ao_draw_pre};
    DK2ML_PostFn post[]={ao_shader115_post,ao_game_post,ao_draw_post,ao_draw_post};
    unsigned created=0,enabled_count=0;
    for(;created<4;created++)
        if(api->CreateSafeHook(targets[created],pre[created],post[created],created==3?(void*)1:NULL)!=DK2ML_OK)break;
    if(created==4){
        for(;enabled_count<4;enabled_count++)
            if(api->EnableHook(targets[enabled_count])!=DK2ML_OK)break;
    }
    if(enabled_count!=4){
        for(unsigned i=0;i<enabled_count;i++)api->DisableHook(targets[i]);
        api->Log("TOC AO diagnostics unavailable on 115: hook registration created=%u enabled=%u",created,enabled_count);return;
    }
    ao_ready=true;
    api->Log("TOC AO diagnostic ready (115): Ctrl+Shift+F2 near plane 0.1m, F3 fog stencil depth clamp, F4 bypass fog stencil, F5 bypass SSAO, F6 R32F depth, F7 bypass height fog, F8 capture, F9 pixel-addressed SSAO blur/composite, F10 wider normals; F11 analytical fog top face (on); all other overrides off; F8 includes stencil writer snapshots.");
}
static void install_ao_trace(void){
    if(camera_115){install_ao_trace_115();return;}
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
