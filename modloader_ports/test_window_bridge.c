#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdbool.h>
#include <assert.h>
#include "window_bridge.h"

static unsigned native_calls;
static LRESULT CALLBACK native_stub(HWND window, UINT message, WPARAM wp, LPARAM lp) {
    (void)window; (void)message; (void)wp; (void)lp;
    assert(forwarding_window);
    ++native_calls;
    return 123;
}
int main(void) {
    native_window_proc = native_stub;
    current_message = WM_KEYDOWN;
    current_wp = 'C';
    current_lp = 1;
    assert(bridge_forward(NULL, WM_KEYDOWN, 'C', 1) == 0);
    assert(window_forwarded && native_calls == 0);
    window_forwarded = false;
    current_message = WM_APP + 0x2d2;
    assert(bridge_forward(NULL, WM_KEYDOWN, 'C', 1) == 123);
    assert(bridge_forward(NULL, WM_KEYUP, 'C', 1) == 123);
    assert(!window_forwarded && !forwarding_window && native_calls == 2);
    // Rebound/canonical dispatch executes once, even if identical to the
    // physical key message; its key-up cannot precede a deferred key-down.
    current_message=WM_KEYDOWN;current_wp='G';current_lp=1;
    window_forwarded=false;
    assert(bridge_direct(NULL,WM_KEYDOWN,'G',1)==123);
    assert(bridge_direct(NULL,WM_KEYUP,'G',0xc0000001u)==123);
    assert(!window_forwarded&&!forwarding_window&&native_calls==4);
    return 0;
}
