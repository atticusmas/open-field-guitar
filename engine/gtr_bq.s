/* A biquad over a block, in place (bf707), the classic multiply-accumulators doing 32 x 32 products.
 *
 *   void gtr_bq_block_asm(Bq* q, int* v, int n);      q: b0 b1 b2 a1 a2 (Q30), then x1 x2 y1 y2 (Q31); n even
 *
 * y = 2 (b0 x + b1 x1 + b2 x2 - a1 y1 - a2 y2): A0 takes the five products' high halves (fractional), A1 their cross
 * products (mixed: signed high half by unsigned low half) from 0x18000, A1 >>> 15 into A0, out as 32 bits and
 * doubled (with saturation). The low halves' products are left out: they would add 2.5 steps of the last bit on average, so A1 starts at
 * that plus half a step for the rounding (3 steps, 0x18000 in A1's units). Without it every frame is cut the same way
 * and a low biquad's feedback (1 + a1 + a2 near 0) turns the bias into an offset. gtr_engine.h (ON_MAC) does the same
 * sum on the Mac.
 *
 * guitar 5: two frames a pass, the registers' roles taken in turn instead of moved (the state's four moves a frame
 * gone), the new frame read into x2's register as x2's last product is made, the rounding word kept in a register:
 * 29 instructions for two frames where guitar 4 took 38. The products and their sums are guitar 4's, in another
 * order (the accumulators hold every sum exactly: five products of at most 2^31 each in 40 bits), so the output is the
 * same bit for bit. The coefficients come round on a circular buffer of five words on the stack in the order b2, b0,
 * b1, -a1, -a2. Frame A: x1 R3, x2 R4, y1 R5, y2 R6; frame B: x1 R4, x2 R3, y1 R6, y2 R5. n must be even (the engine's
 * blocks are 64 frames).
 */
.text
.align 4
.global _gtr_bq_block_asm
.type _gtr_bq_block_asm, STT_FUNC
_gtr_bq_block_asm:
    [--SP] = (R7:4);
    P1 = R0;
    P0 = R1;
    R2 >>= 1;
    P2 = R2;                            /* n / 2: two frames a pass */
    SP += -20;
    R0 = [P1 + 8];
    [SP] = R0;                          /* b2 */
    R0 = [P1];
    [SP + 4] = R0;                      /* b0 */
    R0 = [P1 + 4];
    [SP + 8] = R0;                      /* b1 */
    R0 = [P1 + 12];
    R0 = -R0;
    [SP + 12] = R0;                     /* -a1 */
    R0 = [P1 + 16];
    R0 = -R0;
    [SP + 16] = R0;                     /* -a2 */
    I0 = SP;
    B0 = SP;
    L0 = 20;
    R2.H = 0x1;
    R2.L = 0x8000;                      /* the rounding word, 0x18000: A1 starts there at every frame (see above) */
    R3 = [P1 + 20];                     /* x1 */
    R4 = [P1 + 24];                     /* x2 */
    R5 = [P1 + 28];                     /* y1 */
    R6 = [P1 + 32];                     /* y2 */
    R0 = [I0++];                        /* b2 */
    LSETUP (.Lb_s, .Lb_e) LC0 = P2;
.Lb_s:
    /* frame A: x1 R3, x2 R4, y1 R5, y2 R6; its y into R6 */
    A1 = R2 || R1 = [I0++];                               /* b0 */
    A0 = R4.H * R0.H, A1 += R4.H * R0.L (M);              /* x2 b2 */
    A1 += R0.H * R4.L (M) || R4 = [P0] || R0 = [I0++];    /* x read into x2's place; b1 */
    A0 += R4.H * R1.H, A1 += R4.H * R1.L (M);             /* x b0 */
    A1 += R1.H * R4.L (M) || R1 = [I0++];                 /* -a1 */
    A0 += R3.H * R0.H, A1 += R3.H * R0.L (M);             /* x1 b1 */
    A1 += R0.H * R3.L (M) || R0 = [I0++];                 /* -a2 */
    A0 += R5.H * R1.H, A1 += R5.H * R1.L (M);             /* y1 (-a1) */
    A1 += R1.H * R5.L (M);
    A0 += R6.H * R0.H, A1 += R6.H * R0.L (M);             /* y2 (-a2) */
    A1 += R0.H * R6.L (M) || R0 = [I0++];                 /* b2 */
    A1 = A1 >>> 15;
    R6 = (A0 += A1);
    R6 = R6 << 1 (S);                                     /* doubled with saturation: a wrap here fed back and rang for good */
    /* frame B: x1 R4, x2 R3, y1 R6, y2 R5; its y into R5 */
    A1 = R2 || [P0++] = R6 || R1 = [I0++];                /* frame A's y out; b0 */
    A0 = R3.H * R0.H, A1 += R3.H * R0.L (M);              /* x2 b2 */
    A1 += R0.H * R3.L (M) || R3 = [P0] || R0 = [I0++];    /* x read into x2's place; b1 */
    A0 += R3.H * R1.H, A1 += R3.H * R1.L (M);             /* x b0 */
    A1 += R1.H * R3.L (M) || R1 = [I0++];                 /* -a1 */
    A0 += R4.H * R0.H, A1 += R4.H * R0.L (M);             /* x1 b1 */
    A1 += R0.H * R4.L (M) || R0 = [I0++];                 /* -a2 */
    A0 += R6.H * R1.H, A1 += R6.H * R1.L (M);             /* y1 (-a1) */
    A1 += R1.H * R6.L (M);
    A0 += R5.H * R0.H, A1 += R5.H * R0.L (M);             /* y2 (-a2) */
    A1 += R0.H * R5.L (M) || R0 = [I0++];                 /* b2 */
    A1 = A1 >>> 15;
    R5 = (A0 += A1);
    R5 = R5 << 1 (S);
.Lb_e:
    MNOP || [P0++] = R5;                                  /* frame B's y out */
    /* after frame B the roles are frame A's again: x1 R3, x2 R4, y1 R5, y2 R6 */
    [P1 + 20] = R3;
    [P1 + 24] = R4;
    [P1 + 28] = R5;
    [P1 + 32] = R6;
    L0 = 0;
    SP += 20;
    (R7:4) = [SP++];
    RTS;
.size _gtr_bq_block_asm, .-_gtr_bq_block_asm
