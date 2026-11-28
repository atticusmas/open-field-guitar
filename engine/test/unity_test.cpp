// guitar 5's shortcut for a gain of 0 dB: gain_apply(x, {2^30, 0}) is x with its last bit cleared, for every x. On the
// Mac (-DON_MAC: gtr_engine.h's model of the unit's mul31 and sshl) every one of the 2^32 values; in the Blackfin
// simulator (the unit's own instructions) the edges and 4 million more. Answers 0 when every one agrees.
//   clang++ -std=c++11 -O2 -DON_MAC -I engine engine/test/unity_test.cpp -o /tmp/unity && /tmp/unity
//   SIMFLAGS="-I engine" sim-bfin/harness/simbuild.sh bf707 /tmp/unity.elf engine/test/unity_test.cpp && sim-bfin/simrun.py ...
#include "gtr_engine.h"
#ifdef ON_MAC
#include <stdio.h>
#else
#include "simio.h"
#endif
int main() {
    const Gain one = ex2(0);                                 // what gain_db(0) makes: the mantissa 2^30, no shift
    u32 bad = 0, n = 0;
    if (!gain_unity(one)) bad = 1;
#ifdef ON_MAC
    u32 x = 0;
    unsigned long long all = 0;
    do { if (gain_apply((i32)x, one) != ((i32)x & ~1)) ++bad; ++all; } while (++x != 0u);
    printf("unity %u of %llu differ\n", bad, all); (void)n;
#else
    static const i32 edge[] = {0, 1, -1, 2, -2, 3, -3, 0x7fffffff, (i32)0x80000000, 0x7ffffffe, (i32)0x80000001, 0xffff, 0x10000, -65536, -65535, 0x8000, -32768};
    for (unsigned k = 0; k < sizeof edge / sizeof edge[0]; ++k) { if (gain_apply(edge[k], one) != (edge[k] & ~1)) ++bad; ++n; }
    u32 r = 2463534242u;
    for (int k = 0; k < 4000000; ++k) { r ^= r << 13; r ^= r >> 17; r ^= r << 5; i32 v = (i32)r; if (k & 1) v >>= (r & 31); if (gain_apply(v, one) != (v & ~1)) ++bad; ++n; }
    sim_puts("unity "); sim_putu(bad); sim_puts(" of "); sim_putu(n); sim_puts(" differ\n");
#endif
    return bad ? 1 : 0;
}
