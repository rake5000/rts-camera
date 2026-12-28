#ifndef DK2_TOC_FOG_COVERAGE_H
#define DK2_TOC_FOG_COVERAGE_H
#include <GL/gl.h>
#include "../rts_camera/fog_coverage_math.h"
/* Observed in the paired 1.0.30-dev traces: return 0x147bae,
   six elements, null first argument at DrawBufferObject, inside the native volumetric pass.
   Never change the FOV-volume stencil construction draws. */
static bool fog_fix_target(bool owned_volume,uintptr_t caller,uint64_t arg1,uint64_t arg2){
    return owned_volume&&caller==0x147bae&&arg1==0&&(uint32_t)arg2==6;
}
// 116 final quad is the reference overload; other calls/overloads are excluded.
static bool fog_fix_target_116(bool owned_volume,uintptr_t caller,uintptr_t quad){
    return owned_volume&&caller==0x160442&&quad!=0;
}
static bool fog_fix_state_matches(bool depth,bool depth_write,bool stencil,bool blend,
    GLint depth_func,GLint stencil_func,GLint stencil_ref,GLint stencil_mask,
    GLint blend_src,GLint blend_dst){
    return depth&&!depth_write&&stencil&&blend&&depth_func==GL_GEQUAL&&
        stencil_func==GL_EQUAL&&stencil_ref==0&&stencil_mask==0xf&&
        blend_src==GL_DST_COLOR&&blend_dst==GL_SRC_COLOR;
}
static uintptr_t fog_rva(uintptr_t p){return p>=image&&p-image<0x2000000?p-image:0;}
static bool fog_coverage_ready,fog_coverage_reported,fog_coverage_fallback_reported;
static _Thread_local uintptr_t fog_coverage_renderer;
static _Thread_local struct {
    uintptr_t vertices;
    float original[4][3];
    GLint program,projection_loc;
    float projection[16];
    bool projection_changed;
} fog_coverage_save;
static GLint (APIENTRY *fog_get_uniform_location)(GLuint,const char*);
static void (APIENTRY *fog_get_uniform_fv)(GLuint,GLint,GLfloat*);
static void (APIENTRY *fog_uniform_matrix)(GLint,GLsizei,GLboolean,const GLfloat*);
static bool fog_coverage_proc(void){
    if(fog_get_uniform_location&&fog_get_uniform_fv&&fog_uniform_matrix)return true;
    fog_get_uniform_location=(void*)wglGetProcAddress("glGetUniformLocation");
    fog_get_uniform_fv=(void*)wglGetProcAddress("glGetUniformfv");
    fog_uniform_matrix=(void*)wglGetProcAddress("glUniformMatrix4fv");
    if((uintptr_t)fog_get_uniform_location<=3||(intptr_t)fog_get_uniform_location==-1||
       (uintptr_t)fog_get_uniform_fv<=3||(intptr_t)fog_get_uniform_fv==-1||
       (uintptr_t)fog_uniform_matrix<=3||(intptr_t)fog_uniform_matrix==-1){
        fog_get_uniform_location=NULL;fog_get_uniform_fv=NULL;fog_uniform_matrix=NULL;return false;
    }
    return true;
}
static void fog_coverage_fallback(const char *reason){
    if(!fog_coverage_fallback_reported){api->Log("TOC FOG coverage retained native quad: %s",reason);fog_coverage_fallback_reported=true;}
}
static bool fog_quad_positions(const unsigned char bytes[96],float plane,float hx,float hz){
    // Exact 114-B and 116 stack construction (116 at 0x15af56..0x15afad):
    // (-X,Y,+Z), (+X,Y,+Z), (+X,Y,-Z), (-X,Y,-Z).
    for(int i=0;i<4;i++){
        float p[3];memcpy(p,bytes+24*i,12);
        float x=(i==0||i==3)?-hx:hx,z=i<2?hz:-hz;
        if(!isfinite(p[0])||!isfinite(p[1])||!isfinite(p[2])||
            fabsf(p[0]-x)>.01f||fabsf(p[1]-plane)>.01f||fabsf(p[2]-z)>.01f)return false;
    }
    return true;
}
static bool fog_write_positions(uintptr_t pos,const float positions[4][3]){
    bool ok=true;
    for(int i=0;i<4;i++)if(!write_at(pos+24*i,positions[i],sizeof positions[i]))ok=false;
    return ok;
}
static void fog_exterior_pre(DK2ML_Regs *r);
static void toc_capture_quad(DK2ML_Regs *r,bool after);
static int fog_coverage_pre(DK2ML_Regs *r,void *u){
    (void)u;r->scratch[0]=r->scratch[2]=0;
    if(capture_render_stages)toc_capture_quad(r,false);
    // Exterior runs outside RenderVolumetricHumanFOV. Its own quad has
    // world-aligned UVs and a separate stencil test.
    if(camera_116&&fog_coverage_ready&&r->stack&&fog_rva(r->stack[0])==0x162c3fu){
        fog_exterior_pre(r);
        return DK2ML_CALL_ORIGINAL;
    }
    uintptr_t renderer=fog_coverage_renderer;
    // 114-B uses DrawBufferObject; 116 submits the stack quad directly to
    // the decorated DrawQuad reference overload. The caller identifies the
    // final multiplicative pass, not either FOV-volume stencil submission.
    if(!fog_coverage_ready||!renderer||fog_coverage_save.vertices||!r->stack||!wglGetCurrentContext())return DK2ML_CALL_ORIGINAL;
    uintptr_t caller=fog_rva(r->stack[0]);
    if(camera_116?!fog_fix_target_116(true,caller,r->rcx):
        (!fog_fix_target(true,caller,r->rcx,DK2ML_Arg(r,4))||!r->r8))return DK2ML_CALL_ORIGINAL;
    GLint fb=0,df=0,sf=0,sr=0,sm=0,src=0,dst=0;GLboolean write=GL_TRUE;
    glGetIntegerv(0x8ca6,&fb);
    // The exact owned native FOV draw identifies the scene pass, regardless
    // of whether MSAA uses framebuffer 0 or FXAA/None use an offscreen FBO.
    // Never bind, copy or resolve a framebuffer here.
    if(!glIsEnabled(GL_DEPTH_TEST)||!glIsEnabled(GL_STENCIL_TEST)||!glIsEnabled(GL_BLEND)){
        fog_coverage_fallback("native draw enables");return DK2ML_CALL_ORIGINAL;
    }
    glGetBooleanv(GL_DEPTH_WRITEMASK,&write);
    glGetIntegerv(GL_DEPTH_FUNC,&df);glGetIntegerv(GL_STENCIL_FUNC,&sf);
    glGetIntegerv(GL_STENCIL_REF,&sr);glGetIntegerv(GL_STENCIL_VALUE_MASK,&sm);
    glGetIntegerv(GL_BLEND_SRC,&src);glGetIntegerv(GL_BLEND_DST,&dst);
    if(!fog_fix_state_matches(true,write!=0,true,true,df,sf,sr,sm,src,dst)){
        fog_coverage_fallback("native draw state");return DK2ML_CALL_ORIGINAL;
    }
    // Three descriptors, first position at +8, index=0, size=3, native
    // attribute-type enum=6, stride=24. Verified wrapper at 0x1a9af0
    // and call-site constants 0x76bd30/0x76bd10/0x76bf90.
    unsigned char descriptors[104],vertices[96];uintptr_t pos=0;
    uint32_t count=0,idx=0,size=0,type=0,stride=0;
    if(camera_116)pos=(uintptr_t)r->rcx;
    else{
        if(!read_at(r->r8,descriptors,sizeof descriptors)){fog_coverage_fallback("attribute list");return DK2ML_CALL_ORIGINAL;}
        memcpy(&count,descriptors,4);memcpy(&pos,descriptors+8,8);
        memcpy(&idx,descriptors+16,4);memcpy(&type,descriptors+20,4);
        memcpy(&size,descriptors+24,4);memcpy(&stride,descriptors+32,4);
        if(count!=3||idx!=0||type!=6||size!=3||stride!=24){
            fog_coverage_fallback("quad attribute contract");return DK2ML_CALL_ORIGINAL;
        }
    }
    if(!pos||!read_at(pos,vertices,sizeof vertices)){fog_coverage_fallback("native quad read");return DK2ML_CALL_ORIGINAL;}
    // Disassembly proves m_map width/height/depth bounds at 0x230..0x23c,
    // native camera view at 0x558 and projection upload at 0x5dc.
    int map_size[2];float depth[2],view[16],projection[16];
    if(!read_at(renderer+0x230,map_size,sizeof map_size)||map_size[0]<=0||map_size[1]<=0||
       !read_at(renderer+0x238,depth,sizeof depth)||!isfinite(depth[0])||!isfinite(depth[1])||depth[1]<depth[0]||
       !read_at(renderer+0x558,view,sizeof view)||!read_at(renderer+0x5dc,projection,sizeof projection)){
        fog_coverage_fallback("native renderer inputs");return DK2ML_CALL_ORIGINAL;
    }
    float hx=map_size[0]*.5f+depth[1]-depth[0],hz=map_size[1]*.5f+depth[1]-depth[0];
    FogCoverage fit;
    if(!fog_quad_positions(vertices,depth[0],hx,hz)||!fog_fit_plane(view,projection,depth[0],hx,hz,&fit)){
        fog_coverage_fallback("native quad or viewport-plane intersection");return DK2ML_CALL_ORIGINAL;
    }
    if(fit.min_x>=-hx&&fit.max_x<=hx&&fit.min_z>=-hz&&fit.max_z<=hz&&!fit.far_depth)return DK2ML_CALL_ORIGINAL;
    float adjusted[16];GLint program=0,loc=-1;
    if(fit.far_depth){
        // Native depth test remains enabled. Only the overlay's projection
        // z column is replaced when its plane would otherwise be clipped.
        // Match the exact current uniform before touching it.
        GLdouble range[2];glGetDoublev(GL_DEPTH_RANGE,range);
        if(range[0]!=0||range[1]!=1||!fog_coverage_proc()){fog_coverage_fallback("far-depth prerequisites");return DK2ML_CALL_ORIGINAL;}
        glGetIntegerv(0x8b8d,&program);
        if(program<=0||(loc=fog_get_uniform_location((GLuint)program,"inProjMatrix"))<0){
            fog_coverage_fallback("native projection uniform");return DK2ML_CALL_ORIGINAL;
        }
        float actual[16];fog_get_uniform_fv((GLuint)program,loc,actual);
        if(memcmp(actual,projection,sizeof actual)){fog_coverage_fallback("projection uniform mismatch");return DK2ML_CALL_ORIGINAL;}
        fog_far_depth_projection(projection,adjusted);
    }
    float positions[4][3];
    for(int i=0;i<4;i++){
        memcpy(fog_coverage_save.original[i],vertices+24*i,12);
        if(fit.viewport){memcpy(positions[i],fit.corners[i],12);continue;}
        positions[i][0]=(i==0||i==3)?fit.min_x:fit.max_x;
        positions[i][1]=depth[0];positions[i][2]=i<2?fit.max_z:fit.min_z;
    }
    // Write only XYZ; neither UVs nor colors are touched. Roll back even
    // partial writes before returning without a registered transaction.
    if(!fog_write_positions(pos,positions)){
        if(!fog_write_positions(pos,fog_coverage_save.original))api->Log("TOC FOG coverage: partial vertex rollback failed.");
        fog_coverage_fallback("vertex write");return DK2ML_CALL_ORIGINAL;
    }
    fog_coverage_save.vertices=pos;fog_coverage_save.projection_changed=fit.far_depth;
    fog_coverage_save.program=program;fog_coverage_save.projection_loc=loc;
    if(fit.far_depth){
        memcpy(fog_coverage_save.projection,projection,sizeof projection);
        fog_uniform_matrix(loc,1,GL_FALSE,adjusted);
    }
    r->scratch[0]=pos;
    if(!fog_coverage_reported){
        api->Log("TOC FOG coverage: native half %.3f/%.3f plane %.3f -> X %.3f..%.3f Z %.3f..%.3f far-depth=%d framebuffer=%d",
            hx,hz,depth[0],fit.min_x,fit.max_x,fit.min_z,fit.max_z,fit.far_depth,fb);
        fog_coverage_reported=true;
    }
    return DK2ML_CALL_ORIGINAL;
}
static void fog_coverage_post(DK2ML_Regs *r,void *u){
    (void)u;
    if(r->scratch[2])glEnable(GL_CULL_FACE);
    if(capture_render_stages)toc_capture_quad(r,true);
    if(!r->scratch[0]||r->scratch[0]!=fog_coverage_save.vertices)return;
    if(fog_coverage_save.projection_changed){
        GLint program=0;glGetIntegerv(0x8b8d,&program);
        if(program==fog_coverage_save.program)
            fog_uniform_matrix(fog_coverage_save.projection_loc,1,GL_FALSE,fog_coverage_save.projection);
        else api->Log("TOC FOG coverage: native program changed during draw; projection restore unavailable.");
    }
    if(!fog_write_positions(fog_coverage_save.vertices,fog_coverage_save.original))
        api->Log("TOC FOG coverage: native stack vertex restore failed.");
    fog_coverage_save.vertices=0;fog_coverage_save.projection_changed=false;
}
// Scope the correction to the renderer copy of the active TOC mission camera.
static int fog_vol_pre(DK2ML_Regs *r,void *u){
    (void)u;r->scratch[0]=fog_coverage_renderer;
    uintptr_t renderer=(uintptr_t)DK2ML_Arg(r,0),mission=render_scene_camera(renderer);
    fog_coverage_renderer=fog_coverage_ready&&mission&&renderer&&
        render_camera_matches(renderer+renderer_camera_off,mission)?renderer:0;
    return DK2ML_CALL_ORIGINAL;
}
static void fog_vol_post(DK2ML_Regs *r,void *u){
    (void)u;fog_coverage_renderer=(uintptr_t)r->scratch[0];
}
static void install_fog_coverage(void){
    if(!(camera_114b||camera_116))return;
    if(camera_116){
        // LEA RCX,[RSP+30] and the complete direct CALL to the reference
        // overload. Exact identity, geometry and GL state still gate use.
        static const unsigned char expected115[]={0x48,0x8d,0x4c,0x24,0x30,0xe8,0xee,0xca,0x06,0x00};
        unsigned char actual[sizeof expected115];
        fog_coverage_ready=renderer_camera_off==0x528&&renderer_map_off==0x230&&
            renderer_map_width_off==0&&renderer_map_height_off==4&&renderer_map_depth_off==8&&
            api->GetTypeSize("Camera")==376&&api->GetTypeSize("GameRenderer")==117376&&
            api->GetTypeSize("Render2D::Quad")==96&&
            read_at(image+0x160438,actual,sizeof actual)&&!memcmp(actual,expected115,sizeof actual)&&
            hook_named("?RenderVolumetricHumanFOV@GameRenderer@@AEAAXXZ",0x15fbf0,fog_vol_pre,fog_vol_post)&&
            hook_named("?DrawQuad@Render2D@@YAXAEBUQuad@1@@Z",0x1ccf30,fog_coverage_pre,fog_coverage_post);
        api->Log("TOC FOG viewport coverage %s (116)",fog_coverage_ready?"ready":"unavailable");
        return;
    }
    // Full native argument/stride setup and exact rel32 target. The mapped
    // image identity has already been checked by TOC.
    static const unsigned char expected[]={0xc7,0x45,0xf0,0x03,0,0,0,0xc7,0x45,0x10,0x18,0,0,0,
        0xc7,0x45,0x30,0x18,0,0,0,0xc7,0x45,0x50,0x18,0,0,0,
        0xc7,0x44,0x24,0x20,0x06,0,0,0,0xe8,0x42,0x1f,0x06,0};
    unsigned char bytes[sizeof expected];
    fog_coverage_ready=renderer_camera_off==0x528&&renderer_map_off==0x230&&
        renderer_map_width_off==0&&renderer_map_height_off==4&&renderer_map_depth_off==8&&
        read_at(image+0x147b85,bytes,sizeof bytes)&&!memcmp(bytes,expected,sizeof bytes)&&
        hook_named("GameRenderer::RenderVolumetricHumanFOV",0x147310,fog_vol_pre,fog_vol_post)&&
        hook_named("Render::DrawBufferObject",0x1a9af0,fog_coverage_pre,fog_coverage_post);
    api->Log("TOC FOG viewport coverage %s (114-B)",fog_coverage_ready?"ready":"unavailable");
}
#endif
