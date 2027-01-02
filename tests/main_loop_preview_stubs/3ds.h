#pragma once
#include <cstdint>
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int APT_HookType;
struct touchPosition { u16 px, py; };
static const u32 KEY_TOUCH = 1;
extern int g_main_loop_frames, g_main_loop_limit, g_frame_ms;
extern bool g_cache_idle_scenario;
extern int g_exit_at, g_vblank_calls, g_hid_calls, g_suspend_frame, g_suspend_at;
extern bool g_exit_via_system, g_hook_exit, g_system_close;
inline void inject_exit_at(int stage){if(g_suspend_at==stage){g_suspend_frame=g_main_loop_frames;g_suspend_at=0;}if(g_exit_at==stage){if(g_exit_via_system)g_system_close=true;else g_hook_exit=true;}}

inline bool aptMainLoop() { inject_exit_at(1);return g_main_loop_frames++ < g_main_loop_limit; }
inline bool aptIsActive() { return g_main_loop_frames!=g_suspend_frame; }
inline bool aptShouldClose(){return g_system_close;}
inline bool aptShouldJumpToHome() { return false; }
inline void svcSleepThread(long long) {}
inline void gspWaitForVBlank() {++g_vblank_calls;inject_exit_at(2);}
inline void hidScanInput() {++g_hid_calls;inject_exit_at(3);}
inline void hidTouchRead(touchPosition *touch) { touch->px = 0; touch->py = 0; }
inline u32 hidKeysDown() { return g_cache_idle_scenario &&
    (g_main_loop_frames == 1 || g_main_loop_frames == 15) ? KEY_TOUCH : 0; }
inline u32 hidKeysHeld() { return 0; }
inline u64 osGetTime() { return (u64)g_main_loop_frames * g_frame_ms; }
