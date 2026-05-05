/*
 * sreg.c  –  Package 3 Status Register (SREG) update helpers
 *
 * SREG layout (bits 7:5 always 0):
 *   bit 4 = C (Carry)
 *   bit 3 = V (Two's complement Overflow)
 *   bit 2 = N (Negative)
 *   bit 1 = S (Sign = N XOR V)
 *   bit 0 = Z (Zero)
 *
 * Flag update rules per instruction:
 *   C  : ADD only
 *   V  : ADD, SUB
 *   N  : ADD, SUB, MUL, ANDI, EOR, SLC, SRC
 *   S  : ADD, SUB  (S = N XOR V)
 *   Z  : ADD, SUB, MUL, ANDI, EOR, SLC, SRC
 *
 * Important: a flag is ONLY updated by its own related instructions.
 * Other instructions must NOT change flags they don't own.
 */

#include "processor.h"

extern Processor cpu;   /* defined in main.c */

/* -------------------------------------------------------
 * Carry flag helper (Package 3 uses 8-bit registers)
 * Check bit 8 of the unsigned 16-bit sum/operation.
 * ------------------------------------------------------- */
static int compute_carry_add(uint8_t a, uint8_t b)
{
    /* Promote to unsigned int, add, check bit 8 */
    unsigned int ua = (unsigned int)(uint8_t)a;
    unsigned int ub = (unsigned int)(uint8_t)b;
    unsigned int result = ua + ub;
    return (result & 0x100) ? 1 : 0;
}

/* -------------------------------------------------------
 * Overflow for addition
 * Both operands same sign AND result has opposite sign.
 * ------------------------------------------------------- */
static int compute_overflow_add(uint8_t a, uint8_t b, uint8_t res)
{
    int sa  = (a   >> 7) & 1;
    int sb  = (b   >> 7) & 1;
    int sr  = (res >> 7) & 1;
    if (sa == sb && sa != sr) return 1;
    return 0;
}

/* -------------------------------------------------------
 * Overflow for subtraction (a - b)
 * Signs differ AND result sign == sign of subtrahend (b).
 * ------------------------------------------------------- */
static int compute_overflow_sub(uint8_t a, uint8_t b, uint8_t res)
{
    int sa  = (a   >> 7) & 1;
    int sb  = (b   >> 7) & 1;
    int sr  = (res >> 7) & 1;
    if (sa != sb && sr == sb) return 1;
    return 0;
}

/* -------------------------------------------------------
 * sreg_update_add  –  called after ADD R1 R2 (R1 = R1 + R2)
 * Updates: C, V, N, S, Z
 * ------------------------------------------------------- */
void sreg_update_add(uint8_t a, uint8_t b, uint8_t res)
{
    /* Preserve bits 7:5 (must stay 0), then recompute all 5 flags */
    cpu.SREG &= 0xE0;   /* clear bits 4:0 */

    /* Z */
    if (res == 0)                        cpu.SREG |= (1 << FLAG_Z);
    /* N */
    if ((res >> 7) & 1)                  cpu.SREG |= (1 << FLAG_N);
    /* C */
    if (compute_carry_add(a, b))         cpu.SREG |= (1 << FLAG_C);
    /* V */
    if (compute_overflow_add(a, b, res)) cpu.SREG |= (1 << FLAG_V);
    /* S = N XOR V */
    {
        int n = (cpu.SREG >> FLAG_N) & 1;
        int v = (cpu.SREG >> FLAG_V) & 1;
        if (n ^ v) cpu.SREG |= (1 << FLAG_S);
    }
}

/* -------------------------------------------------------
 * sreg_update_sub  –  called after SUB R1 R2 (R1 = R1 - R2)
 * Updates: V, N, S, Z  (C is NOT updated by SUB in pkg 3)
 * ------------------------------------------------------- */
void sreg_update_sub(uint8_t a, uint8_t b, uint8_t res)
{
    /* We only touch V, N, S, Z — preserve C and bits 7:5 */
    /* Clear only the flags we own */
    cpu.SREG &= ~((1 << FLAG_Z) | (1 << FLAG_N) | (1 << FLAG_V) | (1 << FLAG_S));
    cpu.SREG &= 0xE0 | (1 << FLAG_C);   /* keep C, zero bits 7:5 */

    /* Z */
    if (res == 0)                        cpu.SREG |= (1 << FLAG_Z);
    /* N */
    if ((res >> 7) & 1)                  cpu.SREG |= (1 << FLAG_N);
    /* V */
    if (compute_overflow_sub(a, b, res)) cpu.SREG |= (1 << FLAG_V);
    /* S = N XOR V */
    {
        int n = (cpu.SREG >> FLAG_N) & 1;
        int v = (cpu.SREG >> FLAG_V) & 1;
        if (n ^ v) cpu.SREG |= (1 << FLAG_S);
    }
}

/* -------------------------------------------------------
 * sreg_update_nz  –  called after MUL, ANDI, EOR, SLC, SRC
 * Updates: N, Z only  (C, V, S are NOT touched)
 * ------------------------------------------------------- */
void sreg_update_nz(uint8_t res)
{
    /* Clear only N and Z, preserve everything else */
    cpu.SREG &= ~((1 << FLAG_Z) | (1 << FLAG_N));
    cpu.SREG &= 0xE0 | (1 << FLAG_C) | (1 << FLAG_V) | (1 << FLAG_S);

    if (res == 0)       cpu.SREG |= (1 << FLAG_Z);
    if ((res >> 7) & 1) cpu.SREG |= (1 << FLAG_N);
}
