// The vanilla reinforcement token and its highlight are KHM meshes.
#ifndef R5K_NATIVE_MARKER_UPRIGHT_H
#define R5K_NATIVE_MARKER_UPRIGHT_H
#include <stdlib.h>

static uintptr_t marker_render_lists;
static int marker_list_stride,marker_list_capacity,marker_list_data,marker_list_count;
static int marker_render_passes[2];
static int marker_template_offset,marker_model_offset,marker_diffuse_offset,marker_transform_offset;
static int marker_camera_offset,marker_view_offset;
typedef struct MarkerRestore {
    struct MarkerRestore *next;
    uintptr_t transform;
    float original[12];
} MarkerRestore;
typedef struct {uintptr_t address;bool marker;} MarkerTemplateCache;

// Classify by original model and texture names rather than any transient
// native texture ID. The highlight mesh is shared by native intel tokens.
static bool marker_template_matches(uintptr_t object,MarkerTemplateCache cache[256]){
    uintptr_t source=0;
    // Native batch lists already own these live sRenderObject pointers.
    // Avoid a system call per visible scene object; only template names and
    // the few matching transforms need checked memory access.
    memcpy(&source,(const void*)(object+marker_template_offset),sizeof source);
    if(!source)return false;
    MarkerTemplateCache *entry=&cache[(source>>4)&255u];
    if(entry->address==source)return entry->marker;
    char model[129]={0},texture[129]={0};
    bool match=read_at(source+marker_model_offset,model,128)&&
        (marker_name_is(model,"token_diamond.khm")||marker_name_is(model,"token_diamond_outline.khm"))&&
        read_at(source+marker_diffuse_offset,texture,128)&&upright_native_marker(model,texture);
    *entry=(MarkerTemplateCache){source,match};
    return match;
}
static void marker_prepare_object(uintptr_t object,const float view[16],
    MarkerTemplateCache cache[256],MarkerRestore **restore){
    if(!object||!marker_template_matches(object,cache))return;
    uintptr_t transform=object+marker_transform_offset;
    float original[12],adjusted[12];
    if(!read_at(transform,original,sizeof original))return;
    memcpy(adjusted,original,sizeof adjusted);
    if(!upright_marker_matrix(adjusted,view))return;
    MarkerRestore *saved=malloc(sizeof *saved);
    if(!saved)return;
    saved->transform=transform;memcpy(saved->original,original,sizeof original);
    if(!write_at(transform,adjusted,sizeof adjusted)){free(saved);return;}
    saved->next=*restore;*restore=saved;
}
static void marker_prepare_pass(uintptr_t list,const float view[16],MarkerTemplateCache cache[256],MarkerRestore **restore){
    int capacity,count;
    uintptr_t data=0;
    if(!read_at(list+marker_list_capacity,&capacity,sizeof capacity)||
       !read_at(list+marker_list_count,&count,sizeof count)||count<=0||count>capacity||
       !read_at(list+marker_list_data,&data,sizeof data)||!data)return;
    // Fetch render-list pointers in blocks rather than one OS read per
    // object. The cache is scoped to the batch: no stale map/template IDs.
    for(int first=0;first<count;){
        uintptr_t objects[128];
        int n=count-first;if(n>128)n=128;
        if(!read_at(data+(size_t)first*sizeof(uintptr_t),objects,(size_t)n*sizeof(uintptr_t)))break;
        for(int i=0;i<n;++i)marker_prepare_object(objects[i],view,cache,restore);
        first+=n;
    }
}
static int marker_batch_pre(DK2ML_Regs *regs,void *user){
    (void)user;regs->scratch[0]=0;
    uintptr_t client,map,renderer=(uintptr_t)DK2ML_Arg(regs,0);
    if(!enabled||!keep_icons_upright||(!active&&crd_mode()==CRD_NONE)||
       !renderer||!marker_render_lists||!context(&client,&map))return DK2ML_CALL_ORIGINAL;
    float view[16];
    if(!read_at(renderer+marker_camera_offset+marker_view_offset,view,sizeof view))return DK2ML_CALL_ORIGINAL;
    MarkerTemplateCache cache[256]={0};
    MarkerRestore *restore=NULL;
    for(unsigned i=0;i<2;++i)marker_prepare_pass(
        marker_render_lists+(size_t)marker_render_passes[i]*marker_list_stride,view,cache,&restore);
    regs->scratch[0]=(uintptr_t)restore;
    return DK2ML_CALL_ORIGINAL;
}
static void marker_batch_post(DK2ML_Regs *regs,void *user){
    (void)user;
    // BuildRenderBatches copies Matrix3x4 into its native instance buffer.
    // Restore the original renderer objects before the next game callback.
    MarkerRestore *saved=(MarkerRestore *)(uintptr_t)regs->scratch[0];
    while(saved){
        MarkerRestore *next=saved->next;
        write_at(saved->transform,saved->original,sizeof saved->original);
        free(saved);saved=next;
    }
    regs->scratch[0]=0;
}
static void install_native_marker_upright(void){
    uintptr_t batch=(uintptr_t)api->ResolveSymbol("?BuildRenderBatches@GameRenderer@@AEAAXXZ");
    marker_render_lists=(uintptr_t)api->ResolveSymbol("g_renderLists");
    const char *list_type="List<sRenderObject const *>";
    uint32_t list_size=api->GetTypeSize(list_type);
    if(!list_size){list_type="List<const sRenderObject *>";list_size=api->GetTypeSize(list_type);}
    marker_list_stride=(int)list_size;
    marker_list_capacity=api->GetFieldOffset(list_type,"m_size");
    marker_list_data=api->GetFieldOffset(list_type,"m_list");
    marker_list_count=api->GetFieldOffset(list_type,"m_elements");
    marker_template_offset=api->GetFieldOffset("sRenderObject","pTemplate");
    marker_model_offset=api->GetFieldOffset("sRenderObject_Template","fileName");
    marker_diffuse_offset=api->GetFieldOffset("sRenderObject_Template","diffuseTex");
    int data=api->GetFieldOffset("sRenderObject","data");
    int matrix=api->GetFieldOffset("sRenderObjectData","tr");
    marker_camera_offset=api->GetFieldOffset("GameRenderer","m_camera");
    marker_view_offset=api->GetFieldOffset("Camera","m_matView");
    uint32_t object_size=api->GetTypeSize("sRenderObject"),template_size=api->GetTypeSize("sRenderObject_Template"),
        data_size=api->GetTypeSize("sRenderObjectData"),renderer_size=api->GetTypeSize("GameRenderer"),
        camera_size=api->GetTypeSize("Camera");
    int64_t solid=-1,blend=-1,count=-1;
    bool passes=api->GetEnumValue&&
        api->GetEnumValue("eRenderPass","SOLID",&solid)==DK2ML_OK&&
        api->GetEnumValue("eRenderPass","BLEND",&blend)==DK2ML_OK&&
        api->GetEnumValue("eRenderPass","NUM_RENDER_PASSES",&count)==DK2ML_OK&&
        solid>=0&&blend>=0&&solid!=blend&&solid<count&&blend<count&&count<=INT32_MAX;
    // The existing camera still works if an optional rendering contract is
    // absent. All fields are PDB-derived; no new build-specific RVAs.
    if(!passes||!render_symbol_in_image(batch,true)||!render_symbol_in_image(marker_render_lists,false)||
       list_size!=24||marker_list_capacity!=0||marker_list_data!=8||marker_list_count!=16||
       !render_field_fits(marker_template_offset,sizeof(uintptr_t),object_size)||
       !render_field_fits(marker_model_offset,128,template_size)||
       !render_field_fits(marker_diffuse_offset,128,template_size)||
       !render_field_fits(data,data_size,object_size)||!render_field_fits(matrix,48,data_size)||
       api->GetTypeSize("Matrix3x4")!=48||!render_field_fits(marker_camera_offset,camera_size,renderer_size)||
       !render_field_fits(marker_view_offset,64,camera_size)){
        marker_render_lists=0;
        api->Log("TOC: native reinforcement marker render bindings unavailable.");
        return;
    }
    marker_render_passes[0]=(int)solid;marker_render_passes[1]=(int)blend;
    marker_transform_offset=data+matrix;
    if(api->CreateSafeHook((void*)batch,marker_batch_pre,marker_batch_post,NULL)!=DK2ML_OK||
       api->EnableHook((void*)batch)!=DK2ML_OK){
        marker_render_lists=0;
        api->Log("TOC: native reinforcement marker hook unavailable.");
        return;
    }
    api->Log("TOC: native reinforcement marker alignment ready.");
}
#endif
