#pragma once
class Prefs { public: bool fixed_layout_wide_top_screen=false; void RequestWrite() {} bool FlushPendingWrite(bool) { return false; } };
