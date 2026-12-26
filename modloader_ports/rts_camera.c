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
__declspec(dllexport) const char *DESCRIPTION="Caps Lock switches cameras; Q/E turn 45 degrees; Alt+middle drag smoothly rotates and tilts; wheel zoom; smooth WASD ground pan; Alt+Home resets orientation.";
static uintptr_t image;
// The 1.13 field layout is also used by 1.14 and 1.15; RVAs are build-specific.
static bool camera_113, camera_114, camera_114b, camera_116;
static uintptr_t native_rva(uintptr_t v112,uintptr_t v113,uintptr_t v114a,uintptr_t v114b,uintptr_t v116){
    return camera_116?v116:camera_114b?v114b:camera_114?v114a:camera_113?v113:v112;
}
#include "port_common.h"
DK2ML_PLUGIN_MANIFEST(3, "Tactical Orbit Camera", "1.0.65-dev", "Rake5000", "", 116);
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
static int camera_toggle_key=VK_CAPITAL;
static uintptr_t owner,map_owner,editor_slot;
static struct {
    float impulse[3],position[3],actual_position[3],angles[3];
} stock_pose;
static float saved_yaw,saved_pitch;
static const float locked_pitch=-90.0f;
static float stock_min_height,stock_max_height;
enum { FREE_ZOOM_MIN_DEFAULT=10, FREE_ZOOM_MAX_DEFAULT=145 };
static int free_zoom_min=FREE_ZOOM_MIN_DEFAULT,free_zoom_max=FREE_ZOOM_MAX_DEFAULT;
static bool (*imgui_zoom_slider)(const char *,int,void *,const void *,const void *,const char *,int);
static int64_t imgui_zoom_int_type;
static HWND hooked_window;
static WNDPROC original_proc;
static POINT last_pointer;
static MouseDragFilter drag_filter;
static bool smooth_mouse_pan=true,smooth_replay_camera=true,drag_settling;
static float drag_settle_elapsed;
static float anchor_x,anchor_z,yaw,target_yaw,zoom,target_zoom,drag_ground[2];
static float pitch,tilt_offset,initial_yaw,initial_tilt_offset,camera_fov;
static float pan_velocity_x,pan_velocity_z;
static float replay_zoom_velocity,replay_yaw_velocity,replay_pitch_velocity;
static bool contact_pan,contact_framing;
static float contact_from_zoom,contact_to_zoom,contact_pitch;
static float contact_from_x,contact_from_z,contact_to_x,contact_to_z,contact_elapsed;
static bool precision_pan,resetting_tilt,returning_to_free;
static float turn_elapsed,turn_duration,turn_start_yaw,turn_start_pitch;
static float turn_delta,turn_remaining,turn_speed,turn_initial_speed;

