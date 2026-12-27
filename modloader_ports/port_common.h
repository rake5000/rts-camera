#include "../enemy_autopause/sdk/include/dk2ml.h"
#include "../enemy_autopause/sdk/include/rake_settings_api.h"
#include <wchar.h>
static const DK2ML_API *api;
static wchar_t settings_path[MAX_PATH];
static bool (*imgui_checkbox)(const char *,bool *);
static void (*imgui_text)(const char *,...);
static R5K_SettingsModule shared_settings;

static bool supported_image(void) {
    // Verify the version and layout through the loader so its isolated
    // initialization validator can perform these same checks.
    return api->GetFieldOffset("GameClient", "m_camera") == (camera_113?0x107294:0x107274) &&
        api->GetFieldOffset("GameClient", "m_state") == 0x7e208 &&
        (uintptr_t)api->ResolveSymbol("GameClient::UpdateCamera") == image + native_rva(0x187f70,0x1920e0,0x1924d0,0x187f60,0x1a67e0);
}
static int configure(const DK2ML_API *loader, void (*draw)(void)) {
    api = loader;
    imgui_checkbox=(bool (*)(const char *,bool *))api->ResolveSymbol("ImGui::Checkbox");
    imgui_text=(void (*)(const char *,...))api->ResolveSymbol("ImGui::Text");
    if(!imgui_checkbox||!imgui_text)return 1;
    if (!supported_image()) {
        api->Log("Unsupported executable build");
        return 1;
    }
    const wchar_t *directory = api->GetConfigDir();
    if (directory && directory[0]) {
        if (wcslen(directory) + 13 >= MAX_PATH) return 1;
        swprintf(settings_path, MAX_PATH, L"%lssettings.ini", directory);
    }
    shared_settings=(R5K_SettingsModule){sizeof(R5K_SettingsModule),"Fluid Free Camera",draw};
    return api->PublishInterface("Rake5000.Settings.RTSCamera",R5K_SETTINGS_API_VERSION,&shared_settings)!=DK2ML_OK;
}
static bool hook_named(const char *name, uintptr_t expected_rva,
    DK2ML_PreFn pre, DK2ML_PostFn post) {
    void *target = api->ResolveSymbol(name);
    if (!target || (uintptr_t)target != image + expected_rva) {api->Log("Camera binding failed: %s",name);return false;}
    return api->CreateSafeHook(target, pre, post, NULL) == DK2ML_OK &&
        api->EnableHook(target) == DK2ML_OK;
}
