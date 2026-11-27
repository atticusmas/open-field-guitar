/* The guitar packs' one place in OS 1.7.3+0 (profile.json): G1, 0x8d504b78, in TE's AMP path (0x8d504a80).
 *
 * What stands there: the load of the synth's first voice word (0x84a03c4c) into P1, the first of the steps that call
 * that voice's render on the input block (the render is word +8 of the voice object's table; the AMP path loads R0,
 * R1 and R2 itself right after, and R0 is the same voice word read again). The loader puts a call of gtr_g1 in its
 * place. gtr_g1 sets P1 as the load did, or to our own voice object when the synth slot that plays has its bit in
 * gtr_slots: then the AMP path calls our render on the input block in place of TE's.
 *
 * What is live there (read in the AMP path, 2026-11-24): the code behind sets R0, R1, R2 and P1 again before it reads
 * them and P0, P2, R3 and CC later; it reads P3, P4, P5 and R6 after the render's call (kept by every function, so by
 * us). RETS is the AMP path's own call's, saved by its LINK, and the render's call overwrites it anyway. Two ways reach
 * the place (the fall-through and a jump from 0x8d504b64 when no LFO runs): nothing more is live on either. So the
 * routine may change P1 and nothing else; it keeps R0, R1 and ASTAT too, to be safe. No call, no hardware loop.
 *
 *   gtr_slots:  bit n set: synth slot n plays the guitar engine (the frame function writes it, a single word)
 *   gtr_object: our voice object; its first word points at a table whose word +8 is our render
 */
.text
.align 2
.global _gtr_g1
.type _gtr_g1, STT_FUNC
_gtr_g1:
    [--SP] = ASTAT;
    [--SP] = R0;
    [--SP] = R1;
    P1.H = 0x84a0;
    P1.L = 0x1524;                      /* the synth slot that plays (the AMP path's own index of the knob words) */
    R0 = [P1];
    P1.H = gtr_slots;
    P1.L = gtr_slots;
    R1 = [P1];
    R1 >>= R0;
    CC = BITTST (R1, 0);
    R1 = [SP++];
    R0 = [SP++];
    IF CC JUMP .Lours;
    P1.H = 0x84a0;
    P1.L = 0x3c4c;
    P1 = [P1];                          /* what stood here: the first voice word, TE's */
    ASTAT = [SP++];
    RTS;
.Lours:
    P1.H = gtr_object;
    P1.L = gtr_object;
    ASTAT = [SP++];
    RTS;
.size _gtr_g1, .-_gtr_g1
