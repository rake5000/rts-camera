#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "../rts_camera/rts_math.h"
#include "../rts_camera/focus_pan.h"
#include "../rts_camera/contact_framing.h"
#include "upright_icons.h"
#include "mouse_drag_filter.h"

__declspec(dllexport) const char *AUTHOR="Rake5000";
__declspec(dllexport) const char *DESCRIPTION="Configurable camera shortcuts, smooth ground panning, orbit, tilt and zoom.";
static uintptr_t image;
// The 1.13 field layout is also used by 1.14 and 1.15; RVAs are build-specific.
static bool camera_113, camera_114, camera_114b, camera_116;
static uintptr_t native_rva(uintptr_t v112,uintptr_t v113,uintptr_t v114a,uintptr_t v114b,uintptr_t v116){
    return camera_116?v116:camera_114b?v114b:camera_114?v114a:camera_113?v113:v112;
}
#include "port_common.h"
DK2ML_PLUGIN_MANIFEST(3, "Tactical Orbit Camera", "1.0.91-dev", "Rake5000", "", 116);
typedef void (*view_fn)(void*);
typedef void (*projection_fn)(void*,float,float,float,float,float);
static view_fn update_view_matrix;
static projection_fn set_projection;
static uintptr_t camera_offset=0x107274,viewport_offset=0x10755c,freelook_offset=0x10756c;
static uintptr_t fov_offset=168,bounds_offset=116,beauty_offset=248,targets_offset=348;
static int near_plane_offset,far_plane_offset;
// Only the native UpdateCamera invocation owned by TOC is intercepted.
// Post-refreshes and renderer/shadow copies must not feed back into it.
static _Thread_local uintptr_t projection_update_client;
static _Thread_local bool projection_seen;
static _Thread_local float projection_near,projection_far;
static bool active,panning,rotating,swallowed_middle;
static bool swallowed[256];
static bool locked_view;
typedef enum {
    CAMERA_SWITCH_VIEW, CAMERA_TURN_LEFT, CAMERA_TURN_RIGHT,
    CAMERA_PAN_FORWARD, CAMERA_PAN_LEFT, CAMERA_PAN_BACKWARD, CAMERA_PAN_RIGHT,
    CAMERA_RESET_ORIENTATION,
    CAMERA_HOTKEY_COUNT
} CameraHotkey;
static struct CameraBinding {
    const wchar_t *ini_key;
    const char *label, *tooltip;
    int default_key, key, selected_key;
} camera_bindings[CAMERA_HOTKEY_COUNT]={
    [CAMERA_SWITCH_VIEW]={L"ToggleKey","Toggle top-down view","Look straight down to place waypoints precisely. Snaps to the nearest 90-degree step from the starting heading. Press again to return to free view. Default: Caps Lock.",VK_CAPITAL,0,0},
    [CAMERA_TURN_LEFT]={L"TurnLeftKey","Turn left 45 degrees","Default: Q. Hold Shift to turn faster.",'Q',0,0},
    [CAMERA_TURN_RIGHT]={L"TurnRightKey","Turn right 45 degrees","Default: E. Hold Shift to turn faster.",'E',0,0},
    [CAMERA_PAN_FORWARD]={L"PanForwardKey","Pan forward","Default: W. Hold Shift for precision panning.",'W',0,0},
    [CAMERA_PAN_LEFT]={L"PanLeftKey","Pan left","Default: A. Hold Shift for precision panning.",'A',0,0},
    [CAMERA_PAN_BACKWARD]={L"PanBackwardKey","Pan backward","Default: S. Hold Shift for precision panning.",'S',0,0},
    [CAMERA_PAN_RIGHT]={L"PanRightKey","Pan right","Default: D. Hold Shift for precision panning.",'D',0,0},
    [CAMERA_RESET_ORIENTATION]={L"ResetOrientationKey","Reset orientation key","Default: Home. Choose the modifier separately.",VK_HOME,0,0},
};
enum { RESET_MOD_SHIFT=1, RESET_MOD_CTRL=2, RESET_MOD_ALT=4 };
static const char *const reset_modifier_choices[]={
    "None","Shift","Ctrl","Ctrl+Shift","Alt","Alt+Shift","Ctrl+Alt","Ctrl+Alt+Shift"
};
static int reset_modifier=RESET_MOD_ALT;
static uintptr_t owner,map_owner,editor_slot;
static float saved_yaw,saved_pitch;
static const float locked_pitch=-90.0f;
static float stock_min_height;
enum { FREE_ZOOM_MIN_DEFAULT=0, FREE_ZOOM_MAX_DEFAULT=180, FREE_ZOOM_MAX_MINIMUM=3 };
enum { MIN_HEIGHT_DEFAULT=2, PIVOT_HEIGHT_DEFAULT=2, HIGHEST_ANGLE_LIMIT=-25, HIGHEST_ANGLE_DEFAULT=HIGHEST_ANGLE_LIMIT };
static int min_camera_height=MIN_HEIGHT_DEFAULT;
static float orbit_pivot_height=PIVOT_HEIGHT_DEFAULT;
static int highest_look_angle=HIGHEST_ANGLE_DEFAULT;
static int free_zoom_min=FREE_ZOOM_MIN_DEFAULT,free_zoom_max=FREE_ZOOM_MAX_DEFAULT;
static bool (*imgui_zoom_slider)(const char *,int,void *,const void *,const void *,const char *,int);
static int64_t imgui_zoom_int_type,imgui_zoom_float_type=-1;
typedef struct {float x,y;} CameraButtonSize;
static bool (*imgui_camera_button)(const char *,const CameraButtonSize *);
static const char camera_reset_label[]="Reset Settings";
static HWND hooked_window;
static WNDPROC original_proc;
static POINT last_pointer;
static MouseDragFilter drag_filter;
static bool smooth_replay_camera=true,drag_settling;
// Session only. Capture the next complete scene after the player opts in.
static bool fog_diagnostics,capture_render_stages;
static float drag_settle_elapsed;
static float anchor_x,anchor_z,yaw,target_yaw,zoom,target_zoom,drag_ground[2];
static float pitch,tilt_offset,initial_yaw,initial_tilt_offset,camera_fov;
static float pan_velocity_x,pan_velocity_z;
static float replay_zoom_velocity,replay_yaw_velocity,replay_pitch_velocity;
static float tracking_velocity_x,tracking_velocity_z;
static float applied_near,applied_far;
static bool applied_projection;
static bool contact_pan,contact_framing;
static float contact_from_zoom,contact_to_zoom,contact_pitch;
static float contact_from_x,contact_from_z,contact_to_x,contact_to_z,contact_elapsed;
static bool precision_pan,resetting_tilt,returning_to_free;
static float turn_elapsed,turn_duration,turn_start_yaw,turn_start_pitch;
static float turn_delta,turn_remaining,turn_speed,turn_initial_speed;

// The absolute range and zoom-linked pitch curve remain unchanged.
static void normalize_free_zoom_limits(bool minimum_changed){
    free_zoom_min=(int)rts_clamp_zoom((float)free_zoom_min);
    free_zoom_max=(int)fmaxf(FREE_ZOOM_MAX_MINIMUM,rts_clamp_zoom((float)free_zoom_max));
    if(free_zoom_min>free_zoom_max){
        if(minimum_changed)free_zoom_max=free_zoom_min;
        else free_zoom_min=free_zoom_max;
    }
}
static float clamp_camera_zoom(float distance){
    return fminf((float)free_zoom_max,fmaxf((float)free_zoom_min,distance));
}
static void enforce_zoom_limits(void){
    target_zoom=clamp_camera_zoom(target_zoom);
    float bounded=clamp_camera_zoom(zoom);
    if(bounded!=zoom){
        zoom=bounded;
        replay_zoom_velocity=0;
    }
}
static void start_turn(float delta,float duration,bool reset_tilt,float incoming_speed){
    returning_to_free=false;
    turn_start_yaw=yaw;
    turn_start_pitch=pitch;
    turn_elapsed=0;
    turn_duration=duration;
    turn_delta=turn_remaining=delta;
    turn_speed=turn_initial_speed=incoming_speed;
    resetting_tilt=reset_tilt;
}
static LARGE_INTEGER frequency,last_counter;


