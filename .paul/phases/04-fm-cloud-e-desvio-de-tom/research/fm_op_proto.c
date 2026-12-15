#include <stdint.h>
extern const float npiq_fm_sine[1025];
#define N 1024u
/* A: float phase, mod input, env ramp, accumulate */
__attribute__((noinline)) float opA(float *restrict out, const float *restrict mod, float p, float c, float m, float d, uint32_t k)
{ uint32_t i; for (i = 0; i < k; i++) { float y; int32_t j; const float *t;
    p += c; y = p + mod[i]; j = (int32_t)y; t = &npiq_fm_sine[(uint32_t)j & (N-1u)];
    out[i] += m * (t[0] + (y - (float)j) * (t[1] - t[0])); m += d; } return p; }
/* B: no env ramp (level constant over the tick) */
__attribute__((noinline)) float opB(float *restrict out, const float *restrict mod, float p, float c, float m, uint32_t k)
{ uint32_t i; for (i = 0; i < k; i++) { float y; int32_t j; const float *t;
    p += c; y = p + mod[i]; j = (int32_t)y; t = &npiq_fm_sine[(uint32_t)j & (N-1u)];
    out[i] += m * (t[0] + (y - (float)j) * (t[1] - t[0])); } return p; }
/* C: integer phase Q22 (10 bits index), mod as int */
__attribute__((noinline)) uint32_t opC(float *restrict out, const int32_t *restrict mod, uint32_t p, uint32_t c, float m, float d, uint32_t k)
{ uint32_t i; for (i = 0; i < k; i++) { uint32_t y, j; const float *t;
    p += c; y = p + (uint32_t)mod[i]; j = y >> 22; t = &npiq_fm_sine[j];
    out[i] += m * (t[0] + (float)(y & 0x3FFFFFu) * (1.0f/4194304.0f) * (t[1] - t[0])); m += d; } return p; }
/* E: first op of a stack (no mod input), write not add */
__attribute__((noinline)) float opE(float *restrict out, float p, float c, float m, float d, uint32_t k)
{ uint32_t i; for (i = 0; i < k; i++) { int32_t j; const float *t;
    p += c; j = (int32_t)p; t = &npiq_fm_sine[(uint32_t)j & (N-1u)];
    out[i] = m * (t[0] + (p - (float)j) * (t[1] - t[0])); m += d; } return p; }
/* F: feedback op (recursive), writes */
__attribute__((noinline)) float opF(float *restrict out, float p, float c, float m, float d, float fbc, float *f, uint32_t k)
{ uint32_t i; float f1 = f[0], f2 = f[1]; for (i = 0; i < k; i++) { float y, u; int32_t j; const float *t;
    p += c; y = p + fbc * (f1 + f2); j = (int32_t)y; t = &npiq_fm_sine[(uint32_t)j & (N-1u)];
    u = m * (t[0] + (y - (float)j) * (t[1] - t[0])); f2 = f1; f1 = u; out[i] = u; m += d; } f[0]=f1; f[1]=f2; return p; }
