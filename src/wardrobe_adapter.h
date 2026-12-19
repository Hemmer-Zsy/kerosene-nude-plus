#pragma once
#include "nudeplus.h"

namespace wardrobe {
// Bind on the script thread. Unbind only after returning outstanding clothes
// and draining the worker. The adapter never owns the host keep switches.
void bindHost(const KeroseneApiV1* api, void* ctx);
bool storyOutfitPending(const Ped&);
uint32_t verifiedLookId(const Ped&,int);
bool resumeLook(const Ped&,int,uint32_t,const std::vector<metaped::Worn>&);
}
