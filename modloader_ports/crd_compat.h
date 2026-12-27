#ifndef DK2_TOC_CRD_COMPAT_H
#define DK2_TOC_CRD_COMPAT_H
#include <stdlib.h>
#include "../rts_camera/crd_ownership.h"

// CRD camera-specific patterns derived from the inspected 0.10.27 DLL.
// Mask relocation displacements and branch distances, not opcodes or ABI.
// Resolve addresses from the loaded code rather than the DLL version/hash.
static const char sig_tracking_camera[]="\x80\x3d\x00\x00\x00\x00\x00\x4c\x8b\xc9\x4c\x8b\x41\x10\x74\x00\x4d\x85\xc0\x74\x00\x48\x8b\x05\x00\x00\x00\x00\x4c\x3b\x00";
static const char mask_tracking_camera[]="xx????xxxxxxxxx?xxxx?xxx????xxx";
static const char sig_tracking_input[]="\x80\x3d\x00\x00\x00\x00\x00\x0f\x84\x00\x00\x00\x00\x48\x8b\x05\x00\x00\x00\x00\xff\x50\x58\x85\xc0\x0f\x84\x00\x00\x00\x00\x48\x8b\x05\x00\x00\x00\x00\xff\x90\x08\x01\x00\x00";
static const char mask_tracking_input[]="xx????xxx????xxx????xxxxxxx????xxx????xxxxxx";
static const char sig_highlights[]="\x80\x3d\x00\x00\x00\x00\x00\x0f\x85\x00\x00\x00\x00\x80\x3d\x00\x00\x00\x00\x00\x75\x00\x80\x3d\x00\x00\x00\x00\x00\x75\x00\x48\x85\xdb\x74\x00";
static const char mask_highlights[]="xx????xxx????xx????xx?xx????xx?xxxx?";
static const char sig_regular_highlight[]="\x80\x3d\x00\x00\x00\x00\x00\x0f\x84\x00\x00\x00\x00\x48\x8b\x05\x00\x00\x00\x00\xff\x90\x28\x01\x00\x00\x85\xc0\x0f\x84\x00\x00\x00\x00\x48\x63\x05\x00\x00\x00\x00\x48\x63\x0c\x18";
static const char mask_regular_highlight[]="xx????xxx????xxx????xxxxxxxxxx????xxx????xxxx";
static const char sig_tracked_highlight[]="\x80\x3d\x00\x00\x00\x00\x00\x0f\x85\x00\x00\x00\x00\x80\x3d\x00\x00\x00\x00\x00\x75\x00\x48\x8b\x05\x00\x00\x00\x00\x48\x3b\x18\x75\x00\x48\x85\xdb\x74\x00";
static const char mask_tracked_highlight[]="xx????xxx????xx????xx?xxx????xxxx?xxxx?";
// CRD 0.10.31 folds standalone and tracked highlights into the same
// RenderGame callback. The first flag gates the shot through its return.
static const char sig_world_highlight[]="\x80\x3d\x00\x00\x00\x00\x00\x48\x8b\xf1\x48\x8b\x05\x00\x00\x00\x00\x48\x8b\x18\x0f\x84\x00\x00\x00\x00\x48\x85\xdb\x0f\x84\x00\x00\x00\x00\x48\x8b\x05\x00\x00\x00\x00\xff\x90\x28\x01\x00\x00";
static const char mask_world_highlight[]="xx????xxxxxxx????xxxxx????xxxxx????xxx????xxxxxx";
// CRD's shared RenderGUIItems/UpdateInput callback only hides HUD_Replay.
static const char sig_hide_replay_panel[]="\x40\x53\x48\x83\xec\x20\x80\x3d\x00\x00\x00\x00\x00\x48\x8b\xd9\x74\x00\x48\x8b\x05\x00\x00\x00\x00\xff\x90\x28\x01\x00\x00\x85\xc0\x74\x00\x48\x8b\x05\x00\x00\x00\x00\x48\x8d\x15\x00\x00\x00\x00\x33\xc9\x4c\x8b\x80\xa8\x00\x00\x00\x41\xff\xd0\x48\x85\xc0\x74\x00\x48\x63\x0d\x00\x00\x00\x00\x80\x3c\x01\x00\x75\x00\xc6\x04\x01\x01\x48\x89\x83\x88\x01\x00\x00\x33\xc0\x48\x83\xc4\x20\x5b\xc3";
static const char mask_hide_replay_panel[]="xxxxxxxx????xxxxx?xxx????xxxxxxxxx?xxx????xxx????xxxxxxxxxxxxxxxx?xxx????xxxxx?xxxxxxxxxxxxxxxxxxx";
static const char sig_bindings[]="\x48\x8d\x05\x00\x00\x00\x00\x48\x8d\x15\x00\x00\x00\x00\x39\x18\x74\x00\xff\xc1\x48\x83\xc0\x04\x48\x3b\xc2\x7c\x00";
static const char mask_bindings[]="xxx????xxx????xxx?xxxxxxxxxx?";
static const char sig_toggle[]="\x41\x8b\x14\xb9\x85\xd2\x7e\x00\x3b\x15\x00\x00\x00\x00\x74\x00\x33\xc9\x49\x8b\xc1\x39\x10";
static const char mask_toggle[]="xxxxxxx?xx????x?xxxxxxx";
static const char sig_orbit_mouse[]="\xf3\x0f\x59\x25\x00\x00\x00\x00\xf3\x0f\x59\x1d\x00\x00\x00\x00\x0f\x28\xcc\x0f\x28\xc3\xe8\x00\x00\x00\x00\x89\x3d\x00\x00\x00\x00\x44\x89\x35\x00\x00\x00\x00";
static const char mask_orbit_mouse[]="xxxx????xxxx????xxxxxxx????xx????xxx????";
static const char sig_orbit_keys[]="\x0f\x2e\xd7\xf3\x0f\x59\xf0\xf3\x0f\x59\xc8\x7a\x00\x75\x00\x0f\x2e\xcf\x7a\x00\x74\x00\x0f\x28\xc2\xe8\x00\x00\x00\x00\x0f\x2e\xf7\x0f\x28\x7c\x24\x50";
static const char mask_orbit_keys[]="xxxxxxxxxxxx?x?xxxx?x?xxxx????xxxxxxxx";

