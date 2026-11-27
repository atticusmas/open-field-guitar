/* The learned body's FIR, two outputs at a time on the two multiply-accumulators (bf707).
 *
 *   void gtr_fir_pairs(const short* x, const short* hr, int taps, int* y, int n);
 *
 * y[i] = sum over j < taps of hr[j] * x[i + j], for i = 0 .. n - 1 (n even, taps even), Q15 x Q15 into Q31 in the
 * 40-bit accumulators, saturated to 32 bits. x is 4-byte aligned; it and hr are read two halfwords past their ends.
 * A pair of outputs costs `taps` cycles in the inner loop (two taps a cycle pair for two outputs: half a cycle a tap
 * an output): R0 holds the window x[i + j], x[i + j + 1] in its halves and slides one halfword a step, R1 two taps.
 * gtr_engine.h (ON_MAC) has the same sum. From research/guitar-engine/c/, unchanged.
 */
.text
.align 4
.global _gtr_fir_pairs
.type _gtr_fir_pairs, STT_FUNC
_gtr_fir_pairs:
    [--SP] = (P5:3);
    P3 = [SP + 24];                     /* y: the 4th argument, behind our 12 bytes */
    P4 = [SP + 28];                     /* n */
    P5 = R0;                            /* x + i */
    P1 = R1;                            /* hr */
    R2 >>= 1;
    P2 = R2;                            /* taps / 2 */
    P4 = P4 >> 1;                       /* n / 2 */
    LSETUP (.Lo_start, .Lo_end) LC1 = P4;
.Lo_start:
    I0 = P5;
    I1 = P1;
    R0 = [I0++];                        /* x[i], x[i + 1] */
    A1 = A0 = 0 || R1 = [I1++];         /* hr[0], hr[1] */
    LSETUP (.Li_start, .Li_end) LC0 = P2;
.Li_start:
    A0 += R0.L * R1.L, A1 += R0.H * R1.L || R0.L = W[I0++];
.Li_end:
    A0 += R0.H * R1.H, A1 += R0.L * R1.H || R0.H = W[I0++] || R1 = [I1++];
    R3 = A1, R2 = A0;
    [P3++] = R2;
    [P3++] = R3;
.Lo_end:
    P5 += 4;
    (P5:3) = [SP++];
    RTS;
.size _gtr_fir_pairs, .-_gtr_fir_pairs
