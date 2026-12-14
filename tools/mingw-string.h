#pragma once
// i686 Clang omits the empty iterator tag in basic_string::_M_construct;
// GCC 12's prebuilt substr expects it to consume a 4-byte stack slot.
// Instantiate both the callers and callees with the same compiler.
// libstdc++ uses -1 to disable extern templates for basic_string only.
#if defined(__clang__) && defined(__MINGW32__) && defined(__i386__) && __has_include(<bits/c++config.h>)
#include <bits/c++config.h>
#ifdef __GLIBCXX__
#undef _GLIBCXX_EXTERN_TEMPLATE
#define _GLIBCXX_EXTERN_TEMPLATE -1
#endif
#endif
