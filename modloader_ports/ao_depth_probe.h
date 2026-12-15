#ifndef DK2_TOC_AO_DEPTH_PROBE_H
#define DK2_TOC_AO_DEPTH_PROBE_H
// Manual DK2 115 probe. Read actual producer/consumer resources before the
// next pass overwrites them. No framebuffer binding, shader edits or new hooks.
// The format/texture chain and callsites were confirmed in the 1.0.41 trace.
enum { AO_PROBE_COLS=4, AO_PROBE_MAX_H=8192, AO_PROBE_ROWS=17 };
typedef struct {
    GLuint texture;GLint width,height,format;
    bool valid;
    float values[AO_PROBE_COLS][AO_PROBE_MAX_H];
} AoProbeStrips;
static _Thread_local struct {
    bool ready,depth_seen,ao_seen,fog_seen,composite_seen;
    unsigned blurs;
    GLuint hardware,linear,result;
    float conversion[4],u[AO_PROBE_COLS],cursor_v;
    AoProbeStrips hw,lin,stage;
} ao_probe;
static void (APIENTRY *ao_probe_level)(GLuint,GLint,GLenum,GLint*);
static void (APIENTRY *ao_probe_subimage)(GLuint,GLint,GLint,GLint,GLint,GLsizei,GLsizei,GLsizei,GLenum,GLenum,GLsizei,void*);
static void (APIENTRY *ao_probe_bind_buffer)(GLenum,GLuint);
static void (APIENTRY *ao_probe_uniform_indices)(GLuint,GLsizei,const char *const*,GLuint*);
static void (APIENTRY *ao_probe_uniform_properties)(GLuint,GLsizei,const GLuint*,GLenum,GLint*);
static void ao_probe_begin(void){
    ao_probe.ready=false;
    ao_probe.depth_seen=ao_probe.ao_seen=ao_probe.fog_seen=ao_probe.composite_seen=false;
    ao_probe.blurs=0;ao_probe.hardware=ao_probe.linear=ao_probe.result=0;
    ao_probe.hw.valid=ao_probe.lin.valid=ao_probe.stage.valid=false;
    ao_probe_level=(void*)wglGetProcAddress("glGetTextureLevelParameteriv");
    ao_probe_subimage=(void*)wglGetProcAddress("glGetTextureSubImage");
    ao_probe_bind_buffer=(void*)wglGetProcAddress("glBindBuffer");
    ao_probe_uniform_indices=(void*)wglGetProcAddress("glGetUniformIndices");
    ao_probe_uniform_properties=(void*)wglGetProcAddress("glGetActiveUniformsiv");
    if(!ao_valid_proc((uintptr_t)ao_probe_level)||!ao_valid_proc((uintptr_t)ao_probe_subimage)||
       !ao_valid_proc((uintptr_t)ao_probe_bind_buffer)){
        api->Log("TOC AO PROBE %ld unavailable: named texture readback bindings",ao_capture.id);return;
    }
    ao_probe.u[0]=.25f;ao_probe.u[1]=.5f;ao_probe.u[2]=.75f;ao_probe.u[3]=.5f;
    ao_probe.cursor_v=.5f;
    HWND window=WindowFromDC(wglGetCurrentDC());POINT cursor;RECT rect;
    if(window&&GetCursorPos(&cursor)&&ScreenToClient(window,&cursor)&&GetClientRect(window,&rect)&&
       rect.right>0&&rect.bottom>0&&cursor.x>=0&&cursor.y>=0&&cursor.x<rect.right&&cursor.y<rect.bottom){
        ao_probe.u[3]=(cursor.x+.5f)/rect.right;
        ao_probe.cursor_v=1.f-(cursor.y+.5f)/rect.bottom;
    }
    ao_probe.ready=true;
    api->Log("TOC AO PROBE %ld begin columns=0.25,0.5,0.75,%.6f cursor-v=%.6f (OpenGL bottom-origin)",ao_capture.id,ao_probe.u[3],ao_probe.cursor_v);
}
// DSA reads a 1 x H strip without binding a texture or framebuffer. Restore
// every pack parameter we touch, including a possible pixel-pack buffer.
static bool ao_probe_read(AoProbeStrips *s,GLuint texture,bool depth,const char *label){
    s->valid=false;s->texture=texture;s->width=s->height=s->format=0;
    if(!texture||!glIsTexture(texture))return false;
    ao_probe_level(texture,0,GL_TEXTURE_WIDTH,&s->width);
    ao_probe_level(texture,0,GL_TEXTURE_HEIGHT,&s->height);
    ao_probe_level(texture,0,GL_TEXTURE_INTERNAL_FORMAT,&s->format);
    bool format_ok=depth?(s->format==0x88f0||s->format==0x8cad||
        s->format==0x81a5||s->format==0x81a6||s->format==0x8cac):
        (s->format==0x8229||s->format==0x822a||s->format==0x822d||s->format==0x822e);
    if(!format_ok||s->width<=0||s->height<=0||s->height>AO_PROBE_MAX_H){
        api->Log("TOC AO PROBE %ld %s unsupported texture=%u size=%dx%d format=0x%x",ao_capture.id,label,texture,s->width,s->height,(unsigned)s->format);return false;
    }
    static const GLenum pack[]={GL_PACK_ALIGNMENT,GL_PACK_ROW_LENGTH,GL_PACK_SKIP_ROWS,GL_PACK_SKIP_PIXELS,
        GL_PACK_SWAP_BYTES,GL_PACK_LSB_FIRST,0x806c,0x806b}; // IMAGE_HEIGHT, SKIP_IMAGES
    GLint prior[sizeof pack/sizeof pack[0]],pbo=0;
    glGetIntegerv(0x88ed,&pbo); // PIXEL_PACK_BUFFER_BINDING
    if(pbo)ao_probe_bind_buffer(0x88eb,0); // PIXEL_PACK_BUFFER
    for(unsigned i=0;i<sizeof pack/sizeof pack[0];i++){
        glGetIntegerv(pack[i],&prior[i]);glPixelStorei(pack[i],i==0?4:0);
    }
    for(int col=0;col<AO_PROBE_COLS;col++){
        int x=ao_probe_pixel(ao_probe.u[col],s->width);
        for(int y=0;y<s->height;y++)s->values[col][y]=NAN;
        ao_probe_subimage(texture,0,x,0,0,1,s->height,1,depth?GL_DEPTH_COMPONENT:0x1903,
            GL_FLOAT,(GLsizei)(s->height*sizeof(float)),s->values[col]);
    }
    for(unsigned i=0;i<sizeof pack/sizeof pack[0];i++)glPixelStorei(pack[i],prior[i]);
    if(pbo)ao_probe_bind_buffer(0x88eb,(GLuint)pbo);
    unsigned invalid=0;
    for(int col=0;col<AO_PROBE_COLS;col++)for(int y=0;y<s->height;y++){
        float d=s->values[col][y];if(!isfinite(d)||d<0||d>1)invalid++;
    }
    s->valid=invalid==0;
    api->Log("TOC AO PROBE %ld %s texture=%u size=%dx%d format=0x%x valid=%d invalid=%u",ao_capture.id,label,texture,s->width,s->height,(unsigned)s->format,s->valid,invalid);
    return s->valid;
}
static void ao_probe_summary(const AoProbeStrips *s,const char *label){
    if(!s->valid)return;
    for(int c=0;c<AO_PROBE_COLS;c++){
        float lo=1,hi=0,sum=0,jump=0;int jy=0,neutral=0,zeros=0;
        for(int y=0;y<s->height;y++){
            float v=s->values[c][y];lo=fminf(lo,v);hi=fmaxf(hi,v);sum+=v;
            if(v>=254.5f/255)neutral++;
            if(v<=.5f/255)zeros++;
            if(y){float delta=fabsf(v-s->values[c][y-1]);if(delta>jump){jump=delta;jy=y;}}
        }
        api->Log("TOC AO PROBE %ld %s col=%d x=%d min=%.7g max=%.7g mean=%.7g near-one=%d near-zero=%d largest-step=%.7g y=%d",
            ao_capture.id,label,c,ao_probe_pixel(ao_probe.u[c],s->width),lo,hi,sum/s->height,neutral,zeros,jump,jy);
        // Uniform screen rows plus the mouse-centered neighborhood.
        for(int row=0;row<AO_PROBE_ROWS;row++){
            int y=(s->height-1)*row/(AO_PROBE_ROWS-1);
            api->Log("TOC AO PROBE %ld %s col=%d y=%d value=%.9g",ao_capture.id,label,c,y,s->values[c][y]);
        }
        if(c==AO_PROBE_COLS-1){
            int cy=ao_probe_pixel(ao_probe.cursor_v,s->height);
            for(int d=-8;d<=8;d++){
                int y=cy+d;if(y<0||y>=s->height)continue;
                api->Log("TOC AO PROBE %ld %s cursor y=%d value=%.9g",ao_capture.id,label,y,s->values[c][y]);
            }
        }
    }
}
static bool ao_probe_same_layout(const AoProbeStrips *a,const AoProbeStrips *b){
    return a->valid&&b->valid&&a->width==b->width&&a->height==b->height;
}
static void ao_probe_compare_depth(void){
    const AoProbeStrips *hw=&ao_probe.hw,*lin=&ao_probe.lin;
    if(!ao_probe_same_layout(hw,lin)){api->Log("TOC AO PROBE %ld depth comparison unavailable: input/output layout or readback",ao_capture.id);return;}
    // R16 normalized rounding plus float arithmetic tolerance; R32F has
    // no UNORM quantization. Treat far-plane cancellation separately.
    float tolerance=lin->format==0x822a?1.f/65535.f+2e-6f:2e-6f;
    for(int c=0;c<AO_PROBE_COLS;c++){
        float maxerr=0;int worst=0,bad=0,valid=0;
        for(int y=0;y<lin->height;y++){
            float expected=ao_depth_expected(hw->values[c][y],ao_probe.conversion);
            if(!isfinite(expected))continue;
            float error=fabsf(lin->values[c][y]-expected);valid++;
            if(error>tolerance)bad++;
            if(error>maxerr){maxerr=error;worst=y;}
        }
        api->Log("TOC AO PROBE %ld depth-compare col=%d valid=%d mismatch=%d tolerance=%.8g max-error=%.8g y=%d hardware=%.9g linear=%.9g expected=%.9g",
            ao_capture.id,c,valid,bad,tolerance,maxerr,worst,hw->values[c][worst],lin->values[c][worst],
            ao_depth_expected(hw->values[c][worst],ao_probe.conversion));
    }
}
// Reflect the actual active member offsets and types. Map size is optional;
// the camera eye can be inspected even if the other member was optimized out.
static bool ao_probe_member(GLuint program,const char *member,float *out,int required){
    GLint count=0;ao_get_program(program,0x8b86,&count);
    if(count<=0||count>512||!ao_valid_proc((uintptr_t)ao_probe_uniform_properties)||
       !ao_valid_proc((uintptr_t)ao_get_block)||!ao_valid_proc((uintptr_t)ao_get_indexed)||
       !ao_valid_proc((uintptr_t)ao_get_indexed64)||!ao_valid_proc((uintptr_t)ao_get_buffer_bytes)){
        api->Log("TOC AO PROBE %ld fog member %s reflection bindings unavailable",ao_capture.id,member);return false;
    }
    for(GLint i=0;i<count;i++){
        char name[256]={0};GLsizei length=0;GLint size=0;GLenum type=0;
        ao_get_active(program,(GLuint)i,sizeof name,&length,&size,&type,name);
        if(length<=0||length>=(GLsizei)sizeof name-1||!ao_uniform_member(name,member))continue;
        int n=ao_float_components(type);
        GLuint index=(GLuint)i;GLint offset=-1,block=-1;
        ao_probe_uniform_properties(program,1,&index,0x8a3b,&offset);
        ao_probe_uniform_properties(program,1,&index,0x8a3a,&block);
        api->Log("TOC AO PROBE %ld fog reflected %s index=%u type=0x%x count=%d block=%d offset=%d",ao_capture.id,name,index,(unsigned)type,size,block,offset);
        if(n<required||n>4||size!=1)return false;
        if(block<0){
            GLint loc=fog_get_uniform_location(program,name);
            if(loc<0)return false;
            float values[4]={NAN,NAN,NAN,NAN};fog_get_uniform_fv(program,loc,values);
            for(int j=0;j<required;j++)if(!isfinite(values[j]))return false;
            memcpy(out,values,(size_t)required*sizeof(float));return true;
        }
        GLint binding=-1,bytes=0,buffer=0,max_bindings=0;int64_t start=0,range=0;
        ao_get_block(program,(GLuint)block,0x8a3f,&binding);
        ao_get_block(program,(GLuint)block,0x8a40,&bytes);
        glGetIntegerv(0x8a2f,&max_bindings);
        if(binding<0||binding>=max_bindings||!ao_uniform_range(offset,n,bytes))return false;
        ao_get_indexed(0x8a28,(GLuint)binding,&buffer);
        ao_get_indexed64(0x8a29,(GLuint)binding,&start);
        ao_get_indexed64(0x8a2a,(GLuint)binding,&range);
        // BindBufferBase may expose a zero indexed range; use actual buffer
        // size only for a zero start, never for a nonzero bound range.
        if(buffer>0&&start==0&&range==0){
            void (APIENTRY *get_size)(GLuint,GLenum,int64_t*)=(void*)wglGetProcAddress("glGetNamedBufferParameteri64v");
            if(ao_valid_proc((uintptr_t)get_size))get_size((GLuint)buffer,0x8764,&range);
        }
        api->Log("TOC AO PROBE %ld fog member %s binding=%d buffer=%d start=%lld range=%lld block-bytes=%d",
            ao_capture.id,name,binding,buffer,(long long)start,(long long)range,bytes);
        if(buffer<=0||start<0||range<(int64_t)offset+n*4||start>INTPTR_MAX-offset-n*4)return false;
        float values[4]={NAN,NAN,NAN,NAN};
        ao_get_buffer_bytes((GLuint)buffer,(intptr_t)(start+offset),n*4,values);
        for(int j=0;j<required;j++)if(!isfinite(values[j]))return false;
        memcpy(out,values,(size_t)required*sizeof(float));return true;
    }
    api->Log("TOC AO PROBE %ld fog member %s not active; active uniforms=%d",ao_capture.id,member,count);
    return false;
}
static void ao_probe_fog(GLuint program){
    float eye[3],map[4]={NAN,NAN,NAN,NAN},inv[16],corners[4][3],mission[3];
    GLint loc=fog_get_uniform_location(program,"inInvViewMatrix");
    if(loc<0){api->Log("TOC AO PROBE %ld fog inverse view unavailable",ao_capture.id);return;}
    fog_get_uniform_fv(program,loc,inv);
    bool actual_eye=ao_probe_member(program,"inEyePos",eye,3);
    bool actual_map=ao_probe_member(program,"inMapSize",map,2);
    if(!actual_eye){eye[0]=inv[3];eye[1]=inv[7];eye[2]=inv[11];}
    api->Log("TOC AO PROBE %ld fog eye-source=%s eye=(%.7g %.7g %.7g) map-known=%d map=(%.7g %.7g)",
        ao_capture.id,actual_eye?"active-uniform":"inverse-view-estimate",eye[0],eye[1],eye[2],actual_map,map[0],map[1]);
    for(int i=0;i<4;i++){
        char name[40];snprintf(name,sizeof name,"inFrustumCorners[%d]",i);
        loc=fog_get_uniform_location(program,name);
        if(loc<0)return;
        fog_get_uniform_fv(program,loc,corners[i]);
    }
    if(read_at(ao_capture.mission+12,mission,sizeof mission))
        api->Log("TOC AO PROBE %ld fog eye-minus-mission=(%.8g %.8g %.8g) inverse-view-translation=(%.7g %.7g %.7g)",
            ao_capture.id,eye[0]-mission[0],eye[1]-mission[1],eye[2]-mission[2],inv[3],inv[7],inv[11]);
    const AoProbeStrips *s=&ao_probe.stage;
    if(!s->valid)return;
    bool have_hw=ao_probe_same_layout(s,&ao_probe.hw);
    for(int c=0;c<AO_PROBE_COLS;c++){
        float u=(ao_probe_pixel(ao_probe.u[c],s->width)+.5f)/s->width;
        for(int row=0;row<AO_PROBE_ROWS+((c==AO_PROBE_COLS-1)?17:0);row++){
            int y=row<AO_PROBE_ROWS?(s->height-1)*row/(AO_PROBE_ROWS-1):
                ao_probe_pixel(ao_probe.cursor_v,s->height)+row-AO_PROBE_ROWS-8;
            if(y<0||y>=s->height)continue;
            float v=(y+.5f)/s->height,world[3],expected[3]={NAN,NAN,NAN};
            float linear=s->values[c][y];
            ao_fog_world(corners,inv,eye,u,v,linear,world);
            if(have_hw)ao_fog_world(corners,inv,eye,u,v,
                ao_depth_expected(ao_probe.hw.values[c][y],ao_probe.conversion),expected);
            api->Log("TOC AO PROBE %ld fog world col=%d y=%d linear=%.8g world=(%.6g %.6g %.6g) from-hardware=(%.6g %.6g %.6g) edge-distance=(%.6g %.6g)",
                ao_capture.id,c,y,linear,world[0],world[1],world[2],expected[0],expected[1],expected[2],
                map[0]-2*fabsf(world[0]),map[1]-2*fabsf(world[2]));
        }
    }
}
enum { AO_COLOR_COMPOSITE=1, AO_COLOR_FOG=2 };
static unsigned ao_probe_draw(DK2ML_Regs *r){
    if(!r->stack)return 0;
    uintptr_t caller=fog_rva(r->stack[0]);
    if(caller!=0x1c20bcu&&caller!=0x1c4f36u)return 0;
    GLint current=0,fb=0;glGetIntegerv(0x8b8d,&current);glGetIntegerv(0x8ca6,&fb);
    if(current<=0)return 0;
    GLuint p=(GLuint)current;
    int h=ao_shader_handle(p);const char *frag=h>=0?ao_paths[h].fragment:"";
    GLint loc=fog_get_uniform_location(p,"zLinearConversion");
    if(!ao_probe.depth_seen&&caller==0x1c20bcu&&fb>0&&loc>=0&&ao_path_is(frag,"linearize_depth.frag")){
        GLuint input=ao_exp_input(p,"inTex0"),output=ao_exp_output(fb);
        if(input&&output&&input!=output){
            ao_probe.depth_seen=true;ao_probe.hardware=input;ao_probe.linear=output;
            fog_get_uniform_fv(p,loc,ao_probe.conversion);
            ao_probe_read(&ao_probe.hw,input,true,"hardware-before-linearize");
            ao_probe_summary(&ao_probe.hw,"hardware-before-linearize");
        }
    }else if(!ao_probe.ao_seen&&ao_probe.depth_seen&&caller==0x1c20bcu&&fb>0&&
        fog_get_uniform_location(p,"samples[0]")>=0&&fog_get_uniform_location(p,"strength")>=0&&
        fog_get_uniform_location(p,"depthRange")>=0&&ao_exp_input(p,"inTex0")==ao_probe.linear){
        GLuint output=ao_exp_output(fb);
        if(output&&output!=ao_probe.linear){
            ao_probe.ao_seen=true;ao_probe.result=output;
            ao_probe_read(&ao_probe.lin,ao_probe.linear,false,"linear-before-ssao");
            ao_probe_summary(&ao_probe.lin,"linear-before-ssao");
            ao_probe_compare_depth();
        }
    }else if(ao_probe.ao_seen&&ao_probe.blurs<2&&caller==0x1c4f36u&&fb>0&&
        ao_path_is(frag,"ssao_blur.frag")&&ao_exp_input(p,"inTex0")==ao_probe.result&&
        ao_exp_input(p,"inTex1")==ao_probe.linear){
        GLuint output=ao_exp_output(fb);
        if(output&&output!=ao_probe.linear&&output!=ao_probe.result){
            const char *label=ao_probe.blurs==0?"ssao-raw":"ssao-after-blur1";
            ao_probe_read(&ao_probe.stage,ao_probe.result,false,label);ao_probe_summary(&ao_probe.stage,label);
            ao_probe.result=output;ao_probe.blurs++;
        }
    }else if(!ao_probe.composite_seen&&ao_probe.ao_seen&&caller==0x1c4f36u&&fb==0&&
        ao_path_is(frag,"swizzle_red_to_alpha.frag")&&
        ao115_composite_matches(caller,frag,fb,ao_exp_input(p,"inTex0"),ao_probe.result)){
        ao_probe.composite_seen=true;
        const char *label="ssao-before-composite";
        ao_probe_read(&ao_probe.stage,ao_probe.result,false,label);ao_probe_summary(&ao_probe.stage,label);
        return AO_COLOR_COMPOSITE;
    }else if(!ao_probe.fog_seen&&ao115_height_fog_matches(caller,frag,fb)){
        ao_probe.fog_seen=true;
        GLuint input=ao_exp_input(p,"inTex1");
        api->Log("TOC AO PROBE %ld fog depth input=%u matches-producer=%d",ao_capture.id,input,input&&input==ao_probe.linear);
        if(ao_probe_read(&ao_probe.stage,input,false,"linear-before-height-fog")){
            ao_probe_summary(&ao_probe.stage,"linear-before-height-fog");
            if(input==ao_probe.linear&&ao_probe_same_layout(&ao_probe.stage,&ao_probe.lin)){
                float maxerr=0;int changes=0;
                for(int c=0;c<AO_PROBE_COLS;c++)for(int y=0;y<ao_probe.stage.height;y++){
                    float error=fabsf(ao_probe.stage.values[c][y]-ao_probe.lin.values[c][y]);
                    maxerr=fmaxf(maxerr,error);if(error>1e-7f)changes++;
                }
                api->Log("TOC AO PROBE %ld linear changed between SSAO and fog: count=%d max-error=%.9g",ao_capture.id,changes,maxerr);
            }
        }
        ao_probe_fog(p);
        return AO_COLOR_FOG;
    }
    return 0;
}
static void ao_probe_end(void){
    api->Log("TOC AO PROBE %ld end ready=%d depth=%d ssao=%d blur-count=%u composite=%d fog=%d hardware-ok=%d linear-ok=%d",
        ao_capture.id,ao_probe.ready,ao_probe.depth_seen,ao_probe.ao_seen,ao_probe.blurs,
        ao_probe.composite_seen,ao_probe.fog_seen,ao_probe.hw.valid,ao_probe.lin.valid);
    ao_probe.ready=false;
}
#endif
