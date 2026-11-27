// A learned file (.gir, research/guitar-engine/proto/learn_ir.py) through the unit's loader (gtr_design.h), on the Mac:
// prints what it read, the taps reversed back, for gir_check.py to hold against the file. Broken copies must be refused.
//   clang++ -std=c++11 -O1 -DON_MAC -I .. gir_test.cpp -o /tmp/gt && /tmp/gt FILE.gir
#include <cstdio>
#include <cstring>
#include "gtr_design.h"
int main(int argc, char** argv) {
    static unsigned char b[4096]; static GtrLearned l;
    FILE* f = fopen(argv[1], "rb"); int n = (int)fread(b, 1, sizeof b, f); fclose(f);
    if (!gtr_learned_load(&l, b, n)) { printf("refused\n"); return 1; }
    printf("taps %d shift %d biquads %d unity %d gain %d %d\n", l.taps, l.shift, l.n_bq, l.unity, l.gain.m, l.gain.e);
    for (int i = 0; i < l.n_bq; ++i) printf("bq %d %d %d %d %d\n", l.bq[i][0], l.bq[i][1], l.bq[i][2], l.bq[i][3], l.bq[i][4]);
    printf("taps");
    for (int j = 0; j < l.taps; ++j) printf(" %d", l.hr[l.taps - 1 - j]);
    printf("\n");
    int bad = 0;   // broken copies
    unsigned char c[4096];
    memcpy(c, b, n); c[0] = 'X'; bad += gtr_learned_load(&l, c, n);
    memcpy(c, b, n); bad += gtr_learned_load(&l, c, n - 1);
    memcpy(c, b, n); c[6] = 0x01; c[7] = 0x08; bad += gtr_learned_load(&l, c, n);   // 2049 taps
    memcpy(c, b, n); c[8] = 5; bad += gtr_learned_load(&l, c, n);                  // 5 biquads
    printf("broken copies taken: %d (of 4)\n", bad);
    return bad;
}
