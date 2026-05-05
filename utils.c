/*
 * utils.c  -  Package 3 printing helpers
 *
 * Uses plain ASCII only (no Unicode box-drawing) for cross-platform
 * compatibility (Windows terminal, Linux, etc.).
 */

#include "processor.h"
#include <stdio.h>

void print_cycle_header(int cycle)
{
    printf("\n+------------------------------------------------+\n");
    printf("|            CLOCK CYCLE  %-4d                   |\n", cycle);
    printf("+------------------------------------------------+\n");
}

static void print_sreg_line(uint8_t sreg)
{
    printf("  SREG = 0x%02X  [ C=%d | V=%d | N=%d | S=%d | Z=%d ]\n",
           sreg,
           (sreg >> FLAG_C) & 1,
           (sreg >> FLAG_V) & 1,
           (sreg >> FLAG_N) & 1,
           (sreg >> FLAG_S) & 1,
           (sreg >> FLAG_Z) & 1);
}

/* Called from pipeline.c whenever SREG changes */
void print_sreg_update(uint8_t sreg)
{
    printf("  >>> SREG UPDATE: 0x%02X  [ C=%d | V=%d | N=%d | S=%d | Z=%d ]\n",
           sreg,
           (sreg >> FLAG_C) & 1,
           (sreg >> FLAG_V) & 1,
           (sreg >> FLAG_N) & 1,
           (sreg >> FLAG_S) & 1,
           (sreg >> FLAG_Z) & 1);
}

static void decode_word(uint16_t w, char *buf, int buflen)
{
    const char *mn[] = {
        "ADD","SUB","MUL","MOVI","BEQZ","ANDI",
        "EOR","BR" ,"SLC","SRC" ,"LDR" ,"STR"
    };

    uint8_t opc = (w >> 12) & 0xF;
    uint8_t r1  = (w >>  6) & 0x3F;
    uint8_t r2  =  w        & 0x3F;
    int8_t  imm = (int8_t)((r2 & 0x20) ? (r2 | 0xC0) : r2);

    if (opc > OP_STR) {
        snprintf(buf, (size_t)buflen, "unknown(opc=%d)", opc);
        return;
    }

    int is_r = (opc == OP_ADD || opc == OP_SUB || opc == OP_MUL ||
                opc == OP_EOR || opc == OP_BR);

    if (is_r)
        snprintf(buf, (size_t)buflen, "%-5s R%d, R%d", mn[opc], r1, r2);
    else
        snprintf(buf, (size_t)buflen, "%-5s R%d, %d",  mn[opc], r1, (int)imm);
}

void print_final_state(Processor *p)
{
    int  i;
    char dbuf[64];

    printf("\n");
    printf("+======================================================+\n");
    printf("|               FINAL PROCESSOR STATE                 |\n");
    printf("+======================================================+\n");

    printf("\n--- Special Registers ---\n");
    printf("  PC   = %d\n", p->PC);
    print_sreg_line(p->SREG);

    printf("\n--- General-Purpose Registers (R0 to R63) ---\n");
    for (i = 0; i < GPR_COUNT; i++) {
        printf("  R%-2d = %4d (0x%02X)", i, p->R[i], p->R[i]);
        if ((i + 1) % 4 == 0) printf("\n");
        else                   printf("  |");
    }
    printf("\n");

    printf("\n--- Instruction Memory (1024 x 16-bit words) ---\n");
    printf("  Addr  | Hex    | Binary (opc|r1|r2/imm)  | Assembly\n");
    printf("  ------+--------+-------------------------+------------------\n");
    for (i = 0; i < INST_MEM_SIZE; i++) {
        if (i < p->num_instructions || p->inst_mem[i] != 0) {
            uint16_t w = p->inst_mem[i];
            decode_word(w, dbuf, sizeof(dbuf));
            printf("  [%04d] | 0x%04X | ", i, w);
            int b;
            for (b = 15; b >= 0; b--) {
                printf("%d", (w >> b) & 1);
                if (b == 12 || b == 6) printf("|");
            }
            printf(" | %s\n", dbuf);
        }
    }

    printf("\n--- Data Memory (2048 x 8-bit bytes) ---\n");
    int any = 0;
    for (i = 0; i < DATA_MEM_SIZE; i++) {
        if (p->data_mem[i] != 0) {
            printf("  data_mem[%04d] = %4d  (0x%02X)\n",
                   i, p->data_mem[i], p->data_mem[i]);
            any = 1;
        }
    }
    if (!any) printf("  (all data memory locations contain 0)\n");

    printf("\n+======================================================+\n");
    printf("|                  END OF STATE DUMP                  |\n");
    printf("+======================================================+\n\n");
}
