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
static const char sig_after_camera[]="\x4c\x8b\xdc\x55\x41\x57\x49\x8d\xab\x78\xfd\xff\xff\x48\x81\xec\x78\x03\x00\x00\x48\x8b\x05\x00\x00\x00\x00\x48\x33\xc4\x48\x89\x85\xb0\x01\x00\x00\x4c\x8b\xb9\x88\x01\x00\x00\x48\x8b\xd1\x4d\x85\xff";
static const char mask_after_camera[]="xxxxxxxxxxxxxxxxxxxxxxx????xxxxxxxxxxxxxxxxxxxxxxx";
static const char sig_camera_input[]="\x40\x53\x56\x41\x57\x48\x83\xec\x20\x4d\x8b\xf8\x48\x8b\xda\x8b\xf1\x81\xf9\x15\x02\x00\x00\x74\x00\x83\xf9\x1f\x74\x00\x81\xf9\xa3\x02\x00\x00\x75\x00\x66\xc7\x05\x00\x00\x00\x00\x00\x00\x80\x3d\x00\x00\x00\x00\x00";
static const char mask_camera_input[]="xxxxxxxxxxxxxxxxxxxxxxxx?xxxx?xxxxxxx?xxx????xxxx????x";
static const char sig_settings_input[]="\x48\x83\xec\x28\x48\x85\xc9\x0f\x84\x00\x00\x00\x00\x48\x63\x05\x00\x00\x00\x00\x48\x63\x0c\x08\x48\x3b\x0d\x00\x00\x00\x00\x0f\x85\x00\x00\x00\x00\x48\x8b\x05\x00\x00\x00\x00\x48\x83\x38\x00\x0f\x85\x00\x00\x00\x00\x48\x8b\x05\x00\x00\x00\x00\xff\x50\x58";
static const char mask_settings_input[]="xxxxxxxxx????xxx????xxxxxxx????xx????xxx????xxxxxx????xxx????xxx";
static const char sig_selected_operators[]="\x48\x8b\x0d\x00\x00\x00\x00\x48\x8b\x15\x00\x00\x00\x00\x48\x3b\xca\x74\x00\x44\x8b\xc6\xe8\x00\x00\x00\x00\x48\x3b\x05\x00\x00\x00\x00\x0f\x84";
static const char mask_selected_operators[]="xxx????xxx????xxxx?xxxx????xxx????xx";
static const char sig_group_input[]="\x40\x53\x55\x57\x48\x83\xec\x20\x49\x8b\xd8\x48\x8b\xea\x8b\xf9\x81\xf9\x02\x02\x00\x00\x75\x00\x80\x3d\x00\x00\x00\x00\x00\x74\x00\xc6\x05\x00\x00\x00\x00\x00\xb0\x01";
static const char mask_group_input[]="xxxxxxxxxxxxxxxxxxxxxxx?xx????xx?xx????xxx";
static const char sig_group_poll[]="\x48\x89\x5c\x24\x08\x48\x89\x6c\x24\x10\x48\x89\x74\x24\x18\x57\x41\x56\x41\x57\x48\x83\xec\x20\x48\x8b\xd9\x48\x85\xc9\x74\x00\x48\x8b\x05\x00\x00\x00\x00\xff\x90\x28\x01\x00\x00\x85\xc0\x74\x00\x48\x63\x05\x00\x00\x00\x00\x48\x63\x0c\x18";
static const char mask_group_poll[]="xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx?xxx????xxxxxxxxx?xxx????xxxx";
static const char sig_manual_group_camera[]="\x40\x53\x48\x83\xec\x20\x80\x3d\x00\x00\x00\x00\x00\x74\x00\x80\x3d\x00\x00\x00\x00\x00\x75\x00\x48\x8b\x05\x00\x00\x00\x00\x48\x39\x05\x00\x00\x00\x00\x74\x00\x48\x8b\x05\x00\x00\x00\x00\x48\x8b\x18\x48\x85\xdb\x74\x00";
static const char mask_manual_group_camera[]="xxxxxxxx????xx?xx????xx?xxx????xxx????x?xxx????xxxxxxx?";
static uintptr_t crd_tracking,crd_highlight,crd_tracked_highlight,crd_returning;
static uintptr_t crd_selection;
static struct {
    uintptr_t list;
    int head,next,owner,entity_template,role,owner_mask,health,id,origin;
    int64_t ally;
} crd_units;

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
static bool crd_toc_camera(uintptr_t expected_client){
    uintptr_t client,map;
    unsigned char freelook=0;
    return enabled&&active&&context(&client,&map)&&client==owner&&map==map_owner&&
        (!expected_client||client==expected_client)&&
        read_at(client+freelook_offset,&freelook,1)&&!freelook;
}
static int crd_skip_camera_work(DK2ML_Regs *regs,void *user){
    (void)user;
    if(!crd_toc_camera(0)||!api->IsReplaying())return DK2ML_CALL_ORIGINAL;
    regs->rax=0;
    return DK2ML_SKIP_ORIGINAL;
}
static bool crd_install_skip(const CrdCode *code,HMODULE module,size_t match,size_t length){
    if(match==SIZE_MAX)return false;
    uintptr_t target=code->base+match;
    return crd_mapped(module,target,length,true)&&
        api->CreateSafeHook((void*)target,crd_skip_camera_work,NULL,NULL)==DK2ML_OK&&
        api->EnableHook((void*)target)==DK2ML_OK;
}
static void crd_resolve_units(void){
    if(!crd_selection)return;
    crd_units.head=api->GetFieldOffset("LinkedList<Human_Client>","head");
    crd_units.next=api->GetFieldOffset("LinkedList<Human_Client>","next");
    crd_units.owner=api->GetFieldOffset("LinkedList<Human_Client>","owner");
    crd_units.entity_template=api->GetFieldOffset("Entity_Common","m_pTemplate");
    crd_units.role=api->GetFieldOffset("Human_Template","type");
    crd_units.owner_mask=api->GetFieldOffset("Human_Client","m_ownerMask");
    crd_units.health=api->GetFieldOffset("Entity_Common","m_health");
    crd_units.id=api->GetFieldOffset("Entity_Common","m_id");
    crd_units.origin=api->GetFieldOffset("Entity_Common","m_origin");
    if(crd_units.head>=0&&crd_units.next>=0&&crd_units.owner>=0&&
       crd_units.entity_template>=0&&crd_units.role>=0&&crd_units.owner_mask>=0&&
       crd_units.health>=0&&crd_units.id>=0&&crd_units.origin>=0&&
       api->GetEnumValue("eHumanType","HUMAN_GOODGUY",&crd_units.ally)==DK2ML_OK)
        crd_units.list=(uintptr_t)api->ResolveSymbol("Human_Client::typeList");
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
    size_t tracking_camera=FIND(tracking_camera),tracking_input=FIND(tracking_input);
    crd_tracking=crd_agree(DATA(tracking_camera,2,7,1),DATA(tracking_input,2,7,1));

    // Independent signatures: an unrelated change to one path need not
    // disable the other camera modes. Conflicting matches are not used.
    size_t clip=FIND(highlights),regular=FIND(regular_highlight),tracked=FIND(tracked_highlight);
    size_t world=FIND(world_highlight);
    crd_highlight=crd_agree(crd_agree(DATA(clip,2,7,1),DATA(regular,2,7,1)),DATA(world,2,7,1));
    crd_tracked_highlight=crd_agree(DATA(clip,15,20,1),DATA(tracked,2,7,1));
    crd_returning=crd_agree(DATA(clip,24,29,1),DATA(tracked,15,20,1));

    // Read the live vector of tracked operator IDs. An empty vector
    // represents the entire squad. Require both adjacent pointer fields.
    size_t selection=FIND(selected_operators);
    uintptr_t first=DATA(selection,3,7,2*sizeof(uintptr_t));
    uintptr_t end=DATA(selection,10,14,sizeof(uintptr_t));
    if(first&&end==first+sizeof(uintptr_t)&&DATA(selection,30,34,sizeof(uintptr_t))==end)
        crd_selection=first;
    crd_resolve_units();

    bool camera_work=crd_install_skip(&code,module,FIND(after_camera),sizeof mask_after_camera-1);
    bool camera_inputs=crd_install_skip(&code,module,FIND(camera_input),sizeof mask_camera_input-1);
    bool settings_inputs=crd_install_skip(&code,module,FIND(settings_input),sizeof mask_settings_input-1);
    bool group_messages=crd_install_skip(&code,module,FIND(group_input),sizeof mask_group_input-1);
    bool group_keys=crd_install_skip(&code,module,FIND(group_poll),sizeof mask_group_poll-1);
    // Keep highlights available for selected operators. CRD uses this
    // camera-only mode to suppress cinematic zoom in its own manual view.
    bool group_highlights=crd_install_skip(&code,module,FIND(manual_group_camera),sizeof mask_manual_group_camera-1);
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
#undef DATA
#undef FIND
    free(code.bytes);
    api->Log("TOC CRD: replay integration tracking=%d highlights=%d base-camera=%d camera-input=%d settings-hotkeys=%d group-hotkeys=%d group-highlights=%d.",
        crd_tracking&&crd_units.list,crd_highlight!=0,camera_work,camera_inputs,settings_inputs,
        group_messages&&group_keys,group_highlights);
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
// Collect a single ground-plane request from the current CRD selection.
// Raw unit positions avoid applying TOC easing to CRD's eased camera.
static bool crd_pan_target(float *x,float *z){
    if(!crd_units.list||!crd_flag(crd_tracking)||!api->IsReplaying())return false;
    uintptr_t selection[2];
    uint32_t ids[4096];
    if(!read_at(crd_selection,selection,sizeof selection))return false;
    uintptr_t bytes=selection[1]-selection[0];
    if(selection[1]<selection[0]||bytes>sizeof ids||bytes%sizeof ids[0]||
       (bytes&&!read_at(selection[0],ids,bytes)))return false;

    uintptr_t head,node;
    if(!read_at(crd_units.list+crd_units.head,&head,sizeof head)||
       !read_at(crd_units.list+crd_units.next,&node,sizeof node))return false;
    float min_x=INFINITY,min_z=INFINITY,max_x=-INFINITY,max_z=-INFINITY;
    for(unsigned n=0;node&&node!=head&&n<4096;n++){
        uintptr_t human=0,entity_template=0,next=0;
        if(!read_at(node+crd_units.next,&next,sizeof next))return false;
        bool have_human=read_at(node+crd_units.owner,&human,sizeof human)&&human;
        node=next;
        if(!have_human)continue;
        int role;
        uint32_t mask,id;float health,position[3];
        if(!read_at(human+crd_units.entity_template,&entity_template,sizeof entity_template)||!entity_template||
           !read_at(entity_template+crd_units.role,&role,sizeof role)||role!=crd_units.ally||
           !read_at(human+crd_units.owner_mask,&mask,sizeof mask)||!mask||
           !read_at(human+crd_units.health,&health,sizeof health)||!(health>0)||
           !read_at(human+crd_units.id,&id,sizeof id)||!id||
           !read_at(human+crd_units.origin,position,sizeof position)||!isfinite(position[0])||!isfinite(position[2]))continue;
        bool selected=!bytes;
        for(size_t i=0;!selected&&i<bytes/sizeof ids[0];i++)selected=ids[i]==id;
        if(!selected)continue;
        min_x=fminf(min_x,position[0]);max_x=fmaxf(max_x,position[0]);
        min_z=fminf(min_z,position[2]);max_z=fmaxf(max_z,position[2]);
    }
    if((node&&node!=head)||!isfinite(min_x)||!isfinite(min_z))return false;
    *x=.5f*min_x+.5f*max_x;
    *z=.5f*min_z+.5f*max_z;
    return true;
}
#endif
