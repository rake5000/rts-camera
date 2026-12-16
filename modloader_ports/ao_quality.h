#ifndef DK2_TOC_AO_QUALITY_H
#define DK2_TOC_AO_QUALITY_H
// 115 optional SSAO experiments. Do not edit the game's shader files or
// relink its programs. The separate pixel passes retain the native bilateral
// weights, offsets and alpha composite, but use integer framebuffer coords.
// This tests the mapping from AO texels to pixels, not a new AO algorithm.
static _Thread_local struct {
    HGLRC context;
    GLuint vao,blur,composite;
    bool attempted;
    GLuint normal_program;
    GLint normal_loc;
    float normal_original[2];
    bool normal_active;
} ao_quality;
static GLuint (APIENTRY *aq_create_shader)(GLenum);
static void (APIENTRY *aq_shader_source)(GLuint,GLsizei,const char *const*,const GLint*);
static void (APIENTRY *aq_compile_shader)(GLuint);
static void (APIENTRY *aq_shader_iv)(GLuint,GLenum,GLint*);
static void (APIENTRY *aq_shader_log)(GLuint,GLsizei,GLsizei*,char*);
static void (APIENTRY *aq_delete_shader)(GLuint);
static GLuint (APIENTRY *aq_create_program)(void);
static void (APIENTRY *aq_attach)(GLuint,GLuint);
static void (APIENTRY *aq_link)(GLuint);
static void (APIENTRY *aq_delete_program)(GLuint);
static void (APIENTRY *aq_use)(GLuint);
static void (APIENTRY *aq_uniform1i)(GLint,GLint);
static void (APIENTRY *aq_uniform1fv)(GLint,GLsizei,const GLfloat*);
static void (APIENTRY *aq_uniform2iv)(GLint,GLsizei,const GLint*);
static void (APIENTRY *aq_uniform2fv)(GLint,GLsizei,const GLfloat*);
static void (APIENTRY *aq_gen_vao)(GLsizei,GLuint*);
static void (APIENTRY *aq_bind_vao)(GLuint);
static void (APIENTRY *aq_draw_instanced)(GLenum,GLint,GLsizei,GLsizei);
static void (APIENTRY *aq_texture_level)(GLuint,GLint,GLenum,GLint*);
static const char aq_vertex[]=
    "#version 140\n"
    "void main(){ vec2 p=gl_VertexID==0?vec2(-1,-1):gl_VertexID==1?vec2(3,-1):vec2(-1,3);"
    "gl_Position=vec4(p,0,1); }\n";
static const char aq_blur[]=
    "#version 140\n"
    "uniform sampler2D aoTex,depthTex; uniform ivec2 offsets[5]; uniform float weights[5]; out float outColor;\n"
    "void main(){ivec2 p=ivec2(gl_FragCoord.xy), hi=textureSize(aoTex,0)-ivec2(1);"
    "float z=texelFetch(depthTex,p,0).r, w=weights[0], a=texelFetch(aoTex,p,0).r*w;"
    "for(int i=1;i<5;i++){ivec2 q=clamp(p+offsets[i],ivec2(0),hi);"
    "float k=weights[i]*max(0.0,1.0-2000.0*abs(texelFetch(depthTex,q,0).r-z));"
    "a+=texelFetch(aoTex,q,0).r*k;w+=k;}outColor=a/max(w,0.000001);}\n";
static const char aq_composite[]=
    "#version 140\n"
    "uniform sampler2D aoTex; out vec4 outColor;\n"
    "void main(){outColor=vec4(texelFetch(aoTex,ivec2(gl_FragCoord.xy),0).r);}\n";
