#ifndef DK2_TOC_AO_EXPERIMENTS_H
#define DK2_TOC_AO_EXPERIMENTS_H
// Included after the trace GL bindings and shader registry helpers.
// 115 trace (1.0.40-dev): linearize and SSAO caller 0x1c20bc,
// bilateral blur/composite/height fog caller 0x1c4f36. Shader names and
// the actual texture chain distinguish draws sharing these callsites.
static _Thread_local struct {
    HGLRC context;
    GLuint texture;
} ao_precision;
static _Thread_local struct {
    bool active;
    HGLRC context;
    uintptr_t renderer;
    LONG mode,revision;
    unsigned reported,seen;
    GLuint depth,ao_result,quality_program;
    unsigned quality_pass;
} ao_experiment;
static GLenum (APIENTRY *ao_check_framebuffer)(GLenum);

enum { AO_SEEN_DEPTH=1, AO_SEEN_COMPOSITE=2, AO_SEEN_FOG=4, AO_SEEN_FOG_STENCIL=8, AO_SEEN_FOG_CLAMP=16, AO_SEEN_PIXEL_BLUR=32, AO_SEEN_PIXEL_COMPOSITE=64, AO_SEEN_WIDE_NORMAL=128, AO_SEEN_ANALYTIC_FOG=256 };
static bool ao_exp_report(unsigned bit){
    bool report=ao_capture.id||(ao_experiment.reported&bit)!=bit;
    ao_experiment.reported|=bit;
    return report;
}
static bool ao_experiment_begin(HGLRC context,uintptr_t renderer,LONG mode){
    LONG revision=InterlockedCompareExchange(&ao_experiment_revision,0,0);
    bool refresh=ao_experiment.context!=context||ao_experiment.renderer!=renderer||
        ao_experiment.revision!=revision;
    if(refresh||!ao_get_program){
        if(!ao_gl_ready()){
            if(refresh)api->Log("TOC AO experiment GL bindings unavailable");
            return false;
        }
        ao_check_framebuffer=(void*)wglGetProcAddress("glCheckFramebufferStatus");
        ao_snapshot_programs();
        ao_experiment.reported=0;
    }
    if(ao_precision.texture&&ao_precision.context!=context){
        api->Log("TOC AO precision context changed; old texture no longer tracked");
        ao_precision.texture=0;
    }
    ao_experiment.context=context;ao_experiment.renderer=renderer;
    ao_experiment.revision=revision;ao_experiment.mode=mode;ao_experiment.seen=0;
    ao_experiment.depth=ao_experiment.ao_result=0;
    ao_experiment.active=true;
    return true;
}
static GLuint ao_exp_input(GLuint program,const char *name){
    GLint loc=fog_get_uniform_location(program,name),unit=-1,prior=0,bound=0,max_units=0;
    if(loc<0)return 0;
    ao_get_int(program,loc,&unit);glGetIntegerv(0x8b4d,&max_units);
    if(unit<0||unit>=max_units)return 0;
    glGetIntegerv(0x84e0,&prior);
    ao_active_texture((GLenum)(0x84c0+unit));
    glGetIntegerv(GL_TEXTURE_BINDING_2D,&bound);
    ao_active_texture((GLenum)prior);
    return bound>0?(GLuint)bound:0;
}
static GLuint ao_exp_output(GLint fb){
    if(fb<=0)return 0;
    GLint buffer=0,type=0,object=0,level=-1;
    glGetIntegerv(GL_DRAW_BUFFER,&buffer);
    if(buffer<0x8ce0||buffer>=0x8cf0)return 0;
    ao_get_attachment(0x8ca9,(GLenum)buffer,0x8cd0,&type);
    if(type!=GL_TEXTURE)return 0;
    ao_get_attachment(0x8ca9,(GLenum)buffer,0x8cd1,&object);
    ao_get_attachment(0x8ca9,(GLenum)buffer,0x8cd2,&level);
    return object>0&&level==0?(GLuint)object:0;
}
// Reallocate only the known mutable linear-depth texture at its producer,
// immediately before a full-target redraw. Preserve the texture name,
// sampler parameters, FBO attachment and active texture binding. No data
// copy, no glGetError drain, and no global GL allocation hook.
static void ao_exp_precision(GLuint texture){
    bool want=(ao_experiment.mode&AO_HIGH_PRECISION)!=0;
    if(!texture)return;
    ao_experiment.seen|=AO_SEEN_DEPTH;
    if(!want&&!ao_precision.texture)return;
    if(ao_precision.texture&&ao_precision.texture!=texture){
        // Native render-target recreation: never modify an unrelated or
        // possibly recycled GL name. The new producer has native storage.
        api->Log("TOC AO precision depth target replaced (%u -> %u); old target no longer tracked",ao_precision.texture,texture);
        ao_precision.texture=0;
    }
    GLint prior=0,format=0,width=0,height=0,immutable=0,pbo=0,viewport[4]={0};
    glGetIntegerv(GL_TEXTURE_BINDING_2D,&prior);
    glBindTexture(GL_TEXTURE_2D,texture);
    glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_INTERNAL_FORMAT,&format);
    glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_WIDTH,&width);
    glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_HEIGHT,&height);
    bool owned=ao_precision.texture==texture&&ao_precision.context==ao_experiment.context;
    if(owned&&format!=0x822e){ao_precision.texture=0;owned=false;}
    unsigned target=ao_precision_format((unsigned)format,want,owned);
    const char *status="unchanged";
    if(target!=(unsigned)format){
        glGetTexParameteriv(GL_TEXTURE_2D,0x912f,&immutable); // GL_TEXTURE_IMMUTABLE_FORMAT
        glGetIntegerv(0x88ef,&pbo); // GL_PIXEL_UNPACK_BUFFER_BINDING
        glGetIntegerv(GL_VIEWPORT,viewport);
        GLboolean color[4]={0};glGetBooleanv(GL_COLOR_WRITEMASK,color);
        GLint scissor[4]={0},stencil_attachment=0;
        glGetIntegerv(GL_SCISSOR_BOX,scissor);
        ao_get_attachment(0x8ca9,0x8d20,0x8cd0,&stencil_attachment); // stencil attachment type
        bool full=!glIsEnabled(GL_SCISSOR_TEST)||(scissor[0]<=0&&scissor[1]<=0&&
            scissor[0]+scissor[2]>=width&&scissor[1]+scissor[3]>=height);
        if(immutable)status="immutable storage; allocation-path evidence required";
        else if(pbo||!ao_valid_proc((uintptr_t)ao_check_framebuffer))status="allocation prerequisites unavailable";
        else if(width<=0||height<=0||viewport[0]||viewport[1]||viewport[2]!=width||viewport[3]!=height||
            !full||!color[0]||glIsEnabled(GL_BLEND)||glIsEnabled(GL_DEPTH_TEST)||
            (stencil_attachment&&glIsEnabled(GL_STENCIL_TEST)))
            status="not a full linear-depth redraw";
        else {
            glTexImage2D(GL_TEXTURE_2D,0,(GLint)target,width,height,0,0x1903,
                target==0x822e?GL_FLOAT:GL_UNSIGNED_SHORT,NULL); // GL_RED
            GLint actual=0;glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_INTERNAL_FORMAT,&actual);
            GLenum complete=ao_check_framebuffer(0x8ca9); // GL_DRAW_FRAMEBUFFER
            if(actual==(GLint)target&&complete==0x8cd5){
                format=actual;
                ao_precision.context=ao_experiment.context;ao_precision.texture=want?texture:0;
                status=want?"upgraded":"restored";
                api->Log("TOC AO precision %s texture=%u %dx%d format=0x%x",status,texture,width,height,(unsigned)format);
            }else{
                // Failed storage change: restore the original storage
                // before the native full-depth pass fills it.
                if(actual!=format||complete!=0x8cd5)
                    glTexImage2D(GL_TEXTURE_2D,0,format,width,height,0,0x1903,
                        format==0x822e?GL_FLOAT:GL_UNSIGNED_SHORT,NULL);
                GLint restored=0;glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_INTERNAL_FORMAT,&restored);
                GLenum restored_fb=ao_check_framebuffer(0x8ca9);
                status="upgrade/restore failed";
                api->Log("TOC AO precision change failed actual=0x%x framebuffer=0x%x rollback=0x%x framebuffer=0x%x",
                    (unsigned)actual,(unsigned)complete,(unsigned)restored,(unsigned)restored_fb);
                format=restored;
                if(format==0x822e&&(owned||want)){
                    ao_precision.context=ao_experiment.context;ao_precision.texture=texture;
                }
            }
        }
    }
    glBindTexture(GL_TEXTURE_2D,(GLuint)prior);
    if(ao_exp_report(AO_SEEN_DEPTH))
        api->Log("TOC AO precision result texture=%u %dx%d format=0x%x requested=%d owned=%d status=%s",
            texture,width,height,(unsigned)format,want,ao_precision.texture==texture,status);
}
enum { AO_QUALITY_NONE,AO_QUALITY_NORMAL,AO_QUALITY_BLUR,AO_QUALITY_COMPOSITE };
static int ao_experiment_draw(DK2ML_Regs *r){
    ao_experiment.quality_pass=AO_QUALITY_NONE;
    ao_experiment.quality_program=0;
    if(!(ao_experiment.mode&(AO_BYPASS_SSAO|AO_HIGH_PRECISION|AO_BYPASS_HEIGHT_FOG|AO_PIXEL_PASSES|AO_WIDE_NORMAL))&&!ao_precision.texture)
        return DK2ML_CALL_ORIGINAL;
    if(!r->stack||!wglGetCurrentContext())return DK2ML_CALL_ORIGINAL;
    uintptr_t caller=fog_rva(r->stack[0]);
    if(caller!=0x1c20bcu&&caller!=0x1c4f36u)return DK2ML_CALL_ORIGINAL;
    GLint current=0,fb=0;glGetIntegerv(0x8b8d,&current);glGetIntegerv(0x8ca6,&fb);
    if(current<=0)return DK2ML_CALL_ORIGINAL;
    GLuint program=(GLuint)current;
    int handle=ao_shader_handle(program);
    if(handle<0){ao_snapshot_programs();handle=ao_shader_handle(program);}
    const char *frag=handle>=0?ao_paths[handle].fragment:"";
    if(caller==0x1c20bcu&&fb>0){
        if(ao_path_is(frag,"linearize_depth.frag")&&
            fog_get_uniform_location(program,"zLinearConversion")>=0){
            GLuint output=ao_exp_output(fb);
            if(output&&output!=ao_exp_input(program,"inTex0")){
                ao_experiment.depth=output;
                ao_exp_precision(output);
            }
        }else if((ao_experiment.mode&(AO_BYPASS_SSAO|AO_PIXEL_PASSES|AO_WIDE_NORMAL))&&ao_experiment.depth&&
            fog_get_uniform_location(program,"depthRange")>=0&&
            fog_get_uniform_location(program,"samples[0]")>=0&&
            fog_get_uniform_location(program,"strength")>=0&&
            ao_exp_input(program,"inTex0")==ao_experiment.depth){
            GLuint output=ao_exp_output(fb);
            if(output&&output!=ao_experiment.depth){
                ao_experiment.ao_result=output;
                if(ao_experiment.mode&AO_WIDE_NORMAL){ao_experiment.quality_pass=AO_QUALITY_NORMAL;ao_experiment.quality_program=program;}
            }
        }
    }
    if((ao_experiment.mode&(AO_BYPASS_SSAO|AO_PIXEL_PASSES))&&ao_experiment.ao_result&&
        caller==0x1c4f36u&&fb>0&&ao_path_is(frag,"ssao_blur.frag")&&
        ao_exp_input(program,"inTex0")==ao_experiment.ao_result&&
        ao_exp_input(program,"inTex1")==ao_experiment.depth){
        GLuint output=ao_exp_output(fb);
        if(output&&output!=ao_experiment.depth&&output!=ao_experiment.ao_result){
            ao_experiment.ao_result=output;
            if(ao_experiment.mode&AO_PIXEL_PASSES){ao_experiment.quality_pass=AO_QUALITY_BLUR;ao_experiment.quality_program=program;}
        }
    }
    if((ao_experiment.mode&AO_PIXEL_PASSES)&&ao_experiment.ao_result&&fb==0&&
        ao_path_is(frag,"swizzle_red_to_alpha.frag")&&
        ao115_composite_matches(caller,frag,fb,ao_exp_input(program,"inTex0"),ao_experiment.ao_result)){
        ao_experiment.quality_pass=AO_QUALITY_COMPOSITE;ao_experiment.quality_program=program;
    }
    if((ao_experiment.mode&AO_BYPASS_SSAO)&&ao_experiment.ao_result&&
        fb==0&&ao_path_is(frag,"swizzle_red_to_alpha.frag")&&
        ao115_composite_matches(caller,frag,fb,ao_exp_input(program,"inTex0"),ao_experiment.ao_result)){
        ao_experiment.seen|=AO_SEEN_COMPOSITE;
        if(ao_exp_report(AO_SEEN_COMPOSITE))
            api->Log("TOC AO experiment bypassed verified SSAO composite program=%u texture=%u",program,ao_experiment.ao_result);
        return DK2ML_SKIP_ORIGINAL;
    }
    if((ao_experiment.mode&AO_BYPASS_HEIGHT_FOG)&&ao115_height_fog_matches(caller,frag,fb)){
        ao_experiment.seen|=AO_SEEN_FOG;
        if(ao_exp_report(AO_SEEN_FOG))
            api->Log("TOC AO experiment bypassed height fog program=%u path=%s",program,frag);
        return DK2ML_SKIP_ORIGINAL;
    }
    return DK2ML_CALL_ORIGINAL;
}
static bool ao_exp_fog_stencil(DK2ML_Regs *r){
    if(!r->stack||!wglGetCurrentContext()||fog_rva(r->stack[0])!=0x1c4f36u)return false;
    GLint program=0,fb=0;glGetIntegerv(0x8b8d,&program);glGetIntegerv(0x8ca6,&fb);
    if(program<=0||fb!=0)return false;
    int handle=ao_shader_handle((GLuint)program);
    if(handle<0||!ao115_height_fog_matches(0x1c4f36u,ao_paths[handle].fragment,fb))return false;
    bool enabled=glIsEnabled(GL_STENCIL_TEST)!=0;
    ao_experiment.seen|=AO_SEEN_FOG_STENCIL;
    if(ao_exp_report(AO_SEEN_FOG_STENCIL))
        api->Log("TOC AO experiment height-fog stencil bypass program=%d original-enabled=%d",program,enabled);
    return enabled;
}
static void ao_experiment_end(void){
    if(!ao_experiment.active)return;
    unsigned expected=0;
    if((ao_experiment.mode&AO_HIGH_PRECISION)||ao_precision.texture)expected|=AO_SEEN_DEPTH;
    if(ao_experiment.mode&AO_BYPASS_SSAO)expected|=AO_SEEN_COMPOSITE;
    if(ao_experiment.mode&AO_BYPASS_HEIGHT_FOG)expected|=AO_SEEN_FOG;
    if((ao_experiment.mode&AO_BYPASS_FOG_STENCIL)&&!(ao_experiment.mode&AO_BYPASS_HEIGHT_FOG))expected|=AO_SEEN_FOG_STENCIL;
    if(ao_experiment.mode&AO_FOG_DEPTH_CLAMP)expected|=AO_SEEN_FOG_CLAMP;
    if(ao_experiment.mode&AO_PIXEL_PASSES){expected|=AO_SEEN_PIXEL_BLUR;if(!(ao_experiment.mode&AO_BYPASS_SSAO))expected|=AO_SEEN_PIXEL_COMPOSITE;}
    if(ao_experiment.mode&AO_WIDE_NORMAL)expected|=AO_SEEN_WIDE_NORMAL;
    if(ao_experiment.mode&AO_FOG_ANALYTIC)expected|=AO_SEEN_ANALYTIC_FOG;
    unsigned missing=expected&~ao_experiment.seen;
    if(missing&&ao_exp_report(missing))
        api->Log("TOC AO experiment expected pass not observed: mask=0x%x (depth=1 composite=2 fog=4 fog-stencil=8 fog-clamp=16 pixel-blur=32 pixel-composite=64 wide-normal=128 analytic-fog=256)",missing);
    ao_experiment.active=false;
}
#endif