// Calibrate TOC deltas against CRD's live rotation/tilt sensitivities.
// The wheel remains in CRD's original input path, including its queued input.
static const char sig_orbit_gain[]="\x4c\x8b\xdc\x48\x83\xec\x58\x44\x8b\x0d\x00\x00\x00\x00\x49\x8d\x43\x10\x8b\x15\x00\x00\x00\x00\x4d\x8d\x43";
static const char mask_orbit_gain[]="xxxxxxxxxx????xxxxxx????xxx";
static const char sig_orbit_gain_math[]="\x83\xc0\x19\x41\x83\xf9\x64\x66\x0f\x6e\xc0\x49\x8d\x43\x18\x0f\x5b\xc0\x49\x0f\x4e\xc0\x8b\x00\xf3\x0f\x5e\x05\x00\x00\x00\x00\x83\xc0\x19\xf3\x0f\x59\xf0\x66\x0f\x6e\xc0\x0f\x5b\xc0\xf3\x0f\x5e\x05\x00\x00\x00\x00\xf3\x0f\x59\xc2";
static const char mask_orbit_gain_math[]="xxxxxxxxxxxxxxxxxxxxxxxxxxxx????xxxxxxxxxxxxxxxxxx????xxxx";
static const char sig_zoom_ratio[]="\x48\x81\xec\x88\x00\x00\x00\x0f\x57\x05\x00\x00\x00\x00\xf3\x0f\x5e\x05\x00\x00\x00\x00\xc7\x44\x24\x28\x00\x00\x00\x41\xc7\x44\x24\x20\x00\x00\x80\x3f\x0f\x29\x74\x24\x70\xf3\x0f\x10\x35\x00\x00\x00\x00\xe8\x00\x00\x00\x00\xf3\x0f\x10\x15\x00\x00\x00\x00";
static const char mask_zoom_ratio[]="xxxxxxxxxx????xxxx????xxxxxxxxxxxxxxxxxxxxxxxxx????x????xxxx????";
static const char sig_zoom_call[]="\x48\x8b\x6c\x24\x40\x4c\x8b\x74\x24\x50\x48\x83\xc4\x20\x41\x5f\x5e\x5b\xc3\x0f\x28\xc1\xe8\x00\x00\x00\x00\xeb\x00";
static const char mask_zoom_call[]="xxxxxxxxxxxxxxxxxxxxxxx????x?";

