#ifndef DK2_TOC_RENDER_STAGES_H
#define DK2_TOC_RENDER_STAGES_H
// One opt-in scene. Read only the active scene color buffer, never the desktop.
// OpenGL and positive-height BMPs both store rows from bottom to top.
enum { STAGE_ALPHA, STAGE_STENCIL, STAGE_HEIGHT, STAGE_GRID, STAGE_GRID_END,
       STAGE_FOV, STAGE_FOV_END, STAGE_FINAL };
static const wchar_t *const toc_stage_names[]={
    L"before-blend",L"grid-stencil",L"before-height",L"before-grid",
    L"after-grid",L"before-fov",L"after-fov",L"scene-end"
};
static _Thread_local struct {
    unsigned attempted,saved,sequence;
    ULONGLONG id;
    bool active;
} toc_stages;
static void toc_stages_begin(void){
    memset(&toc_stages,0,sizeof toc_stages);
    toc_stages.id=GetTickCount64();
    toc_stages.active=true;
}
static bool toc_stage_save(unsigned stage){
    GLint read_fb=0,draw_fb=0,draw=0,prior=0,pbo=0,vp[4]={0};
    glGetIntegerv(0x8caa,&read_fb);glGetIntegerv(0x8ca6,&draw_fb);
    glGetIntegerv(GL_DRAW_BUFFER,&draw);glGetIntegerv(GL_READ_BUFFER,&prior);
    glGetIntegerv(0x88ed,&pbo);glGetIntegerv(GL_VIEWPORT,vp);
    if(stage==STAGE_STENCIL){
        GLint bits=0;glGetIntegerv(GL_STENCIL_BITS,&bits);
        if(bits!=8)return false;
    }
    if(read_fb||draw_fb||pbo||(draw!=GL_BACK&&draw!=GL_BACK_LEFT)||
       vp[0]||vp[1]||vp[2]<=0||vp[3]<=0||vp[2]>8192||vp[3]>8192)return false;
    wchar_t path[MAX_PATH]={0};
    const wchar_t *dir=api->GetConfigDir();
    if(!dir||!*dir||wcslen(dir)+68>=MAX_PATH)return false;
    int n=swprintf(path,MAX_PATH,L"%lsTOC-%llu-%02u-%ls.bmp",dir,
        (unsigned long long)toc_stages.id,toc_stages.sequence,toc_stage_names[stage]);
    if(n<=0||n>=MAX_PATH)return false;
    DWORD size=(((DWORD)vp[2]*3u+3u)&~3u)*(DWORD)vp[3];
    if(size>64u*1024u*1024u)return false;
    BYTE *pixels=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,size);
    if(!pixels)return false;
    const GLenum names[]={GL_PACK_ALIGNMENT,GL_PACK_ROW_LENGTH,GL_PACK_SKIP_ROWS,GL_PACK_SKIP_PIXELS};
    GLint pack[4]={0};
    for(int i=0;i<4;i++){glGetIntegerv(names[i],&pack[i]);glPixelStorei(names[i],i?0:4);}
    if(prior!=draw)glReadBuffer((GLenum)draw);
    if(stage==STAGE_STENCIL){
        // Keep the raw stencil value in blue and visualize bit 0x10 in red.
        // Expand backwards in place so no unread byte is overwritten.
        glPixelStorei(GL_PACK_ALIGNMENT,1);
        glReadPixels(0,0,vp[2],vp[3],GL_STENCIL_INDEX,GL_UNSIGNED_BYTE,pixels);
        DWORD stride=size/(DWORD)vp[3];
        for(int y=vp[3]-1;y>=0;y--)for(int x=vp[2]-1;x>=0;x--){
            BYTE value=pixels[y*vp[2]+x];
            BYTE *dst=pixels+(DWORD)y*stride+x*3;
            dst[0]=value;dst[1]=(value&0x40)?255:0;dst[2]=(value&0x10)?255:0;
        }
    }else glReadPixels(0,0,vp[2],vp[3],0x80e0,GL_UNSIGNED_BYTE,pixels); // GL_BGR
    if(prior!=draw)glReadBuffer((GLenum)prior);
    for(int i=0;i<4;i++)glPixelStorei(names[i],pack[i]);
    BITMAPFILEHEADER f={0};
    BITMAPINFOHEADER info={0};
    f.bfType=0x4d42;f.bfOffBits=sizeof f+sizeof info;f.bfSize=f.bfOffBits+size;
    info.biSize=sizeof info;info.biWidth=vp[2];info.biHeight=vp[3];
    info.biPlanes=1;info.biBitCount=24;info.biSizeImage=size;
    HANDLE out=CreateFileW(path,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);
    bool ok=false;
    if(out!=INVALID_HANDLE_VALUE){
        DWORD bytes=0;
        ok=WriteFile(out,&f,sizeof f,&bytes,NULL)&&bytes==sizeof f&&
           WriteFile(out,&info,sizeof info,&bytes,NULL)&&bytes==sizeof info&&
           WriteFile(out,pixels,size,&bytes,NULL)&&bytes==size;
        CloseHandle(out);
    }
    HeapFree(GetProcessHeap(),0,pixels);
    return ok;
}
static void toc_stage(unsigned stage){
    if(!toc_stages.active||(toc_stages.attempted&(1u<<stage)))return;
    toc_stages.attempted|=1u<<stage;
    ++toc_stages.sequence;
    if(toc_stage_save(stage))toc_stages.saved|=1u<<stage;
}
static void toc_capture_quad(DK2ML_Regs *r,bool after){
    if(!toc_stages.active)return;
    if(!after){
        r->scratch[1]=0;
        if(!r->stack)return;
        uintptr_t caller=fog_rva(r->stack[0]);
        if(caller==0x162c3fu)r->scratch[1]=STAGE_GRID_END;
        if(caller==0x160442u){
            toc_stage(STAGE_FOV);
            r->scratch[1]=STAGE_FOV_END;
        }
    }else if(r->scratch[1]==STAGE_GRID_END||r->scratch[1]==STAGE_FOV_END){
        toc_stage((unsigned)r->scratch[1]);
    }
}
static void toc_capture_draw(const char *frag,bool height,bool grid){
    if(height)toc_stage(STAGE_HEIGHT);
    if(grid){toc_stage(STAGE_GRID);toc_stage(STAGE_STENCIL);}

    if(!(toc_stages.attempted&1u)&&ao_path_is(frag,"unified.frag")&&
       glIsEnabled(GL_BLEND)&&glIsEnabled(GL_DEPTH_TEST)){
        GLint fb=0;glGetIntegerv(0x8ca6,&fb);
        if(!fb)toc_stage(STAGE_ALPHA);
    }
}
static void toc_stages_end(void){
    toc_stage(STAGE_FINAL);
    api->Log("TOC render stages: id=%llu attempted=%x saved=%x (local BMPs beside settings.ini)",
        (unsigned long long)toc_stages.id,toc_stages.attempted,toc_stages.saved);
    toc_stages.active=false;
    capture_render_stages=false;
}
#endif
