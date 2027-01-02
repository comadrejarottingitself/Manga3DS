#pragma once
namespace browser_exit_policy {
// An empty selection is not an exit request. Only explicit confirmation or
// APT's close/exit signal may leave the application.
inline bool ShouldExit(bool empty,bool explicitQuit,bool aptExit){return empty&&(explicitQuit||aptExit);}
}
