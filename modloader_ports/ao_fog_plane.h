#ifndef DK2_TOC_AO_FOG_PLANE_H
#define DK2_TOC_AO_FOG_PLANE_H
// Replace only the native depth-independent top face of the height-fog
// stencil volume. The volume's depth-tested bit-0x10 producer and its
// side-face bit-0x40 clears remain unchanged. The shader reproduces the
// bounded map-plane intersection without near clipping or face culling.
static _Thread_local struct {
    HGLRC context;
    GLuint program,vao;
    bool attempted;
    GLint eye,right,up,forward,bounds,viewport,heights;
} ao_plane;
static void (APIENTRY *ap_uniform3fv)(GLint,GLsizei,const GLfloat*);
static void (APIENTRY *ap_uniform4fv)(GLint,GLsizei,const GLfloat*);
static void (APIENTRY *ap_uniform3f)(GLint,GLfloat,GLfloat,GLfloat);
static const char ap_fragment[]=
    "#version 140\n"
    "uniform vec3 eye,axisX,axisY,forward,heights; uniform vec4 bounds,viewport; out vec4 outColor;\n"
    "bool insideMap(vec2 p){return p.x>=bounds.x&&p.x<=bounds.y&&p.y>=bounds.z&&p.y<=bounds.w;}\n"
    "void main(){"
    "if(eye.y<=heights.x){if(eye.y<heights.y||!insideMap(eye.xz))discard;}"
    "else{vec2 ndc=2.0*(gl_FragCoord.xy-viewport.xy)/viewport.zw-1.0;"
    "vec3 ray=forward+axisX*ndc.x+axisY*ndc.y;"
    "if(ray.y>=0.0)discard;float t=(heights.x-eye.y)/ray.y;"
    "if(t>heights.z||!insideMap(eye.xz+t*ray.xz))discard;}"
    "outColor=vec4(0.0);}\n";
