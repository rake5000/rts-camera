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
static bool ao_fog_plane_replace(DK2ML_Regs *r,bool arrays){
    if(!(ao_experiment.mode&AO_FOG_ANALYTIC)||!r->stack||
       fog_rva(r->stack[0])!=0x1c1ce2u||arrays||
       DK2ML_Arg(r,0)!=GL_TRIANGLES||DK2ML_Arg(r,1)!=6||DK2ML_Arg(r,2)!=GL_UNSIGNED_SHORT||
       glIsEnabled(GL_DEPTH_TEST)||!glIsEnabled(GL_STENCIL_TEST))return false;
    // The verified top face is a depth-independent replacement of bit 40
    // on both faces. This is intentionally not a broad shader or GL hook.
    GLint front[6],back[6],p=0,bits=0;
    glGetIntegerv(GL_STENCIL_FUNC,&front[0]);glGetIntegerv(GL_STENCIL_REF,&front[1]);
    glGetIntegerv(GL_STENCIL_WRITEMASK,&front[2]);glGetIntegerv(GL_STENCIL_FAIL,&front[3]);
    glGetIntegerv(GL_STENCIL_PASS_DEPTH_FAIL,&front[4]);glGetIntegerv(GL_STENCIL_PASS_DEPTH_PASS,&front[5]);
    glGetIntegerv(0x8800,&back[0]);glGetIntegerv(0x8ca3,&back[1]);glGetIntegerv(0x8ca5,&back[2]);
    glGetIntegerv(0x8801,&back[3]);glGetIntegerv(0x8802,&back[4]);glGetIntegerv(0x8803,&back[5]);
    if(memcmp(front,back,sizeof front)||!ao115_fog_writer(0x1c1ce2u,"unified.vert","unified.frag",0,false,
        (unsigned)front[0],(unsigned)front[1],(unsigned)front[2],(unsigned)front[3],(unsigned)front[4],(unsigned)front[5]))return false;
    glGetIntegerv(GL_STENCIL_BITS,&bits);if(bits<7)return false;
    glGetIntegerv(0x8b8d,&p);if(p<=0)return false;
    int h=ao_shader_handle((GLuint)p);
    if(h<0){ao_snapshot_programs();h=ao_shader_handle((GLuint)p);}
    if(h<0||!ao_path_is(ao_paths[h].vertex,"unified.vert")||!ao_path_is(ao_paths[h].fragment,"unified.frag"))return false;
    // Scope to the active mission renderer and the actual native map
    // rectangle; use its current top height, not the 2.1m example.
    uintptr_t renderer=ao_experiment.renderer,mission=render_mission_camera();
    if(!renderer||!mission||!render_camera_matches(renderer+renderer_camera_off,mission))return false;
    uintptr_t map=renderer+renderer_map_off;
    int w=0,hgt=0;float depth[2],model[12],view[16],proj[16];
    if(!read_at(map+renderer_map_width_off,&w,sizeof w)||!read_at(map+renderer_map_height_off,&hgt,sizeof hgt)||
       !read_at(map+renderer_map_depth_off,depth,sizeof depth)||!isfinite(depth[0]))return false;
    GLint ml=fog_get_uniform_location((GLuint)p,"inModelMatrix[0]"),vl=fog_get_uniform_location((GLuint)p,"inViewMatrix"),
        pl=fog_get_uniform_location((GLuint)p,"inProjMatrix");
    if(ml<0||vl<0||pl<0)return false;
    fog_get_uniform_fv((GLuint)p,ml,model);fog_get_uniform_fv((GLuint)p,vl,view);fog_get_uniform_fv((GLuint)p,pl,proj);
    AoFogRays rays;
    if(!ao_fog_top_model(model,w,hgt)||model[7]<depth[0]||!ao_fog_rays(view,proj,&rays))return false;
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
    ao_experiment.seen|=AO_SEEN_ANALYTIC_FOG;
    if(ao_exp_report(AO_SEEN_ANALYTIC_FOG))
        api->Log("TOC FOG analytic top-face applied eye=(%.6g %.6g %.6g) top=%.6g bottom=%.6g bounds=(%.6g %.6g %.6g %.6g) far=%.6g inside=%d",
            rays.eye[0],rays.eye[1],rays.eye[2],model[7],depth[0],bounds[0],bounds[1],bounds[2],bounds[3],
            rays.far_depth,rays.eye[1]<=model[7]&&rays.eye[1]>=depth[0]&&ao_fog_footprint(bounds,rays.eye[0],rays.eye[2]));
    return true;
}
#endif
