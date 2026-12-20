#ifndef _WASM_LIBC_MATH_H
#define _WASM_LIBC_MATH_H
#define HUGE_VALF __builtin_huge_valf()
#define INFINITY  __builtin_inff()
#define NAN       __builtin_nanf("")
static inline float fabsf(float x) { return __builtin_fabsf(x); }
static inline float sqrtf(float x) { return __builtin_sqrtf(x); }
static inline float floorf(float x) { return __builtin_floorf(x); }
static inline float ceilf(float x) { return __builtin_ceilf(x); }
static inline float fmaxf(float a, float b) { return a > b ? a : b; }
static inline float fminf(float a, float b) { return a < b ? a : b; }
#define isfinite(x) __builtin_isfinite(x)
float  roundf(float x);
static inline long lroundf(float x) { return (long)roundf(x); }
float  fmodf(float x, float y);
float  sinf(float x);
float  cosf(float x);
float  atan2f(float y, float x);
float  expf(float x);
float  powf(float x, float y);
double floor(double x);
double fabs(double x);
#endif
