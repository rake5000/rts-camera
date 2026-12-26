// Native briefing intel tokens are drawn individually in RenderSceneUI,
// after the world-instance batches have already been built.
#ifndef R5K_NATIVE_MARKER_UPRIGHT_H
#define R5K_NATIVE_MARKER_UPRIGHT_H
#include <stdlib.h>

static int marker_template_offset,marker_model_offset,marker_diffuse_offset,marker_transform_offset;
static int marker_camera_offset,marker_view_offset;
static int marker_texture_offset,marker_geometry_offset,marker_element_offset,marker_texture_name_offset;
static uintptr_t marker_texture_manager_slot;
static const void *(*marker_get_texture)(const void *,unsigned);
static bool marker_draw_reported[2];
typedef struct {
    uintptr_t transform;
    float original[12];
} MarkerRestore;

// Match the template first; UI render objects can also be generated or
// cloned without a template, so use the actual texture and mesh size then.
static unsigned marker_object_kind(uintptr_t object){
    uintptr_t source=0;
    char model[129]={0},texture[129]={0};
    if(read_at(object+marker_template_offset,&source,sizeof source)&&source&&
       read_at(source+marker_model_offset,model,128)&&
       read_at(source+marker_diffuse_offset,texture,128)&&upright_native_marker(model,texture))
        return marker_name_is(model,"token_diamond_outline.khm")?2u:1u;
    if(!marker_get_texture||!marker_texture_manager_slot)return 0;
    uintptr_t geometry=0,manager=0;uint32_t elements=0,slot=0;
    if(!read_at(object+marker_geometry_offset,&geometry,sizeof geometry)||!geometry||
       !read_at(geometry+marker_element_offset,&elements,sizeof elements)||
       (elements!=6&&elements!=24)||
       !read_at(object+marker_texture_offset,&slot,sizeof slot)||!slot||
       !read_at(marker_texture_manager_slot,&manager,sizeof manager)||!manager)return 0;
    uintptr_t tex=(uintptr_t)marker_get_texture((const void*)manager,slot);
    char path[513]={0};
    if(!tex||!read_at(tex+marker_texture_name_offset,path,512))return 0;
    if(elements==6&&(marker_name_is(path,"token_reinforcements_enemy.dds")||
                      marker_name_is(path,"token_reinforcements_friendly.dds")))return 1;
    if(elements==24&&marker_name_is(path,"zone_objective.dds"))return 2;
    return 0;
}
static int marker_draw_pre(DK2ML_Regs *regs,void *user){
    (void)user;regs->scratch[0]=0;
    uintptr_t renderer=(uintptr_t)DK2ML_Arg(regs,0),object=(uintptr_t)DK2ML_Arg(regs,1);
    if(!enabled||!keep_icons_upright||(!active&&crd_mode()==CRD_NONE)||!renderer||!object)
        return DK2ML_CALL_ORIGINAL;
    unsigned kind=marker_object_kind(object);
    uintptr_t client,map;
    if(!kind||!context(&client,&map))return DK2ML_CALL_ORIGINAL;
    float view[16],original[12],adjusted[12];
    uintptr_t transform=object+marker_transform_offset;
    if(!read_at(renderer+marker_camera_offset+marker_view_offset,view,sizeof view)||
       !read_at(transform,original,sizeof original))return DK2ML_CALL_ORIGINAL;
    if(!marker_draw_reported[kind-1]){
        marker_draw_reported[kind-1]=true;
        api->Log("TOC: native reinforcement marker direct draw matched (%s).",kind==1?"body":"outline");
    }
    memcpy(adjusted,original,sizeof adjusted);
    if(!upright_marker_matrix(adjusted,view))return DK2ML_CALL_ORIGINAL;
    MarkerRestore *saved=malloc(sizeof *saved);
    if(!saved)return DK2ML_CALL_ORIGINAL;
    saved->transform=transform;memcpy(saved->original,original,sizeof original);
    if(!write_at(transform,adjusted,sizeof adjusted)){free(saved);return DK2ML_CALL_ORIGINAL;}
    regs->scratch[0]=(uintptr_t)saved;
    return DK2ML_CALL_ORIGINAL;
}
static void marker_draw_post(DK2ML_Regs *regs,void *user){
    (void)user;
    // RenderObject has already passed this transform to the native shader.
    // Restore it before returning; entity placement and rotation are intact.
    MarkerRestore *saved=(MarkerRestore *)(uintptr_t)regs->scratch[0];
    if(saved){
        write_at(saved->transform,saved->original,sizeof saved->original);
        free(saved);
    }
    regs->scratch[0]=0;
}
static void install_native_marker_upright(void){
    uintptr_t draw=(uintptr_t)api->ResolveSymbol("?RenderObject@GameRenderer@@AEBAXAEBUsRenderObject@@PEBUsShaderProgram@@@Z");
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
    if(!render_symbol_in_image(draw,true)||
       !render_field_fits(marker_template_offset,sizeof(uintptr_t),object_size)||
       !render_field_fits(marker_model_offset,128,template_size)||
       !render_field_fits(marker_diffuse_offset,128,template_size)||
       !render_field_fits(data,data_size,object_size)||!render_field_fits(matrix,48,data_size)||
       api->GetTypeSize("Matrix3x4")!=48||!render_field_fits(marker_camera_offset,camera_size,renderer_size)||
       !render_field_fits(marker_view_offset,64,camera_size)){
        api->Log("TOC: native reinforcement marker render bindings unavailable.");
        return;
    }
    marker_transform_offset=data+matrix;
    // The texture route is optional; the normal template route is independent.
    marker_texture_manager_slot=(uintptr_t)api->ResolveSymbol("g_textureManager");
    marker_get_texture=(void *)api->ResolveSymbol("?Get@TextureManagerImpl@@UEBAPEBUTexture@@I@Z");
    if(!marker_get_texture)marker_get_texture=(void *)api->ResolveSymbol("TextureManagerImpl::Get");
    marker_texture_offset=api->GetFieldOffset("sRenderObject","texDiffuse");
    marker_geometry_offset=api->GetFieldOffset("sRenderObject","pGeometry");
    marker_element_offset=api->GetFieldOffset("sRenderGeometry","numElements");
    marker_texture_name_offset=api->GetFieldOffset("Texture","fileName");
    if(!render_symbol_in_image((uintptr_t)marker_get_texture,true)||
       !render_symbol_in_image(marker_texture_manager_slot,false)||
       !render_field_fits(marker_texture_offset,4,object_size)||
       !render_field_fits(marker_geometry_offset,sizeof(uintptr_t),object_size)||
       !render_field_fits(marker_element_offset,4,api->GetTypeSize("sRenderGeometry"))||
       !render_field_fits(marker_texture_name_offset,512,api->GetTypeSize("Texture")))
        marker_get_texture=NULL;
    if(api->CreateSafeHook((void*)draw,marker_draw_pre,marker_draw_post,NULL)!=DK2ML_OK||
       api->EnableHook((void*)draw)!=DK2ML_OK){
        api->Log("TOC: native reinforcement marker direct draw hook unavailable.");
        return;
    }
    api->Log("TOC: native reinforcement marker direct draw ready (texture fallback=%d).",marker_get_texture!=NULL);
}
#endif
