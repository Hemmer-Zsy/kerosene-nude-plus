#pragma once

#include "kerosene_addon.h"

namespace npaddon {
bool buildPanel(const KeroseneApiV1* api);
void panelTick(double now);  // monotonic seconds on the host UI fiber
void clearPanel();           // host owns and retires its menu handles
}  // namespace npaddon
