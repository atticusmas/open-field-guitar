// The frame function's coefficients against the float formulas: prints, for every value 0..100 of tone, air, warm and
// space, the coefficients gtr_design makes (Q30). design_check.py compares them with RBJ's cookbook in float.
//   clang++ -std=c++11 -O1 -DON_MAC -I .. design_test.cpp -o /tmp/dt && /tmp/dt > coefs.csv
#include <cstdio>
#include "gtr_design.h"
int main() {
    for (int v = 0; v <= 100; ++v) {
        GtrValues gv = {75, 0, v, v, 0, v, v, 4, 70, 0, 0, 0, 0};
        GtrSet t;
        gtr_design(&t, &gv, 0);
        printf("tone,%d,%d", v, t.n_tone);
        for (int b = 0; b < 4; ++b) for (int i = 0; i < 5; ++i) printf(",%d", t.tone[b][i]);
        printf("\nwarm,%d", v);
        for (int b = 0; b < 2; ++b) for (int i = 0; i < 5; ++i) printf(",%d", t.warm[b][i]);
        printf("\npair,%d", v);
        for (int b = 0; b < 3; ++b) for (int i = 0; i < 5; ++i) printf(",%d", t.pair_l[b][i]);
        for (int b = 0; b < 3; ++b) for (int i = 0; i < 5; ++i) printf(",%d", t.pair_r[b][i]);
        printf("\n");
    }
    return 0;
}