typedef void (*CrdOrbitFn)(float,float);
static CrdOrbitFn crd_orbit;
static uintptr_t crd_tracking,crd_highlight,crd_tracked_highlight,crd_returning;
static uintptr_t crd_bindings,crd_toggle;
static uintptr_t crd_yaw_sensitivity,crd_pitch_sensitivity;
static float crd_yaw_divisor=100.0f,crd_pitch_divisor=100.0f;
static float crd_wheel_scale=1.0f;
static size_t crd_binding_count;

typedef struct {
    uintptr_t base;
    unsigned char *bytes;
    size_t size;
} CrdCode;

// Inspect the loaded DLL's ordinary executable code section once, after
// plugins have loaded. No external files, checksum, or version gate.
static bool crd_load_code(HMODULE module,CrdCode *code){
    uintptr_t base=(uintptr_t)module;
    IMAGE_DOS_HEADER dos;
    IMAGE_NT_HEADERS64 nt;
    if(!read_at(base,&dos,sizeof dos)||dos.e_magic!=IMAGE_DOS_SIGNATURE||dos.e_lfanew<=0||
       !read_at(base+(uintptr_t)dos.e_lfanew,&nt,sizeof nt)||nt.Signature!=IMAGE_NT_SIGNATURE||
       nt.OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR64_MAGIC||
       nt.FileHeader.Machine!=IMAGE_FILE_MACHINE_AMD64)return false;
    uintptr_t sections=base+(uintptr_t)dos.e_lfanew+offsetof(IMAGE_NT_HEADERS64,OptionalHeader)+
        nt.FileHeader.SizeOfOptionalHeader;
    for(unsigned i=0;i<nt.FileHeader.NumberOfSections;++i){
        IMAGE_SECTION_HEADER sec;
        if(!read_at(sections+i*sizeof sec,&sec,sizeof sec))return false;
        if(!(sec.Characteristics&IMAGE_SCN_CNT_CODE)||!(sec.Characteristics&IMAGE_SCN_MEM_EXECUTE))continue;
        size_t length=sec.Misc.VirtualSize;
        if(!length||sec.VirtualAddress>=nt.OptionalHeader.SizeOfImage||
           length>nt.OptionalHeader.SizeOfImage-sec.VirtualAddress)continue;
        unsigned char *bytes=malloc(length);
        if(!bytes)return false;
        if(!read_at(base+sec.VirtualAddress,bytes,length)){free(bytes);continue;}
        *code=(CrdCode){base+sec.VirtualAddress,bytes,length};
        return true;
    }
    return false;
}
static bool crd_mapped(HMODULE module,uintptr_t address,size_t length,bool executable){
    MEMORY_BASIC_INFORMATION m;
    if(!address||!length||!VirtualQuery((void*)address,&m,sizeof m)||
       m.AllocationBase!=(void*)module||m.State!=MEM_COMMIT||m.Type!=MEM_IMAGE||
       (m.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;
    size_t offset=address-(uintptr_t)m.BaseAddress;
    if(offset>m.RegionSize||length>m.RegionSize-offset)return false;
    DWORD allowed=executable?(PAGE_EXECUTE|PAGE_EXECUTE_READ|PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY):
        (PAGE_READWRITE|PAGE_WRITECOPY);
    return (m.Protect&allowed)!=0;
}
static uintptr_t crd_reference(const CrdCode *code,HMODULE module,size_t match,
                               size_t disp,size_t next,size_t bytes,bool executable){
    uintptr_t target=crd_rip_target(code->bytes,code->size,code->base,match,disp,next);
    return crd_mapped(module,target,bytes,executable)?target:0;
}
static int crd_keep_replay_panel(DK2ML_Regs *regs,void *user){
    (void)user;
    if(!enabled||!api->IsReplaying())return DK2ML_CALL_ORIGINAL;
    // Return CALL_ORIGINAL to the outer GUI hook chain without hiding the HUD.
    regs->rax=DK2ML_CALL_ORIGINAL;
    return DK2ML_SKIP_ORIGINAL;
}
static void crd_plugins_loaded(const DK2ML_Event *event,void *user){
    (void)event;(void)user;
    if(!camera_116)return;
    HMODULE module=GetModuleHandleW(L"dk2_cinematic_director.dll");
    if(!module)return;
    CrdCode code={0};
    if(!crd_load_code(module,&code)){
        api->Log("TOC CRD: could not read director code; standalone camera unchanged.");
        return;
    }
#define FIND(name) crd_find_unique(code.bytes,code.size,sig_##name,mask_##name)
#define DATA(match,disp,next,size) crd_reference(&code,module,match,disp,next,size,false)
#define CALL(match,disp,next) crd_reference(&code,module,match,disp,next,1,true)
    size_t tracking_camera=FIND(tracking_camera),tracking_input=FIND(tracking_input);
    crd_tracking=crd_agree(DATA(tracking_camera,2,7,1),DATA(tracking_input,2,7,1));

    // Independent signatures: an unrelated change to one path need not
    // disable the other camera modes. Conflicting matches are not used.
    size_t clip=FIND(highlights),regular=FIND(regular_highlight),tracked=FIND(tracked_highlight);
    size_t world=FIND(world_highlight);
    crd_highlight=crd_agree(crd_agree(DATA(clip,2,7,1),DATA(regular,2,7,1)),DATA(world,2,7,1));
    crd_tracked_highlight=crd_agree(DATA(clip,15,20,1),DATA(tracked,2,7,1));
    crd_returning=crd_agree(DATA(clip,24,29,1),DATA(tracked,15,20,1));

    // The native key loop references both ends of the live bindings.
    // Accept a relocated/resized array, not a hardcoded RVA or key layout.
    size_t bindings=FIND(bindings);
    uintptr_t begin=DATA(bindings,3,7,sizeof(int));
    uintptr_t end=crd_rip_target(code.bytes,code.size,code.base,bindings,10,14);
    if(begin&&end>begin&&(end-begin)%sizeof(int)==0&&
       crd_mapped(module,begin,end-begin,false)){
        crd_bindings=begin;crd_binding_count=(end-begin)/sizeof(int);
    }
    size_t toggle=FIND(toggle);
    crd_toggle=DATA(toggle,10,14,sizeof(int));

    // Both native callsites supply the yaw/pitch floats in XMM0/XMM1.
    // Decode their relocated CALL targets; either surviving pattern suffices.
    size_t orbit_mouse=FIND(orbit_mouse),orbit_keys=FIND(orbit_keys);
    uintptr_t orbit=crd_agree(CALL(orbit_mouse,23,27),CALL(orbit_keys,26,30));
    if(orbit)crd_orbit=(CrdOrbitFn)orbit;
    size_t gain=FIND(orbit_gain),math=FIND(orbit_gain_math);
    if(orbit&&gain!=SIZE_MAX&&code.base+gain==orbit&&math!=SIZE_MAX&&math>=gain&&math-gain<256){
        crd_yaw_sensitivity=DATA(gain,10,14,sizeof(int));
        crd_pitch_sensitivity=DATA(gain,20,24,sizeof(int));
        float divisor;
        uintptr_t address=crd_rip_target(code.bytes,code.size,code.base,math,28,32);
        if(read_at(address,&divisor,sizeof divisor)&&isfinite(divisor)&&divisor>0)crd_pitch_divisor=divisor;
        address=crd_rip_target(code.bytes,code.size,code.base,math,50,54);
        if(read_at(address,&divisor,sizeof divisor)&&isfinite(divisor)&&divisor>0)crd_yaw_divisor=divisor;
    }
    // CRD applies exp2(-wheel_steps/divisor); TOC applies pow(.85,steps).
    // Scale the original message rather than bypassing CRD's input queue.
    size_t zoom_math=FIND(zoom_ratio),zoom_call=FIND(zoom_call);
    uintptr_t zoom_helper=CALL(zoom_call,23,27);
    if(zoom_helper&&zoom_math!=SIZE_MAX&&zoom_helper==code.base+zoom_math){
        uintptr_t address=crd_rip_target(code.bytes,code.size,code.base,zoom_math,18,22);
        float divisor;
        if(read_at(address,&divisor,sizeof divisor)&&isfinite(divisor)&&divisor>0)
            crd_wheel_scale=-divisor*log2f(.85f);
    }
    size_t panel=FIND(hide_replay_panel);
    if(panel!=SIZE_MAX){
        uintptr_t callback=code.base+panel;
        uintptr_t name=crd_rip_target(code.bytes,code.size,code.base,panel,45,49);
        char hud[sizeof "HUD_Replay"];
        if(crd_mapped(module,callback,sizeof mask_hide_replay_panel-1,true)&&
           read_at(name,hud,sizeof hud)&&!memcmp(hud,"HUD_Replay",sizeof hud)&&
           (api->CreateSafeHook((void*)callback,crd_keep_replay_panel,NULL,NULL)!=DK2ML_OK||
            api->EnableHook((void*)callback)!=DK2ML_OK))
            api->Log("TOC CRD: replay panel compatibility hook unavailable.");
    }
#undef CALL
#undef DATA
#undef FIND
    free(code.bytes);
    api->Log("TOC CRD: camera contracts tracking=%d highlight=%d tracked=%d return=%d Q/E=%d.",
        crd_tracking!=0,crd_highlight!=0,crd_tracked_highlight!=0,crd_returning!=0,
        crd_tracking&&crd_bindings&&crd_orbit);
    api->Log("TOC CRD: input calibration yaw=%d pitch=%d wheel=%.3f.",
        crd_yaw_sensitivity!=0,crd_pitch_sensitivity!=0,crd_wheel_scale);
}
static bool crd_flag(uintptr_t address){
    unsigned char value=0;
    return address&&read_at(address,&value,1)&&value!=0;
}
static CrdMode crd_mode(void){
    uintptr_t client,map;
    if(!(crd_tracking||crd_highlight||crd_tracked_highlight||crd_returning)||
       !api->IsReplaying()||!context(&client,&map))return CRD_NONE;
    return crd_classify(true,crd_flag(crd_tracking),crd_flag(crd_highlight),
        crd_flag(crd_tracked_highlight),crd_flag(crd_returning));
}
static bool crd_input_ready(void){
    return crd_orbit&&api->IsGameFocused()&&!api->IsGameMenuOpen()&&crd_mode()==CRD_TRACKING;
}
static float crd_gain(uintptr_t address,float divisor){
    int value;
    if(!address||!read_at(address,&value,sizeof value))return 1.0f;
    return (fminf(100,fmaxf(0,(float)value))+25.0f)/divisor;
}
static void crd_apply_orbit(float dyaw,float dpitch){
    if(dyaw!=0||dpitch!=0)
        crd_orbit(dyaw/crd_gain(crd_yaw_sensitivity,crd_yaw_divisor),
                  dpitch/crd_gain(crd_pitch_sensitivity,crd_pitch_divisor));
}
// Relative TOC movement only changes CRD's own preferences. Its camera hook
// stays authoritative and can continue automatically following/framing troops.
static struct {
    float yaw_pending,pitch_pending,yaw_velocity,pitch_velocity;
    float elapsed,duration,delta,applied,speed,initial_speed;
    LARGE_INTEGER frequency,last;
} crd_motion;
static void crd_reset_motion(void){
    memset(&crd_motion,0,sizeof crd_motion);
}
static void crd_drag_by(float dx,float dy){
    if(crd_motion.duration>0){
        crd_motion.yaw_pending+=crd_motion.delta-crd_motion.applied;
        crd_motion.duration=0;
    }
    crd_motion.yaw_pending-=dx*.35f;
    crd_motion.pitch_pending-=dy*.25f;
}
static float crd_eased_delta(float *pending,float *velocity,float dt){
    if(fabsf(*pending)<.001f){
        float tail=*pending;*pending=*velocity=0;return tail;
    }
    float travel=smooth_replay_camera?rts_replay_ease(0,*pending,velocity,dt):rts_ease(0,*pending,dt);
    *pending-=travel;
    return travel;
}
static void crd_step_motion(void){
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    if(!crd_motion.frequency.QuadPart){
        QueryPerformanceFrequency(&crd_motion.frequency);
        crd_motion.last=now;
        return;
    }
    float dt=fminf(.05f,fmaxf(0,(float)((double)(now.QuadPart-crd_motion.last.QuadPart)/crd_motion.frequency.QuadPart)));
    crd_motion.last=now;
    if(!crd_input_ready()||dt<=0)return;
    float dyaw;
    if(crd_motion.duration>0){
        crd_motion.elapsed+=dt;
        float t=fminf(1,crd_motion.elapsed/crd_motion.duration);
        float travel=rts_turn_travel(crd_motion.delta,crd_motion.duration,crd_motion.initial_speed,t,&crd_motion.speed);
        dyaw=travel-crd_motion.applied;crd_motion.applied=travel;
        if(t>=1)crd_motion.duration=0;
    }else dyaw=crd_eased_delta(&crd_motion.yaw_pending,&crd_motion.yaw_velocity,dt);
    float dpitch=crd_eased_delta(&crd_motion.pitch_pending,&crd_motion.pitch_velocity,dt);
    crd_apply_orbit(dyaw,dpitch);
}
static WPARAM crd_scaled_wheel(WPARAM wp){
    float delta=(short)HIWORD(wp)*crd_wheel_scale;
    short scaled=(short)lroundf(fminf(32767,fmaxf(-32768,delta)));
    return MAKEWPARAM(LOWORD(wp),(WORD)scaled);
}
static bool crd_route_orbit(WPARAM key){
    if(!crd_orbit||!crd_bindings||!api->IsGameFocused()||api->IsGameMenuOpen()||
       crd_mode()!=CRD_TRACKING)return false;
    int binding;
    // Do not duplicate CRD's polling of a key it already handles.
    if(crd_toggle&&read_at(crd_toggle,&binding,sizeof binding)&&binding==(int)key)return false;
    for(size_t i=0;i<crd_binding_count;++i){
        if(!read_at(crd_bindings+i*sizeof binding,&binding,sizeof binding)||binding==(int)key)return false;
    }
    float step=key=='Q'?-45.0f:45.0f;
    float remaining=crd_motion.duration>0?crd_motion.delta-crd_motion.applied:crd_motion.yaw_pending;
    float delta=remaining+step;
    bool quick=(GetKeyState(VK_SHIFT)&0x8000)!=0;
    bool extend=crd_motion.duration>0&&crd_motion.delta*step>0;
    float speed=crd_motion.duration>0&&(smooth_replay_camera||crd_motion.speed*delta>0)?crd_motion.speed:0;
    crd_motion.duration=rts_key_turn_duration(delta,speed,smooth_replay_camera,quick,extend);
    crd_motion.delta=delta;crd_motion.applied=crd_motion.elapsed=0;
    crd_motion.speed=crd_motion.initial_speed=speed;
    crd_motion.yaw_pending=crd_motion.yaw_velocity=0;
    return true;
}
#endif