static bool ap_ready(void){
    HGLRC context=wglGetCurrentContext();if(!context)return false;
    if(context!=ao_plane.context){
        memset(&ao_plane,0,sizeof ao_plane);ao_plane.context=context;
    }
    if(!ao_plane.attempted){
        ao_plane.attempted=true;
        if(!aq_draw_bindings())return false;
        ap_uniform3fv=(void*)wglGetProcAddress("glUniform3fv");
        ap_uniform4fv=(void*)wglGetProcAddress("glUniform4fv");
        ap_uniform3f=(void*)wglGetProcAddress("glUniform3f");
        if(!ao_valid_proc((uintptr_t)ap_uniform3fv)||!ao_valid_proc((uintptr_t)ap_uniform4fv)||
           !ao_valid_proc((uintptr_t)ap_uniform3f))return false;
        GLuint p=aq_program(ap_fragment);if(!p)return false;
        ao_plane.eye=fog_get_uniform_location(p,"eye");
        ao_plane.right=fog_get_uniform_location(p,"axisX");ao_plane.up=fog_get_uniform_location(p,"axisY");
        ao_plane.forward=fog_get_uniform_location(p,"forward");ao_plane.bounds=fog_get_uniform_location(p,"bounds");
        ao_plane.viewport=fog_get_uniform_location(p,"viewport");ao_plane.heights=fog_get_uniform_location(p,"heights");
        if(ao_plane.eye<0||ao_plane.right<0||ao_plane.up<0||ao_plane.forward<0||
           ao_plane.bounds<0||ao_plane.viewport<0||ao_plane.heights<0){aq_delete_program(p);return false;}
        aq_gen_vao(1,&ao_plane.vao);
        if(!ao_plane.vao){aq_delete_program(p);return false;}
        ao_plane.program=p;
        api->Log("TOC FOG analytical top-face shader ready program=%u vao=%u",p,ao_plane.vao);
    }
    return ao_plane.program&&ao_plane.vao;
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
    bool behind=false;
    float scale=0;
    for(int i=0;i<4;i++){
        if(q[i].y!=plane||q[i].color!=0xffffffffu)return false;
        float w=-(view[8]*q[i].x+view[9]*plane+view[10]*q[i].z+view[11]);
        if(!isfinite(w)||w<=0)behind=true;
        if(!scale&&isfinite(q[i].z)&&fabsf(q[i].z)>.001f&&isfinite(q[i].v))
            scale=q[i].v/q[i].z;
    }
    if(!behind||!isfinite(scale)||scale<=0||proj[14]!=-1||proj[15]!=0)return false;
    double m[4][4],inv[4][4];
    FogCoverage fit;
    if(!fog_clip_matrices(view,proj,m,inv)||!fog_fit_visible_slice(inv,plane,1,1,&fit))return false;
    // Bottom right, bottom left, top left, top right. Preserve the native
    // background texture aspect and the shader's independent grid layer.
    for(int i=0;i<4;i++){
        q[i].x=(i==0||i==3)?fit.max_x:fit.min_x;
        q[i].z=i<2?fit.max_z:fit.min_z;
        q[i].u=q[i].x/15.f;
        q[i].v=q[i].z*scale;
    }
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
    if(!ao_experiment.correct||!r->stack||
       fog_rva(r->stack[0])!=0x1c9c29u||arrays)return false;
    if(fog_diagnostics)++fog_probe.caller;
    if(DK2ML_Arg(r,0)!=GL_TRIANGLES||DK2ML_Arg(r,1)!=6||DK2ML_Arg(r,2)!=GL_UNSIGNED_SHORT)return false;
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
    // Scope to the active mission renderer and the actual native map
    // rectangle; use its current top height, not the 2.1m example.
    uintptr_t renderer=ao_experiment.renderer,mission=render_scene_camera(renderer);
    if(!renderer||!mission||!render_camera_matches(renderer+renderer_camera_off,mission))return false;
    if(fog_diagnostics)++fog_probe.camera;
    uintptr_t map=renderer+renderer_map_off;
    int w=0,hgt=0;float depth[2],model[12],view[16],proj[16];
    if(!read_at(map+renderer_map_width_off,&w,sizeof w)||!read_at(map+renderer_map_height_off,&hgt,sizeof hgt)||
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
    AoFogRays rays;
    if(!ao_fog_top_model(model,w,hgt)||model[7]<depth[0]||!ao_fog_rays(view,proj,&rays))return false;
    if(fog_diagnostics)++fog_probe.geometry;
    GLint vp[4]={0};glGetIntegerv(GL_VIEWPORT,vp);
    if(vp[2]<=0||vp[3]<=0||!ap_ready())return false;
    float bounds[4]={model[3],model[3]+w,model[11],model[11]+hgt};
    float viewport[4]={(float)vp[0],(float)vp[1],(float)vp[2],(float)vp[3]};
    GLint vao=0;glGetIntegerv(0x85b5,&vao);
    GLboolean color[4];glGetBooleanv(GL_COLOR_WRITEMASK,color);
    bool cull=glIsEnabled(GL_CULL_FACE)!=0;
    // The replacement is stencil-only. Preserve the native stencil
    // operations, depth state, framebuffer, scissor and sample settings.
    if(cull)glDisable(GL_CULL_FACE);
    glColorMask(GL_FALSE,GL_FALSE,GL_FALSE,GL_FALSE);
    aq_use(ao_plane.program);aq_bind_vao(ao_plane.vao);
    ap_uniform3fv(ao_plane.eye,1,rays.eye);ap_uniform3fv(ao_plane.right,1,rays.right);
    ap_uniform3fv(ao_plane.up,1,rays.up);ap_uniform3fv(ao_plane.forward,1,rays.forward);
    ap_uniform4fv(ao_plane.bounds,1,bounds);ap_uniform4fv(ao_plane.viewport,1,viewport);
    ap_uniform3f(ao_plane.heights,model[7],depth[0],rays.far_depth);
    aq_draw_instanced(GL_TRIANGLES,0,3,1);
    aq_bind_vao((GLuint)vao);aq_use((GLuint)p);
    glColorMask(color[0],color[1],color[2],color[3]);
    if(cull)glEnable(GL_CULL_FACE);
    if(fog_diagnostics)++fog_probe.applied;
    ao_experiment.seen|=AO_SEEN_ANALYTIC_FOG;
    if(ao_exp_report(AO_SEEN_ANALYTIC_FOG))
        api->Log("TOC FOG analytic top-face applied eye=(%.6g %.6g %.6g) top=%.6g bottom=%.6g bounds=(%.6g %.6g %.6g %.6g) far=%.6g inside=%d",
            rays.eye[0],rays.eye[1],rays.eye[2],model[7],depth[0],bounds[0],bounds[1],bounds[2],bounds[3],
            rays.far_depth,rays.eye[1]<=model[7]&&rays.eye[1]>=depth[0]&&ao_fog_footprint(bounds,rays.eye[0],rays.eye[2]));
    return true;
}
#endif
