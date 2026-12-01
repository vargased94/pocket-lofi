#pragma once

// The console's glibc is not verified yet (S0-01). Recent glibc gives pow, exp
// (2.29) and powf (2.27) new symbol versions; binding them to the aarch64
// baseline (2.17) keeps the port loadable on older firmware. Only the FX
// headers call these functions, and they include this file. No effect elsewhere.
#if defined(__linux__) && defined(__aarch64__) && defined(__GLIBC__)
__asm__(".symver pow,pow@GLIBC_2.17");
__asm__(".symver exp,exp@GLIBC_2.17");
__asm__(".symver powf,powf@GLIBC_2.17");
#endif
