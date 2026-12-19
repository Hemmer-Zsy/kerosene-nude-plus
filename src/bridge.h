#pragma once
#include "nudeplus.h"
namespace bridge {
extern const KeroseneApiV1* api;
extern uintptr_t host;
extern std::wstring path;
extern bool live;
void cancelQueued();
void entered(); void drained();
bool playerKeeping();
void playerTake();
void playerDress();
void playerSetKeeping(bool on);
template<typename F> F at(size_t rva) {return reinterpret_cast<F>(host+rva);}
}

