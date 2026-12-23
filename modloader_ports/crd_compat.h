#ifndef DK2_TOC_CRD_COMPAT_H
#define DK2_TOC_CRD_COMPAT_H
#include <bcrypt.h>
#include "../rts_camera/crd_ownership.h"

// Private contracts verified for CRD 0.10.27 on DK2 1.16 only. The version
// label is not sufficient to call a private function; identify its exact DLL.
static const unsigned char crd_sha256[32]={
    0xaf,0x7c,0xc2,0xf8,0xaf,0x68,0x28,0x15,0xee,0x9f,0xa0,0xa6,0x8b,0xcb,0xf4,0x79,
    0x86,0x2f,0x7f,0x21,0xef,0x65,0xdb,0xfe,0x78,0x94,0xa8,0x69,0x0d,0xa7,0x61,0xee
};
static HMODULE crd_module;
typedef void (*CrdOrbitFn)(float,float);
static CrdOrbitFn crd_orbit;

static bool crd_matches_file(HMODULE module){
    wchar_t path[32768];
    DWORD length=GetModuleFileNameW(module,path,(DWORD)(sizeof path/sizeof path[0]));
    if(!length||length>=sizeof path/sizeof path[0])return false;
    HANDLE file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
        NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    if(file==INVALID_HANDLE_VALUE)return false;
    // Resolve Windows' SHA-256 provider from System32 so the optional
    // adapter needs no extra linker dependency in the module updater.
    HMODULE bcrypt=LoadLibraryExW(L"bcrypt.dll",NULL,LOAD_LIBRARY_SEARCH_SYSTEM32);
    if(!bcrypt){CloseHandle(file);return false;}
    __typeof__(&BCryptOpenAlgorithmProvider) open_alg=(void*)GetProcAddress(bcrypt,"BCryptOpenAlgorithmProvider");
    __typeof__(&BCryptCreateHash) create_hash=(void*)GetProcAddress(bcrypt,"BCryptCreateHash");
    __typeof__(&BCryptHashData) hash_data=(void*)GetProcAddress(bcrypt,"BCryptHashData");
    __typeof__(&BCryptFinishHash) finish_hash=(void*)GetProcAddress(bcrypt,"BCryptFinishHash");
    __typeof__(&BCryptDestroyHash) destroy_hash=(void*)GetProcAddress(bcrypt,"BCryptDestroyHash");
    __typeof__(&BCryptCloseAlgorithmProvider) close_alg=(void*)GetProcAddress(bcrypt,"BCryptCloseAlgorithmProvider");
    BCRYPT_ALG_HANDLE alg=NULL;
    BCRYPT_HASH_HANDLE hash=NULL;
    unsigned char buffer[32768],digest[32];
    bool match=false;
    if(!open_alg||!create_hash||!hash_data||!finish_hash||!destroy_hash||!close_alg)goto done;
    if(open_alg(&alg,BCRYPT_SHA256_ALGORITHM,NULL,0)<0||
       create_hash(alg,&hash,NULL,0,NULL,0,0)<0)goto done;
    for(;;){
        DWORD bytes=0;
        if(!ReadFile(file,buffer,sizeof buffer,&bytes,NULL))goto done;
        if(!bytes)break;
        if(hash_data(hash,buffer,bytes,0)<0)goto done;
    }
    if(finish_hash(hash,digest,sizeof digest,0)>=0)
        match=memcmp(digest,crd_sha256,sizeof digest)==0;
done:
    if(hash)destroy_hash(hash);
    if(alg)close_alg(alg,0);
    FreeLibrary(bcrypt);
    CloseHandle(file);
    return match;
}
static void crd_plugins_loaded(const DK2ML_Event *event,void *user){
    (void)event;(void)user;
    if(!camera_116)return;
    HMODULE module=GetModuleHandleW(L"dk2_cinematic_director.dll");
    if(!module)return;
    if(!crd_matches_file(module)){
        api->Log("TOC CRD: unrecognized or unreadable DLL; standalone camera unchanged.");
        return;
    }
    uintptr_t entry=(uintptr_t)module+0xDC70;
    MEMORY_BASIC_INFORMATION memory;
    if(!VirtualQuery((void*)entry,&memory,sizeof memory)||memory.AllocationBase!=(void*)module||
       memory.Type!=MEM_IMAGE||memory.State!=MEM_COMMIT||(memory.Protect&(PAGE_GUARD|PAGE_NOACCESS))||
       !(memory.Protect&(PAGE_EXECUTE|PAGE_EXECUTE_READ|PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY))){
        api->Log("TOC CRD: verified DLL but orbit helper unavailable; standalone camera unchanged.");
        return;
    }
    crd_module=module;
    crd_orbit=(CrdOrbitFn)entry;
    api->Log("TOC CRD: verified 0.10.27; replay tracking compatibility ready.");
}
static CrdMode crd_mode(void){
    uintptr_t client,map;
    if(!crd_module||!api->IsReplaying()||!context(&client,&map))return CRD_NONE;
    unsigned char tracking,highlight,tracked_highlight,returning;
    uintptr_t base=(uintptr_t)crd_module;
    if(!read_at(base+0x6CFD0,&tracking,1)||!read_at(base+0x67F30,&highlight,1)||
       !read_at(base+0x6D0AC,&tracked_highlight,1)||!read_at(base+0x6D0DC,&returning,1))
        return CRD_NONE;
    return crd_classify(true,tracking!=0,highlight!=0,tracked_highlight!=0,returning!=0);
}
static bool crd_route_orbit(WPARAM key){
    if(!crd_orbit||!api->IsGameFocused()||api->IsGameMenuOpen()||
       crd_mode()!=CRD_TRACKING)return false;
    int bindings[6];
    if(!read_at((uintptr_t)crd_module+0x69398,bindings,sizeof bindings)||
       !crd_unbound_key(bindings,(int)key))return false;
    // CRD applies its own sensitivity. Matching TOC's exact turn animation
    // and angle is a later stage, not a second camera writer in this MVP.
    crd_orbit(key=='Q'?-45.0f:45.0f,0.0f);
    return true;
}
#endif
