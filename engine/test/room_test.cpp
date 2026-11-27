// The engine on 20 s of a made input (noise bursts and a tone), every MODE at SPACE 0, 40 and 100, written out whole,
// so that two builds of the engine can be held to each other bit for bit (the room's sums were made a block at a time
// on 2026-11-24: built once with the engine before, once after, the outputs must be the same).
//   clang++ -std=c++11 -O2 -DON_MAC -I .. room_test.cpp -o /tmp/rn && /tmp/rn > new.raw
#include <cstdio>
#include "gtr_design.h"
int main() {
    static GtrState st; static GtrSet set;
    i32 io[128];
    u32 seed = 12345;
    for (int mode = 0; mode < 5; ++mode) for (int sp = 0; sp <= 100; sp += 40) {
        GtrValues v = {75, 3, 60, 40, 50, 30, sp, mode, 70, 55, 0, 0, 0};
        gtr_design(&set, &v, 0); gtr_clear(&st); gtr_take(&st, &set);
        GtrLive lv = {v.body, v.squeeze, v.warm, v.space};
        for (int b = 0; b < 20 * 689 / 15; ++b) {
            for (int i = 0; i < 64; ++i) {
                seed = seed * 1664525u + 1013904223u;
                i32 n = ((i32)seed >> 4) >> ((b / 100) % 3 ? 3 : 0);
                i32 t = (i32)(((b * 64 + i) * 2 % 200) - 100) * 4000000;
                io[2 * i] = (n >> 1) + t; io[2 * i + 1] = 0;
            }
            gtr_block(&st, &set, &lv, io);
            fwrite(io, 4, 128, stdout);
        }
    }
    return 0;
}