static void log_text(int level,const char *s){(void)level;api->Log("%s",s);}
static bool read_at(uintptr_t p,void*out,SIZE_T n){SIZE_T got=0;return p&&ReadProcessMemory(GetCurrentProcess(),(void*)p,out,n,&got)&&got==n;}
static bool write_at(uintptr_t p,const void*data,SIZE_T n){SIZE_T got=0;return WriteProcessMemory(GetCurrentProcess(),(void*)p,data,n,&got)&&got==n;}
static bool outside_editor(void){
    uintptr_t editor=0;
    return read_at(editor_slot,&editor,sizeof editor)&&editor==0;
}
static bool context(uintptr_t *client,uintptr_t *map){
    uint32_t phase=0;
    return outside_editor()&&read_at(image+(native_rva(0xff0ea8,0x105d3f0,0x105d400,0x1039c60,0x110ede0)),client,8)&&
        read_at(*client+0x7e208,&phase,4)&&phase==8&&
        read_at(*client+0x28,map,8)&&*map;
}
#include "crd_compat.h"
static bool input_allowed(HWND window){
    uintptr_t client,map,gui=0,manager=0,list=0,top=0,base=0;
    uintptr_t stack_offset=camera_113?0x70:0x68;
    int captures=0;DWORD pid=0;
    if(GetForegroundWindow()!=window||!GetWindowThreadProcessId(window,&pid)||pid!=GetCurrentProcessId()||
        !context(&client,&map)||(camera_113&&api->IsGameMenuOpen())||
        !read_at(image+(native_rva(0xfe71a8,0x10315c8,0x10315d8,0x100de38,0x10e2fa8)),&gui,8)||
        !read_at(image+(native_rva(0xfe7180,0x1030930,0x1030940,0x100d1a0,0x10e2300)),&manager,8)||
        !read_at(manager+stack_offset+16,&captures,4)||captures<0||captures>99)return false;
    if(captures&&(!read_at(manager+stack_offset+8,&list,8)||!read_at(list+(captures-1)*8,&top,8)||
        !read_at(gui+(camera_113?0xf8:0xf0),&base,8)||top!=base))return false;
    return true;
}
static bool smooth_replay_active(void){
    return smooth_replay_camera&&api&&api->IsReplaying&&api->IsReplaying();
}
static void reset_replay_velocity(void){
    replay_zoom_velocity=replay_yaw_velocity=replay_pitch_velocity=0;
    tracking_velocity_x=tracking_velocity_z=0;
}
static void release_drag(void){
    panning=rotating=false;drag_settling=false;
    if(GetCapture()==hooked_window)ReleaseCapture();
}
static void suspend_camera(void){
    active=false;
    applied_projection=false;
    if(panning||rotating)release_drag();
    drag_settling=false;
    reset_replay_velocity();
    contact_pan=false;
    turn_duration=0;
    swallowed_middle=false;
    memset(swallowed,0,sizeof swallowed);
}
static bool activate(HWND window){
    uintptr_t client,map;
    if(!input_allowed(window)||!context(&client,&map))return false;
    if(active&&client==owner&&map==map_owner)return true;
    uintptr_t camera=client+camera_offset;
    float view[16],native_fov;unsigned char existing_free=0;
    struct {
        float impulse[3],position[3],actual_position[3],angles[3];
    } stock_pose;
    if(!read_at(client+freelook_offset,&existing_free,1)||existing_free||
        !read_at(camera,&stock_pose,sizeof(stock_pose)))return false;
    if(!read_at(camera+0x30,view,sizeof(view))||
       !read_at(camera+fov_offset,&native_fov,4)||
       !isfinite(native_fov)||native_fov<=1||native_fov>=170)return false;
    float *eye=stock_pose.actual_position;
    const float relative_eye[3]={eye[0],eye[1]-orbit_pivot_height,eye[2]};
    if(!rts_adopt_pose(relative_eye,view+8,stock_pose.angles[1],&anchor_x,&anchor_z,&yaw,&zoom,&pitch)&&
       !rts_adopt_pose(eye,view+8,stock_pose.angles[1],&anchor_x,&anchor_z,&yaw,&zoom,&pitch))return false;
    float stock_max_height;
    if(!read_at(camera+112,&stock_min_height,4)||!read_at(camera+bounds_offset+16,&stock_max_height,4)||
       !isfinite(stock_min_height)||!isfinite(stock_max_height)||stock_max_height<stock_min_height)return false;
    locked_view=false;
    applied_projection=false;
    reset_replay_velocity();
    camera_fov=native_fov;target_zoom=zoom;target_yaw=yaw;
    enforce_zoom_limits();
    tilt_offset=pitch-rts_pitch(zoom);initial_tilt_offset=tilt_offset;
    pan_velocity_x=pan_velocity_z=0;
    contact_pan=false;
    precision_pan=false;
    turn_duration=0;
    initial_yaw=yaw;
    owner=client;map_owner=map;active=true;
    QueryPerformanceFrequency(&frequency);QueryPerformanceCounter(&last_counter);
    log_text(3,"Tactical Orbit Camera: active; zoom-linked tilt and ground-plane panning.");
    return true;
}
static float camera_max_zoom(void){
    return (float)free_zoom_max;
}
static void toggle_view_angle(void){
    // Both views orbit the existing ground anchor. Native camera input never
    // resumes between the two views, so it cannot change the handoff pose.
    locked_view=!locked_view;
    float heading,desired_pitch;
    if(locked_view){
        saved_yaw=yaw;
        saved_pitch=pitch;
        heading=rts_wrap(initial_yaw+90.0f*roundf(rts_wrap(yaw-initial_yaw)/90.0f));
        desired_pitch=locked_pitch;
    }else{
        heading=saved_yaw;
        desired_pitch=saved_pitch;
    }
    // Stop pending wheel and replay motion at the current distance.
    target_zoom=zoom;
    replay_zoom_velocity=0;
    target_yaw=heading;
    tilt_offset=desired_pitch-rts_pitch(zoom);
    release_drag();
    contact_pan=false;
    pan_velocity_x=pan_velocity_z=0;
    start_turn(rts_wrap(heading-yaw),smooth_replay_active()?1.5f:0.35f,true,0);
    returning_to_free=!locked_view;
}
static void camera_eye(float eye[3]){
    rts_raised_pose(anchor_x,anchor_z,yaw,zoom,pitch,orbit_pivot_height,(float)min_camera_height,eye);
}
static bool ground_at(HWND window,float x,float y,float hit[2]){
    RECT r;if(!GetClientRect(window,&r))return false;
    return rts_ground_hit_with_height(anchor_x,anchor_z,yaw,zoom,pitch,camera_fov,
        r.right-r.left,r.bottom-r.top,x,y,orbit_pivot_height,(float)min_camera_height,pitch>-25.0f,hit);
}
// Optional main-thread interface for the native enemy-contact mod. No hooks or
// game memory writes occur here; camera_update owns the normal camera pose.
__declspec(dllexport) bool DK2RTSCamera_PanToContact(float x,float z){
    if(!isfinite(x)||!isfinite(z)||!hooked_window||!activate(hooked_window))return false;
    release_drag();pan_velocity_x=pan_velocity_z=0;
    contact_from_x=anchor_x;contact_from_z=anchor_z;
    contact_to_x=x;contact_to_z=z;contact_elapsed=0;contact_pan=true;contact_framing=false;
    return true;
}
/* Optional 114-B/116 interface. Keep the legacy export and smoothing intact.
 * The current rendered perspective supplies the actual viewport scale.
 * Contact framing is a single synchronized pan/zoom, not continuous tracking. */
__declspec(dllexport) bool DK2RTSCamera_FrameContactMode(float ex,float ey,float ez,
        float sx,float sy,float sz,bool allow_zoom,int mode){
    if(mode<FRAME_MINIMUM||mode>FRAME_ENEMY_FOCUSED)return false;
    FramePoint enemy={ex,ey,ez},spotter={sx,sy,sz};
    if(!(camera_114b||camera_116)||!frame_finite(enemy)||!frame_finite(spotter)||
       !hooked_window||!activate(hooked_window))return false;
    /* Do not interrupt an explicit manual camera gesture or angle transition. */
    if(panning||rotating||drag_settling||turn_duration>0||
       (locked_view&&fabsf(pitch-locked_pitch)>.01f)){
        return true;
    }
    uintptr_t camera=owner+camera_offset;
    float view[16],projection[16],eye[3];
    if(!read_at(camera+48,view,sizeof view)||!read_at(camera+180,projection,sizeof projection))return false;
    float max_zoom=camera_max_zoom();
    FrameCamera c;
    if(!isfinite(max_zoom)||!isfinite(zoom)||
       !frame_from_view(view,projection,.1,fmax(0,max_zoom-zoom),&c))return false;
    camera_eye(eye);
    if(fabs(c.eye.x-eye[0])>.05||fabs(c.eye.y-eye[1])>.05||fabs(c.eye.z-eye[2])>.05)return false;
    FrameResult r;
    if(!frame_contact_mode(&c,enemy,spotter,allow_zoom,mode,&r))return false;
    if(fabs(r.dx)+fabs(r.dz)+r.extra<.00001){return true;}
    float x=(float)(anchor_x+r.dx),z=(float)(anchor_z+r.dz),distance=(float)(zoom+r.extra);
    if(!isfinite(x)||!isfinite(z)||!isfinite(distance))return false;
    release_drag();pan_velocity_x=pan_velocity_z=0;reset_replay_velocity();
    contact_from_x=anchor_x;contact_from_z=anchor_z;contact_from_zoom=zoom;
    contact_to_x=x;contact_to_z=z;contact_to_zoom=fminf(distance,max_zoom);contact_pitch=pitch;
    target_zoom=zoom;target_yaw=yaw;
    if(!locked_view)tilt_offset=pitch-rts_pitch(zoom);
    contact_elapsed=0;contact_pan=true;contact_framing=true;
    return true;
}
/* Preserve the exact old ABI and behavior for existing Gameplay Tweaks. */
__declspec(dllexport) bool DK2RTSCamera_FrameContact(float ex,float ey,float ez,
        float sx,float sy,float sz,bool allow_zoom){
    return DK2RTSCamera_FrameContactMode(ex,ey,ez,sx,sy,sz,allow_zoom,FRAME_MINIMUM);
}
static void cancel_contact_framing(void){
    if(contact_pan&&contact_framing){contact_pan=false;contact_framing=false;}
}
static bool camera_key_matches(CameraHotkey action, WPARAM key){
    int bound=camera_bindings[action].key;
    return bound>0&&key==(WPARAM)bound;
}
static bool reset_shortcut_matches(WPARAM key,bool shift,bool ctrl,bool alt){
    int modifiers=(shift?RESET_MOD_SHIFT:0)|(ctrl?RESET_MOD_CTRL:0)|(alt?RESET_MOD_ALT:0);
    return modifiers==reset_modifier&&camera_key_matches(CAMERA_RESET_ORIENTATION,key);
}
static bool pan_key(WPARAM key){
    return camera_key_matches(CAMERA_PAN_FORWARD,key)||camera_key_matches(CAMERA_PAN_LEFT,key)||
        camera_key_matches(CAMERA_PAN_BACKWARD,key)||camera_key_matches(CAMERA_PAN_RIGHT,key);
}
#include "window_bridge.h"

