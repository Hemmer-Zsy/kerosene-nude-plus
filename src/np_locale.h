#pragma once
#include <string>
#define NUDE_PLUS_VERSION "1.0"
namespace nptext {
const char* L(const char* key);
std::string message(const char* source);
bool sync();
const char* initialName();
bool title();
bool chinese();
const char* language();
}
