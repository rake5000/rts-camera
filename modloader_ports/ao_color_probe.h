#ifndef DK2_TOC_AO_COLOR_PROBE_H
#define DK2_TOC_AO_COLOR_PROBE_H
// Manual captures read the attributed scene draw attachment, whether
// default or offscreen. Temporarily bind only GL_READ_FRAMEBUFFER when
// needed; restore the target's read-buffer selector, original read FBO
// and pack state. No draw framebuffer change or resolve.
static _Thread_local struct {
    unsigned pass;
    GLint width,height,buffer,framebuffer;
    bool stencil_valid;
    float before[AO_PROBE_COLS][AO_PROBE_MAX_H][3];
    float after[AO_PROBE_MAX_H][3];
    unsigned stencil[AO_PROBE_COLS][AO_PROBE_MAX_H];
} ao_color;
typedef struct {GLint prior[8],pbo,read_buffer,read_fb,draw_fb;} AoColorPack;
static void (APIENTRY *ao_color_bind_fb)(GLenum,GLuint);
static const GLenum ao_color_pack_names[]={GL_PACK_ALIGNMENT,GL_PACK_ROW_LENGTH,GL_PACK_SKIP_ROWS,GL_PACK_SKIP_PIXELS,
    GL_PACK_SWAP_BYTES,GL_PACK_LSB_FIRST,0x806c,0x806b};