static LRESULT rts_proc(HWND window,UINT message,WPARAM wp,LPARAM lp){
    WNDPROC forward=original_proc;
    bool key_down=message==WM_KEYDOWN||message==WM_SYSKEYDOWN;
    bool key_up=message==WM_KEYUP||message==WM_SYSKEYUP;
    if(key_up&&wp<256&&swallowed[wp]){swallowed[wp]=false;return 0;}
    if(key_down&&wp<256&&swallowed[wp])return 0;
    if(message==WM_MBUTTONUP&&swallowed_middle){
        bool settle=panning;swallowed_middle=false;release_drag();
        drag_settling=settle;drag_settle_elapsed=0;return 0;
    }
    if(key_up&&(wp==VK_MENU||wp==VK_LMENU||wp==VK_RMENU)&&rotating)release_drag();
    if(message==WM_KILLFOCUS||message==WM_CANCELMODE){release_drag();pan_velocity_x=pan_velocity_z=0;swallowed_middle=false;memset(swallowed,0,sizeof(swallowed));}
    bool alt=(GetKeyState(VK_MENU)&0x8000)!=0,control=(GetKeyState(VK_CONTROL)&0x8000)!=0;
    if(input_allowed(window)){
        bool shift=(GetKeyState(VK_SHIFT)&0x8000)!=0;
        if(key_down&&camera_key_matches(CAMERA_SWITCH_VIEW,wp)&&
           !(lp&((LPARAM)1<<30))&&!alt&&!control&&!shift&&
           activate(window)){
            toggle_view_angle();
            swallowed[wp]=true;
            return 0;
        }
        if(message==WM_MOUSEWHEEL&&!control&&activate(window)){
            cancel_contact_framing();
            drag_settling=false;
            float steps=(short)HIWORD(wp)/(float)WHEEL_DELTA;
            float requested=rts_wheel_zoom(target_zoom,steps);
            target_zoom=clamp_camera_zoom(requested);
            return 0;
        }
        if((message==WM_MBUTTONDOWN||message==WM_MBUTTONDBLCLK)&&!control&&activate(window)){
            cancel_contact_framing();
            release_drag();
            pan_velocity_x=pan_velocity_z=0;
            if(alt&&!locked_view){
                rotating=true;swallowed_middle=true;
                last_pointer.x=(short)LOWORD(lp);last_pointer.y=(short)HIWORD(lp);
                SetCapture(window);return 0;
            }
            if(ground_at(window,(short)LOWORD(lp),(short)HIWORD(lp),drag_ground)){
                last_pointer.x=(short)LOWORD(lp);last_pointer.y=(short)HIWORD(lp);
                drag_filter=(MouseDragFilter){.x=(float)last_pointer.x,.y=(float)last_pointer.y};
                panning=true;swallowed_middle=true;SetCapture(window);return 0;
            }
        }
        if(message==WM_MOUSEMOVE&&(panning||rotating)){
            int x=(short)LOWORD(lp),y=(short)HIWORD(lp);
            if(panning&&alt&&!locked_view){panning=false;rotating=true;drag_settling=false;}
            if(rotating){
                turn_duration=0;
                rts_drag_target(&target_yaw,&tilt_offset,zoom,(float)(x-last_pointer.x),(float)(y-last_pointer.y),(float)highest_look_angle);
            }
            last_pointer.x=x;last_pointer.y=y;return 0;
        }
        if(!locked_view&&key_down&&reset_shortcut_matches(wp,shift,control,alt)&&activate(window)){
            cancel_contact_framing();
            release_drag();pan_velocity_x=pan_velocity_z=0;
            target_yaw=initial_yaw;tilt_offset=initial_tilt_offset;
            start_turn(rts_wrap(target_yaw-yaw),smooth_replay_active()?2.0f:1.0f,true,0);
            swallowed[wp]=true;return 0;
        }
        bool turn_left=camera_key_matches(CAMERA_TURN_LEFT,wp);
        if(!locked_view&&key_down&&(turn_left||camera_key_matches(CAMERA_TURN_RIGHT,wp))&&!alt&&!control&&
            !(lp&((LPARAM)1<<30))&&activate(window)){
            cancel_contact_framing();
            drag_settling=false;
            float step=turn_left?-45.0f:45.0f;
            float remaining=turn_duration>0?turn_remaining:rts_wrap(target_yaw-yaw);
            float delta=remaining+step;
            bool replay=smooth_replay_active();
            float incoming_speed=turn_duration>0&&(replay||turn_speed*delta>0)?turn_speed:0;
            bool extend=turn_duration>0&&!resetting_tilt&&turn_delta*step>0;
            float duration=rts_key_turn_duration(delta,incoming_speed,replay,shift,extend);
            target_yaw=rts_wrap(yaw+delta);
            start_turn(delta,duration,turn_duration>0&&resetting_tilt,incoming_speed);
            swallowed[wp]=true;return 0;
        }
        if(key_down&&wp<256&&pan_key(wp)&&!control&&activate(window)){
            swallowed[wp]=true;return 0;
        }
    }else if(panning||rotating)release_drag();
    LRESULT result=CallWindowProcW(forward,window,message,wp,lp);
    if(message==WM_NCDESTROY){
        release_drag();active=false;
        hooked_window=NULL;original_proc=NULL;
    }
    return result;
}
static bool down(int key){return (GetAsyncKeyState(key)&0x8000)!=0;}
static bool camera_key_held(CameraHotkey action){
    int key=camera_bindings[action].key;
    return key>0&&down(key);
}
static void put_pose(uintptr_t camera){
    float eye[3],angles[3]={pitch,yaw,0},zero[3]={0};unsigned char off=0;
    uint64_t no_targets=0;camera_eye(eye);
    write_at(camera,zero,sizeof(zero));write_at(camera+0xc,eye,sizeof(eye));
    write_at(camera+0x18,eye,sizeof(eye));write_at(camera+0x24,angles,sizeof(angles));
    write_at(camera+beauty_offset,&off,1);write_at(camera+targets_offset,&no_targets,8);
}
static bool camera_prepare(void *object){
    uintptr_t client=(uintptr_t)object,current,map;
    if(!active||!context(&current,&map)||current!=owner||map!=map_owner||client!=owner){
        contact_pan=false;
        if(active)suspend_camera();
        return false;
    }
    LARGE_INTEGER now;QueryPerformanceCounter(&now);
    float elapsed=frequency.QuadPart?fminf(0.05f,fmaxf(0,(float)((double)(now.QuadPart-last_counter.QuadPart)/frequency.QuadPart))):0;
    last_counter=now;
    const bool replay=smooth_replay_active();
    enforce_zoom_limits();
    if(!replay)reset_replay_velocity();
    if(input_allowed(hooked_window)){
        bool pan_forward=camera_key_held(CAMERA_PAN_FORWARD);
        bool pan_left=camera_key_held(CAMERA_PAN_LEFT);
        bool pan_backward=camera_key_held(CAMERA_PAN_BACKWARD);
        bool pan_right=camera_key_held(CAMERA_PAN_RIGHT);
        bool keyboard_pan=pan_forward||pan_left||pan_backward||pan_right;
        if(keyboard_pan)drag_settling=false;
        bool manual_pan=panning||drag_settling||keyboard_pan;
        if(manual_pan||rotating)contact_pan=false;
        float track_x,track_z;
        if(!manual_pan&&!contact_pan&&crd_pan_target(&track_x,&track_z)){
            anchor_x=replay?rts_replay_ease(anchor_x,track_x,&tracking_velocity_x,elapsed):
                rts_ease(anchor_x,track_x,elapsed);
            anchor_z=replay?rts_replay_ease(anchor_z,track_z,&tracking_velocity_z,elapsed):
                rts_ease(anchor_z,track_z,elapsed);
        }else tracking_velocity_x=tracking_velocity_z=0;
        if(rotating&&!down(VK_MENU))release_drag();
        if(!panning&&!down(VK_CONTROL)){
            float forward=(float)(pan_forward-pan_backward);
            float right=(float)(pan_right-pan_left);
            if(forward!=0||right!=0)precision_pan=down(VK_SHIFT);
            float speed=1.25f*fmaxf(8,fminf(80,zoom*0.5f));
            float target_x=0,target_z=0;
            rts_pan(&target_x,&target_z,yaw,forward,right,speed*(precision_pan?0.4f:1.0f));
            float response=replay?3.5f:(precision_pan?10.0f:22.0f);
            if(replay){target_x*=0.55f;target_z*=0.55f;}
            anchor_x+=rts_pan_step_rate(&pan_velocity_x,target_x,elapsed,response);
            anchor_z+=rts_pan_step_rate(&pan_velocity_z,target_z,elapsed,response);
        }else pan_velocity_x=pan_velocity_z=0;
        zoom=replay?rts_replay_ease(zoom,target_zoom,&replay_zoom_velocity,elapsed):rts_ease(zoom,target_zoom,elapsed);
        enforce_zoom_limits();
        float target_pitch=locked_view?locked_pitch:rts_clamp_pitch(rts_pitch(zoom)+tilt_offset,(float)highest_look_angle);
        if(turn_duration>0&&returning_to_free){
            target_pitch=saved_pitch;
            tilt_offset=saved_pitch-rts_pitch(zoom);
        }
        if(turn_duration>0){
            turn_elapsed+=elapsed;
            float t=fminf(turn_elapsed/turn_duration,1.0f);
            float blend=t*t*t*(t*(6*t-15)+10);
            float travel=rts_turn_travel(turn_delta,turn_duration,turn_initial_speed,t,&turn_speed);
            turn_remaining=turn_delta-travel;
            yaw=rts_wrap(turn_start_yaw+travel);
            replay_yaw_velocity=0;
            if(resetting_tilt){
                replay_pitch_velocity=0;
                pitch=turn_start_pitch+(target_pitch-turn_start_pitch)*blend;
            }else pitch=replay?rts_replay_ease(pitch,target_pitch,&replay_pitch_velocity,elapsed):
                rts_ease(pitch,target_pitch,elapsed);
            if(t>=1)turn_duration=0;
        }else if(replay){
            yaw=rts_replay_ease_yaw(yaw,target_yaw,&replay_yaw_velocity,elapsed);
            pitch=rts_replay_ease(pitch,target_pitch,&replay_pitch_velocity,elapsed);
        }else{
            yaw=rts_ease_yaw(yaw,target_yaw,elapsed);
            pitch=rts_ease(pitch,target_pitch,elapsed);
        }
        if(panning||drag_settling){
            RECT area;float x=(float)last_pointer.x,y=(float)last_pointer.y;
            if(GetClientRect(hooked_window,&area)){
                mouse_drag_step(&drag_filter,x,y,(float)(area.bottom-area.top),elapsed,replay);
                if(drag_settling){
                    drag_settle_elapsed+=elapsed;
                    if(drag_settle_elapsed>=(replay?2.0f:.10f)||hypotf(x-drag_filter.x,y-drag_filter.y)<.10f){
                        drag_filter=(MouseDragFilter){.x=x,.y=y};drag_settling=false;
                    }
                }
                x=drag_filter.x;y=drag_filter.y;
            }
            float hit[2];if(ground_at(hooked_window,x,y,hit)){
                anchor_x+=drag_ground[0]-hit[0];anchor_z+=drag_ground[1]-hit[1];
            }
        }
        if(contact_pan){
            contact_elapsed+=elapsed;
            float duration=replay?1.5f:0.45f;
            anchor_x=focus_pan_position(contact_from_x,contact_to_x,contact_elapsed,duration);
            anchor_z=focus_pan_position(contact_from_z,contact_to_z,contact_elapsed,duration);
            if(contact_framing){
                zoom=focus_pan_position(contact_from_zoom,contact_to_zoom,contact_elapsed,duration);
                target_zoom=zoom;pitch=contact_pitch;
                // The ordinary zoom-linked pitch offset must not undo the
                // fixed-orientation framing during or after the transition.
                if(!locked_view)tilt_offset=pitch-rts_pitch(zoom);
            }
            if(contact_elapsed>=duration){contact_pan=false;contact_framing=false;}
        }
    }else {contact_pan=false;release_drag();turn_duration=0;pan_velocity_x=pan_velocity_z=0;reset_replay_velocity();target_yaw=yaw;target_zoom=zoom;}
    uintptr_t camera=client+camera_offset;
    enforce_zoom_limits();
    // Replay easing, contact framing and saved views can bypass the drag target.
    pitch=rts_clamp_pitch(pitch,(float)highest_look_angle);
    if(locked_view&&turn_duration==0)pitch=locked_pitch;
    put_pose(camera);return true;
}
static bool adapt_projection(uintptr_t camera,float fov,float *near_plane,float *far_plane){
    float bounds[6],eye[3];
    bool have_bounds=read_at(camera+bounds_offset,bounds,sizeof bounds);
    camera_eye(eye);
    float close_height=have_bounds&&isfinite(bounds[1])&&bounds[1]>0?
        bounds[1]:stock_min_height;
    return rts_adaptive_clip(eye,pitch,fov,close_height,
        have_bounds?bounds:NULL,near_plane,far_plane);
}
static int projection_pre(DK2ML_Regs *regs,void *user){
    (void)user;
    if(!projection_update_client||!active||!regs->stack||
        DK2ML_Arg(regs,0)!=projection_update_client+camera_offset)return DK2ML_CALL_ORIGINAL;
    float n=DK2ML_ArgFloat(regs,4),f=DK2ML_ArgFloat(regs,5);
    // Use the authoritative final TOC pose/FOV, even if the native camera
    // collision has temporarily moved its eye during UpdateCamera.
    if(adapt_projection(projection_update_client+camera_offset,camera_fov,&n,&f)){
        DK2ML_SetArgFloat(regs,4,n);DK2ML_SetArgFloat(regs,5,f);
        projection_near=n;projection_far=f;projection_seen=true;
    }
    return DK2ML_CALL_ORIGINAL;
}
static void camera_finish(uintptr_t client,bool from_update){
    uintptr_t camera=client+camera_offset;
    put_pose(camera);
    update_view_matrix((void*)camera);
    int width=0,height=0;
    float n,f;
    if(!read_at(client+viewport_offset+8,&width,sizeof width)||
        !read_at(client+viewport_offset+12,&height,sizeof height)||width<=0||height<=0)return;
    if(from_update&&projection_seen){
        n=projection_near;f=projection_far;
    }else{
        // Fallback for an inlined/missed native call and locked render-entry
        // refresh. Correct a reversed range before checking the ordering.
        if(!from_update&&applied_projection){
            n=applied_near;f=applied_far;
        }else if(!read_at(camera+near_plane_offset,&n,sizeof n)||
                 !read_at(camera+far_plane_offset,&f,sizeof f))return;
        if(!adapt_projection(camera,camera_fov,&n,&f))return;
    }
    set_projection((void*)camera,(float)width,(float)height,camera_fov,n,f);
    applied_near=n;applied_far=f;applied_projection=true;
}

