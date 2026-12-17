#pragma once

// hang-watch-v1: when the window thread stops pumping messages for 3 s (Windows shows
// "Not responding" at 5 s), write every thread's call stack to aimval-hang-<time>.txt next to
// the exe, once per stall. Armed by the first beat, so startup setup is not reported.
namespace aimval {

void hang_watch_start();
void hang_watch_beat() noexcept;

}  // namespace aimval
