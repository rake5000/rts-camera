#ifndef DK2_TOC_AO_STENCIL_PROBE_H
#define DK2_TOC_AO_STENCIL_PROBE_H
// Manual read-only stencil timeline. Compare sampled values before/after
// each relevant native submission, including repeated draws. Keep a last
// post snapshot to detect intervening clears/writes not attributed to a draw.
// No rendering state changes other than temporary pixel-pack configuration.
enum { ST_MAX_DRAWS=512, ST_MAX_VERTICES=32 };
typedef struct {
    unsigned v[AO_PROBE_COLS][AO_PROBE_MAX_H];
} StStrips;
static _Thread_local struct {
    bool enabled,pending,last_valid,final_seen;
    unsigned number,completed,failed,overflow,gaps,changed;
    GLint width,height,buffer,bits,program;
    uintptr_t caller;
    unsigned mode,count,index_type,ref,mask,backref,backmask;
    uintptr_t indices;
    int first;
    bool arrays;
    StStrips before,after,last;
} st_probe;
static void ao_stencil_begin(void){
    st_probe.enabled=ao_probe.ready;st_probe.pending=st_probe.last_valid=st_probe.final_seen=false;
    st_probe.number=st_probe.completed=st_probe.failed=st_probe.overflow=st_probe.gaps=st_probe.changed=0;
    st_probe.width=st_probe.height=0;
}
static bool st_layout(void){
    GLint vp[4]={0},fb=0,rfb=0,buffer=0,bits=0;
    glGetIntegerv(0x8ca6,&fb);glGetIntegerv(0x8caa,&rfb);
    if(fb||rfb)return false;
    glGetIntegerv(GL_VIEWPORT,vp);glGetIntegerv(GL_DRAW_BUFFER,&buffer);glGetIntegerv(GL_STENCIL_BITS,&bits);
    if(vp[0]||vp[1]||vp[2]<=0||vp[3]<=0||vp[3]>AO_PROBE_MAX_H||bits<=0||bits>8)return false;
    if(vp[2]!=st_probe.width||vp[3]!=st_probe.height||buffer!=st_probe.buffer||bits!=st_probe.bits)
        st_probe.last_valid=false;
    st_probe.width=vp[2];st_probe.height=vp[3];st_probe.buffer=buffer;st_probe.bits=bits;
    return true;
}
static bool st_read(StStrips *s){
    AoColorPack pack;
    if(!ao_color_pack_begin(&pack,st_probe.buffer))return false;
    bool valid=true;
    for(int col=0;col<AO_PROBE_COLS;col++){
        int x=ao_probe_pixel(ao_probe.u[col],st_probe.width);
        for(int y=0;y<st_probe.height;y++)s->v[col][y]=~0u;
        glReadPixels(x,0,1,st_probe.height,GL_STENCIL_INDEX,GL_UNSIGNED_INT,s->v[col]);
        for(int y=0;y<st_probe.height;y++)if(s->v[col][y]>=(1u<<st_probe.bits)){valid=false;break;}
    }
    ao_color_pack_end(&pack);return valid;
}
static unsigned st_compare(const StStrips *a,const StStrips *b,const char *label){
    unsigned total=0;
    for(int col=0;col<AO_PROBE_COLS;col++){
        unsigned changed=0,added=0,removed=0,set10=0,clear10=0,set40=0,clear40=0,bpass=0,apass=0;
        int first=-1,last=-1,transitions=0,logged=0;
        bool final=!strcmp(label,"final");
        for(int y=0;y<st_probe.height;y++){
            unsigned x=ao_fog_bits(a->v[col][y]),z=ao_fog_bits(b->v[col][y]);
            bool was=ao_fog_stencil_pass(x),now=ao_fog_stencil_pass(z);
            bpass+=was;apass+=now;
            if(x!=z){changed++;if(first<0)first=y;last=y;}
            added+=!was&&now;removed+=was&&!now;
            set10+=!(x&0x10)&&(z&0x10);clear10+=(x&0x10)&&!(z&0x10);
            set40+=!(x&0x40)&&(z&0x40);clear40+=(x&0x40)&&!(z&0x40);
            if(y&&ao_fog_bits(b->v[col][y-1])!=z){
                transitions++;
                if(logged<12&&(changed||final)){
                    api->Log("TOC STENCIL %ld draw=%u %s col=%d boundary-y=%d %02x->%02x",
                        ao_capture.id,st_probe.number,label,col,y,ao_fog_bits(b->v[col][y-1]),z);logged++;
                }
            }
        }
        total+=changed;
        if(changed||final)
            api->Log("TOC STENCIL %ld draw=%u %s col=%d changed=%u pass-before=%u pass-after=%u added=%u removed=%u set10=%u clear10=%u set40=%u clear40=%u y-range=%d..%d transitions=%d",
                ao_capture.id,st_probe.number,label,col,changed,bpass,apass,added,removed,set10,clear10,set40,clear40,first,last,transitions);
    }
    return total;
}
// Report real geometry metadata and, for small draws with float positions,
// read the actual indexed vertices using bounded named-buffer reads.
// Never bind buffers or dereference unchecked CPU pointers.
static void st_geometry(void){
    GLuint p=(GLuint)st_probe.program;
    GLint vao=0,ebo=0,depthfunc=0,frontface=0,cullmode=0;
    glGetIntegerv(0x85b5,&vao);glGetIntegerv(0x8895,&ebo);
    glGetIntegerv(GL_DEPTH_FUNC,&depthfunc);glGetIntegerv(GL_FRONT_FACE,&frontface);glGetIntegerv(GL_CULL_FACE_MODE,&cullmode);
    api->Log("TOC STENCIL %ld draw=%u geometry mode=0x%x count=%u arrays=%d first=%d index-type=0x%x indices=0x%llx vao=%d ebo=%d depth=%d func=0x%x cull=%d mode=0x%x front=0x%x",
        ao_capture.id,st_probe.number,st_probe.mode,st_probe.count,st_probe.arrays,st_probe.first,st_probe.index_type,
        (unsigned long long)st_probe.indices,vao,ebo,glIsEnabled(GL_DEPTH_TEST),(unsigned)depthfunc,glIsEnabled(GL_CULL_FACE),(unsigned)cullmode,(unsigned)frontface);
    const char *names[]={"inProjMatrix","inViewMatrix","inModelMatrix[0]"};
    for(int i=0;i<3;i++){
        GLint loc=fog_get_uniform_location(p,names[i]);
        if(loc<0)continue;
        float values[16]={0};fog_get_uniform_fv(p,loc,values);
        int rows=i==2?3:4;
        for(int j=0;j<rows;j++)api->Log("TOC STENCIL %ld draw=%u %s[%d]=%.8g %.8g %.8g %.8g",
            ao_capture.id,st_probe.number,names[i],j,values[j*4],values[j*4+1],values[j*4+2],values[j*4+3]);
    }
    GLint (APIENTRY *location)(GLuint,const char*)=(void*)wglGetProcAddress("glGetAttribLocation");
    void (APIENTRY *attrib)(GLuint,GLenum,GLint*)=(void*)wglGetProcAddress("glGetVertexAttribiv");
    void (APIENTRY *pointer)(GLuint,GLenum,void**)=(void*)wglGetProcAddress("glGetVertexAttribPointerv");
    void (APIENTRY *size64)(GLuint,GLenum,int64_t*)=(void*)wglGetProcAddress("glGetNamedBufferParameteri64v");
    if(!ao_valid_proc((uintptr_t)location)||!ao_valid_proc((uintptr_t)attrib)||!ao_valid_proc((uintptr_t)pointer)||
       !ao_valid_proc((uintptr_t)size64)||!ao_valid_proc((uintptr_t)ao_get_buffer_bytes))return;
    GLint loc=location(p,"inPosition");if(loc<0)return;
    GLint enabled=0,n=0,type=0,stride=0,vbo=0;void *offset=NULL;
    attrib(loc,0x8622,&enabled);attrib(loc,0x8623,&n);attrib(loc,0x8625,&type);
    attrib(loc,0x8624,&stride);attrib(loc,0x889f,&vbo);pointer(loc,0x8645,&offset);
    api->Log("TOC STENCIL %ld draw=%u position loc=%d enabled=%d components=%d type=0x%x stride=%d vbo=%d offset=0x%llx",
        ao_capture.id,st_probe.number,loc,enabled,n,(unsigned)type,stride,vbo,(unsigned long long)(uintptr_t)offset);
    if(!enabled||n<2||n>4||type!=GL_FLOAT||stride<0||!st_probe.count||st_probe.count>ST_MAX_VERTICES)return;
    // The core GL entry points carry either array start or index offset;
    // no base-vertex or instancing offset is implicit in these signatures.
    unsigned ix[ST_MAX_VERTICES];
    if(st_probe.arrays){
        if(st_probe.first<0)return;
        for(unsigned j=0;j<st_probe.count;j++)ix[j]=(unsigned)st_probe.first+j;
    }else{
        unsigned bytes=st_probe.index_type==GL_UNSIGNED_BYTE?1:st_probe.index_type==GL_UNSIGNED_SHORT?2:st_probe.index_type==GL_UNSIGNED_INT?4:0;
        if(!bytes)return;
        unsigned char raw[ST_MAX_VERTICES*4]={0};size_t len=st_probe.count*bytes;
        if(ebo>0){
            int64_t size=0;size64((GLuint)ebo,0x8764,&size);
            if(size<0||st_probe.indices>(uint64_t)size||len>(uint64_t)size-st_probe.indices||st_probe.indices>INTPTR_MAX)return;
            ao_get_buffer_bytes((GLuint)ebo,(intptr_t)st_probe.indices,(intptr_t)len,raw);
        }else if(!st_probe.indices||!read_at(st_probe.indices,raw,len))return;
        for(unsigned j=0;j<st_probe.count;j++){ix[j]=0;memcpy(&ix[j],raw+j*bytes,bytes);}
    }
    int64_t size=0;if(vbo>0)size64((GLuint)vbo,0x8764,&size);
    uint64_t step=stride?(unsigned)stride:(unsigned)n*sizeof(float),base=(uintptr_t)offset;
    for(unsigned j=0;j<st_probe.count;j++){
        if(ix[j]>(UINT64_MAX-base)/step)return;
        uint64_t at=base+step*ix[j],len=(unsigned)n*sizeof(float);float pos[4]={NAN,NAN,NAN,NAN};
        if(vbo>0){
            if(size<0||at>(uint64_t)size||len>(uint64_t)size-at||at>INTPTR_MAX)return;
            ao_get_buffer_bytes((GLuint)vbo,(intptr_t)at,(intptr_t)len,pos);
        }else if(!at||at>UINTPTR_MAX-len||!read_at((uintptr_t)at,pos,(size_t)len))return;
        api->Log("TOC STENCIL %ld draw=%u vertex[%u] index=%u pos=%.8g %.8g %.8g %.8g",
            ao_capture.id,st_probe.number,j,ix[j],pos[0],pos[1],pos[2],pos[3]);
    }
}
static bool ao_stencil_before(DK2ML_Regs *r,bool arrays){
    if(!st_probe.enabled||st_probe.pending||st_probe.final_seen||!r->stack||!glIsEnabled(GL_STENCIL_TEST))return false;
    uintptr_t caller=fog_rva(r->stack[0]);if(!caller||caller>=0x155d000u)return false;
    GLint mask=0,bmask=0,ops[3],bops[3],p=0,ref=0,bref=0;
    glGetIntegerv(GL_STENCIL_WRITEMASK,&mask);glGetIntegerv(0x8ca5,&bmask);
    if(!((mask|bmask)&0x50))return false;
    glGetIntegerv(GL_STENCIL_FAIL,&ops[0]);glGetIntegerv(GL_STENCIL_PASS_DEPTH_FAIL,&ops[1]);glGetIntegerv(GL_STENCIL_PASS_DEPTH_PASS,&ops[2]);
    glGetIntegerv(0x8801,&bops[0]);glGetIntegerv(0x8802,&bops[1]);glGetIntegerv(0x8803,&bops[2]);
    if(!ao_stencil_writer(mask,ops[0],ops[1],ops[2])&&!ao_stencil_writer(bmask,bops[0],bops[1],bops[2]))return false;
    if(!st_layout())return false;
    if(st_probe.number>=ST_MAX_DRAWS){st_probe.overflow++;return false;}
    st_probe.number++;
    if(!st_read(&st_probe.before)){
        st_probe.failed++;st_probe.last_valid=false;
        api->Log("TOC STENCIL %ld draw=%u before read failed",ao_capture.id,st_probe.number);
        // Do not repeatedly stall the renderer on an unsupported readback.
        st_probe.enabled=false;return false;
    }
    if(st_probe.last_valid&&st_compare(&st_probe.last,&st_probe.before,"between-draws"))st_probe.gaps++;
    glGetIntegerv(0x8b8d,&p);glGetIntegerv(GL_STENCIL_REF,&ref);glGetIntegerv(0x8ca3,&bref);
    st_probe.caller=caller;st_probe.program=p;st_probe.ref=ref;st_probe.mask=mask;
    st_probe.backref=bref;st_probe.backmask=bmask;st_probe.arrays=arrays;
    st_probe.mode=(unsigned)DK2ML_Arg(r,0);st_probe.count=(unsigned)DK2ML_Arg(r,arrays?2:1);
    st_probe.first=arrays?(int)DK2ML_Arg(r,1):0;st_probe.index_type=arrays?0:(unsigned)DK2ML_Arg(r,2);
    st_probe.indices=arrays?0:(uintptr_t)DK2ML_Arg(r,3);
    int h=ao_shader_handle((GLuint)p);
    api->Log("TOC STENCIL %ld draw=%u before order=%u caller=0x%llx program=%d vertex=%s fragment=%s front=%x/%x ops=%x/%x/%x back=%x/%x ops=%x/%x/%x",
        ao_capture.id,st_probe.number,ao_capture.draws,(unsigned long long)caller,p,h>=0?ao_paths[h].vertex:"?",h>=0?ao_paths[h].fragment:"?",
        (unsigned)ref,(unsigned)mask,(unsigned)ops[0],(unsigned)ops[1],(unsigned)ops[2],
        (unsigned)bref,(unsigned)bmask,(unsigned)bops[0],(unsigned)bops[1],(unsigned)bops[2]);
    // The exact fog volume submissions are small. Read geometry before
    // drawing; other writers retain metadata and read geometry only if
    // their sampled fog bits actually change in the post callback.
    if(mask==0x10||mask==0x40||bmask==0x10||bmask==0x40)st_geometry();
    st_probe.pending=true;return true;
}
static void ao_stencil_after(void){
    if(!st_probe.pending)return;
    st_probe.pending=false;
    GLint width=st_probe.width,height=st_probe.height,buffer=st_probe.buffer,bits=st_probe.bits;
    if(!st_layout()||width!=st_probe.width||height!=st_probe.height||buffer!=st_probe.buffer||
       bits!=st_probe.bits||!st_read(&st_probe.after)){
        st_probe.failed++;st_probe.last_valid=false;st_probe.enabled=false;
        api->Log("TOC STENCIL %ld draw=%u after read failed",ao_capture.id,st_probe.number);return;
    }
    st_probe.completed++;
    unsigned changed=st_compare(&st_probe.before,&st_probe.after,"draw");
    api->Log("TOC STENCIL %ld draw=%u result changed=%u",ao_capture.id,st_probe.number,changed);
    if(changed){
        st_probe.changed++;
        if(st_probe.mask!=0x10&&st_probe.mask!=0x40&&st_probe.backmask!=0x10&&st_probe.backmask!=0x40){
            GLint p=0;glGetIntegerv(0x8b8d,&p);
            if(p==st_probe.program)st_geometry();
        }
    }
    memcpy(&st_probe.last,&st_probe.after,sizeof st_probe.last);st_probe.last_valid=true;
}
static void ao_stencil_final(void){
    if(!st_probe.enabled||st_probe.final_seen)return;
    if(!st_layout()||!st_read(&st_probe.after)){
        st_probe.failed++;api->Log("TOC STENCIL %ld final read failed",ao_capture.id);return;
    }
    st_probe.final_seen=true;
    if(st_probe.last_valid&&st_compare(&st_probe.last,&st_probe.after,"between-last-and-fog"))st_probe.gaps++;
    // Same-buffer comparison logs final coverage even without a delta.
    st_compare(&st_probe.after,&st_probe.after,"final");
}
static void ao_stencil_end(void){
    api->Log("TOC STENCIL %ld end requested=%u completed=%u changed=%u gaps=%u failed=%u overflow=%u final=%d pending=%d",
        ao_capture.id,st_probe.number,st_probe.completed,st_probe.changed,st_probe.gaps,st_probe.failed,st_probe.overflow,st_probe.final_seen,st_probe.pending);
    st_probe.enabled=st_probe.pending=false;
}
#endif
