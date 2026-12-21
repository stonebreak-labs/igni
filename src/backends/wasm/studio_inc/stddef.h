#pragma once

#ifndef NULL
#define NULL  ((void*)0)
#endif

#define offsetof(S, mem)  ((size_t)&(((S *)0)->mem))

typedef unsigned long size_t;
typedef long ptrdiff_t;

//

#ifndef _WCHAR_T_DEFINED
#define _WCHAR_T_DEFINED
typedef unsigned int wchar_t;
#endif

#if defined(__XCC) && !defined(_Static_assert)
#define _Static_assert(cond, msg) typedef char _iui_static_assert_shim[(cond) ? 1 : -1]
#endif
