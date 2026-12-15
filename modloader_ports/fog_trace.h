#ifndef DK2_TOC_FOG_TRACE_H
#define DK2_TOC_FOG_TRACE_H
/* Temporary manual-only diagnostic adapted from GIBe's 114-B pixel trace
   (56ed6fcb48e7ca1076bb189419932e4b017a022c). Also contains the
   narrowly scoped 114-B grey-fog depth-test correction candidate. */
#include <GL/gl.h>
static void (APIENTRY *fog_bind_fb)(GLenum,GLuint);
static void (APIENTRY *fog_bind_buffer)(GLenum,GLuint);
static bool fog_trace_ready,fog_trace_down;
static _Thread_local bool fog_fix_volume;
static bool fog_fix_reported;
enum { FOG_DRAW_TRACE=1, FOG_DRAW_DEPTH_DISABLED=2 };
/* Observed in the paired 1.0.30-dev traces: return 0x147bae,
   six elements, null second argument, inside the native volumetric pass.
   Never change the FOV-volume stencil construction draws. */
static bool fog_fix_target(bool owned_volume,uintptr_t caller,uint64_t arg1,uint64_t arg2){
    return owned_volume&&caller==0x147bae&&arg1==0&&(uint32_t)arg2==6;
}
static bool fog_fix_state_matches(bool depth,bool depth_write,bool stencil,bool blend,
    GLint depth_func,GLint stencil_func,GLint stencil_ref,GLint stencil_mask,
    GLint blend_src,GLint blend_dst){
    return depth&&!depth_write&&stencil&&blend&&depth_func==GL_GEQUAL&&
        stencil_func==GL_EQUAL&&stencil_ref==0&&stencil_mask==0xf&&
        blend_src==GL_DST_COLOR&&blend_dst==GL_SRC_COLOR;
}
static uintptr_t fog_rva(uintptr_t p);
static bool fog_fix_begin(DK2ML_Regs *r){
    if(!fog_trace_ready||!r->stack||
        !fog_fix_target(fog_fix_volume,fog_rva(r->stack[0]),r->rdx,r->r8)||
        !wglGetCurrentContext())return false;
    GLint fb=0,depth_func=0,stencil_func=0,stencil_ref=0,stencil_mask=0,src=0,dst=0;
    GLboolean write=GL_TRUE;
    glGetIntegerv(0x8ca6,&fb);
    if(fb!=0||!glIsEnabled(GL_DEPTH_TEST)||!glIsEnabled(GL_STENCIL_TEST)||!glIsEnabled(GL_BLEND))return false;
    glGetBooleanv(GL_DEPTH_WRITEMASK,&write);
    glGetIntegerv(GL_DEPTH_FUNC,&depth_func);
    glGetIntegerv(GL_STENCIL_FUNC,&stencil_func);
    glGetIntegerv(GL_STENCIL_REF,&stencil_ref);
    glGetIntegerv(GL_STENCIL_VALUE_MASK,&stencil_mask);
    glGetIntegerv(GL_BLEND_SRC,&src);glGetIntegerv(GL_BLEND_DST,&dst);
    if(!fog_fix_state_matches(true,write!=0,true,true,depth_func,stencil_func,stencil_ref,stencil_mask,src,dst))return false;
    // Keep stencil, colour masks, blend, cull and all other state native.
    glDisable(GL_DEPTH_TEST);
    if(!fog_fix_reported){
        api->Log("TOC FOG fix active: native final darkening draw 0x147bae, depth test temporarily disabled.");
        fog_fix_reported=true;
    }
    return true;
}
static const unsigned char *fog_shader_global;
static struct {char vertex[160],fragment[160];uint64_t flags;} fog_shaders[4096];
static _Thread_local struct {
    bool active,in_draw;
    double u,v;
    unsigned draws,reported,vol,serial,program_count;
    GLuint programs[64];
    uintptr_t parent;
    struct {uint32_t color;int stencil;bool valid;} before;
    GLint program,view[4],scissor[4],blend_src,blend_dst,stencil_func,stencil_ref,stencil_mask,stencil_write,stencil_fail,stencil_zfail,stencil_zpass,depth_func;
    GLboolean blend,depth,depth_write,stencil,scissor_on,cull;
} fog_trace;
static bool fog_trace_pixel_xy(double u,double v,const GLint view[4],int *x,int *y){
    if(!(u>=0&&u<1&&v>=0&&v<1)||view[2]<=0||view[3]<=0)return false;
    *x=view[0]+(int)(u*view[2]);*y=view[1]+(int)((1-v)*view[3]);
    if(*y>=view[1]+view[3])*y=view[1]+view[3]-1;
    return true;
}
typedef struct {uint32_t color;int stencil;bool valid;} FogPixel;
static bool fog_trace_gl(void){
    if(!wglGetCurrentContext())return false;
    fog_bind_fb=(void*)wglGetProcAddress("glBindFramebuffer");
    fog_bind_buffer=(void*)wglGetProcAddress("glBindBuffer");
    return (uintptr_t)fog_bind_fb>3&&(intptr_t)fog_bind_fb!=-1&&
        (uintptr_t)fog_bind_buffer>3&&(intptr_t)fog_bind_buffer!=-1;
}
static FogPixel fog_trace_pixel(void){
    FogPixel p={0,-1,false};GLint fb=0,view[4];int x,y;
    if(!fog_trace.active||!wglGetCurrentContext())return p;
    glGetIntegerv(0x8ca6,&fb);glGetIntegerv(GL_VIEWPORT,view);
    if(fb||!fog_trace_pixel_xy(fog_trace.u,fog_trace.v,view,&x,&y))return p;
    GLint read,buffer,pack,alignment,row,skip_rows,skip_pixels,bits;
    glGetIntegerv(0x8caa,&read);fog_bind_fb(0x8ca8,0);
    glGetIntegerv(GL_READ_BUFFER,&buffer);
    GLboolean twice=0;glGetBooleanv(GL_DOUBLEBUFFER,&twice);glReadBuffer(twice?GL_BACK:GL_FRONT);
    glGetIntegerv(0x88ed,&pack);fog_bind_buffer(0x88eb,0);
    glGetIntegerv(GL_PACK_ALIGNMENT,&alignment);glGetIntegerv(GL_PACK_ROW_LENGTH,&row);
    glGetIntegerv(GL_PACK_SKIP_ROWS,&skip_rows);glGetIntegerv(GL_PACK_SKIP_PIXELS,&skip_pixels);
    glPixelStorei(GL_PACK_ALIGNMENT,1);glPixelStorei(GL_PACK_ROW_LENGTH,0);
    glPixelStorei(GL_PACK_SKIP_ROWS,0);glPixelStorei(GL_PACK_SKIP_PIXELS,0);
    unsigned char rgba[4]={0};glReadPixels(x,y,1,1,GL_RGBA,GL_UNSIGNED_BYTE,rgba);
    p.color=((uint32_t)rgba[0]<<24)|((uint32_t)rgba[1]<<16)|((uint32_t)rgba[2]<<8)|rgba[3];p.valid=true;
    if(fog_trace.vol){
        glGetIntegerv(GL_STENCIL_BITS,&bits);
        if(bits>0){unsigned char s=0;glReadPixels(x,y,1,1,GL_STENCIL_INDEX,GL_UNSIGNED_BYTE,&s);p.stencil=s;}
    }
    glPixelStorei(GL_PACK_ALIGNMENT,alignment);glPixelStorei(GL_PACK_ROW_LENGTH,row);
    glPixelStorei(GL_PACK_SKIP_ROWS,skip_rows);glPixelStorei(GL_PACK_SKIP_PIXELS,skip_pixels);
    fog_bind_buffer(0x88eb,(GLuint)pack);glReadBuffer((GLenum)buffer);fog_bind_fb(0x8ca8,(GLuint)read);
    return p;
}
static uintptr_t fog_rva(uintptr_t p){return p>=image&&p-image<0x2000000?p-image:0;}
static int fog_shader_pre(DK2ML_Regs *r,void *u){
    (void)u;r->scratch[0]=r->rcx;r->scratch[1]=r->rdx;r->scratch[2]=r->r8;r->scratch[3]=0;
    read_at(r->r9,&r->scratch[3],sizeof r->scratch[3]);return DK2ML_CALL_ORIGINAL;
}
static void fog_shader_post(DK2ML_Regs *r,void *u){
    (void)u;uintptr_t manager=0;uint32_t h=(uint32_t)r->rax;
    if(!fog_trace_ready||h>=4096||!read_at((uintptr_t)fog_shader_global,&manager,sizeof manager)||manager!=r->scratch[0])return;
    if(!read_at(r->scratch[1],fog_shaders[h].vertex,159))fog_shaders[h].vertex[0]=0;
    if(!read_at(r->scratch[2],fog_shaders[h].fragment,159))fog_shaders[h].fragment[0]=0;
    fog_shaders[h].vertex[159]=fog_shaders[h].fragment[159]=0;fog_shaders[h].flags=r->scratch[3];
}
static void fog_shader_log(GLuint program){
    for(unsigned i=0;i<fog_trace.program_count;i++)if(fog_trace.programs[i]==program)return;
    if(!program||fog_trace.program_count>=64)return;
    fog_trace.programs[fog_trace.program_count++]=program;
    uintptr_t manager=0,table=0;uint32_t count=0;
    if(read_at((uintptr_t)fog_shader_global,&manager,sizeof manager)&&manager&&
       read_at(manager+0x20040,&table,sizeof table)&&table&&read_at(manager+0x20048,&count,sizeof count)&&count<=4096){
        for(uint32_t i=0;i<count;i++){
            uintptr_t obj=0;GLuint id=0;
            if(fog_shaders[i].fragment[0]&&read_at(table+(uintptr_t)i*sizeof obj,&obj,sizeof obj)&&
                read_at(obj,&id,sizeof id)&&id==program){
                api->Log("TOC FOG shader program=%u handle=%u vertex=%s fragment=%s flags=%llx",program,i,fog_shaders[i].vertex,fog_shaders[i].fragment,(unsigned long long)fog_shaders[i].flags);
                return;
            }
        }
    }
    api->Log("TOC FOG shader program=%u native path unavailable",program);
}
static int fog_game_pre(DK2ML_Regs *r,void *u){
    (void)r;(void)u;
    if(!fog_trace_ready)return DK2ML_CALL_ORIGINAL;
    bool down=api->IsGameFocused()&&(GetAsyncKeyState(VK_CONTROL)&0x8000)&&(GetAsyncKeyState(VK_MENU)&0x8000)&&(GetAsyncKeyState(VK_F9)&0x8000);
    if(down&&!fog_trace_down&&fog_trace_gl()){
        HWND w=WindowFromDC(wglGetCurrentDC());RECT rect;POINT p;
        if(w&&GetClientRect(w,&rect)&&GetCursorPos(&p)&&ScreenToClient(w,&p)&&rect.right>0&&rect.bottom>0&&p.x>=0&&p.y>=0&&p.x<rect.right&&p.y<rect.bottom){
            fog_trace.active=true;fog_trace.u=(p.x+.5)/rect.right;fog_trace.v=(p.y+.5)/rect.bottom;
            fog_trace.draws=fog_trace.reported=fog_trace.vol=fog_trace.program_count=0;fog_trace.in_draw=false;
            fog_trace.parent=0;fog_trace.serial++;
            api->Log("TOC FOG start #%u cursor=%ld,%ld viewport=%ld,%ld TOC=%d zoom=%.3f pitch=%.3f yaw=%.3f",fog_trace.serial,p.x,p.y,rect.right,rect.bottom,active,zoom,pitch,yaw);
        }
    }
    fog_trace_down=down;return DK2ML_CALL_ORIGINAL;
}
static void fog_game_post(DK2ML_Regs *r,void *u){
    (void)r;(void)u;if(!fog_trace.active)return;
    FogPixel p=fog_trace_pixel();api->Log("TOC FOG end #%u draws=%u reported=%u final=%08x valid=%d",fog_trace.serial,fog_trace.draws,fog_trace.reported,p.color,p.valid);
    fog_trace.active=false;fog_trace.in_draw=false;
}
static int fog_vol_pre(DK2ML_Regs *r,void *u){
    (void)u;r->scratch[0]=fog_trace.active;
    r->scratch[1]=fog_fix_volume;
    fog_fix_volume=fog_trace_ready&&render_mission_camera()!=0;
    if(fog_trace.active){fog_trace.vol++;FogPixel p=fog_trace_pixel();api->Log("TOC FOG volumetric entry rgba=%08x stencil=%d valid=%d",p.color,p.stencil,p.valid);}
    return DK2ML_CALL_ORIGINAL;
}
static void fog_vol_post(DK2ML_Regs *r,void *u){
    (void)u;fog_fix_volume=r->scratch[1]!=0;
    if(r->scratch[0]&&fog_trace.active&&fog_trace.vol){FogPixel p=fog_trace_pixel();api->Log("TOC FOG volumetric exit rgba=%08x stencil=%d valid=%d",p.color,p.stencil,p.valid);fog_trace.vol--;}
}
static int fog_vertex_pre(DK2ML_Regs *r,void *u){
    (void)u;r->scratch[0]=fog_trace.parent;
    if(fog_trace.active)fog_trace.parent=r->stack?(uintptr_t)r->stack[0]:0;
    return DK2ML_CALL_ORIGINAL;
}
static void fog_vertex_post(DK2ML_Regs *r,void *u){(void)u;if(fog_trace.active)fog_trace.parent=(uintptr_t)r->scratch[0];}
static int fog_trace_draw_pre(DK2ML_Regs *r,void *u){
    (void)u;r->scratch[0]=0;
    if(!fog_trace.active||fog_trace.in_draw||fog_trace.draws>=3000)return DK2ML_CALL_ORIGINAL;
    FogPixel p=fog_trace_pixel();if(!p.valid)return DK2ML_CALL_ORIGINAL;
    fog_trace.in_draw=true;fog_trace.draws++;fog_trace.before.color=p.color;fog_trace.before.stencil=p.stencil;
    glGetIntegerv(0x8b8d,&fog_trace.program);
    glGetIntegerv(GL_VIEWPORT,fog_trace.view);glGetIntegerv(GL_SCISSOR_BOX,fog_trace.scissor);
    fog_trace.blend=glIsEnabled(GL_BLEND);fog_trace.depth=glIsEnabled(GL_DEPTH_TEST);
    fog_trace.stencil=glIsEnabled(GL_STENCIL_TEST);fog_trace.scissor_on=glIsEnabled(GL_SCISSOR_TEST);fog_trace.cull=glIsEnabled(GL_CULL_FACE);
    glGetBooleanv(GL_DEPTH_WRITEMASK,&fog_trace.depth_write);
    glGetIntegerv(GL_BLEND_SRC,&fog_trace.blend_src);glGetIntegerv(GL_BLEND_DST,&fog_trace.blend_dst);
    glGetIntegerv(GL_DEPTH_FUNC,&fog_trace.depth_func);glGetIntegerv(GL_STENCIL_FUNC,&fog_trace.stencil_func);
    glGetIntegerv(GL_STENCIL_REF,&fog_trace.stencil_ref);glGetIntegerv(GL_STENCIL_VALUE_MASK,&fog_trace.stencil_mask);
    glGetIntegerv(GL_STENCIL_WRITEMASK,&fog_trace.stencil_write);glGetIntegerv(GL_STENCIL_FAIL,&fog_trace.stencil_fail);
    glGetIntegerv(GL_STENCIL_PASS_DEPTH_FAIL,&fog_trace.stencil_zfail);glGetIntegerv(GL_STENCIL_PASS_DEPTH_PASS,&fog_trace.stencil_zpass);
    r->scratch[0]=FOG_DRAW_TRACE;r->scratch[1]=r->stack?fog_rva(r->stack[0]):0;r->scratch[2]=r->rdx;r->scratch[3]=r->r8;
    return DK2ML_CALL_ORIGINAL;
}
static void fog_trace_draw_post(DK2ML_Regs *r,void *u){
    (void)u;if(!fog_trace.active||!(r->scratch[0]&FOG_DRAW_TRACE))return;
    FogPixel p=fog_trace_pixel();fog_trace.in_draw=false;
    if(!p.valid||(!fog_trace.vol&&p.color==fog_trace.before.color)||fog_trace.reported>=512)return;
    fog_trace.reported++;
    api->Log("TOC FOG draw=%u vol=%u caller=%llx parent=%llx program=%d rgba=%08x->%08x stencil=%d->%d raw-arg1=%llx arg2=%llx",fog_trace.draws,fog_trace.vol,(unsigned long long)r->scratch[1],(unsigned long long)fog_rva(fog_trace.parent),fog_trace.program,fog_trace.before.color,p.color,fog_trace.before.stencil,p.stencil,(unsigned long long)r->scratch[2],(unsigned long long)r->scratch[3]);
    api->Log("TOC FOG state viewport=%d,%d,%d,%d scissor=%d:%d,%d,%d,%d blend=%d:%x/%x depth=%d:%x/write%d cull=%d stencil=%d:%x/ref%d/mask%x/write%x/ops%x,%x,%x",fog_trace.view[0],fog_trace.view[1],fog_trace.view[2],fog_trace.view[3],fog_trace.scissor_on,fog_trace.scissor[0],fog_trace.scissor[1],fog_trace.scissor[2],fog_trace.scissor[3],fog_trace.blend,fog_trace.blend_src,fog_trace.blend_dst,fog_trace.depth,fog_trace.depth_func,fog_trace.depth_write,fog_trace.cull,fog_trace.stencil,fog_trace.stencil_func,fog_trace.stencil_ref,fog_trace.stencil_mask,fog_trace.stencil_write,fog_trace.stencil_fail,fog_trace.stencil_zfail,fog_trace.stencil_zpass);
    fog_shader_log((GLuint)fog_trace.program);
}
static int fog_draw_pre(DK2ML_Regs *r,void *u){
    // Apply the correction independently of manual tracing. The tracer then
    // sees the actual draw state, including the disabled depth test.
    bool changed=fog_fix_begin(r);
    int action=fog_trace_draw_pre(r,u);
    if(changed)r->scratch[0]|=FOG_DRAW_DEPTH_DISABLED;
    return action;
}
static void fog_draw_post(DK2ML_Regs *r,void *u){
    // Restore before any diagnostic readback or subsequent rendering.
    if(r->scratch[0]&FOG_DRAW_DEPTH_DISABLED)glEnable(GL_DEPTH_TEST);
    fog_trace_draw_post(r,u);
}
static void install_fog_trace(void){
    if(!camera_114b)return;
    // Exact 114-B offsets from GIBe's already validated diagnostic contract.
    const uintptr_t vol=image+0x147310,request=image+0x1b21b0;
    const unsigned char table_code[]={0x48,0x8b,0x05,0x24,0x3a,0xef,0x00,0x85,0xd2,0x78,0x15,0x3b,0x90,0x48,0x00,0x02,0x00,0x7d,0x0d,0x48,0x8b,0x80,0x40,0x00,0x02,0x00,0x48,0x8d,0x14,0xd0,0xeb,0x07,0x48,0x8b,0x90,0x40,0x00,0x02,0x00,0x48,0x8b,0x1a,0x8b,0x0b};
    unsigned char bytes[sizeof table_code];int32_t rel;
    if((uintptr_t)api->ResolveSymbol("GameRenderer::RenderVolumetricHumanFOV")==vol&&
       (uintptr_t)api->ResolveSymbol("CShaderManager::RequestShader")==request&&
       read_at(vol+0x4d,bytes,sizeof bytes)&&!memcmp(bytes,table_code,sizeof bytes)&&read_at(vol+0x50,&rel,4)){
        fog_shader_global=(const unsigned char*)(vol+0x54+rel);
        if(!hook_named("CShaderManager::RequestShader",0x1b21b0,fog_shader_pre,fog_shader_post))fog_shader_global=NULL;
    }
    fog_trace_ready=hook_named("GameRenderer::RenderGame",0x144d50,fog_game_pre,fog_game_post)&&
        hook_named("GameRenderer::RenderVolumetricHumanFOV",0x147310,fog_vol_pre,fog_vol_post)&&
        hook_named("Render::DrawVertexArray",0x1a9a10,fog_vertex_pre,fog_vertex_post)&&
        hook_named("Render::ActualDrawCall",0x1a9950,fog_draw_pre,fog_draw_post);
    api->Log("TOC FOG diagnostic %s; shader attribution %s; Ctrl+Alt+F9",fog_trace_ready?"ready":"unavailable",fog_shader_global?"ready":"unavailable");
}
#endif
