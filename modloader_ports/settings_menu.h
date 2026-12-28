#ifndef TOC_SETTINGS_MENU_H
#define TOC_SETTINGS_MENU_H

#include "replay_settings_button.h"

#define TOC_SETTINGS_TITLE "Tactical Orbit Camera settings"
static ReplaySettingsButton settings_replay_button;
static bool settings_open, settings_from_replay, settings_input_claimed;
static int settings_window_flags;
static bool (*settings_begin)(const char *,bool *,int);
static void (*settings_end)(void);
static void **settings_imgui_context;
static int settings_io_offset, settings_mouse_offset, settings_keyboard_offset;

static void settings_capture(bool capture) {
    settings_capture_input=capture;
    if(capture!=settings_input_claimed&&api->CaptureGameInput(capture)==DK2ML_OK)
        settings_input_claimed=capture;
}

static void close_settings(void) {
    settings_open=false;
    capture_action=conflict_action=-1;
    settings_capture(false);
}

static void toggle_settings(bool from_replay) {
    if(settings_open&&settings_from_replay==from_replay){
        close_settings();
        return;
    }
    settings_open=true;
    settings_from_replay=from_replay;
    if(panning||rotating)release_drag();
    pan_velocity_x=pan_velocity_z=0;
}

static void open_mission_settings(void *item,float x,float y,void *user) {
    (void)item;(void)x;(void)y;(void)user;
    if(api->IsGameMenuOpen()&&!api->IsReplaying())toggle_settings(false);
}

static void open_replay_settings(void *item,float x,float y,void *user) {
    (void)item;(void)x;(void)y;(void)user;
    if(api->IsReplaying())toggle_settings(true);
}

static void settings_gui_loaded(const DK2ML_Event *event,void *user) {
    (void)event;(void)user;
    replay_settings_reset(&settings_replay_button);
    close_settings();
}

static bool settings_imgui_wants_input(void) {
    const unsigned char *context=*settings_imgui_context;
    if(!context)return false;
    const unsigned char *io=context+settings_io_offset;
    bool mouse,keyboard;
    memcpy(&mouse,io+settings_mouse_offset,sizeof mouse);
    memcpy(&keyboard,io+settings_keyboard_offset,sizeof keyboard);
    return mouse||keyboard;
}

static void settings_frame(const DK2ML_Event *event,void *user) {
    (void)event;(void)user;
    const bool replaying=api->IsReplaying()!=0;
    replay_settings_attach(&settings_replay_button,api,open_replay_settings);
    if(settings_replay_button.attached){
        if(replaying){
            if(!api->GuiIsShown(settings_replay_button.container))
                api->GuiShow(settings_replay_button.container,1);
            RECT bounds;
            HWND window=api->GetGameWindow();
            float half_width=0;
            if(window&&GetClientRect(window,&bounds)&&bounds.bottom>bounds.top)
                half_width=720.0f*(bounds.right-bounds.left)/(bounds.bottom-bounds.top);
            replay_settings_place(&settings_replay_button,api,half_width);
        }else api->GuiShow(settings_replay_button.container,0);
    }
    if(!settings_open)return;
    if(!replay_settings_window_allowed(settings_from_replay,api->IsGameMenuOpen()!=0,replaying)){
        close_settings();
        return;
    }
    if(settings_begin(TOC_SETTINGS_TITLE "###toc_settings",&settings_open,settings_window_flags)){
        draw_camera_settings();
        if(imgui_separator)imgui_separator();
        const CameraButtonSize automatic={0,0};
        if(imgui_camera_button("Reset this tab",&automatic))reset_camera_settings();
        imgui_same_line(0,-1);
        if(imgui_camera_button("Close",&automatic))settings_open=false;
    }else capture_action=conflict_action=-1;
    settings_end();
    if(settings_open)settings_capture(settings_imgui_wants_input()||capturing_key());
    else close_settings();
}

static bool configure_settings_window(void) {
    if(!api->IsGameMenuOpen||!api->IsReplaying||!api->CaptureGameInput||!api->GetEnumValue||
       !imgui_camera_button||!imgui_same_line)return false;
    settings_begin=(void *)api->ResolveSymbol("ImGui::Begin");
    settings_end=(void *)api->ResolveSymbol("ImGui::End");
    settings_imgui_context=api->ResolveSymbol("GImGui");
    settings_io_offset=api->GetFieldOffset("ImGuiContext","IO");
    settings_mouse_offset=api->GetFieldOffset("ImGuiIO","WantCaptureMouse");
    settings_keyboard_offset=api->GetFieldOffset("ImGuiIO","WantCaptureKeyboard");
    if(!settings_begin||!settings_end||!settings_imgui_context||
       settings_io_offset<0||settings_mouse_offset<0||settings_keyboard_offset<0)return false;

    const char *flags[]={"ImGuiWindowFlags_AlwaysAutoResize","ImGuiWindowFlags_NoSavedSettings"};
    for(unsigned i=0;i<sizeof flags/sizeof flags[0];i++){
        int64_t flag;
        if(api->GetEnumValue("ImGuiWindowFlags_",flags[i],&flag)!=DK2ML_OK)return false;
        settings_window_flags|=(int)flag;
    }
    return true;
}

static void register_settings_menu(void) {
    if(!configure_settings_window()||
       api->Subscribe(DK2ML_EVENT_GUI_LOADED,settings_gui_loaded,NULL)!=DK2ML_OK||
       api->Subscribe(DK2ML_EVENT_FRAME,settings_frame,NULL)!=DK2ML_OK){
        api->Log("TOC settings: in-game window unavailable. Use Modloader settings.");
        return;
    }
    const DK2ML_MenuButton button={
        .structSize=sizeof(DK2ML_MenuButton),.tooltip=TOC_SETTINGS_TITLE,
        .icon="data/textures/gui/toc_settings_normal.tga",
        .iconHover="data/textures/gui/toc_settings_hover.tga",
        .onClick=open_mission_settings
    };
    if(!api->AddMenuButton||api->AddMenuButton(&button)!=DK2ML_OK)
        api->Log("TOC settings: mission button unavailable.");

    int64_t event;
    if(api->GuiFind&&api->GuiParent&&api->GuiAddChild&&api->GuiSetCallback&&
       api->GuiShow&&api->GuiIsShown&&
       api->GetEnumValue("GUI::Item::eItemEventType","EVENT_CLICK",&event)==DK2ML_OK){
        settings_replay_button.enabled=true;
        settings_replay_button.click_event=(int)event;
    }else api->Log("TOC settings: replay button unavailable.");
}

#endif
