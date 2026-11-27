/* A biquad over a block, in place (bf707), the classic multiply-accumulators doing 32 x 32 products.
 *
 *   void gtr_bq_block_asm(Bq* q, int* v, int n);      q: b0 b1 b2 a1 a2 (Q30), then x1 x2 y1 y2 (Q31)
 *
 * y = 2 (b0 x + b1 x1 + b2 x2 - a1 y1 - a2 y2): A0 takes the five products' high halves (fractional), A1 their cross
 * products (mixed: signed high half by unsigned low half) from 0x18000, A1 >>> 15 into A0, out as 32 bits and
 * doubled (with saturation). The low halves' products are left out: they would add 2.5 steps of the last bit on average, so A1 starts at
 * that plus half a step for the rounding (3 steps, 0x18000 in A1's units). Without it every frame is cut the same way
 * and a low biquad's feedback (1 + a1 + a2 near 0) turns the bias into an offset. gtr_engine.h (ON_MAC) does the same
 * sum on the Mac. 16 cycles a frame by count; the coefficients come round on a circular
 * buffer of five words on the stack (a1, a2 negated there).
 */
.text
.align 4
.global _gtr_bq_block_asm
.type _gtr_bq_block_asm, STT_FUNC
_gtr_bq_block_asm:
    [--SP] = (R7:4);
    P1 = R0;
    P0 = R1;
    P2 = R2;                            /* n */
    SP += -24;
    R0 = [P1];
    [SP] = R0;
    R0 = [P1 + 4];
    [SP + 4] = R0;
    R0 = [P1 + 8];
    [SP + 8] = R0;
    R0 = [P1 + 12];
    R0 = -R0;
    [SP + 12] = R0;
    R0 = [P1 + 16];
    R0 = -R0;
    [SP + 16] = R0;
    R0.H = 0x1;
    R0.L = 0x8000;
    [SP + 20] = R0;                     /* the rounding word, 0x18000 */
    I0 = SP;
    B0 = SP;
    L0 = 20;
    I1 = SP;
    M1 = 20;
    I1 += M1;                           /* the rounding word */
    R4 = [P1 + 20];                     /* x1 */
    R5 = [P1 + 24];                     /* x2 */
    R6 = [P1 + 28];                     /* y1 */
    R7 = [P1 + 32];                     /* y2 */
    R0 = [I0++];                        /* b0 */
    R2 = [I1];                          /* A1 starts at three steps of the cut (0x18000): see above */
    LSETUP (.Lb_s, .Lb_e) LC0 = P2;
.Lb_s:
    A1 = R2 || R3 = [P0] || R1 = [I0++];
    A0 = R3.H * R0.H, A1 += R3.H * R0.L (M);
    A1 += R0.H * R3.L (M) || R0 = [I0++];
    A0 += R4.H * R1.H, A1 += R4.H * R1.L (M);
    A1 += R1.H * R4.L (M) || R1 = [I0++];
    A0 += R5.H * R0.H, A1 += R5.H * R0.L (M);
    A1 += R0.H * R5.L (M) || R0 = [I0++];
    A0 += R6.H * R1.H, A1 += R6.H * R1.L (M);
    A1 += R1.H * R6.L (M);
    A0 += R7.H * R0.H, A1 += R7.H * R0.L (M);
    A1 += R0.H * R7.L (M) || R0 = [I0++];
    A1 = A1 >>> 15;
    R2 = (A0 += A1);
    R2 = R2 << 1 (S);                      /* doubled with saturation: a wrap here fed back and rang for good */
    R5 = R4;
    R4 = R3;
    R7 = R6;
    R6 = R2;
.Lb_e:
    MNOP || [P0++] = R2 || R2 = [I1];
    [P1 + 20] = R4;
    [P1 + 24] = R5;
    [P1 + 28] = R6;
    [P1 + 32] = R7;
    L0 = 0;
    SP += 24;
    (R7:4) = [SP++];
    RTS;
.size _gtr_bq_block_asm, .-_gtr_bq_block_asm
