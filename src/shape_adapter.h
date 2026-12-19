#pragma once
#include "kerosene.h"
#include "nudeplus.h"

namespace bodyshape {
// Host bridge owns registration and quiescence. There is no game hook in this unit.
// poseAfter is called on a pose worker only after the original host callback.
// Call off() on the script thread before disabling, and shutdown() only on detach.
// On the script thread after the official bodyshape::tick, once per attachment.
bool activatePose(void* install) noexcept;
// Normal disable on the script thread, while the verified host is present.
// Do not call from the loader, the reload callback, or a pose worker.
void poseDetach() noexcept;
void poseAttached(bool attached) noexcept;
void poseAfter(uintptr_t skel) noexcept;
bool poseConnected() noexcept;
}

