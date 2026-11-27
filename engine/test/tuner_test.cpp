// The tuner on test tones and on a guitar's open strings (sines with a few harmonics), on the Mac.
//   clang++ -std=c++11 -O1 -DON_MAC -I .. tuner_test.cpp -o /tmp/tt && /tmp/tt
#include <cstdio>
#include <cmath>
#include "gtr_tuner.h"
int main() {
    static i16 ring[TUNE_RING];
    const double fs[] = {82.41, 110.0, 146.83, 196.0, 246.94, 329.63, 440.0, 445.0, 261.63 * 1.01, 659.26, 98.0 * 0.985};
    int bad = 0;
    for (double f : fs) {
        for (int i = 0; i < TUNE_RING; ++i) {
            double t = i / (double)TUNE_RATE;
            double x = 0.5 * sin(2 * M_PI * f * t) + 0.25 * sin(2 * M_PI * 2 * f * t + 0.3) + 0.12 * sin(2 * M_PI * 3 * f * t + 1.1);
            ring[i] = (i16)(x * 16000);
        }
        Tuning t = tune(ring, TUNE_RING);
        double want = 69 + 12 * log2(f / 440.0);
        int wn = (int)floor(want + 0.5); int wc = (int)lround((want - wn) * 100);
        printf("%8.2f Hz: note %d cents %+d (want %d %+d) %s\n", f, t.note, t.cents, wn, wc, (t.ok && t.note == wn && abs(t.cents - wc) <= 2) ? "ok" : "BAD");
        if (!(t.ok && t.note == wn && abs(t.cents - wc) <= 2)) ++bad;
    }
    for (int i = 0; i < TUNE_RING; ++i) ring[i] = 0;
    Tuning q = tune(ring, TUNE_RING);
    printf("silence: %s\n", q.ok ? "BAD (a reading)" : "no reading, ok");
    return bad || q.ok;
}