static bool ao_color_pack_begin(AoColorPack *p,GLint buffer){
    glGetIntegerv(0x8caa,&p->read_fb);glGetIntegerv(0x8ca6,&p->draw_fb);
    if(p->draw_fb){
        GLint samples=0;glGetIntegerv(0x80a9,&samples); // GL_SAMPLES
        // glReadPixels cannot read a multisampled non-default FBO directly.
        if(samples>1||buffer<0x8ce0||buffer>=0x8d00)return false;
    }else if(buffer!=GL_BACK&&buffer!=GL_FRONT&&buffer!=GL_BACK_LEFT&&buffer!=GL_FRONT_LEFT)return false;
    if(p->read_fb!=p->draw_fb){
        ao_color_bind_fb=(void*)wglGetProcAddress("glBindFramebuffer");
        if(!ao_valid_proc((uintptr_t)ao_color_bind_fb))return false;
        ao_color_bind_fb(0x8ca8,(GLuint)p->draw_fb); // GL_READ_FRAMEBUFFER
    }
    glGetIntegerv(GL_READ_BUFFER,&p->read_buffer);glReadBuffer((GLenum)buffer);
    glGetIntegerv(0x88ed,&p->pbo);
    if(p->pbo)ao_probe_bind_buffer(0x88eb,0);
    for(unsigned i=0;i<8;i++){
        glGetIntegerv(ao_color_pack_names[i],&p->prior[i]);glPixelStorei(ao_color_pack_names[i],i==0?4:0);
    }
    return true;
}
static void ao_color_pack_end(const AoColorPack *p){
    for(unsigned i=0;i<8;i++)glPixelStorei(ao_color_pack_names[i],p->prior[i]);
    if(p->pbo)ao_probe_bind_buffer(0x88eb,(GLuint)p->pbo);
    glReadBuffer((GLenum)p->read_buffer);
    if(p->read_fb!=p->draw_fb)ao_color_bind_fb(0x8ca8,(GLuint)p->read_fb);
}
static bool ao_color_read(float values[][3],int x,int height){
    for(int y=0;y<height;y++)for(int k=0;k<3;k++)values[y][k]=NAN;
    glReadPixels(x,0,1,height,GL_RGB,GL_FLOAT,values);
    for(int y=0;y<height;y++)for(int k=0;k<3;k++)if(!isfinite(values[y][k]))return false;
    return true;
}
static bool ao_color_before(unsigned pass){
    ao_color.pass=0;
    GLint vp[4]={0},buffer=0,bits=0;
    glGetIntegerv(GL_VIEWPORT,vp);glGetIntegerv(GL_DRAW_BUFFER,&buffer);
    if(vp[0]||vp[1]||vp[2]<=0||vp[3]<=0||vp[3]>AO_PROBE_MAX_H)return false;
    AoColorPack pack;
    if(!ao_color_pack_begin(&pack,buffer)){
        api->Log("TOC AO COLOR %ld pass=%u unavailable: scene read attachment",ao_capture.id,pass);return false;
    }
    ao_color.width=vp[2];ao_color.height=vp[3];ao_color.buffer=buffer;ao_color.framebuffer=pack.draw_fb;
    glGetIntegerv(GL_STENCIL_BITS,&bits);
    ao_color.stencil_valid=pass==AO_COLOR_FOG&&bits>0&&bits<=8;
    bool ok=true;
    for(int c=0;c<AO_PROBE_COLS;c++){
        int x=ao_probe_pixel(ao_probe.u[c],vp[2]);
        if(!ao_color_read(ao_color.before[c],x,vp[3]))ok=false;
        if(ao_color.stencil_valid){
            for(int y=0;y<vp[3];y++)ao_color.stencil[c][y]=~0u;
            glReadPixels(x,0,1,vp[3],GL_STENCIL_INDEX,GL_UNSIGNED_INT,ao_color.stencil[c]);
            for(int y=0;y<vp[3];y++)if(ao_color.stencil[c][y]>=(1u<<bits)){ao_color.stencil_valid=false;break;}
        }
    }
    ao_color_pack_end(&pack);
    if(ok)ao_color.pass=pass;
    api->Log("TOC AO COLOR %ld pass=%u before valid=%d stencil-valid=%d stencil-bits=%d size=%dx%d fb=%d buffer=0x%x",
        ao_capture.id,pass,ok,ao_color.stencil_valid,bits,vp[2],vp[3],pack.draw_fb,(unsigned)buffer);
    return ok;
}
static float ao_color_luma(const float rgb[3]){
    return .2126f*rgb[0]+.7152f*rgb[1]+.0722f*rgb[2];
}
static void ao_color_after(unsigned pass){
    if(ao_color.pass!=pass)return;
    ao_color.pass=0;
    GLint fb=0;glGetIntegerv(0x8ca6,&fb);
    if(fb!=ao_color.framebuffer){api->Log("TOC AO COLOR %ld pass=%u after framebuffer changed",ao_capture.id,pass);return;}
    AoColorPack pack;
    if(!ao_color_pack_begin(&pack,ao_color.buffer)){
        api->Log("TOC AO COLOR %ld pass=%u after unavailable",ao_capture.id,pass);return;
    }
    for(int c=0;c<AO_PROBE_COLS;c++){
        int x=ao_probe_pixel(ao_probe.u[c],ao_color.width),height=ao_color.height;
        if(!ao_color_read(ao_color.after,x,height)){
            api->Log("TOC AO COLOR %ld pass=%u col=%d after invalid",ao_capture.id,pass,c);continue;
        }
        float min=1,max=-1,sum=0,largest=0,prev=0;
        int changed=0,step_y=0,stencil_pass=0,stencil_changes=0;
        for(int y=0;y<height;y++){
            float *before=ao_color.before[c][y],*after=ao_color.after[y];
            float delta=ao_color_luma(after)-ao_color_luma(before);
            min=fminf(min,delta);max=fmaxf(max,delta);sum+=delta;
            if(fabsf(delta)>1.f/255.f)changed++;
            if(y&&fabsf(delta-prev)>largest){largest=fabsf(delta-prev);step_y=y;}
            prev=delta;
            if(ao_color.stencil_valid){
                unsigned s=ao_color.stencil[c][y];
                if((s&0x50)==0x10)stencil_pass++;
                if(y&&(s&0x50)!=(ao_color.stencil[c][y-1]&0x50))stencil_changes++;
            }
        }
        api->Log("TOC AO COLOR %ld pass=%u col=%d x=%d changed=%d min-delta=%.6g max-delta=%.6g mean-delta=%.6g largest-step=%.6g y=%d stencil-match=%d stencil-transitions=%d",
            ao_capture.id,pass,c,x,changed,min,max,sum/height,largest,step_y,
            ao_color.stencil_valid?stencil_pass:-1,ao_color.stencil_valid?stencil_changes:-1);
        // Include cursor and the strongest horizontal transition on every strip.
        for(int row=0;row<AO_PROBE_ROWS+17+9;row++){
            int y=row<AO_PROBE_ROWS?(height-1)*row/(AO_PROBE_ROWS-1):
                row<AO_PROBE_ROWS+17?ao_probe_pixel(ao_probe.cursor_v,height)+row-AO_PROBE_ROWS-8:
                step_y+row-AO_PROBE_ROWS-17-4;
            if(y<0||y>=height)continue;
            float *a=ao_color.before[c][y],*b=ao_color.after[y];
            const AoProbeStrips *s=&ao_probe.stage;
            float value=s->valid&&s->width==ao_color.width&&s->height==height?s->values[c][y]:NAN;
            api->Log("TOC AO COLOR %ld pass=%u col=%d y=%d before=(%.5g %.5g %.5g) after=(%.5g %.5g %.5g) delta=%.6g input=%.7g stencil=%d",
                ao_capture.id,pass,c,y,a[0],a[1],a[2],b[0],b[1],b[2],
                ao_color_luma(b)-ao_color_luma(a),value,ao_color.stencil_valid?(int)ao_color.stencil[c][y]:-1);
        }
    }
    ao_color_pack_end(&pack);
}
#endif
