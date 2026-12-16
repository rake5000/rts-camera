#ifndef DK2_TOC_AO_COVERAGE_PROBE_H
#define DK2_TOC_AO_COVERAGE_PROBE_H
// Read-only stencil writer attribution retained from 1.0.45-dev.
static unsigned ao_cov_writer_count;
static struct {uintptr_t caller;GLint program,ref,mask,ops[3];unsigned count;} ao_cov_writers[64];
static void ao_coverage_begin(void){ao_cov_writer_count=0;}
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

// Depth clamp preserves the original projection and window depth mapping
// for fragments inside the frustum. It clamps depth outside near/far;
// this is a diagnostic, not yet a permanent stencil-volume correction.
static bool ao_fog_depth_clamp(DK2ML_Regs *r){
    if(!r->stack||!wglGetCurrentContext())return false;
    uintptr_t caller=fog_rva(r->stack[0]);
    if(caller!=0x1c20aeu&&caller!=0x1c1ce2u)return false;
    if(!glIsEnabled(GL_STENCIL_TEST))return false;
    GLint fb=0,p=0,func=0,ref=0,mask=0,ops[3],backfunc=0,backref=0,backmask=0,back[3];
    glGetIntegerv(0x8ca6,&fb);if(fb)return false;
    glGetIntegerv(0x8b8d,&p);if(p<=0)return false;
    int h=ao_shader_handle((GLuint)p);
    glGetIntegerv(GL_STENCIL_FUNC,&func);glGetIntegerv(GL_STENCIL_REF,&ref);
    glGetIntegerv(GL_STENCIL_WRITEMASK,&mask);
    glGetIntegerv(GL_STENCIL_FAIL,&ops[0]);glGetIntegerv(GL_STENCIL_PASS_DEPTH_FAIL,&ops[1]);glGetIntegerv(GL_STENCIL_PASS_DEPTH_PASS,&ops[2]);
    glGetIntegerv(0x8800,&backfunc);glGetIntegerv(0x8ca3,&backref);glGetIntegerv(0x8ca5,&backmask);
    glGetIntegerv(0x8801,&back[0]);glGetIntegerv(0x8802,&back[1]);glGetIntegerv(0x8803,&back[2]);
    bool depth=glIsEnabled(GL_DEPTH_TEST)!=0;
    if(func!=backfunc||ref!=backref||mask!=backmask||memcmp(ops,back,sizeof ops)||
       !ao115_fog_writer(caller,"unified.vert","unified.frag",fb,depth,
        (unsigned)func,(unsigned)ref,(unsigned)mask,(unsigned)ops[0],(unsigned)ops[1],(unsigned)ops[2]))return false;
    // The default correction can run on the first frame of a new mission,
    // before every native shader was present in the RenderGame snapshot.
    if(h<0){ao_snapshot_programs();h=ao_shader_handle((GLuint)p);}
    if(h<0||!ao_path_is(ao_paths[h].vertex,"unified.vert")||!ao_path_is(ao_paths[h].fragment,"unified.frag"))return false;
    bool prior=glIsEnabled(0x864f)!=0; // GL_DEPTH_CLAMP
    if(!prior)glEnable(0x864f);
    bool actual=glIsEnabled(0x864f)!=0;
    ao_experiment.seen|=AO_SEEN_FOG_CLAMP;
    if(ao_exp_report(AO_SEEN_FOG_CLAMP))
        api->Log("TOC AO fog depth-clamp caller=0x%llx ref=0x%x mask=0x%x depth=%d original=%d enabled=%d",
            (unsigned long long)caller,(unsigned)ref,(unsigned)mask,depth,prior,actual);
    return actual&&!prior;
}
#endif
