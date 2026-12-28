#ifndef DK2_TOC_AO_FOG_PLANE_H
#define DK2_TOC_AO_FOG_PLANE_H
// Keep the game's VAO, triangle list, model placement and stencil ops.
// The small replacement shader changes only how the roof is clipped.
static _Thread_local struct {
    HGLRC context;
    GLuint program;
    GLint position,clip,min_inv_w;
} ao_plane;
static GLint (APIENTRY *ap_attrib)(GLuint,const char*);
static void (APIENTRY *ap_bind_attrib)(GLuint,GLuint,const char*);
static void (APIENTRY *ap_elements)(GLenum,GLsizei,GLenum,const void*,GLsizei);
static void (APIENTRY *ap_uniform1f)(GLint,GLfloat);
static bool ap_ready(GLuint native){
    HGLRC context=wglGetCurrentContext();if(!context)return false;
    if(ao_plane.context!=context){
        memset(&ao_plane,0,sizeof ao_plane);
        if(!aq_draw_bindings())return false;
        ap_attrib=(void*)wglGetProcAddress("glGetAttribLocation");
        ap_bind_attrib=(void*)wglGetProcAddress("glBindAttribLocation");
        ap_elements=(void*)wglGetProcAddress("glDrawElementsInstanced");
        ap_uniform1f=(void*)wglGetProcAddress("glUniform1f");
        if(!ao_valid_proc((uintptr_t)ap_attrib)||!ao_valid_proc((uintptr_t)ap_bind_attrib)||
           !ao_valid_proc((uintptr_t)ap_elements)||!ao_valid_proc((uintptr_t)ap_uniform1f))return false;
        ao_plane.context=context;
        ao_plane.position=-1;
    }
    GLint slot=ap_attrib(native,"inPosition");
    if(slot<0)return false;
    if(slot==ao_plane.position)return ao_plane.program!=0;
    if(ao_plane.program)aq_delete_program(ao_plane.program);
    ao_plane.position=slot;ao_plane.program=0;
    GLuint v=aq_compile(0x8b31,"#version 140\n"
        "in vec3 inPosition; uniform mat4 roofClip;"
        "void main(){gl_Position=vec4(inPosition,1.0)*roofClip;}\n");
    GLuint f=aq_compile(0x8b30,"#version 140\n"
        "uniform float minInvW; out vec4 color;"
        "void main(){if(gl_FragCoord.w<minInvW)discard;color=vec4(0.0);}\n");
    GLuint p=0;
    if(v&&f&&(p=aq_create_program())){
        aq_attach(p,v);aq_attach(p,f);ap_bind_attrib(p,(GLuint)slot,"inPosition");aq_link(p);
        GLint linked=0;ao_get_program(p,0x8b82,&linked);
        if(linked){
            ao_plane.clip=fog_get_uniform_location(p,"roofClip");
            ao_plane.min_inv_w=fog_get_uniform_location(p,"minInvW");
            if(ao_plane.clip>=0&&ao_plane.min_inv_w>=0)ao_plane.program=p;
        }
        if(!ao_plane.program)aq_delete_program(p);
    }
    if(v)aq_delete_shader(v);
    if(f)aq_delete_shader(f);
    return ao_plane.program!=0;
}
// One requested scene only. Observe native draws before any replacement.
// Keep the original production caller, shader and stencil checks independent.
static _Thread_local struct {
    unsigned caller,quad,state,stencil,shader,camera,map,uniforms,geometry,applied;
    unsigned draws,unknown,exterior,height,writes,clears,legacy,exact;
} fog_probe;
static void fog_probe_draw(DK2ML_Regs *r,bool arrays){
    if(!r->stack)return;
    ++fog_probe.draws;
    GLint program=0,mask=0,ref=0,pass=GL_KEEP,fail=GL_KEEP,zfail=GL_KEEP;
    glGetIntegerv(0x8b8d,&program);
    int h=program>0?ao_shader_handle((GLuint)program):-1;
    if(h<0)++fog_probe.unknown;
    const char *frag=h<0?"unknown":ao_paths[h].fragment;
    bool grid=ao_path_is(frag,"map_exterior.frag");
    bool height=ao_path_is(frag,"height_fog.frag")||ao_path_is(frag,"height_fog_new.frag");
    if(capture_render_stages)toc_capture_draw(frag,height,grid);
    bool stencil=glIsEnabled(GL_STENCIL_TEST)!=0;
    if(stencil){
        glGetIntegerv(GL_STENCIL_WRITEMASK,&mask);
        if(mask&0x40){
            glGetIntegerv(GL_STENCIL_PASS_DEPTH_PASS,&pass);
            glGetIntegerv(GL_STENCIL_PASS_DEPTH_FAIL,&zfail);
            glGetIntegerv(GL_STENCIL_FAIL,&fail);
        }
    }
    bool writer=pass!=GL_KEEP||fail!=GL_KEEP||zfail!=GL_KEEP;
    uintptr_t caller=fog_rva(r->stack[0]);
    unsigned count=(unsigned)DK2ML_Arg(r,arrays?2:1);
    bool legacy=caller==0x1c9c29u&&!arrays&&count==6&&DK2ML_Arg(r,0)==GL_TRIANGLES;
    if(!writer&&!grid&&!height&&!legacy)return;
    glGetIntegerv(GL_STENCIL_REF,&ref);
    bool sets=writer&&(ref&0x40)&&(pass==GL_REPLACE||zfail==GL_REPLACE||fail==GL_REPLACE);
    bool log=false;
    if(grid&&++fog_probe.exterior<=3)log=true;
    if(height&&++fog_probe.height<=3)log=true;
    if(legacy&&++fog_probe.legacy<=6)log=true;
    if(sets&&++fog_probe.writes<=12)log=true;
    if(writer&&!sets&&++fog_probe.clears<=6)log=true;
    // Ordinary objects write a full mask and can exhaust the sample
    // budget before the dedicated fog pass. Reserve its own samples.
    if(writer&&mask==0x40&&++fog_probe.exact<=12)log=true;
    if(!log)return;
    GLint fb=0,depth_func=0,func=0;
    glGetIntegerv(0x8ca6,&fb);
    glGetIntegerv(GL_DEPTH_FUNC,&depth_func);
    glGetIntegerv(GL_STENCIL_FUNC,&func);
    api->Log("TOC FOG draw %u: rva=%x arrays=%d mode=%x count=%u fb=%d program=%d frag=%s depth=%d/%x stencil=%d/%x mask=%x ref=%x fail/zfail/pass=%x/%x/%x",
        fog_probe.draws,(unsigned)caller,(int)arrays,(unsigned)DK2ML_Arg(r,0),count,fb,program,frag,
        (int)glIsEnabled(GL_DEPTH_TEST),depth_func,(int)stencil,func,mask,ref,fail,zfail,pass);
    if(sets&&h>=0&&ao_path_is(ao_paths[h].vertex,"unified.vert")){
        GLint loc=fog_get_uniform_location((GLuint)program,"inModelMatrix[0]");
        if(loc>=0){
            float model[16]={0};
            fog_get_uniform_fv((GLuint)program,loc,model);
            api->Log("TOC FOG writer model: diagonal=%g/%g/%g translation=%g/%g/%g",
                model[0],model[5],model[10],model[3],model[7],model[11]);
        }
    }
}
static void fog_probe_finish(void){
    float eye[3]={0};
    if(read_at(ao_experiment.renderer+renderer_camera_off+12,eye,sizeof eye))
        api->Log("TOC FOG pose: eye=%g/%g/%g pitch=%g",eye[0],eye[1],eye[2],pitch);
    api->Log("TOC FOG scene: draws=%u unknown=%u exterior=%u height=%u bit40Replace=%u otherWriters=%u",
        fog_probe.draws,fog_probe.unknown,fog_probe.exterior,fog_probe.height,fog_probe.writes,fog_probe.clears);
    api->Log("TOC FOG capture: caller=%u quad=%u depth/stencil=%u bit40=%u shader=%u camera=%u map=%u uniforms=%u geometry=%u applied=%u",
        fog_probe.caller,fog_probe.quad,fog_probe.state,fog_probe.stencil,fog_probe.shader,
        fog_probe.camera,fog_probe.map,fog_probe.uniforms,fog_probe.geometry,fog_probe.applied);
    fog_diagnostics=false;
}
// 116 DrawQuad at 0x162c3a projects screen corners onto Y=0, then
// sets Y=-0.01 and applies world-space texture scales. A ray pointing
// above the horizon intersects behind the eye, inverting the quad.
typedef struct {float x,y,z,u,v; uint32_t color;} FogExteriorVertex;
_Static_assert(sizeof(FogExteriorVertex)==24,"native exterior vertex stride");
static bool fog_exterior_fit(FogExteriorVertex q[4],const float view[16],const float proj[16]){
    const float plane=-.01f;
    if(proj[14]!=-1||proj[15]!=0)return false;
    bool clipped=false;
    float scale=0;
    for(int i=0;i<4;i++){
        if(q[i].y!=plane||q[i].color!=0xffffffffu)return false;
        float w=-(view[8]*q[i].x+view[9]*plane+view[10]*q[i].z+view[11]);
        float z=proj[11]-proj[10]*w;
        if(!isfinite(w)||w<=0||z>=w)clipped=true;
        if(!scale&&isfinite(q[i].z)&&fabsf(q[i].z)>.001f&&isfinite(q[i].v))
            scale=q[i].v/q[i].z;
    }
    if(!clipped||!isfinite(scale)||scale<=0)return false;
    double m[4][4],inv[4][4];
    if(!fog_clip_matrices(view,proj,m,inv))return false;
    // The grid shader uses the direction from the eye to each fragment.
    // Keep every vertex on its own corner ray. Where the ground is out
    // of reach, stop just inside the far clip, even above the horizon.
    // A flat rectangle at ground height cannot cover those pixels.
    FogExteriorVertex fitted[4];
    for(int i=0;i<4;i++){
        double x=(i==0||i==3)?1.001:-1.001,y=i<2?-1.001:1.001;
        double a[3],b[3];
        if(!fog_unproject(inv,x,y,-1,a)||!fog_unproject(inv,x,y,1,b))return false;
        double dy=b[1]-a[1],t=.98;
        if(dy < -1e-8&&a[1]>plane)t=fmin(t,(plane-a[1])/dy);
        double point[3];
        for(int k=0;k<3;k++){
            point[k]=a[k]+t*(b[k]-a[k]);
            if(!isfinite(point[k])||fabs(point[k])>20000)return false;
        }
        fitted[i]=(FogExteriorVertex){(float)point[0],(float)point[1],(float)point[2],
            (float)(point[0]/15.0),(float)(point[2]*scale),q[i].color};
    }
    memcpy(q,fitted,sizeof fitted);
    return true;
}
static void fog_exterior_pre(DK2ML_Regs *r){
    if(!ao_experiment.active||!ao_experiment.correct||!r->rcx||
       glIsEnabled(GL_DEPTH_TEST)||!glIsEnabled(GL_STENCIL_TEST))return;
    GLint program=0,func=0,ref=0;
    glGetIntegerv(0x8b8d,&program);
    glGetIntegerv(GL_STENCIL_FUNC,&func);
    glGetIntegerv(GL_STENCIL_REF,&ref);
    if(program<=0||func!=GL_NOTEQUAL||ref!=0x10)return;
    int h=ao_shader_handle((GLuint)program);
    if(h<0){ao_snapshot_programs();h=ao_shader_handle((GLuint)program);}
    if(h<0||!ao_path_is(ao_paths[h].fragment,"map_exterior.frag"))return;
    static _Thread_local _Alignas(16) FogExteriorVertex copy[4];
    float view[16],proj[16];
    uintptr_t renderer=ao_experiment.renderer;
    if(!read_at(r->rcx,copy,sizeof copy)||!read_at(renderer+0x558,view,sizeof view)||
       !read_at(renderer+0x5dc,proj,sizeof proj))return;
    bool fitted=fog_exterior_fit(copy,view,proj);
    if(fitted)DK2ML_SetArg(r,0,(uintptr_t)copy);
    if(fog_diagnostics)api->Log("TOC FOG exterior: fitted=%d xz=(%g,%g) (%g,%g) (%g,%g) (%g,%g)",
        (int)fitted,copy[0].x,copy[0].z,copy[1].x,copy[1].z,copy[2].x,copy[2].z,copy[3].x,copy[3].z);
}
static bool ao_fog_plane_replace(DK2ML_Regs *r,bool arrays){
    if(!ao_experiment.correct||!r->stack)return false;
    uintptr_t caller=fog_rva(r->stack[0]);
    if(caller!=(arrays?AO_ROOF_ARRAYS:AO_ROOF_ELEMENTS))return false;
    if(fog_diagnostics)++fog_probe.caller;
    unsigned count=(unsigned)DK2ML_Arg(r,arrays?2:1);
    if(!ao_roof_draw(caller,arrays,(unsigned)DK2ML_Arg(r,0),count,(unsigned)DK2ML_Arg(r,2)))return false;
    if(fog_diagnostics)++fog_probe.quad;
    if(glIsEnabled(GL_DEPTH_TEST)||!glIsEnabled(GL_STENCIL_TEST))return false;
    if(fog_diagnostics)++fog_probe.state;
    // The verified top face is a depth-independent replacement of bit 40
    // on both faces. This is intentionally not a broad shader or GL hook.
    GLint front[4],back[4],p=0,bits=0;
    glGetIntegerv(GL_STENCIL_FUNC,&front[0]);glGetIntegerv(GL_STENCIL_REF,&front[1]);
    glGetIntegerv(GL_STENCIL_WRITEMASK,&front[2]);glGetIntegerv(GL_STENCIL_PASS_DEPTH_PASS,&front[3]);
    glGetIntegerv(0x8800,&back[0]);glGetIntegerv(0x8ca3,&back[1]);glGetIntegerv(0x8ca5,&back[2]);
    glGetIntegerv(0x8803,&back[3]);
    if(fog_diagnostics&&fog_probe.state<=3)
        api->Log("TOC FOG stencil: front=%x/%x/%x/%x back=%x/%x/%x/%x",
            front[0],front[1],front[2],front[3],back[0],back[1],back[2],back[3]);
    if(!ao115_fog_top_state((unsigned)front[0],(unsigned)front[1],(unsigned)front[2],(unsigned)front[3])||
       !ao115_fog_top_state((unsigned)back[0],(unsigned)back[1],(unsigned)back[2],(unsigned)back[3]))return false;
    if(fog_diagnostics)++fog_probe.stencil;
    glGetIntegerv(GL_STENCIL_BITS,&bits);if(bits<7)return false;
    glGetIntegerv(0x8b8d,&p);if(p<=0)return false;
    int h=ao_shader_handle((GLuint)p);
    if(h<0){ao_snapshot_programs();h=ao_shader_handle((GLuint)p);}
    if(fog_diagnostics&&fog_probe.stencil<=3)
        api->Log("TOC FOG shader: bits=%d program=%d handle=%d vertex=%s fragment=%s",
            bits,p,h,h<0?"unknown":ao_paths[h].vertex,h<0?"unknown":ao_paths[h].fragment);
    if(h<0||!ao_path_is(ao_paths[h].vertex,"unified.vert")||!ao_path_is(ao_paths[h].fragment,"unified.frag"))return false;
    if(fog_diagnostics)++fog_probe.shader;
    // Use this roof instance and the current mission camera.
    uintptr_t renderer=ao_experiment.renderer,mission=render_scene_camera(renderer);
    if(!renderer||!mission||!render_camera_matches(renderer+renderer_camera_off,mission))return false;
    if(fog_diagnostics)++fog_probe.camera;
    uintptr_t map=renderer+renderer_map_off;
    int w=0,hgt=0;float depth[2],model[12],view[16],proj[16];
    if(!read_at(map+renderer_map_width_off,&w,sizeof w)||!read_at(map+renderer_map_height_off,&hgt,sizeof hgt)||w<=0||hgt<=0||
       !read_at(map+renderer_map_depth_off,depth,sizeof depth)||!isfinite(depth[0]))return false;
    if(fog_diagnostics)++fog_probe.map;
    GLint ml=fog_get_uniform_location((GLuint)p,"inModelMatrix[0]"),vl=fog_get_uniform_location((GLuint)p,"inViewMatrix"),
        pl=fog_get_uniform_location((GLuint)p,"inProjMatrix");
    if(ml<0||vl<0||pl<0)return false;
    fog_get_uniform_fv((GLuint)p,ml,model);fog_get_uniform_fv((GLuint)p,vl,view);fog_get_uniform_fv((GLuint)p,pl,proj);
    if(fog_diagnostics&&++fog_probe.uniforms<=3)
        api->Log("TOC FOG geometry: map=%dx%d bottom=%g model=(%g %g %g %g | %g %g %g %g | %g %g %g %g) projection=%g/%g/%g/%g/%g/%g",
            w,hgt,depth[0],model[0],model[1],model[2],model[3],model[4],model[5],model[6],model[7],
            model[8],model[9],model[10],model[11],proj[0],proj[5],proj[10],proj[11],proj[14],proj[15]);
    float clip[16],min_inv_w=0;
    if(!ao_roof_clip(model,view,proj,depth[0],clip,&min_inv_w))return false;
    if(fog_diagnostics)++fog_probe.geometry;
    if(!ap_ready((GLuint)p))return false;
    GLboolean color[4];glGetBooleanv(GL_COLOR_WRITEMASK,color);
    bool cull=glIsEnabled(GL_CULL_FACE)!=0;
    if(cull)glDisable(GL_CULL_FACE);
    glColorMask(GL_FALSE,GL_FALSE,GL_FALSE,GL_FALSE);
    aq_use(ao_plane.program);
    fog_uniform_matrix(ao_plane.clip,1,GL_FALSE,clip);
    ap_uniform1f(ao_plane.min_inv_w,min_inv_w);
    // One instance through the unhooked entry points. Preserve the native
    // element buffer offset or first vertex and leave the VAO untouched.
    if(arrays)aq_draw_instanced(GL_TRIANGLES,(GLint)DK2ML_Arg(r,1),(GLsizei)count,1);
    else ap_elements(GL_TRIANGLES,(GLsizei)count,GL_UNSIGNED_SHORT,(const void*)(uintptr_t)DK2ML_Arg(r,3),1);
    aq_use((GLuint)p);
    glColorMask(color[0],color[1],color[2],color[3]);
    if(cull)glEnable(GL_CULL_FACE);
    if(fog_diagnostics)++fog_probe.applied;
    ao_experiment.seen|=AO_SEEN_ANALYTIC_FOG;
    return true;
}
#endif