#define AQ_LOAD(var,name) do{var=(void*)wglGetProcAddress(name);if(!ao_valid_proc((uintptr_t)var))return false;}while(0)
static bool aq_draw_bindings(void){
    AQ_LOAD(aq_create_shader,"glCreateShader");
    AQ_LOAD(aq_shader_source,"glShaderSource");AQ_LOAD(aq_compile_shader,"glCompileShader");
    AQ_LOAD(aq_shader_iv,"glGetShaderiv");AQ_LOAD(aq_shader_log,"glGetShaderInfoLog");AQ_LOAD(aq_delete_shader,"glDeleteShader");
    AQ_LOAD(aq_create_program,"glCreateProgram");AQ_LOAD(aq_attach,"glAttachShader");AQ_LOAD(aq_link,"glLinkProgram");
    AQ_LOAD(aq_delete_program,"glDeleteProgram");AQ_LOAD(aq_use,"glUseProgram");
    AQ_LOAD(aq_gen_vao,"glGenVertexArrays");AQ_LOAD(aq_bind_vao,"glBindVertexArray");
    // Use the separate instanced GL entrypoint rather than calling either
    // of the two exports intercepted by the diagnostic draw hooks.
    AQ_LOAD(aq_draw_instanced,"glDrawArraysInstanced");
    return true;
}
static bool aq_bindings(void){
    if(!aq_draw_bindings())return false;
    AQ_LOAD(aq_uniform1i,"glUniform1i");AQ_LOAD(aq_uniform1fv,"glUniform1fv");AQ_LOAD(aq_uniform2iv,"glUniform2iv");
    AQ_LOAD(aq_texture_level,"glGetTextureLevelParameteriv");
    return true;
}
#undef AQ_LOAD
static GLuint aq_compile(GLenum type,const char *src){
    GLuint s=aq_create_shader(type);if(!s)return 0;
    aq_shader_source(s,1,&src,NULL);aq_compile_shader(s);
    GLint ok=0;aq_shader_iv(s,0x8b81,&ok);
    if(!ok){char log[512]={0};aq_shader_log(s,sizeof log,NULL,log);api->Log("TOC AO pixel shader compile failed: %s",log);aq_delete_shader(s);return 0;}
    return s;
}
static GLuint aq_program(const char *fragment){
    GLuint v=aq_compile(0x8b31,aq_vertex),f=aq_compile(0x8b30,fragment),p=0;
    if(v&&f&&(p=aq_create_program())){
        aq_attach(p,v);aq_attach(p,f);aq_link(p);
        GLint ok=0;ao_get_program(p,0x8b82,&ok);
        if(!ok){api->Log("TOC AO pixel shader link failed");aq_delete_program(p);p=0;}
    }
    if(v)aq_delete_shader(v);if(f)aq_delete_shader(f);
    return p;
}
static bool aq_ready(void){
    HGLRC ctx=wglGetCurrentContext();if(!ctx)return false;
    if(ctx!=ao_quality.context){
        // GL resources are owned by their original context.
        ao_quality.context=ctx;ao_quality.vao=ao_quality.blur=ao_quality.composite=0;ao_quality.attempted=false;
    }
    if(!ao_quality.attempted){
        ao_quality.attempted=true;
        if(!aq_bindings()){api->Log("TOC AO pixel-pass GL bindings unavailable");return false;}
        ao_quality.blur=aq_program(aq_blur);ao_quality.composite=aq_program(aq_composite);
        if(ao_quality.blur&&ao_quality.composite)aq_gen_vao(1,&ao_quality.vao);
        api->Log("TOC AO pixel-pass programs blur=%u composite=%u vao=%u",ao_quality.blur,ao_quality.composite,ao_quality.vao);
    }
    return ao_quality.vao&&ao_quality.blur&&ao_quality.composite;
}
static bool aq_input(GLuint p,const char *name,int w,int h,GLint *unit){
    GLint loc=fog_get_uniform_location(p,name),max=0,tw=0,th=0;
    if(loc<0)return false;
    ao_get_int(p,loc,unit);glGetIntegerv(0x8b4d,&max);
    if(*unit<0||*unit>=max)return false;
    GLuint tex=ao_exp_input(p,name);if(!tex)return false;
    aq_texture_level(tex,0,GL_TEXTURE_WIDTH,&tw);aq_texture_level(tex,0,GL_TEXTURE_HEIGHT,&th);
    return tw==w&&th==h;
}
static bool ao_quality_replace(void){
    unsigned pass=ao_experiment.quality_pass;
    if(pass!=AO_QUALITY_BLUR&&pass!=AO_QUALITY_COMPOSITE)return false;
    bool blur=pass==AO_QUALITY_BLUR;
    if(!(ao_experiment.mode&(blur?AO_PIXEL_BLUR:AO_PIXEL_COMPOSITE)))return false;
    GLuint native=ao_experiment.quality_program;
    GLint vp[4]={0},old=0,vao=0,src=0,dst=0;
    glGetIntegerv(0x8b8d,&old);glGetIntegerv(GL_VIEWPORT,vp);
    if((GLuint)old!=native||vp[0]||vp[1]||vp[2]<=0||vp[3]<=0||glIsEnabled(GL_DEPTH_TEST)||glIsEnabled(GL_STENCIL_TEST))return false;
    if(blur?glIsEnabled(GL_BLEND):!glIsEnabled(GL_BLEND))return false;
    if(!blur){
        glGetIntegerv(GL_BLEND_SRC,&src);glGetIntegerv(GL_BLEND_DST,&dst);
        if(src!=GL_ZERO||dst!=GL_SRC_ALPHA)return false;
    }
    if(!aq_ready())return false;
    GLint au=0,du=0;
    if(!aq_input(native,"inTex0",vp[2],vp[3],&au))return false;
    GLint offsets[10]={0};float weights[5]={0};
    if(blur){
        if(!aq_input(native,"inTex1",vp[2],vp[3],&du))return false;
        for(int i=0;i<5;i++){
            char name[32];float v[2]={0};
            snprintf(name,sizeof name,"g_offsets[%d]",i);
            GLint loc=fog_get_uniform_location(native,name);if(loc<0)return false;
            fog_get_uniform_fv(native,loc,v);
            if(!isfinite(v[0])||!isfinite(v[1])||fabsf(v[0]*vp[2])>32||fabsf(v[1]*vp[3])>32)return false;
            offsets[2*i]=ao_pixel_offset(v[0],vp[2]);offsets[2*i+1]=ao_pixel_offset(v[1],vp[3]);
            snprintf(name,sizeof name,"gaussian[%d]",i);
            loc=fog_get_uniform_location(native,name);if(loc<0)return false;
            fog_get_uniform_fv(native,loc,&weights[i]);if(!isfinite(weights[i])||weights[i]<0)return false;
        }
        if(weights[0]<=0)return false;
    }
    GLuint p=blur?ao_quality.blur:ao_quality.composite;
    GLint al=fog_get_uniform_location(p,"aoTex"),dl=-1,ol=-1,wl=-1;
    if(al<0)return false;
    if(blur){
        dl=fog_get_uniform_location(p,"depthTex");ol=fog_get_uniform_location(p,"offsets[0]");wl=fog_get_uniform_location(p,"weights[0]");
        if(dl<0||ol<0||wl<0)return false;
    }
    // Preserve native textures, framebuffer, depth/stencil, blend, color
    // masks and multisampling. Restore the program, VAO and face-culling
    // state before skipping the native submission. The replacement triangle
    // is CCW; its coverage must not depend on the native quad's winding.
    glGetIntegerv(0x85b5,&vao);
    bool cull=glIsEnabled(GL_CULL_FACE)!=0;
    if(cull)glDisable(GL_CULL_FACE);
    aq_use(p);aq_bind_vao(ao_quality.vao);aq_uniform1i(al,au);
    if(blur){aq_uniform1i(dl,du);aq_uniform2iv(ol,5,offsets);aq_uniform1fv(wl,5,weights);}
    aq_draw_instanced(GL_TRIANGLES,0,3,1);
    aq_bind_vao((GLuint)vao);aq_use(native);
    if(cull)glEnable(GL_CULL_FACE);
    if(blur)ao_experiment.blur_replacements++;else ao_experiment.composite_replacements++;
    unsigned bit=blur?AO_SEEN_PIXEL_BLUR:AO_SEEN_PIXEL_COMPOSITE;
    ao_experiment.seen|=bit;
    if(ao_exp_report(bit))api->Log("TOC AO pixel %s applied native=%u units=%d/%d size=%dx%d offsets=(%d,%d),(%d,%d)",
        blur?"blur":"composite",native,au,du,vp[2],vp[3],offsets[2],offsets[3],offsets[4],offsets[5]);
    return true;
}
static bool ao_quality_normal_pre(void){
    if(!(ao_experiment.mode&AO_WIDE_NORMAL)||ao_experiment.quality_pass!=AO_QUALITY_NORMAL||ao_quality.normal_active)return false;
    GLuint p=ao_experiment.quality_program;
    GLint loc=fog_get_uniform_location(p,"depthTexPixelSize"),vp[4]={0},current=0;
    if(loc<0)return false;
    glGetIntegerv(GL_VIEWPORT,vp);glGetIntegerv(0x8b8d,&current);
    if((GLuint)current!=p||vp[2]<=0||vp[3]<=0)return false;
    float v[2]={0};fog_get_uniform_fv(p,loc,v);
    // Verified shader uses this uniform only for forward-difference
    // surface normals. Keep radius, projection, bias and strength intact.
    if(!isfinite(v[0])||!isfinite(v[1])||fabsf(v[0]*vp[2]-1)>0.01f||fabsf(v[1]*vp[3]-1)>0.01f)return false;
    aq_uniform2fv=(void*)wglGetProcAddress("glUniform2fv");
    if(!ao_valid_proc((uintptr_t)aq_uniform2fv))return false;
    ao_quality.normal_program=p;ao_quality.normal_loc=loc;
    memcpy(ao_quality.normal_original,v,sizeof v);
    float wide[2]={3*v[0],3*v[1]};aq_uniform2fv(loc,1,wide);
    ao_quality.normal_active=true;ao_experiment.seen|=AO_SEEN_WIDE_NORMAL;
    if(ao_exp_report(AO_SEEN_WIDE_NORMAL))api->Log("TOC AO wider normals applied program=%u pixel-size=(%.8g %.8g) -> (%.8g %.8g)",p,v[0],v[1],wide[0],wide[1]);
    return true;
}
static void ao_quality_normal_post(void){
    if(!ao_quality.normal_active)return;
    GLint p=0;glGetIntegerv(0x8b8d,&p);
    if((GLuint)p==ao_quality.normal_program)aq_uniform2fv(ao_quality.normal_loc,1,ao_quality.normal_original);
    else api->Log("TOC AO wider normal uniform restore unavailable: program changed");
    ao_quality.normal_active=false;
}
#endif