// The absolute range and zoom-linked pitch curve remain unchanged.
static void normalize_free_zoom_limits(bool minimum_changed){
    free_zoom_min=(int)rts_clamp_zoom((float)free_zoom_min);
    free_zoom_max=(int)rts_clamp_zoom((float)free_zoom_max);
    if(free_zoom_min>free_zoom_max){
        if(minimum_changed)free_zoom_max=free_zoom_min;
        else free_zoom_min=free_zoom_max;
    }
}
static float clamp_free_zoom(float distance){
    return fminf((float)free_zoom_max,fmaxf((float)free_zoom_min,distance));
}
static void enforce_free_zoom(void){
    if(locked_view)return;
    target_zoom=clamp_free_zoom(target_zoom);
    float bounded=clamp_free_zoom(zoom);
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
static bool display_effects_active(void){
    return enabled&&active&&crd_mode()==CRD_NONE;
}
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
}
static void release_drag(void){
    panning=rotating=false;drag_settling=false;
    if(GetCapture()==hooked_window)ReleaseCapture();
}
static void suspend_camera(void){
    active=false;
    if(panning||rotating)release_drag();
    drag_settling=false;
    reset_replay_velocity();
    contact_pan=false;
    turn_duration=0;
    swallowed_middle=false;
    memset(swallowed,0,sizeof swallowed);
}
static void hand_back_camera(void){
    if(!active)return;
    uintptr_t client,map;
    unsigned char existing_free=0;
    if(context(&client,&map)&&client==owner&&map==map_owner&&
       read_at(client+freelook_offset,&existing_free,sizeof(existing_free))&&!existing_free){
        uintptr_t camera=client+camera_offset;
        if(write_at(camera,&stock_pose,sizeof(stock_pose))){
            update_view_matrix((void*)camera);
            log_text(3,"DK2 Tactical Orbit Camera: restored stock camera pose.");
        }
    }
    suspend_camera();
}
typedef struct {
    float x,z,yaw,zoom,pitch,fov;
    bool valid;
} CrdHandoffPose;
static CrdHandoffPose crd_last_tracking;
static void camera_finish(uintptr_t client,bool from_update);
static bool activate_with_pose(HWND window,const CrdHandoffPose *handoff){
    uintptr_t client,map;
    if(crd_mode()!=CRD_NONE||!input_allowed(window)||!context(&client,&map))return false;
    if(!handoff&&active&&client==owner&&map==map_owner)return true;
    uintptr_t camera=client+camera_offset;
    float view[16],native_fov;unsigned char existing_free=0;
    if(!read_at(client+freelook_offset,&existing_free,1)||existing_free||
        !read_at(camera,&stock_pose,sizeof(stock_pose)))return false;
    if(handoff){
        anchor_x=handoff->x;anchor_z=handoff->z;
        yaw=handoff->yaw;zoom=handoff->zoom;pitch=handoff->pitch;
        native_fov=handoff->fov;
    }else{
        if(!read_at(camera+0x30,view,sizeof(view))||
           !read_at(camera+fov_offset,&native_fov,4)||
           !isfinite(native_fov)||native_fov<=1||native_fov>=170||
           !rts_adopt_pose(stock_pose.actual_position,view+8,stock_pose.angles[1],
                           &anchor_x,&anchor_z,&yaw,&zoom,&pitch))return false;
    }
    if(!read_at(camera+112,&stock_min_height,4)||!read_at(camera+bounds_offset+16,&stock_max_height,4)||
       !isfinite(stock_min_height)||!isfinite(stock_max_height)||stock_max_height<stock_min_height)return false;
    locked_view=false;
    reset_replay_velocity();
    camera_fov=native_fov;target_zoom=zoom;target_yaw=yaw;
    enforce_free_zoom();
    tilt_offset=pitch-rts_pitch(zoom);initial_tilt_offset=tilt_offset;
    pan_velocity_x=pan_velocity_z=0;
    contact_pan=false;
    precision_pan=false;
    turn_duration=0;
    initial_yaw=yaw;
    owner=client;map_owner=map;active=true;
    QueryPerformanceFrequency(&frequency);QueryPerformanceCounter(&last_counter);
    log_text(3,"DK2 Tactical Orbit Camera: active; zoom-linked tilt and ground-plane panning.");
    return true;
}
static bool activate(HWND window){return activate_with_pose(window,NULL);}
// CRD can restore a pre-tracking camera before its tracking latch clears.
// Keep the most recent completed tracking pose, not the restored one.
static bool crd_yielded,crd_resume;
static uintptr_t crd_resume_client,crd_resume_map;
static void crd_capture_tracking_pose(uintptr_t client){
    uintptr_t current,map;
    if(!crd_resume||!context(&current,&map)||client!=current||
       client!=crd_resume_client||map!=crd_resume_map)return;
    uintptr_t camera=client+camera_offset;
    float eye[3],back[3],native_yaw;
    CrdHandoffPose pose={0};
    if(read_at(camera+0x18,eye,sizeof eye)&&
       read_at(camera+0x50,back,sizeof back)&&
       read_at(camera+0x28,&native_yaw,sizeof native_yaw)&&
       read_at(camera+fov_offset,&pose.fov,sizeof pose.fov)&&
       isfinite(pose.fov)&&pose.fov>1&&pose.fov<170&&
       rts_adopt_pose(eye,back,native_yaw,&pose.x,&pose.z,&pose.yaw,&pose.zoom,&pose.pitch)){
        pose.valid=true;
        crd_last_tracking=pose;
    }
}
static CrdMode crd_sync_ownership(void){
    CrdMode mode=crd_mode();
    if(mode!=CRD_NONE){
        if(!crd_yielded){
            crd_yielded=true;
            crd_reset_motion();
            crd_last_tracking.valid=false;
            crd_resume=active&&enabled;
            crd_resume_client=owner;crd_resume_map=map_owner;
            if(active){
                bool held[256],middle=swallowed_middle;
                memcpy(held,swallowed,sizeof held);
                suspend_camera();
                memcpy(swallowed,held,sizeof held);
                swallowed_middle=middle;
            }
            api->Log("TOC CRD: director owns replay camera.");
        }
        // A standalone highlight has its own return blend; never replace it
        // with a stale tracking shot.
        if(mode==CRD_HIGHLIGHT||!enabled){
            crd_last_tracking.valid=false;
            crd_reset_motion();
            if(rotating)release_drag();
        }
        if(!enabled)crd_resume=false;
        return mode;
    }
    if(crd_yielded){
        crd_yielded=false;
        crd_reset_motion();
        if(rotating)release_drag();
        api->Log("TOC CRD: director released replay camera.");
    }
    if(crd_resume){
        uintptr_t client,map;
        if(!enabled||!context(&client,&map)||client!=crd_resume_client||map!=crd_resume_map){
            crd_resume=false;crd_last_tracking.valid=false;
        }else if(hooked_window){
            const CrdHandoffPose *pose=api->IsReplaying()&&crd_last_tracking.valid?&crd_last_tracking:NULL;
            if(activate_with_pose(hooked_window,pose)){
                crd_resume=false;
                crd_last_tracking.valid=false;
                if(pose){
                    camera_finish(client,false);
                    api->Log("TOC CRD: adopted last tracking pose.");
                }
            }
        }
    }
    return CRD_NONE;
}
static float clamp_stock_zoom(float distance){
    return fminf(stock_max_height,fmaxf(stock_min_height,distance));
}
static float clamp_camera_zoom(float distance){
    return locked_view?clamp_stock_zoom(distance):clamp_free_zoom(distance);
}
static float camera_max_zoom(void){
    return locked_view?stock_max_height:(float)free_zoom_max;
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
        target_zoom=clamp_stock_zoom(zoom);
    }else{
        heading=saved_yaw;
        desired_pitch=saved_pitch;
        target_zoom=clamp_free_zoom(zoom);
    }
    target_yaw=heading;
    tilt_offset=desired_pitch-rts_pitch(zoom);
    release_drag();
    contact_pan=false;
    pan_velocity_x=pan_velocity_z=0;
    start_turn(rts_wrap(heading-yaw),smooth_replay_active()?1.5f:0.35f,true,0);
    returning_to_free=!locked_view;
}
static bool ground_at(HWND window,float x,float y,float hit[2]){
    RECT r;if(!GetClientRect(window,&r))return false;
    return rts_ground_hit_lens(anchor_x,anchor_z,yaw,zoom,pitch,camera_fov,r.right-r.left,r.bottom-r.top,x,y,hit);
}
// Optional main-thread interface for the native enemy-contact mod. No hooks or
// game memory writes occur here; camera_update owns the normal camera pose.
__declspec(dllexport) bool DK2RTSCamera_PanToContact(float x,float z){
    if(!enabled||!isfinite(x)||!isfinite(z)||!hooked_window||!activate(hooked_window))return false;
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
    if(!(camera_114b||camera_116)||!enabled||!frame_finite(enemy)||!frame_finite(spotter)||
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
    rts_pose_tilt(anchor_x,anchor_z,yaw,zoom,pitch,eye);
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
static bool pan_key(WPARAM k){return k=='W'||k=='A'||k=='S'||k=='D';}
#include "window_bridge.h"

static LRESULT rts_proc(HWND window,UINT message,WPARAM wp,LPARAM lp,CrdMode director){
    WNDPROC forward=original_proc;
    bool key_down=message==WM_KEYDOWN||message==WM_SYSKEYDOWN;
    bool key_up=message==WM_KEYUP||message==WM_SYSKEYUP;
    if(key_up&&wp<256&&swallowed[wp]){swallowed[wp]=false;return 0;}
    if(key_down&&wp<256&&swallowed[wp])return 0;
    if(message==WM_MBUTTONUP&&swallowed_middle){
        bool settle=panning&&(smooth_mouse_pan||smooth_replay_active());swallowed_middle=false;release_drag();
        drag_settling=settle;drag_settle_elapsed=0;return 0;
    }
    if(key_up&&(wp==VK_MENU||wp==VK_LMENU||wp==VK_RMENU)&&rotating)release_drag();
    if(message==WM_KILLFOCUS||message==WM_CANCELMODE){release_drag();crd_reset_motion();pan_velocity_x=pan_velocity_z=0;swallowed_middle=false;memset(swallowed,0,sizeof(swallowed));}
    bool alt=(GetKeyState(VK_MENU)&0x8000)!=0,control=(GetKeyState(VK_CONTROL)&0x8000)!=0;
    if(director!=CRD_NONE){
        // Drive the director's own orbit preferences, not the camera pose.
        if(director==CRD_TRACKING&&input_allowed(window)){
            if(key_down&&(wp=='Q'||wp=='E')&&!alt&&!control&&
               !(lp&((LPARAM)1<<30))&&crd_route_orbit(wp)){
                swallowed[wp]=true;return 0;
            }
            if(!control&&alt&&crd_input_ready()&&
               (message==WM_MBUTTONDOWN||message==WM_MBUTTONDBLCLK)){
                release_drag();
                rotating=true;swallowed_middle=true;
                last_pointer.x=(short)LOWORD(lp);last_pointer.y=(short)HIWORD(lp);
                SetCapture(window);return 0;
            }
            if(message==WM_MOUSEMOVE&&rotating&&swallowed_middle){
                int mx=(short)LOWORD(lp),my=(short)HIWORD(lp);
                if(alt&&!control&&crd_input_ready())
                    crd_drag_by((float)(mx-last_pointer.x),(float)(my-last_pointer.y));
                else release_drag();
                last_pointer.x=mx;last_pointer.y=my;
                return 0;
            }
        }else if(rotating)release_drag();
        // Non-TOC input still reaches CRD, including its native wheel queue.
    }else if(input_allowed(window)){
        if(key_down&&wp<256&&camera_toggle_key>0&&wp==(WPARAM)camera_toggle_key&&
           !(lp&((LPARAM)1<<30))&&!alt&&!control&&!(GetKeyState(VK_SHIFT)&0x8000)&&
           activate(window)){
            toggle_view_angle();
            swallowed[wp]=true;
            return 0;
        }
        if(message==WM_MOUSEWHEEL&&!control&&activate(window)){
            cancel_contact_framing();
            drag_settling=false;
            float steps=(short)HIWORD(wp)/(float)WHEEL_DELTA;
            float requested=target_zoom*powf(0.85f,steps);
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
                rts_drag_target(&target_yaw,&tilt_offset,zoom,(float)(x-last_pointer.x),(float)(y-last_pointer.y));
            }
            else if(!smooth_mouse_pan&&!smooth_replay_active()) {
                float hit[2];if(ground_at(window,x,y,hit)){
                    anchor_x+=drag_ground[0]-hit[0];anchor_z+=drag_ground[1]-hit[1];
                }
            }
            last_pointer.x=x;last_pointer.y=y;return 0;
        }
        if(!locked_view&&key_down&&wp==VK_HOME&&alt&&!control&&activate(window)){
            cancel_contact_framing();
            release_drag();pan_velocity_x=pan_velocity_z=0;
            target_yaw=initial_yaw;tilt_offset=initial_tilt_offset;
            start_turn(rts_wrap(target_yaw-yaw),smooth_replay_active()?2.0f:1.0f,true,0);
            swallowed[wp]=true;return 0;
        }
        if(!locked_view&&key_down&&(wp=='Q'||wp=='E')&&!alt&&!control&&
            !(lp&((LPARAM)1<<30))&&activate(window)){
            cancel_contact_framing();
            drag_settling=false;
            float step=wp=='Q'?-45.0f:45.0f;
            float remaining=turn_duration>0?turn_remaining:rts_wrap(target_yaw-yaw);
            float delta=remaining+step;
            bool replay=smooth_replay_active();
            float incoming_speed=turn_duration>0&&(replay||turn_speed*delta>0)?turn_speed:0;
            bool quick=(GetKeyState(VK_SHIFT)&0x8000)!=0;
            bool extend=turn_duration>0&&!resetting_tilt&&turn_delta*step>0;
            float duration=rts_key_turn_duration(delta,incoming_speed,replay,quick,extend);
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
static void put_pose(uintptr_t camera){
    float eye[3],angles[3]={pitch,yaw,0},zero[3]={0};unsigned char off=0;
    uint64_t no_targets=0;rts_pose_tilt(anchor_x,anchor_z,yaw,zoom,pitch,eye);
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
    enforce_free_zoom();
    if(!replay)reset_replay_velocity();
    if(!replay&&!smooth_mouse_pan)drag_settling=false;
    if(input_allowed(hooked_window)){
        if(drag_settling&&(down('W')||down('A')||down('S')||down('D')))drag_settling=false;
        if(panning||rotating||drag_settling||down('W')||down('A')||down('S')||down('D')){
            contact_pan=false;
        }
        if(rotating&&!down(VK_MENU))release_drag();
        if(!panning&&!down(VK_CONTROL)){
            float forward=(float)(down('W')-down('S'));
            float right=(float)(down('D')-down('A'));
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
        enforce_free_zoom();
        float target_pitch=locked_view?locked_pitch:rts_clamp_pitch(rts_pitch(zoom)+tilt_offset);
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
            if((smooth_mouse_pan||replay)&&GetClientRect(hooked_window,&area)){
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
    enforce_free_zoom();
    if(locked_view&&turn_duration==0)pitch=locked_pitch;
    // The anchor is always on Y=0; altitude comes only from zoom, never panning.
    put_pose(camera);return true;
}
static bool adapt_projection(uintptr_t camera,float fov,float *near_plane,float *far_plane){
    float bounds[6],eye[3];
    bool have_bounds=read_at(camera+bounds_offset,bounds,sizeof bounds);
    rts_pose_tilt(anchor_x,anchor_z,yaw,zoom,pitch,eye);
    float close_height=have_bounds&&isfinite(bounds[1])&&bounds[1]>0?
        bounds[1]:stock_min_height;
    return rts_adaptive_clip(eye,pitch,fov,close_height,
        have_bounds?bounds:NULL,near_plane,far_plane);
}
static int projection_pre(DK2ML_Regs *regs,void *user){
    (void)user;
    if(!projection_update_client||!enabled||!active||crd_mode()!=CRD_NONE||!regs->stack||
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
        if(!read_at(camera+near_plane_offset,&n,sizeof n)||
            !read_at(camera+far_plane_offset,&f,sizeof f)||
            !adapt_projection(camera,camera_fov,&n,&f))return;
    }
    set_projection((void*)camera,(float)width,(float)height,camera_fov,n,f);
}

#include "render_camera.h"
#include "fog_coverage.h"
#include "ao_trace.h"

static int window_pre(DK2ML_Regs *regs, void *user) {
    (void)user;
    if (forwarding_window ||
        (HWND)(uintptr_t)DK2ML_Arg(regs, 0) != hooked_window) return DK2ML_CALL_ORIGINAL;
    CrdMode director=crd_sync_ownership();
    if(!enabled){
        hand_back_camera();
        return DK2ML_CALL_ORIGINAL;
    }
    if(!outside_editor()){
        suspend_camera();
        return DK2ML_CALL_ORIGINAL;
    }
    current_message = (UINT)DK2ML_Arg(regs, 1);
    current_wp = (WPARAM)DK2ML_Arg(regs, 2);
    current_lp = (LPARAM)DK2ML_Arg(regs, 3);
    if(director==CRD_TRACKING&&current_message==WM_MOUSEWHEEL&&
       !(LOWORD(current_wp)&(MK_CONTROL|MK_SHIFT))&&input_allowed(hooked_window)&&
       api->IsGameFocused()&&!api->IsGameMenuOpen()){
        current_wp=crd_scaled_wheel(current_wp);
        DK2ML_SetArg(regs,2,(uintptr_t)current_wp);
    }
    window_forwarded = false;
    LRESULT result = rts_proc(hooked_window, current_message, current_wp, current_lp,director);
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
    CrdMode director=crd_sync_ownership();
    if(!enabled)hand_back_camera();
    else if(director==CRD_TRACKING)crd_step_motion();
    regs->scratch[0] = director==CRD_NONE && enabled && camera_prepare((void *)(uintptr_t)DK2ML_Arg(regs, 0));
    regs->scratch[1] = DK2ML_Arg(regs, 0);
    projection_update_client=regs->scratch[0]?(uintptr_t)regs->scratch[1]:0;
    projection_seen=false;
    return DK2ML_CALL_ORIGINAL;
}
static void camera_post(DK2ML_Regs *regs, void *user) {
    (void)user;
    projection_update_client=0;
    CrdMode director=crd_sync_ownership();
    // This post-hook follows CRD's own UpdateCamera post-hook.
    if(director==CRD_TRACKING)crd_capture_tracking_pose((uintptr_t)regs->scratch[1]);
    else if(director==CRD_NONE && enabled && regs->scratch[0] && outside_editor()) camera_finish((uintptr_t)regs->scratch[1],true);
    projection_seen=false;
}
// The scene copies the tactical camera at render entry. Keep the locked
// pose authoritative here as well as during the normal camera update.
static bool owns_locked_camera(uintptr_t client){
    uintptr_t current,map;
    return enabled&&active&&locked_view&&client==owner&&
        context(&current,&map)&&current==client&&map==map_owner;
}
static int locked_render_pre(DK2ML_Regs *regs, void *user){
    (void)user;
    uintptr_t client=(uintptr_t)DK2ML_Arg(regs,0);
    CrdMode director=crd_sync_ownership();
    if(!enabled)hand_back_camera();
    else if(director==CRD_NONE&&owns_locked_camera(client))camera_finish(client,false);
    return DK2ML_CALL_ORIGINAL;
}
static void frame(const DK2ML_Event *event, void *user) {
    (void)event; (void)user;
    hooked_window = (HWND)api->GetGameWindow();
    (void)crd_sync_ownership();
    if(!enabled)hand_back_camera();
    else if(!outside_editor())suspend_camera();
}
static bool keep_icons_upright = true;
#include "native_marker_upright.h"
static _Thread_local bool inside_letter_batch;
static int render_origin_offset, render_quad_offset, render_dirty_offset;

static void upright_changed(const DK2ML_Option *option, void *user) {
    (void)option; (void)user;
    if (settings_path[0])
        WritePrivateProfileStringW(L"Camera", L"KeepIconsUpright",
            keep_icons_upright ? L"1" : L"0", settings_path);
}
typedef struct { float foot[3]; bool valid; } StatusRenderContext;
static _Thread_local StatusRenderContext status_render;
static bool status_at_feet=true;
static bool fixed_ring_size=true;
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
static void status_position_changed(const DK2ML_Option *option,void *user) {
    (void)option;(void)user;
    if(settings_path[0])WritePrivateProfileStringW(L"Camera",L"StatusAtFeet",
        status_at_feet?L"1":L"0",settings_path);
}
static int status_batch_pre(DK2ML_Regs *regs,void *user) {
    (void)user;
    memcpy(regs->scratch,&status_render,sizeof(status_render));
    status_render.valid=display_effects_active()&&read_at(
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
    if(status_at_feet) {
        float size[2],origin[3],adjusted[2];
        if(read_at(object+68,size,sizeof(size))&&upright_status_layout(
            status_render.foot,active?yaw:0.0f,(unsigned)regs->r15,
            (unsigned)((camera_113&&!camera_114b)?regs->rdi:regs->rsi),
            size[0],size[1],origin,adjusted)) {
            write_at(object+render_origin_offset,origin,sizeof(origin));
            write_at(object+68,adjusted,sizeof(adjusted));
        }
    }
    if(active&&keep_icons_upright) {
        float angle=yaw*0.017453292519943295f;
        float basis[6]={cosf(angle),0,-sinf(angle),sinf(angle),0,cosf(angle)};
        write_at(object+36,basis,sizeof(basis));
    }
}
static void mouse_pan_changed(const DK2ML_Option *option,void *user){
    (void)option;(void)user;release_drag();
    if(settings_path[0])WritePrivateProfileStringW(L"Camera",L"SmoothMousePan",smooth_mouse_pan?L"1":L"0",settings_path);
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
    if(active&&!locked_view){
        cancel_contact_framing();
        enforce_free_zoom();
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
static bool register_free_zoom(void){
    free_zoom_min=(int)GetPrivateProfileIntW(L"Camera",L"FreeZoomMin",FREE_ZOOM_MIN_DEFAULT,settings_path);
    free_zoom_max=(int)GetPrivateProfileIntW(L"Camera",L"FreeZoomMax",FREE_ZOOM_MAX_DEFAULT,settings_path);
    normalize_free_zoom_limits(true);
    // Same SliderScalar ABI and enum lookup as Gameplay Tweaks. Modloader
    // options still work if the optional shared-menu binding is unavailable.
    imgui_zoom_slider=NULL;
    if(api->GetEnumValue&&api->GetEnumValue("ImGuiDataType_","ImGuiDataType_S32",&imgui_zoom_int_type)==DK2ML_OK)
        imgui_zoom_slider=(void *)api->ResolveSymbol("ImGui::SliderScalar");
    DK2ML_Option option={0};
    option.structSize=sizeof option;
    option.type=DK2ML_OPTION_INT;
    option.label="Minimum free-camera zoom distance";
    option.tooltip="Closest free-orbit distance. Extreme values may clip the scene.";
    option.value=&free_zoom_min;
    option.min=RTS_MIN_DISTANCE;option.max=RTS_MAX_DISTANCE;option.format="%d m";
    option.onChange=free_zoom_changed;option.user=&free_zoom_min;
    if(api->AddOption(&option)!=DK2ML_OK)return false;
    option.label="Maximum free-camera zoom distance";
    option.tooltip="Farthest free-orbit distance, including Pause on Contact. Extreme values may clip the scene.";
    option.value=&free_zoom_max;option.user=&free_zoom_max;
    return api->AddOption(&option)==DK2ML_OK;
}
static void draw_camera_settings(void) {
    if(imgui_checkbox("Enable Tactical Orbit Camera",&enabled))settings_changed(NULL,NULL);
    if(imgui_zoom_slider){
        const int low=(int)RTS_MIN_DISTANCE,high=(int)RTS_MAX_DISTANCE;
        if(imgui_zoom_slider("Minimum free-camera zoom distance",(int)imgui_zoom_int_type,&free_zoom_min,&low,&high,"%d m",0))
            free_zoom_changed(NULL,&free_zoom_min);
        if(imgui_zoom_slider("Maximum free-camera zoom distance",(int)imgui_zoom_int_type,&free_zoom_max,&low,&high,"%d m",0))
            free_zoom_changed(NULL,&free_zoom_max);
    }else imgui_text("Free-camera zoom: %d-%d m (adjust in Modloader).",free_zoom_min,free_zoom_max);
    if(imgui_checkbox("Smooth mouse-drag panning",&smooth_mouse_pan))mouse_pan_changed(NULL,NULL);
    if(imgui_checkbox("Smooth replay camera",&smooth_replay_camera))replay_smoothing_changed(NULL,NULL);
    if(imgui_checkbox("Fixed world-size selection ring",&fixed_ring_size))ring_size_changed(NULL,NULL);
    if(imgui_checkbox("Trooper status icons at feet",&status_at_feet))status_position_changed(NULL,NULL);
    if (imgui_checkbox("Keep icons upright", &keep_icons_upright))
        upright_changed(NULL, NULL);
    imgui_text("Upright waypoint symbols, deployment portraits and reinforcement markers.");
}
static int letter_batch_pre(DK2ML_Regs *regs, void *user) {
    (void)user;
    regs->scratch[0] = inside_letter_batch;
    unsigned code = (unsigned)DK2ML_Arg(regs, 0);
    inside_letter_batch = enabled && keep_icons_upright && active && upright_gocode(code);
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
    unsigned ring_kind=fixed_ring_size&&display_effects_active()?ring_texture_kind(object):0;
    if(ring_kind) {
        regs->scratch[0]=object;regs->scratch[2]=ring_kind;
        unsigned char needs_update=1;write_at(object+render_dirty_offset,&needs_update,1);
        return DK2ML_CALL_ORIGINAL;
    }
    prepare_trooper_status(regs,object);
    bool action_glyph = regs->stack && upright_action_glyph((uintptr_t)regs->stack[0] - image, camera_116?CAMERA_BUILD_116:camera_114b?CAMERA_BUILD_114_B:camera_114?CAMERA_BUILD_114_A:camera_113?113:112);
    if (enabled && keep_icons_upright && active && (inside_letter_batch || action_glyph) &&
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
        if(corrected&&regs->scratch[2]==2&&active&&keep_icons_upright) {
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
    if (!enabled || !keep_icons_upright || !active || !regs->stack ||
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
    fixed_ring_size=GetPrivateProfileIntW(L"Camera",L"FixedSelectionRingSize",1,settings_path)!=0;
    status_at_feet=GetPrivateProfileIntW(L"Camera",L"StatusAtFeet",1,settings_path)!=0;
    keep_icons_upright = GetPrivateProfileIntW(L"Camera", L"KeepIconsUpright", 1, settings_path) != 0;
    DK2ML_Option option = {0};
    option.structSize = sizeof(option);
    option.type = DK2ML_OPTION_BOOL;
    option.label = "Keep icons upright";
    option.tooltip = "Keeps waypoint symbols, deployment portraits and native reinforcement markers upright during camera rotation.";
    option.value = &keep_icons_upright;
    option.onChange = upright_changed;
    DK2ML_Option placement=option;
    placement.label="Trooper status icons at feet";
    placement.tooltip="Place the trooper status row near the selection ring.";
    placement.value=&status_at_feet;
    placement.onChange=status_position_changed;
    if(api->AddOption(&placement)!=DK2ML_OK)return false;
    DK2ML_Option ring=option;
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
    return api->AddOption(&option) == DK2ML_OK &&
        hook_named(camera_116 ? "Math::ProjectToScreen" : "GameGUI::ConvertMapToGUICoords",
                   native_rva(0x0fb3a0,0x1091c0,0x1096f0,0xfae70,0x25b1b0), deployment_scale_pre, NULL) &&
        hook_named("BatchLOSBlockerAndCoverAndROE", native_rva(0x1699c0,0x176150,0x176280,0x169590,0x184650), status_batch_pre, status_batch_post) &&
        hook_named("BatchGoCodeIcon", native_rva(0x16d6b0,0x178240,0x178370,0x16cdc0,0x188060), letter_batch_pre, letter_batch_post) &&
        hook_named("RenderObject2D::UpdateRenderData", native_rva(0x1acc30,0x1b9770,0x1b9e50,0x1aed80,0x1d0640), letter_quad_pre, letter_quad_post);
}
static bool register_camera_smoothing(void){
    smooth_mouse_pan=GetPrivateProfileIntW(L"Camera",L"SmoothMousePan",1,settings_path)!=0;
    smooth_replay_camera=GetPrivateProfileIntW(L"Camera",L"SmoothReplayCamera",1,settings_path)!=0;
    DK2ML_Option mouse={0};
    mouse.structSize=sizeof mouse;
    mouse.type=DK2ML_OPTION_BOOL;
    mouse.label="Smooth mouse-drag panning";
    mouse.tooltip="Filter mouse jitter during regular play and replays when Smooth replay camera is disabled.";
    mouse.value=&smooth_mouse_pan;
    mouse.onChange=mouse_pan_changed;
    if(api->AddOption(&mouse)!=DK2ML_OK)return false;
    DK2ML_Option replay={0};
    replay.structSize=sizeof replay;
    replay.type=DK2ML_OPTION_BOOL;
    replay.label="Smooth replay camera";
    replay.tooltip="Use slower, smoother camera movement during replays. Disable to use normal gameplay camera responsiveness.";
    replay.value=&smooth_replay_camera;
    replay.onChange=replay_smoothing_changed;
    return api->AddOption(&replay)==DK2ML_OK;
}
static void camera_key_changed(const DK2ML_Option *option,void *user){
    (void)option;(void)user;
    wchar_t value[12];
    swprintf(value,12,L"%d",camera_toggle_key);
    if(settings_path[0])WritePrivateProfileStringW(L"Camera",L"ToggleKey",value,settings_path);
}
static bool register_camera_key(void){
    camera_toggle_key=GetPrivateProfileIntW(L"Camera",L"ToggleKey",VK_CAPITAL,settings_path);
    if(camera_toggle_key<0||camera_toggle_key>255)camera_toggle_key=VK_CAPITAL;
    DK2ML_Option option={0};
    option.structSize=sizeof option;
    option.type=DK2ML_OPTION_KEY;
    option.label="Switch default / free camera";
    option.tooltip="Default: Caps Lock. Switches viewing angles around the current map position.";
    option.value=&camera_toggle_key;
    option.onChange=camera_key_changed;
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
        configure(loader, "Enable RTS camera controls", "Smooth RTS camera with Q/E turns, Alt+middle orbit and Shift precision panning.") ||
        !register_camera_key() ||
        !register_free_zoom() ||
        !register_camera_smoothing() ||
        !install_window_bridge() ||
        !install_upright_icons() ||
        !hook_named("Camera::SetProjectionPerspective",native_rva(0x19ed10,0x1aa400,0x1aaa50,0x1a0820,0x1bfb10),projection_pre,NULL) ||
        !install_render_camera() ||
        !hook_named("GameClient::UpdateCamera", camera_rva, camera_pre, camera_post) ||
        !hook_named("GameClient::Render", native_rva(0x184cb0,0x18e750,0x18eb40,0x184e00,0x1a2ba0), locked_render_pre, NULL) ||
        api->Subscribe(DK2ML_EVENT_FRAME, frame, NULL) != DK2ML_OK) {loader->Log("Camera initialization failed: option, hook or frame registration");return 1;}
    if(camera_116&&api->Subscribe(DK2ML_EVENT_PLUGINS_LOADED,crd_plugins_loaded,NULL)!=DK2ML_OK)
        api->Log("TOC CRD: discovery unavailable; standalone camera unchanged.");
    install_native_marker_upright();
    install_fog_coverage();
    install_ao_rendering();
    shared_settings.draw=draw_camera_settings;
    api->Log("Tactical Orbit Camera 1.0.65-dev");
    api->Log("Ready: Tactical Orbit Camera controls and contact-pan integration on %u.",version);
    return 0;
}
