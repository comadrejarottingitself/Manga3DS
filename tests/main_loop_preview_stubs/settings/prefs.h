#pragma once
#include <3ds.h>
class Prefs { public: bool fixed_layout_wide_top_screen=false; void RequestWrite() {} int flush_calls=0; bool FlushPendingWrite(bool) { ++flush_calls; inject_exit_at(10); return false; } };
