// The engine's code built for the Mac (gtr_engine.h with ON_MAC: the same steps as the unit's, the assembly kernels
// modelled exactly) run on a capture's input from a cleared state, and held to the capture's output sample for sample:
// says whether the unit-side output (from the emulator) is bit for bit the Mac build's.
//   clang++ -std=c++11 -O2 -DON_MAC -I .. host_engine.cpp -o /tmp/he
//   /tmp/he CAPTURE.raw body model tone air squeeze warm space mode lowcut quack [mine1.gir]
#include <cstdio>
#include <cstdlib>
#include <vector>
#include "gtr_design.h"
int main(int argc, char** argv) {
    FILE* f = fopen(argv[1], "rb");
    std::vector<i32> cap;
    i32 w[3];
    while (fread(w, 4, 3, f) == 3) { cap.push_back(w[0]); cap.push_back(w[1]); cap.push_back(w[2]); }
    fclose(f);
    GtrValues v = {atoi(argv[2]), atoi(argv[3]), atoi(argv[4]), atoi(argv[5]), atoi(argv[6]), atoi(argv[7]), atoi(argv[8]),
                   atoi(argv[9]), atoi(argv[10]), atoi(argv[11]), 0, 0, 0};
    static GtrLearned learned[4]; const GtrLearned* L[4] = {0, 0, 0, 0};
    if (argc > 12) { static unsigned char b[4096]; FILE* g = fopen(argv[12], "rb"); int n = (int)fread(b, 1, sizeof b, g); fclose(g); if (gtr_learned_load(&learned[0], b, n)) L[0] = &learned[0]; }
    static GtrState st; static GtrSet set;
    gtr_design(&set, &v, L);
    gtr_clear(&st); gtr_take(&st, &set);
    GtrLive lv = {v.body, v.squeeze, v.warm, v.space};
    const size_t frames = cap.size() / 3, blocks = frames / 64;
    size_t diff = 0, first = (size_t)-1; long long worst = 0;
    i32 io[128];
    for (size_t b = 0; b < blocks; ++b) {
        for (int i = 0; i < 64; ++i) { io[2 * i] = cap[3 * (64 * b + i)]; io[2 * i + 1] = 0; }
        gtr_block(&st, &set, &lv, io);
        for (int i = 0; i < 64; ++i) for (int c = 0; c < 2; ++c) {
            long long d = (long long)io[2 * i + c] - cap[3 * (64 * b + i) + 1 + c];
            if (d) { ++diff; if (first == (size_t)-1) first = 64 * b + i; if (llabs(d) > worst) worst = llabs(d); }
        }
    }
    printf("%zu blocks: %zu samples differ from the Mac build", blocks, diff);
    if (diff) printf(" (the first at frame %zu, the most %lld)", first, worst);
    printf("\n");
    return diff ? 1 : 0;
}