#include "render_camera.h"
#include "fog_coverage.h"
#include "ao_trace.h"

static int window_pre(DK2ML_Regs *regs, void *user) {
    (void)user;
    if (forwarding_window ||
        (HWND)(uintptr_t)DK2ML_Arg(regs, 0) != hooked_window) return DK2ML_CALL_ORIGINAL;
    if(!outside_editor()){
        suspend_camera();
        return DK2ML_CALL_ORIGINAL;
    }
    current_message = (UINT)DK2ML_Arg(regs, 1);
    current_wp = (WPARAM)DK2ML_Arg(regs, 2);
    current_lp = (LPARAM)DK2ML_Arg(regs, 3);
    window_forwarded = false;
    LRESULT result = rts_proc(hooked_window, current_message, current_wp, current_lp);
    if (window_forwarded) return DK2ML_CALL_ORIGINAL;
    regs->rax = (uint64_t)result;
    return DK2ML_SKIP_ORIGINAL;
}
static bool install_window_bridge(void) {
    native_window_proc = (WNDPROC)api->ResolveSymbol("WndProc");
    if (!native_window_proc || ((camera_114||camera_116) && (uintptr_t)native_window_proc!=image+(camera_116?0x26cea0:camera_114b?0x241270:0x24e2b0))) return false;
    original_proc = bridge_forward;
    return api->CreateSafeHook((void *)native_window_proc, window_pre, NULL, NULL) == DK2ML_OK &&
        api->EnableHook((void *)native_window_proc) == DK2ML_OK;
}

static int camera_pre(DK2ML_Regs *regs, void *user) {
    (void)user;
    regs->scratch[0] = camera_prepare((void *)(uintptr_t)DK2ML_Arg(regs, 0));
    regs->scratch[1] = DK2ML_Arg(regs, 0);
    projection_update_client=regs->scratch[0]?(uintptr_t)regs->scratch[1]:0;
    projection_seen=false;
    return DK2ML_CALL_ORIGINAL;
}
static void camera_post(DK2ML_Regs *regs, void *user) {
    (void)user;
    projection_update_client=0;
    // Post-hooks unwind in reverse creation order. Publish TOC's pose
    // after any director callback the compatibility layer did not recognize.
    if(regs->scratch[0]&&crd_toc_camera((uintptr_t)regs->scratch[1]))
        camera_finish((uintptr_t)regs->scratch[1],true);
    projection_seen=false;
}
// The scene copies the tactical camera at render entry. Refresh locked
// views and replay views where CRD may have just restored its home camera.
static bool owns_locked_camera(uintptr_t client){
    uintptr_t current,map;
    return active&&locked_view&&client==owner&&
        context(&current,&map)&&current==client&&map==map_owner;
}
static int locked_render_pre(DK2ML_Regs *regs, void *user){
    (void)user;
    uintptr_t client=(uintptr_t)DK2ML_Arg(regs,0);
    if(owns_locked_camera(client)||
            ((crd_tracking||crd_highlight)&&api->IsReplaying()&&crd_toc_camera(client)))
        camera_finish(client,false);
    return DK2ML_CALL_ORIGINAL;
}
static void frame(const DK2ML_Event *event, void *user) {
    (void)event; (void)user;
    hooked_window = (HWND)api->GetGameWindow();
    if(!outside_editor())suspend_camera();
}
static _Thread_local bool inside_letter_batch;
static int render_origin_offset, render_quad_offset, render_dirty_offset;

