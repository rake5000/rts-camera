#ifndef DK2_TOC_AO_COVERAGE_PROBE_H
#define DK2_TOC_AO_COVERAGE_PROBE_H
// Only the two SSAO blur draws and final composite identified by their
// native texture chain are eligible for the optional coverage experiments.
static const GLenum ao_raster_caps[]={GL_CULL_FACE,GL_SCISSOR_TEST,0x809e,0x809f,0x80a0,
    0x8e51,0x8c89,0x8db9}; // alpha-to-coverage, alpha-to-one, sample coverage, sample mask, discard, framebuffer sRGB
// sRGB is recorded, never disabled: changing color space is not coverage.
static _Thread_local struct {
    bool active,quad;
    unsigned disabled,clip;
    GLint program,vao,array,proj_loc,view_loc,model_loc;
    GLuint own_vao,own_vbo,own_ibo;
    HGLRC context;
    float proj[16],view[16],model[12];
} ao_cov;
static void (APIENTRY *ao_cov_bind_vao)(GLuint);
static void (APIENTRY *ao_cov_bind_buffer)(GLenum,GLuint);
static void (APIENTRY *ao_cov_matrix34)(GLint,GLsizei,GLboolean,const GLfloat*);
static unsigned ao_cov_trace_count,ao_cov_writer_count;
static struct {uintptr_t caller;GLint program,ref,mask,ops[3];unsigned count;} ao_cov_writers[64];
static void ao_coverage_begin(void){ao_cov_trace_count=ao_cov_writer_count=0;}
// Record actual stencil writers, not merely draws with stencil enabled.
// Back-facing writes can differ, so report both sets of state.
static void ao_stencil_trace(DK2ML_Regs *r){
    if(!r->stack||!glIsEnabled(GL_STENCIL_TEST))return;
    uintptr_t caller=fog_rva(r->stack[0]);if(!caller||caller>=0x155d000u)return;
    GLint fb=0;glGetIntegerv(0x8ca6,&fb);if(fb)return;
    GLint program=0,mask=0,ref=0,ops[3],backmask=0,backref=0,back[3],func=0,backfunc=0;
    glGetIntegerv(0x8b8d,&program);glGetIntegerv(GL_STENCIL_WRITEMASK,&mask);
    glGetIntegerv(GL_STENCIL_REF,&ref);glGetIntegerv(GL_STENCIL_FUNC,&func);
    glGetIntegerv(GL_STENCIL_FAIL,&ops[0]);glGetIntegerv(GL_STENCIL_PASS_DEPTH_FAIL,&ops[1]);glGetIntegerv(GL_STENCIL_PASS_DEPTH_PASS,&ops[2]);
    glGetIntegerv(0x8ca5,&backmask);glGetIntegerv(0x8ca3,&backref);glGetIntegerv(0x8800,&backfunc);
    glGetIntegerv(0x8801,&back[0]);glGetIntegerv(0x8802,&back[1]);glGetIntegerv(0x8803,&back[2]);
    bool front=ao_stencil_writer(mask,ops[0],ops[1],ops[2]),rear=ao_stencil_writer(backmask,back[0],back[1],back[2]);
    if(!front&&!rear)return;
    // Keep distinct face operations and references in the log; group only
    // repeated front state when the back state is identical.
    int *keyops=front?ops:back;GLint keymask=front?mask:backmask,keyref=front?ref:backref;
    unsigned i=0;
    for(;i<ao_cov_writer_count;i++)if(ao_cov_writers[i].caller==caller&&ao_cov_writers[i].program==program&&
        ao_cov_writers[i].ref==keyref&&ao_cov_writers[i].mask==keymask&&!memcmp(ao_cov_writers[i].ops,keyops,sizeof ops)){
        ao_cov_writers[i].count++;return;
    }
    if(i>=64)return;
    ao_cov_writer_count++;
    ao_cov_writers[i].caller=caller;ao_cov_writers[i].program=program;ao_cov_writers[i].ref=keyref;
    ao_cov_writers[i].mask=keymask;memcpy(ao_cov_writers[i].ops,keyops,sizeof ops);ao_cov_writers[i].count=1;
    int h=ao_shader_handle((GLuint)program);
    api->Log("TOC AO COVER %ld stencil-writer caller=0x%llx program=%d vertex=%s fragment=%s draw-order=%u front=%x/%x/%x ops=%x/%x/%x back=%x/%x/%x ops=%x/%x/%x depth=%d cull=%d",
        ao_capture.id,(unsigned long long)caller,program,h>=0?ao_paths[h].vertex:"?",h>=0?ao_paths[h].fragment:"?",ao_capture.draws,
        (unsigned)func,(unsigned)ref,(unsigned)mask,(unsigned)ops[0],(unsigned)ops[1],(unsigned)ops[2],
        (unsigned)backfunc,(unsigned)backref,(unsigned)backmask,(unsigned)back[0],(unsigned)back[1],(unsigned)back[2],
        glIsEnabled(GL_DEPTH_TEST),glIsEnabled(GL_CULL_FACE));
    GLint loc=fog_get_uniform_location((GLuint)program,"inProjMatrix");
    if(loc>=0){float v[16];fog_get_uniform_fv((GLuint)program,loc,v);ao_matrix("stencil-writer projection",v);}
    loc=fog_get_uniform_location((GLuint)program,"inViewMatrix");
    if(loc>=0){float v[16];fog_get_uniform_fv((GLuint)program,loc,v);ao_matrix("stencil-writer view",v);}
}
static void ao_coverage_end(void){
    for(unsigned i=0;i<ao_cov_writer_count;i++)
        api->Log("TOC AO COVER %ld writer-summary caller=0x%llx program=%d ref=0x%x mask=0x%x count=%u",ao_capture.id,
            (unsigned long long)ao_cov_writers[i].caller,ao_cov_writers[i].program,(unsigned)ao_cov_writers[i].ref,
            (unsigned)ao_cov_writers[i].mask,ao_cov_writers[i].count);
}
static bool ao_cov_make_quad(GLuint p,bool arrays){
    typedef void (APIENTRY *Gen)(GLsizei,GLuint*);
    typedef void (APIENTRY *Data)(GLenum,intptr_t,const void*,GLenum);
    typedef void (APIENTRY *Attr)(GLuint,GLint,GLenum,GLboolean,GLsizei,const void*);
    typedef GLint (APIENTRY *Loc)(GLuint,const char*);
    typedef void (APIENTRY *Enable)(GLuint);
    Gen genvao=(void*)wglGetProcAddress("glGenVertexArrays"),genbuf=(void*)wglGetProcAddress("glGenBuffers");
    Data data=(void*)wglGetProcAddress("glBufferData");
    Attr attrib=(void*)wglGetProcAddress("glVertexAttribPointer");
    Loc location=(void*)wglGetProcAddress("glGetAttribLocation");
    Enable enable=(void*)wglGetProcAddress("glEnableVertexAttribArray");
    ao_cov_bind_vao=(void*)wglGetProcAddress("glBindVertexArray");
    ao_cov_bind_buffer=(void*)wglGetProcAddress("glBindBuffer");
    ao_cov_matrix34=(void*)wglGetProcAddress("glUniformMatrix3x4fv");
    if(!ao_valid_proc((uintptr_t)genvao)||!ao_valid_proc((uintptr_t)genbuf)||!ao_valid_proc((uintptr_t)data)||
       !ao_valid_proc((uintptr_t)attrib)||!ao_valid_proc((uintptr_t)location)||!ao_valid_proc((uintptr_t)enable)||
       !ao_valid_proc((uintptr_t)ao_cov_bind_vao)||!ao_valid_proc((uintptr_t)ao_cov_bind_buffer)||!ao_valid_proc((uintptr_t)ao_cov_matrix34))return false;
    GLint pos=location(p,"inPosition"),uv=location(p,"inTexCoord1");
    if(pos<0||uv<0||pos==uv)return false;
    ao_cov.proj_loc=fog_get_uniform_location(p,"inProjMatrix");
    ao_cov.view_loc=fog_get_uniform_location(p,"inViewMatrix");
    ao_cov.model_loc=fog_get_uniform_location(p,"inModelMatrix[0]");
    // The reviewed unified.vert uses all three matrices for position.
    if(ao_cov.proj_loc<0||ao_cov.view_loc<0||ao_cov.model_loc<0)return false;
    glGetIntegerv(0x85b5,&ao_cov.vao);glGetIntegerv(0x8894,&ao_cov.array);
    fog_get_uniform_fv(p,ao_cov.proj_loc,ao_cov.proj);
    fog_get_uniform_fv(p,ao_cov.view_loc,ao_cov.view);
    fog_get_uniform_fv(p,ao_cov.model_loc,ao_cov.model);
    HGLRC ctx=wglGetCurrentContext();
    if(ao_cov.context!=ctx){ao_cov.context=ctx;ao_cov.own_vao=ao_cov.own_vbo=ao_cov.own_ibo=0;}
    // New VAO for each distinct attribute layout would be unnecessary:
    // clear the previous two attribute enables before configuring this one.
    static _Thread_local GLint lastpos=-1,lastuv=-1;
    void (APIENTRY *disable)(GLuint)=(void*)wglGetProcAddress("glDisableVertexAttribArray");
    if(!ao_valid_proc((uintptr_t)disable))return false;
    bool fresh=!ao_cov.own_vao;
    if(fresh){
        genvao(1,&ao_cov.own_vao);genbuf(1,&ao_cov.own_vbo);genbuf(1,&ao_cov.own_ibo);
        lastpos=lastuv=-1;
    }
    if(!ao_cov.own_vao||!ao_cov.own_vbo||!ao_cov.own_ibo)return false;
    static const GLfloat verts[6][5]={{0,0,0,0,0},{1,0,0,1,0},{1,1,0,1,1},
        {0,0,0,0,0},{1,1,0,1,1},{0,1,0,0,1}};
    static const GLushort idx[6]={0,1,2,3,4,5};
    ao_cov_bind_vao(ao_cov.own_vao);
    if(lastpos>=0)disable((GLuint)lastpos);if(lastuv>=0)disable((GLuint)lastuv);
    ao_cov_bind_buffer(0x8892,ao_cov.own_vbo);
    if(fresh)data(0x8892,sizeof verts,verts,0x88e4);
    ao_cov_bind_buffer(0x8893,ao_cov.own_ibo);
    if(fresh)data(0x8893,sizeof idx,idx,0x88e4);
    attrib((GLuint)pos,3,GL_FLOAT,GL_FALSE,5*sizeof(GLfloat),NULL);enable((GLuint)pos);
    attrib((GLuint)uv,2,GL_FLOAT,GL_FALSE,5*sizeof(GLfloat),(void*)(3*sizeof(GLfloat)));enable((GLuint)uv);
    lastpos=pos;lastuv=uv;
    // Row-vector GLSL convention: unit square -> clip space. Model is
    // mat3x4 with three columns, each containing four components.
    static const float projection[16]={2,0,0,-1,0,2,0,-1,0,0,1,0,0,0,0,1};
    static const float identity[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    fog_uniform_matrix(ao_cov.proj_loc,1,GL_FALSE,projection);
    fog_uniform_matrix(ao_cov.view_loc,1,GL_FALSE,identity);
    ao_cov_matrix34(ao_cov.model_loc,1,GL_FALSE,identity);
    (void)arrays;
    ao_cov.quad=true;return true;
}
static void ao_cov_attribute(GLuint p,const char *name){
    GLint (APIENTRY *location)(GLuint,const char*)=(void*)wglGetProcAddress("glGetAttribLocation");
    void (APIENTRY *get)(GLuint,GLenum,GLint*)=(void*)wglGetProcAddress("glGetVertexAttribiv");
    void (APIENTRY *pointer)(GLuint,GLenum,void**)=(void*)wglGetProcAddress("glGetVertexAttribPointerv");
    if(!ao_valid_proc((uintptr_t)location)||!ao_valid_proc((uintptr_t)get)||!ao_valid_proc((uintptr_t)pointer))return;
    GLint loc=location(p,name);if(loc<0)return;
    GLint enabled=0,size=0,type=0,stride=0,buffer=0;
    void *offset=NULL;
    get(loc,0x8622,&enabled);get(loc,0x8623,&size);get(loc,0x8625,&type);
    get(loc,0x8624,&stride);get(loc,0x889f,&buffer);pointer(loc,0x8645,&offset);
    api->Log("TOC AO COVER %ld attrib=%s loc=%d enabled=%d size=%d type=0x%x stride=%d buffer=%d offset=0x%llx",
        ao_capture.id,name,loc,enabled,size,(unsigned)type,stride,buffer,(unsigned long long)(uintptr_t)offset);
}
static void ao_coverage_pre(DK2ML_Regs *r,void *user,int result){
    if(!r->stack||ao_cov.active||!wglGetCurrentContext()||fog_rva(r->stack[0])!=0x1c4f36u)return;
    bool experiment=ao_experiment.active&&ao_experiment.coverage_pass;
    // Capture only known AO blur or composite, identified by the probe's
    // resource chain after ao_probe_draw. The probe updates result on blur.
    GLint p=0,fb=0;glGetIntegerv(0x8b8d,&p);glGetIntegerv(0x8ca6,&fb);
    int h=ao_shader_handle((GLuint)p);const char *frag=h>=0?ao_paths[h].fragment:"";
    bool trace=ao_capture.id&&ao_probe.ao_seen&&
        ((fb>0&&ao_path_is(frag,"ssao_blur.frag")&&ao_exp_output(fb)==ao_probe.result&&
            ao_exp_input((GLuint)p,"inTex1")==ao_probe.linear)||
         (fb==0&&ao115_composite_matches(0x1c4f36u,frag,fb,ao_exp_input((GLuint)p,"inTex0"),ao_probe.result)));
    if(!trace&&!experiment)return;
    bool arrays=user!=NULL;
    unsigned mode=(unsigned)DK2ML_Arg(r,0),count=(unsigned)DK2ML_Arg(r,arrays?2:1);
    GLint maxclip=0,vao=0;glGetIntegerv(0x0d32,&maxclip);glGetIntegerv(0x85b5,&vao);
    if(maxclip<0)maxclip=0;if(maxclip>8)maxclip=8;
    unsigned caps=0,clip=0;
    for(unsigned i=0;i<sizeof ao_raster_caps/sizeof ao_raster_caps[0];i++)if(glIsEnabled(ao_raster_caps[i]))caps|=1u<<i;
    for(int i=0;i<maxclip;i++)if(glIsEnabled(0x3000+i))clip|=1u<<i;
    if(trace&&ao_cov_trace_count++<12){
        GLint mask=0,polygon[2]={0},frontface=0;GLfloat coverage=0;GLboolean invert=0;
        glGetIntegerv(GL_POLYGON_MODE,polygon);glGetIntegerv(GL_FRONT_FACE,&frontface);
        glGetFloatv(0x80aa,&coverage);glGetBooleanv(0x80ab,&invert);
        if(ao_valid_proc((uintptr_t)ao_get_indexed))ao_get_indexed(0x8e52,0,&mask);
        api->Log("TOC AO COVER %ld draw program=%d frag=%s fb=%d vao=%d arrays=%d mode=0x%x count=%u caps=0x%x clip=0x%x sample-coverage=%.6g invert=%d sample-mask=0x%x",
            ao_capture.id,p,frag,fb,vao,arrays,mode,count,caps,clip,coverage,invert,(unsigned)mask);
        api->Log("TOC AO COVER %ld multisample=%d polygon=%x/%x front-face=%x",
            ao_capture.id,glIsEnabled(0x809d),(unsigned)polygon[0],(unsigned)polygon[1],(unsigned)frontface);
        ao_cov_attribute((GLuint)p,"inPosition");ao_cov_attribute((GLuint)p,"inTexCoord1");
        GLint loc=fog_get_uniform_location((GLuint)p,"inModelMatrix[0]");
        if(loc>=0){float model[12];fog_get_uniform_fv((GLuint)p,loc,model);
            for(int j=0;j<3;j++)api->Log("TOC AO COVER %ld model[%d] %.7g %.7g %.7g %.7g",ao_capture.id,j,model[4*j],model[4*j+1],model[4*j+2],model[4*j+3]);}
    }
    if(!experiment||result!=DK2ML_CALL_ORIGINAL)return;
    unsigned want=(unsigned)ao_experiment.mode;
    if(!(want&(AO_RASTER_NORMALIZE|AO_REPLACE_QUAD)))return;
    ao_cov.program=p;ao_cov.disabled=ao_cov.clip=0;ao_cov.quad=false;
    if(want&AO_REPLACE_QUAD){
        // Only native two-triangle quads. Never substitute arbitrary draws.
        if(mode==GL_TRIANGLES&&count==6&&ao_cov_make_quad((GLuint)p,arrays)){
            if(arrays){DK2ML_SetArg(r,1,0);DK2ML_SetArg(r,2,6);}
            else{DK2ML_SetArg(r,1,6);DK2ML_SetArg(r,2,GL_UNSIGNED_SHORT);DK2ML_SetArg(r,3,0);}
        }
    }
    if(want&AO_RASTER_NORMALIZE){
        // Preserve framebuffer sRGB, multisampling, blend, depth and stencil semantics.
        for(unsigned i=0;i<7;i++)if(caps&(1u<<i)){glDisable(ao_raster_caps[i]);ao_cov.disabled|=1u<<i;}
        for(int i=0;i<maxclip;i++)if(clip&(1u<<i)){glDisable(0x3000+i);ao_cov.clip|=1u<<i;}
    }
    if(trace)api->Log("TOC AO COVER %ld override program=%d quad=%d disabled=0x%x clip=0x%x",
        ao_capture.id,p,ao_cov.quad,ao_cov.disabled,ao_cov.clip);
    ao_cov.active=ao_cov.quad||ao_cov.disabled||ao_cov.clip;
    if(ao_cov.active)r->scratch[0]=1;
}
static void ao_coverage_restore(void){
    if(!ao_cov.active)return;
    if(ao_cov.quad){
        fog_uniform_matrix(ao_cov.proj_loc,1,GL_FALSE,ao_cov.proj);
        fog_uniform_matrix(ao_cov.view_loc,1,GL_FALSE,ao_cov.view);
        ao_cov_matrix34(ao_cov.model_loc,1,GL_FALSE,ao_cov.model);
        ao_cov_bind_vao((GLuint)ao_cov.vao);
        ao_cov_bind_buffer(0x8892,(GLuint)ao_cov.array);
    }
    for(unsigned i=0;i<7;i++)if(ao_cov.disabled&(1u<<i))glEnable(ao_raster_caps[i]);
    for(unsigned i=0;i<8;i++)if(ao_cov.clip&(1u<<i))glEnable(0x3000+i);
    ao_cov.active=false;ao_cov.quad=false;
}
#endif