typedef struct { float foot[3]; bool valid; } StatusRenderContext;
static _Thread_local StatusRenderContext status_render;
static bool fixed_ring_size;
static void ring_size_changed(const DK2ML_Option *option,void *user) {
    (void)option;(void)user;
    if(settings_path[0])WritePrivateProfileStringW(L"Camera",L"FixedSelectionRingSize",
        fixed_ring_size?L"1":L"0",settings_path);
}
static unsigned ring_texture_kind(uintptr_t object) {
    uintptr_t renderer=0;uint32_t texture=0,ids[3]={0},endpoint=0;
    if(!read_at(object+8,&texture,sizeof(texture))||!texture)return 0;
    if(read_at(image+(native_rva(0xff0e98,0x105d3e0,0x105d3f0,0x1039c50,0x110edd0)),&renderer,sizeof(renderer))&&
        read_at(renderer+(native_rva(0x840,0x888,0x88c,0x88c,0x88c)),ids,sizeof(ids))&&fixed_ring_texture(texture,ids[0],ids[1],ids[2]))return 1;
    // m_selectionTexture[0] is unselected; [1]/[2] selected/highlight.
    // BatchSelectionCircles picks [0] for the ordinary unselected-human pass.
    // MergeActionWaypointFile's defaults/path resource: ignore_path.dds.
    if(read_at(image+(native_rva(0x1378d48,0x1067418,0x1067438,0x1044a08,0x1118e18)),&endpoint,sizeof(endpoint))&&
        matching_endpoint_texture(texture,endpoint))return 2;
    return 0;
}
static int status_batch_pre(DK2ML_Regs *regs,void *user) {
    (void)user;
    memcpy(regs->scratch,&status_render,sizeof(status_render));
    status_render.valid=active&&read_at(
        (uintptr_t)DK2ML_Arg(regs,0)+0x6c,status_render.foot,sizeof(status_render.foot));
    return DK2ML_CALL_ORIGINAL;
}
static void status_batch_post(DK2ML_Regs *regs,void *user) {
    (void)user;memcpy(&status_render,regs->scratch,sizeof(status_render));
}
static void prepare_trooper_status(DK2ML_Regs *regs,uintptr_t object) {
    // Only the native five-entry trooper status row. Cover/LOS directional
    // batches in this same function have separate call sites.
    if(!status_render.valid||!regs->stack||
        (uintptr_t)regs->stack[0]!=image+(native_rva(0x16a862,0x176db7,0x176ee7,0x16a2d6,0x18540c)))return;
    float size[2],origin[3],adjusted[2];
    if(read_at(object+68,size,sizeof(size))&&upright_status_layout(
        status_render.foot,active?yaw:0.0f,(unsigned)regs->r15,
        (unsigned)((camera_113&&!camera_114b)?regs->rdi:regs->rsi),
        size[0],size[1],origin,adjusted)) {
        write_at(object+render_origin_offset,origin,sizeof(origin));
        write_at(object+68,adjusted,sizeof(adjusted));
    }
    if(active) {
        float angle=yaw*0.017453292519943295f;
        float basis[6]={cosf(angle),0,-sinf(angle),sinf(angle),0,cosf(angle)};
        write_at(object+36,basis,sizeof(basis));
    }
}
static void replay_smoothing_changed(const DK2ML_Option *option,void *user){
    (void)option;(void)user;
    if(api&&api->IsReplaying&&api->IsReplaying()){
        release_drag();
        reset_replay_velocity();
        pan_velocity_x=pan_velocity_z=0;
        // Changing profiles must not jump along a partially completed contact pan.
        contact_pan=contact_framing=false;
    }
    if(settings_path[0])WritePrivateProfileStringW(L"Camera",L"SmoothReplayCamera",smooth_replay_camera?L"1":L"0",settings_path);
}
static void free_zoom_changed(const DK2ML_Option *option,void *user){
    (void)option;
    normalize_free_zoom_limits(user==&free_zoom_min);
    if(active){
        cancel_contact_framing();
        enforce_zoom_limits();
        replay_zoom_velocity=0;
    }
    if(settings_path[0]){
        wchar_t value[12];
        swprintf(value,12,L"%d",free_zoom_min);
        WritePrivateProfileStringW(L"Camera",L"FreeZoomMin",value,settings_path);
        swprintf(value,12,L"%d",free_zoom_max);
        WritePrivateProfileStringW(L"Camera",L"FreeZoomMax",value,settings_path);
    }
}
static void normalize_view_limits(void){
    min_camera_height=(int)fminf(5,fmaxf(0,(float)min_camera_height));
    orbit_pivot_height=roundf(fminf(2.5f,fmaxf(0,orbit_pivot_height))*10.0f)*0.1f;
    highest_look_angle=(int)rts_clamp_pitch((float)highest_look_angle,HIGHEST_ANGLE_LIMIT);
}
static void view_limits_changed(const DK2ML_Option *option,void *user){
    (void)option;(void)user;
    normalize_view_limits();
    cancel_contact_framing();
    release_drag();
    drag_settling=false;
    replay_pitch_velocity=0;
    if(settings_path[0]){
        wchar_t value[12];
        swprintf(value,12,L"%d",min_camera_height);
        WritePrivateProfileStringW(L"Camera",L"MinimumCameraHeight",value,settings_path);
        swprintf(value,12,L"%d",(int)lroundf(orbit_pivot_height*10.0f));
        WritePrivateProfileStringW(L"Camera",L"OrbitPivotHeightDecimeters",value,settings_path);
        swprintf(value,12,L"%d",highest_look_angle);
        WritePrivateProfileStringW(L"Camera",L"HighestLookAngle",value,settings_path);
    }
}
static const char height_label[]="Minimum camera height";
static const char pivot_label[]="Orbit pivot height";
static const char angle_label[]="Highest look angle";
static bool register_free_zoom(void){
    free_zoom_min=(int)GetPrivateProfileIntW(L"Camera",L"FreeZoomMin",FREE_ZOOM_MIN_DEFAULT,settings_path);
    free_zoom_max=(int)GetPrivateProfileIntW(L"Camera",L"FreeZoomMax",FREE_ZOOM_MAX_DEFAULT,settings_path);
    normalize_free_zoom_limits(true);
    min_camera_height=(int)GetPrivateProfileIntW(L"Camera",L"MinimumCameraHeight",MIN_HEIGHT_DEFAULT,settings_path);
    int pivot_decimeters=(int)GetPrivateProfileIntW(L"Camera",L"OrbitPivotHeightDecimeters",-1,settings_path);
    orbit_pivot_height=pivot_decimeters<0?
        (float)(int)GetPrivateProfileIntW(L"Camera",L"OrbitPivotHeight",PIVOT_HEIGHT_DEFAULT,settings_path):
        (float)pivot_decimeters*0.1f;
    highest_look_angle=(int)GetPrivateProfileIntW(L"Camera",L"HighestLookAngle",HIGHEST_ANGLE_DEFAULT,settings_path);
    normalize_view_limits();
    // Same SliderScalar ABI and enum lookup as Gameplay Tweaks. Modloader
    // options still work if the optional shared-menu binding is unavailable.
    imgui_camera_button=(void *)api->ResolveSymbol("ImGui::Button");
    imgui_zoom_slider=NULL;
    if(api->GetEnumValue&&api->GetEnumValue("ImGuiDataType_","ImGuiDataType_S32",&imgui_zoom_int_type)==DK2ML_OK)
        imgui_zoom_slider=(void *)api->ResolveSymbol("ImGui::SliderScalar");
    imgui_zoom_float_type=-1;
    int64_t float_type;
    if(imgui_zoom_slider&&api->GetEnumValue("ImGuiDataType_","ImGuiDataType_Float",&float_type)==DK2ML_OK)
        imgui_zoom_float_type=float_type;
    DK2ML_Option option={0};
    option.structSize=sizeof option;
    option.type=DK2ML_OPTION_INT;
    option.label="Minimum zoom distance";
    option.tooltip="Closest distance in both free and top-down views. Extreme values may clip the scene.";
    option.value=&free_zoom_min;
    option.min=RTS_MIN_DISTANCE;option.max=RTS_MAX_DISTANCE;option.format="%d m";
    option.onChange=free_zoom_changed;option.user=&free_zoom_min;
    if(api->AddOption(&option)!=DK2ML_OK)return false;
    option.label="Maximum zoom distance";
    option.tooltip="Farthest distance in both views, including Pause on Contact. Extreme values may clip the scene.";
    option.value=&free_zoom_max;option.user=&free_zoom_max;option.min=FREE_ZOOM_MAX_MINIMUM;
    if(api->AddOption(&option)!=DK2ML_OK)return false;
    option.label=height_label;
    option.tooltip="How close the camera can get to ground level. Default: 2 m. Set to 0 m to allow ground-level views.";
    option.value=&min_camera_height;option.min=0;option.max=5;option.format="%d m";
    option.onChange=view_limits_changed;option.user=NULL;
    if(api->AddOption(&option)!=DK2ML_OK)return false;
    option.label=pivot_label;
    option.tooltip="Height of the point the camera rotates around. 0 m is the map floor. Default: 2 m.";
    option.value=&orbit_pivot_height;option.type=DK2ML_OPTION_FLOAT;option.max=2.5f;option.format="%.1f m";
    if(api->AddOption(&option)!=DK2ML_OK)return false;
    option.label=angle_label;option.type=DK2ML_OPTION_INT;
    option.tooltip="Limit the shallowest camera angle. The default is -25 degrees. Choose -90 degrees for a straight-down view.";
    option.value=&highest_look_angle;option.min=-90;option.max=HIGHEST_ANGLE_LIMIT;option.format="%+d deg";
    return api->AddOption(&option)==DK2ML_OK;
}
static void reset_camera_settings(void);
static void draw_camera_settings(void) {
    if(imgui_zoom_slider){
        const int low=(int)RTS_MIN_DISTANCE,max_low=FREE_ZOOM_MAX_MINIMUM,high=(int)RTS_MAX_DISTANCE;
        if(imgui_zoom_slider("Minimum zoom distance",(int)imgui_zoom_int_type,&free_zoom_min,&low,&high,"%d m",0))
            free_zoom_changed(NULL,&free_zoom_min);
        if(imgui_zoom_slider("Maximum zoom distance",(int)imgui_zoom_int_type,&free_zoom_max,&max_low,&high,"%d m",0))
            free_zoom_changed(NULL,&free_zoom_max);
        const int ground=0,height_max=5,down=-90,up=HIGHEST_ANGLE_LIMIT;
        if(imgui_zoom_slider(height_label,(int)imgui_zoom_int_type,&min_camera_height,&ground,&height_max,"%d m",0))
            view_limits_changed(NULL,NULL);
        const float pivot_min=0.0f,pivot_max=2.5f;
        if(imgui_zoom_float_type>=0&&imgui_zoom_slider(pivot_label,(int)imgui_zoom_float_type,&orbit_pivot_height,&pivot_min,&pivot_max,"%.1f m",0))
            view_limits_changed(NULL,NULL);
        if(imgui_zoom_slider(angle_label,(int)imgui_zoom_int_type,&highest_look_angle,&down,&up,"%+d deg",0))
            view_limits_changed(NULL,NULL);
        imgui_text("0 degrees is level with the ground.");
    }else imgui_text("Zoom: %d-%d m (adjust in Modloader).",free_zoom_min,free_zoom_max);
    imgui_checkbox("Capture fog diagnostics",&fog_diagnostics);
    imgui_checkbox("Capture render stages (local BMPs)",&capture_render_stages);
    if(imgui_checkbox("Smooth replay camera",&smooth_replay_camera))replay_smoothing_changed(NULL,NULL);
    if(imgui_checkbox("Fixed world-size selection ring",&fixed_ring_size))ring_size_changed(NULL,NULL);
    const CameraButtonSize automatic_size={0,0};
    if(imgui_camera_button&&imgui_camera_button(camera_reset_label,&automatic_size))
        reset_camera_settings();
}
static int letter_batch_pre(DK2ML_Regs *regs, void *user) {
    (void)user;
    regs->scratch[0] = inside_letter_batch;
    unsigned code = (unsigned)DK2ML_Arg(regs, 0);
    inside_letter_batch = active && upright_gocode(code);
    return DK2ML_CALL_ORIGINAL;
}
static void letter_batch_post(DK2ML_Regs *regs, void *user) {
    (void)user;
    inside_letter_batch = regs->scratch[0] != 0;
}
static int letter_quad_pre(DK2ML_Regs *regs, void *user) {
    (void)user;
    regs->scratch[0] = 0;
    regs->scratch[2] = 0;
    unsigned char dirty = 0;
    uintptr_t object = (uintptr_t)DK2ML_Arg(regs, 0);
    unsigned ring_kind=fixed_ring_size&&active?ring_texture_kind(object):0;
    if(ring_kind) {
        regs->scratch[0]=object;regs->scratch[2]=ring_kind;
        unsigned char needs_update=1;write_at(object+render_dirty_offset,&needs_update,1);
        return DK2ML_CALL_ORIGINAL;
    }
    prepare_trooper_status(regs,object);
    bool action_glyph = regs->stack && upright_action_glyph((uintptr_t)regs->stack[0] - image, camera_116?CAMERA_BUILD_116:camera_114b?CAMERA_BUILD_114_B:camera_114?CAMERA_BUILD_114_A:camera_113?113:112);
    if (active && (inside_letter_batch || action_glyph) &&
        read_at(object + render_dirty_offset, &dirty, sizeof(dirty)) && dirty) {
        regs->scratch[0] = object;
        float heading = yaw;
        memcpy(&regs->scratch[1], &heading, sizeof(heading));
    }
    return DK2ML_CALL_ORIGINAL;
}
static void letter_quad_post(DK2ML_Regs *regs, void *user) {
    (void)user;
    if (!regs->scratch[0]) return;
    uintptr_t object = (uintptr_t)regs->scratch[0];
    float anchor[3], heading;
    unsigned char quad[96];
    memcpy(&heading, &regs->scratch[1], sizeof(heading));
    if (!read_at(object + render_origin_offset, anchor, sizeof(anchor)) ||
        !read_at(object + render_quad_offset, quad, sizeof(quad))) return;
    if(regs->scratch[2]) {
        bool corrected=fixed_world_ring(quad,anchor,WORLD_SELECTION_DIAMETER);
        if(corrected&&regs->scratch[2]==2&&active) {
            for(unsigned i=0;i<4;++i) {
                float position[3];memcpy(position,quad+i*24,sizeof(position));
                upright_position(position,anchor,yaw);memcpy(quad+i*24,position,sizeof(position));
            }
        }
        if(corrected)write_at(object+render_quad_offset,quad,sizeof(quad));
        return;
    }
    // Render2D::Quad holds four 24-byte vertices. Change positions only.
    // Native UVs, colors, origin, size, hit tests and waypoint data are retained.
    for (unsigned i = 0; i < 4; ++i) {
        float position[3];
        memcpy(position, quad + i * 24, sizeof(position));
        upright_position(position, anchor, heading);
        memcpy(quad + i * 24, position, sizeof(position));
    }
    write_at(object + render_quad_offset, quad, sizeof(quad));
}
// Deploy_Update estimates map-slot GUI scale with the projected X coordinate
// of (1,0,0), compared to the origin. Under camera yaw this becomes zero or
// negative. Substitute a unit camera-right vector for that one scale probe.
// Native ResizeDeploySlot_Recursive then sizes visual children and hit areas.
static _Thread_local float deployment_scale_probe[3];
static int deployment_scale_pre(DK2ML_Regs *regs, void *user) {
    (void)user;
    if (!active || !regs->stack ||
        (uintptr_t)regs->stack[0] != image + (native_rva(0x11eed2,0x1265c4,0x126b66,0x11dc5b,0x132e84))) return DK2ML_CALL_ORIGINAL;
    upright_scale_probe(yaw, deployment_scale_probe);
    DK2ML_SetArg(regs, camera_116 ? 1 : 2, (uintptr_t)deployment_scale_probe);
    return DK2ML_CALL_ORIGINAL;
}
static bool install_upright_icons(void) {
    render_origin_offset = api->GetFieldOffset("RenderObject2D", "origin");
    render_quad_offset = api->GetFieldOffset("RenderObject2D", "quad");
    render_dirty_offset = api->GetFieldOffset("RenderObject2D", "bNeedsUpdate");
    if (api->GetFieldOffset("GameRenderer","m_selectionTexture") != (int)native_rva(0x840,0x888,0x88c,0x88c,0x88c) ||
        render_origin_offset != 24 || render_quad_offset != 92 || render_dirty_offset != 16 ||
        api->GetTypeSize("Render2D::Quad") != 96) return false;
    fixed_ring_size=GetPrivateProfileIntW(L"Camera",L"FixedSelectionRingSize",0,settings_path)!=0;
    DK2ML_Option ring={0};
    ring.structSize=sizeof ring;
    ring.type=DK2ML_OPTION_BOOL;
    ring.label="Fixed world-size selection ring";
    ring.tooltip="Keep selected, unselected and highlighted trooper rings and neutral path endpoints at the same fixed ground diameter.";
    ring.value=&fixed_ring_size;
    ring.onChange=ring_size_changed;
    if(api->AddOption(&ring)!=DK2ML_OK)return false;
    // 116 checks the direct glyph call bytes in verify_native_image instead.
    if (!camera_116 && (uintptr_t)api->ResolveSymbol("RenderPaths_BatchActionWaypoints") !=
        image+native_rva(0x16d9e0,0x178510,0x178640,0x16d130,0x188370)) {
        api->Log("Camera binding failed: RenderPaths_BatchActionWaypoints");return false;
    }
    return hook_named(camera_116 ? "Math::ProjectToScreen" : "GameGUI::ConvertMapToGUICoords",
                   native_rva(0x0fb3a0,0x1091c0,0x1096f0,0xfae70,0x25b1b0), deployment_scale_pre, NULL) &&
        hook_named("BatchLOSBlockerAndCoverAndROE", native_rva(0x1699c0,0x176150,0x176280,0x169590,0x184650), status_batch_pre, status_batch_post) &&
        hook_named("BatchGoCodeIcon", native_rva(0x16d6b0,0x178240,0x178370,0x16cdc0,0x188060), letter_batch_pre, letter_batch_post) &&
        hook_named("RenderObject2D::UpdateRenderData", native_rva(0x1acc30,0x1b9770,0x1b9e50,0x1aed80,0x1d0640), letter_quad_pre, letter_quad_post);
}
static bool register_replay_smoothing(void){
    smooth_replay_camera=GetPrivateProfileIntW(L"Camera",L"SmoothReplayCamera",1,settings_path)!=0;
    DK2ML_Option replay={0};
    replay.structSize=sizeof replay;
    replay.type=DK2ML_OPTION_BOOL;
    replay.label="Smooth replay camera";
    replay.tooltip="Use slower, smoother camera movement during replays. Disable to use normal gameplay camera responsiveness.";
    replay.value=&smooth_replay_camera;
    replay.onChange=replay_smoothing_changed;
    return api->AddOption(&replay)==DK2ML_OK;
}
static bool valid_camera_key(int key){
    // Zero retains the existing INI convention for disabling a binding.
    return key==0||(key>=VK_BACK&&key<256&&key!=VK_SHIFT&&key!=VK_CONTROL&&key!=VK_MENU&&
        (key<VK_LSHIFT||key>VK_RMENU));
}
static void save_camera_shortcut(const wchar_t *ini_key,int key){
    if(settings_path[0]){
        wchar_t value[12];
        swprintf(value,12,L"%d",key);
        WritePrivateProfileStringW(L"Camera",ini_key,value,settings_path);
    }
}
static void reset_modifier_changed(const DK2ML_Option *option,void *user){
    (void)option;(void)user;
    save_camera_shortcut(L"ResetOrientationModifier",reset_modifier);
}
static void camera_key_changed(const DK2ML_Option *option,void *user){
    (void)option;
    struct CameraBinding *binding=user;
    int key=binding->selected_key;
    if(!valid_camera_key(key)){
        binding->selected_key=binding->key;
        return;
    }
    for(int i=0;i<CAMERA_HOTKEY_COUNT;++i){
        if(key&&binding!=&camera_bindings[i]&&key==camera_bindings[i].key){
            binding->selected_key=binding->key;
            return;
        }
    }
    binding->key=key;
    save_camera_shortcut(binding->ini_key,key);
}
static bool register_camera_keys(void){
    DK2ML_Option option={0};
    option.structSize=sizeof option;
    option.type=DK2ML_OPTION_HEADER;
    option.label="Camera hotkeys";
    if(api->AddOption(&option)!=DK2ML_OK)return false;

    option.type=DK2ML_OPTION_KEY;
    option.onChange=camera_key_changed;
    for(int i=0;i<CAMERA_HOTKEY_COUNT;++i){
        struct CameraBinding *binding=&camera_bindings[i];
        int key=binding->default_key;
        if(settings_path[0])key=(int)GetPrivateProfileIntW(L"Camera",binding->ini_key,key,settings_path);
        binding->key=binding->selected_key=valid_camera_key(key)?key:binding->default_key;
        option.label=binding->label;
        option.tooltip=binding->tooltip;
        option.value=&binding->selected_key;
        option.user=binding;
        if(api->AddOption(&option)!=DK2ML_OK)return false;
    }
    const int choice_count=sizeof reset_modifier_choices/sizeof reset_modifier_choices[0];
    if(settings_path[0]){
        unsigned saved=GetPrivateProfileIntW(L"Camera",L"ResetOrientationModifier",RESET_MOD_ALT,settings_path);
        reset_modifier=saved<(unsigned)choice_count?(int)saved:RESET_MOD_ALT;
    }
    DK2ML_Option modifier={0};
    modifier.structSize=sizeof modifier;
    modifier.type=DK2ML_OPTION_CHOICE;
    modifier.label="Reset orientation modifier";
    modifier.tooltip="Choose which modifiers must be held with the reset key. Default: Alt.";
    modifier.value=&reset_modifier;
    modifier.choices=reset_modifier_choices;
    modifier.choiceCount=choice_count;
    modifier.onChange=reset_modifier_changed;
    return api->AddOption(&modifier)==DK2ML_OK;
}
static void reset_camera_settings(void){
    for(int i=0;i<CAMERA_HOTKEY_COUNT;++i){
        struct CameraBinding *binding=&camera_bindings[i];
        binding->selected_key=binding->key=binding->default_key;
        save_camera_shortcut(binding->ini_key,binding->key);
    }
    reset_modifier=RESET_MOD_ALT;
    reset_modifier_changed(NULL,NULL);

    free_zoom_min=FREE_ZOOM_MIN_DEFAULT;
    free_zoom_max=FREE_ZOOM_MAX_DEFAULT;
    free_zoom_changed(NULL,&free_zoom_min);
    min_camera_height=MIN_HEIGHT_DEFAULT;
    orbit_pivot_height=PIVOT_HEIGHT_DEFAULT;
    highest_look_angle=HIGHEST_ANGLE_DEFAULT;
    view_limits_changed(NULL,NULL);
    fog_diagnostics=false;capture_render_stages=false;
    smooth_replay_camera=true;
    replay_smoothing_changed(NULL,NULL);
    fixed_ring_size=false;
    ring_size_changed(NULL,NULL);
}
static void reset_camera_options(const DK2ML_Option *option,void *user){
    (void)option;(void)user;
    reset_camera_settings();
}
static bool register_fog_diagnostics(void){
    DK2ML_Option option={0};
    option.structSize=sizeof option;
    option.type=DK2ML_OPTION_BOOL;
    option.label="Capture fog diagnostics";
    option.tooltip="Log camera, grid and fog checks for the next TOC scene in dk2ml.log. Turns itself off after capture.";
    option.value=&fog_diagnostics;
    if(api->AddOption(&option)!=DK2ML_OK)return false;
    option.label="Capture render stages (local BMPs)";
    option.tooltip="Save up to 8 local images from one game frame beside TOC settings.ini. Can pause rendering briefly. Includes fog diagnostics and switches off automatically.";
    option.value=&capture_render_stages;
    return api->AddOption(&option)==DK2ML_OK;
}
static bool register_camera_reset(void){
    DK2ML_Option option={0};
    option.structSize=sizeof option;
    option.type=DK2ML_OPTION_BUTTON;
    option.label=camera_reset_label;
    option.tooltip="Restore all Tactical Orbit Camera settings, including hotkeys, to their defaults.";
    option.onChange=reset_camera_options;
    return api->AddOption(&option)==DK2ML_OK;
}
// The validator maps the game EXE into its own process. Obtain the actual
// allocation base before selecting an RVA table, not by subtracting an assumed RVA.
static bool mapped_native_identity(const DK2ML_API *loader,uintptr_t symbol,unsigned version){
    MEMORY_BASIC_INFORMATION mapping={0};
    if(!VirtualQuery((const void*)symbol,&mapping,sizeof mapping)||mapping.Type!=MEM_IMAGE){
        loader->Log("Camera guard failed: mapped game symbol");return false;
    }
    image=(uintptr_t)mapping.AllocationBase;
    HMODULE game=GetModuleHandleW(L"DoorKickers2.exe");
    if(game&&(uintptr_t)game!=image){loader->Log("Camera guard failed: mapped game identity");return false;}
    IMAGE_DOS_HEADER dos;
    IMAGE_NT_HEADERS64 nt;
    if(!read_at(image,&dos,sizeof dos)||dos.e_magic!=IMAGE_DOS_SIGNATURE||dos.e_lfanew<=0||dos.e_lfanew>4096||
       !read_at(image+(uintptr_t)dos.e_lfanew,&nt,sizeof nt)||nt.Signature!=IMAGE_NT_SIGNATURE||
       nt.FileHeader.Machine!=IMAGE_FILE_MACHINE_AMD64||nt.OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR64_MAGIC){
        loader->Log("Camera guard failed: mapped PE header");return false;
    }
    unsigned variant=camera_native_variant(nt.FileHeader.TimeDateStamp,nt.OptionalHeader.SizeOfImage);
    if(!variant||((variant==CAMERA_BUILD_116)!=(version==116))){loader->Log("Camera guard failed: unrecognized %u PE timestamp=%x size=%x",version,
        (unsigned)nt.FileHeader.TimeDateStamp,(unsigned)nt.OptionalHeader.SizeOfImage);return false;}
    camera_114b=variant==CAMERA_BUILD_114_B;
    return true;
}
// Require exact native contract bytes in the selected mapped EXE.
static bool verify_native_image(const DK2ML_API *loader){
    { uintptr_t actual=(uintptr_t)((uintptr_t)loader->ResolveSymbol("g_pRenderer")); if(actual!=(uintptr_t)(image+(camera_116?0x110edd0:camera_114b?0x1039c50:0x105d3f0))){loader->Log("Camera guard failed: g_pRenderer actual=%llx expected=%llx",(unsigned long long)actual,(unsigned long long)(image+(camera_116?0x110edd0:camera_114b?0x1039c50:0x105d3f0)));return false;} }
    { uintptr_t actual=(uintptr_t)((uintptr_t)loader->ResolveSymbol("g_pGameClient")); if(actual!=(uintptr_t)(image+(camera_116?0x110ede0:camera_114b?0x1039c60:0x105d400))){loader->Log("Camera guard failed: g_pGameClient actual=%llx expected=%llx",(unsigned long long)actual,(unsigned long long)(image+(camera_116?0x110ede0:camera_114b?0x1039c60:0x105d400)));return false;} }
    { uintptr_t actual=(uintptr_t)((uintptr_t)loader->ResolveSymbol("g_pGameGUI")); if(actual!=(uintptr_t)(image+(camera_116?0x10e2fa8:camera_114b?0x100de38:0x10315d8))){loader->Log("Camera guard failed: g_pGameGUI actual=%llx expected=%llx",(unsigned long long)actual,(unsigned long long)(image+(camera_116?0x10e2fa8:camera_114b?0x100de38:0x10315d8)));return false;} }
    { uintptr_t actual=(uintptr_t)((uintptr_t)loader->ResolveSymbol("g_pGUIManager")); if(actual!=(uintptr_t)(image+(camera_116?0x10e2300:camera_114b?0x100d1a0:0x1030940))){loader->Log("Camera guard failed: g_pGUIManager actual=%llx expected=%llx",(unsigned long long)actual,(unsigned long long)(image+(camera_116?0x10e2300:camera_114b?0x100d1a0:0x1030940)));return false;} }
    { uintptr_t actual=(uintptr_t)((uintptr_t)loader->ResolveSymbol("WndProc")); if(actual!=(uintptr_t)(image+(camera_116?0x26cea0:camera_114b?0x241270:0x24e2b0))){loader->Log("Camera guard failed: WndProc actual=%llx expected=%llx",(unsigned long long)actual,(unsigned long long)(image+(camera_116?0x26cea0:camera_114b?0x241270:0x24e2b0)));return false;} }
    { uintptr_t actual=(uintptr_t)(loader->GetFieldOffset("GameClient","m_state")); if(actual!=(uintptr_t)(0x7e208)){loader->Log("Camera guard failed: GameClient::m_state actual=%llx expected=%llx",(unsigned long long)actual,(unsigned long long)(0x7e208));return false;} }
    { uintptr_t actual=(uintptr_t)(loader->GetFieldOffset("Entity_Common","m_origin")); if(actual!=(uintptr_t)(0x6c)){loader->Log("Camera guard failed: Entity_Common::m_origin actual=%llx expected=%llx",(unsigned long long)actual,(unsigned long long)(0x6c));return false;} }
    { uintptr_t actual=(uintptr_t)(loader->GetFieldOffset("Camera","m_impulse")); if(actual!=(uintptr_t)(0)){loader->Log("Camera guard failed: Camera::m_impulse actual=%llx expected=%llx",(unsigned long long)actual,(unsigned long long)(0));return false;} }
    { uintptr_t actual=(uintptr_t)(loader->GetFieldOffset("Camera","m_pos")); if(actual!=(uintptr_t)(12)){loader->Log("Camera guard failed: Camera::m_pos actual=%llx expected=%llx",(unsigned long long)actual,(unsigned long long)(12));return false;} }
    { uintptr_t actual=(uintptr_t)(loader->GetFieldOffset("Camera","m_rotAngles")); if(actual!=(uintptr_t)(36)){loader->Log("Camera guard failed: Camera::m_rotAngles actual=%llx expected=%llx",(unsigned long long)actual,(unsigned long long)(36));return false;} }
    { uintptr_t actual=(uintptr_t)(loader->GetFieldOffset("Camera","m_minHeight")); if(actual!=(uintptr_t)(112)){loader->Log("Camera guard failed: Camera::m_minHeight actual=%llx expected=%llx",(unsigned long long)actual,(unsigned long long)(112));return false;} }
    { uintptr_t actual=(uintptr_t)(loader->GetTypeSize("Camera")); if(actual!=(uintptr_t)(376)){loader->Log("Camera guard failed: Camera actual=%llx expected=%llx",(unsigned long long)actual,(unsigned long long)(376));return false;} }
    { uintptr_t actual=(uintptr_t)(loader->GetFieldOffset("RenderObject2D","texture")); if(actual!=(uintptr_t)(8)){loader->Log("Camera guard failed: RenderObject2D::texture actual=%llx expected=%llx",(unsigned long long)actual,(unsigned long long)(8));return false;} }
    { uintptr_t actual=(uintptr_t)(loader->GetFieldOffset("RenderObject2D","flags")); if(actual!=(uintptr_t)(20)){loader->Log("Camera guard failed: RenderObject2D::flags actual=%llx expected=%llx",(unsigned long long)actual,(unsigned long long)(20));return false;} }
    { uintptr_t actual=(uintptr_t)(loader->GetFieldOffset("RenderObject2D","forward")); if(actual!=(uintptr_t)(36)){loader->Log("Camera guard failed: RenderObject2D::forward actual=%llx expected=%llx",(unsigned long long)actual,(unsigned long long)(36));return false;} }
    { uintptr_t actual=(uintptr_t)(loader->GetFieldOffset("RenderObject2D","right")); if(actual!=(uintptr_t)(48)){loader->Log("Camera guard failed: RenderObject2D::right actual=%llx expected=%llx",(unsigned long long)actual,(unsigned long long)(48));return false;} }
    { uintptr_t actual=(uintptr_t)(loader->GetFieldOffset("RenderObject2D","size")); if(actual!=(uintptr_t)(68)){loader->Log("Camera guard failed: RenderObject2D::size actual=%llx expected=%llx",(unsigned long long)actual,(unsigned long long)(68));return false;} }
    if(!loader->IsReplaying){loader->Log("Camera guard failed: IsReplaying");return false;}
    if((camera_114b||camera_116) &&
       ((uintptr_t)loader->ResolveSymbol("ImGui::Checkbox")!=image+(camera_116?0x356130:0x313d70) ||
        (uintptr_t)loader->ResolveSymbol("ImGui::Text")!=image+(camera_116?0x353440:0x311160) ||
        loader->GetFieldOffset("GameClient::sFreelook","bEnabled")!=0 ||
        loader->GetFieldOffset("Camera","m_matProjection")!=180)){
        loader->Log("Camera guard failed: %s UI or camera layout",camera_116?"116":"114-B");return false;
    }
    typedef struct {uintptr_t rva;unsigned size;unsigned char bytes[12];} NativeSite;
    static const NativeSite sites_a[]={
        {0x126b61,5,{0xe8,0x8a,0x2b,0xfe,0xff}},
        {0x176ee2,5,{0xe8,0x69,0x2f,0x04,0x00}},
        {0x17aa08,5,{0xe8,0x43,0xf4,0x03,0x00}}
    };
    // 114-B: origin vs unit-X projection; five-entry status row (RSI count,
    // R15 index); action icon after the bracket; default path texture slot.
    static const NativeSite sites_b[]={
        {0x11dc27,5,{0xe8,0x44,0xd2,0xfd,0xff}},
        {0x11dc41,9,{0x48,0xc7,0x44,0x24,0x20,0x00,0x00,0x80,0x3f}},
        {0x11dc56,5,{0xe8,0x15,0xd2,0xfd,0xff}},
        {0x16a2d1,5,{0xe8,0xaa,0x4a,0x04,0x00}},
        {0x16a3c5,10,{0x41,0xff,0xc7,0x49,0x83,0xc4,0x04,0x44,0x3b,0xfe}},
        {0x16f449,6,{0x8b,0x3d,0xf1,0xda,0xe9,0x00}},
        {0x16f4b2,5,{0xe8,0xc9,0xf8,0x03,0x00}},
        {0x16f646,5,{0xe8,0x35,0xf7,0x03,0x00}},
        {0x97add,6,{0x89,0x05,0x25,0xcf,0xfa,0x00}},
        {0x9875b,6,{0x8b,0x05,0xa7,0xc2,0xfa,0x00}}
    };
    static const NativeSite sites_116[]={
        {0x132e7f,5,{0xe8,0x2c,0x83,0x12,0x00}},
        {0x185407,5,{0xe8,0x34,0xb2,0x04,0x00}},
        {0x18a85e,5,{0xe8,0xdd,0x5d,0x04,0x00}},
    };
    const NativeSite *sites=camera_116?sites_116:camera_114b?sites_b:sites_a;
    unsigned count=camera_116?sizeof(sites_116)/sizeof(*sites):camera_114b?sizeof(sites_b)/sizeof(sites_b[0]):sizeof(sites_a)/sizeof(sites_a[0]);
    for(unsigned i=0;i<count;++i){
        unsigned char actual[12];
        if(!read_at(image+sites[i].rva,actual,sites[i].size)||
           memcmp(actual,sites[i].bytes,sites[i].size)){
            loader->Log("Camera guard failed: native contract bytes at %llx",(unsigned long long)sites[i].rva);return false;
        }
    }
    return true;
}
DK2ML_EXPORT int DK2ML_PluginInit(const DK2ML_API *loader, const DK2ML_PluginInfo *info) {
    (void)info;
    unsigned version=loader->GetGameVersion();
    if(version!=112&&version!=113&&version!=114&&version!=116)return 1;
    camera_116=version==116;
    camera_114=version==114;
    camera_113=version>=113;
    camera_114b=false;
    uintptr_t camera_update=(uintptr_t)loader->ResolveSymbol("GameClient::UpdateCamera");
    if(!camera_update)return 1;
    if((camera_114||camera_116)&&!mapped_native_identity(loader,camera_update,version))return 1;
    uintptr_t camera_rva=native_rva(0x187f70,0x1920e0,0x1924d0,0x187f60,0x1a67e0);
    if(camera_114||camera_116){
        if(camera_update!=image+camera_rva||!verify_native_image(loader))return 1;
        loader->Log("Tactical Orbit Camera exact native build: %s",camera_116?"116":camera_114b?"114-B":"114-A");
    }else image=camera_update-camera_rva;
    camera_offset=camera_113?0x107294:0x107274;
    viewport_offset=camera_113?0x107584:0x10755c;
    freelook_offset=camera_113?0x107594:0x10756c;
    fov_offset=camera_113?172:168;
    bounds_offset=camera_113?120:116;
    beauty_offset=camera_113?252:248;
    targets_offset=camera_113?352:348;
    // UpdateGame creates/clears this pointer when toggling the map editor.
    editor_slot=(uintptr_t)loader->ResolveSymbol("g_pEditor");
    update_view_matrix=(view_fn)loader->ResolveSymbol("Camera::UpdateViewMatrix");
    set_projection=(projection_fn)loader->ResolveSymbol("Camera::SetProjectionPerspective");
    near_plane_offset=loader->GetFieldOffset("Camera","m_nearPlane");
    far_plane_offset=loader->GetFieldOffset("Camera","m_farPlane");
    if(near_plane_offset!=(camera_113?148:144)||far_plane_offset!=(camera_113?152:148)){
        loader->Log("Camera guard failed: near/far plane offsets %d / %d",near_plane_offset,far_plane_offset);
        return 1;
    }
    if (editor_slot!=image+(native_rva(0x7e5ee0,0x82f690,0x82f6a0,0x80bf00,0x8e1060)) ||
        (uintptr_t)update_view_matrix!=image+(native_rva(0x19ee70,0x1aa560,0x1aabb0,0x1a0980,0x1bfc80)) ||
        (uintptr_t)set_projection!=image+(native_rva(0x19ed10,0x1aa400,0x1aaa50,0x1a0820,0x1bfb10)) ||
        (uintptr_t)loader->ResolveSymbol("g_pGameClient")!=image+(native_rva(0xff0ea8,0x105d3f0,0x105d400,0x1039c60,0x110ede0)) ||
        (uintptr_t)loader->ResolveSymbol("g_pGameGUI")!=image+(native_rva(0xfe71a8,0x10315c8,0x10315d8,0x100de38,0x10e2fa8)) ||
        (uintptr_t)loader->ResolveSymbol("g_pGUIManager")!=image+(native_rva(0xfe7180,0x1030930,0x1030940,0x100d1a0,0x10e2300)) ||
        loader->GetFieldOffset("GameCommon","m_pMap")!=0x28 ||
        loader->GetFieldOffset("GameClient","m_viewport")!=(int)viewport_offset ||
        loader->GetFieldOffset("GameClient","m_freelook")!=(int)freelook_offset ||
        loader->GetFieldOffset("Camera","m_impulse")!=0 ||
        loader->GetFieldOffset("Camera","m_pos")!=12 ||
        loader->GetFieldOffset("Camera","m_actualPos")!=24 ||
        loader->GetFieldOffset("Camera","m_rotAngles")!=36 ||
        loader->GetFieldOffset("Camera","m_matView")!=48 ||
        loader->GetFieldOffset("Camera","m_bounds")!=(int)bounds_offset ||
        loader->GetFieldOffset("Camera","m_fov")!=(int)fov_offset ||
        loader->GetFieldOffset("Camera","m_beautyMode")!=(int)beauty_offset ||
        loader->GetFieldOffset("Camera","m_moveTargetsNum")!=(int)targets_offset ||
        loader->GetFieldOffset("Camera","m_moveTargetsIndex")!=(int)targets_offset+4 ||
        loader->GetFieldOffset("GUIManager","m_exclusiveInputStack")!=(camera_113?0x70:0x68) ||
        loader->GetFieldOffset("List<GUI::Item *>","m_list")!=8 ||
        loader->GetFieldOffset("List<GUI::Item *>","m_elements")!=16 ||
        loader->GetFieldOffset("GameGUI","m_pChatBox")!=(camera_113?0xf8:0xf0) ||
        (camera_113&&!loader->IsGameMenuOpen)) {loader->Log("Camera guard failed: shared native layout/symbol checks");return 1;}
    if (
        configure(loader, draw_camera_settings) ||
        !register_camera_keys() ||
        !register_free_zoom() ||
        !register_replay_smoothing() ||
        !install_window_bridge() ||
        !install_upright_icons() ||
        !register_fog_diagnostics() ||
        !register_camera_reset() ||
        !hook_named("Camera::SetProjectionPerspective",native_rva(0x19ed10,0x1aa400,0x1aaa50,0x1a0820,0x1bfb10),projection_pre,NULL) ||
        !install_render_camera() ||
        !hook_named("GameClient::UpdateCamera", camera_rva, camera_pre, camera_post) ||
        !hook_named("GameClient::Render", native_rva(0x184cb0,0x18e750,0x18eb40,0x184e00,0x1a2ba0), locked_render_pre, NULL) ||
        api->Subscribe(DK2ML_EVENT_FRAME, frame, NULL) != DK2ML_OK) {loader->Log("Camera initialization failed: option, hook or frame registration");return 1;}
    if(camera_116&&api->Subscribe(DK2ML_EVENT_PLUGINS_LOADED,render_plugins_loaded,NULL)!=DK2ML_OK){
        api->Log("TOC CRD: discovery unavailable; standalone camera unchanged.");
        install_ao_rendering();
    }
    install_fog_coverage();
    api->Log("Tactical Orbit Camera 1.0.91-dev");
    api->Log("Ready: Tactical Orbit Camera controls and contact-pan integration on %u.",version);
    return 0;
}
