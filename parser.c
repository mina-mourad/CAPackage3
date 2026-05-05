/*
 * parser.c  –  Package 3 instruction parser
 *
 * Reads assembly from a text file, encodes each instruction into a
 * 16-bit word (4-bit OPCODE | 6-bit R1 | 6-bit R2_or_IMM) and stores
 * it in the Harvard instruction memory.
 *
 * Rules from spec:
 *   R-Format:  OPCODE(4) | R1(6) | R2(6)
 *   I-Format:  OPCODE(4) | R1(6) | IMMEDIATE(6)  [signed, 2's complement]
 *
 *   NO field information is kept after parsing – the raw 16-bit word is
 *   stored, and the decode stage re-derives all fields from the word.
 *
 *   Immediate values are signed 6-bit (range -32 .. 31).
 *   Shift immediates (SLC, SRC) are always positive.
 */

#include "processor.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>

/* -------------------------------------------------------
 * Helper: parse a register token like "R0", "R63"
 * Returns register index 0-63, or -1 on error.
 * ------------------------------------------------------- */
static int parse_reg(const char *tok)
{
    if (tok == NULL) return -1;
    if (tok[0] != 'R' && tok[0] != 'r') return -1;
    int idx = atoi(tok + 1);
    if (idx < 0 || idx > 63) {
        fprintf(stderr, "Parser error: register index %d out of range (R0-R63)\n", idx);
        exit(1);
    }
    return idx;
}

/* -------------------------------------------------------
 * Helper: strip trailing whitespace / newline
 * ------------------------------------------------------- */
static void strip(char *s)
{
    int len = (int)strlen(s);
    while (len > 0 && (s[len-1] == '\n' || s[len-1] == '\r' ||
                        s[len-1] == ' '  || s[len-1] == '\t'))
        s[--len] = '\0';
}

/* -------------------------------------------------------
 * Encode one instruction into a 16-bit word
 * ------------------------------------------------------- */
static uint16_t encode(int opcode, int r1, int field2)
{
    /* opcode: 4 bits [15:12]
       r1:     6 bits [11:6]
       field2: 6 bits [5:0]  (register index OR signed immediate) */
    return (uint16_t)(((opcode & 0xF) << 12) |
                      ((r1     & 0x3F) << 6)  |
                       (field2  & 0x3F));
}

/* -------------------------------------------------------
 * Main parse function
 * ------------------------------------------------------- */
void parse_instructions(Processor *p, const char *filename)
{
    FILE *fp = fopen(filename, "r");
    if (!fp) {
        fprintf(stderr, "Parser error: cannot open '%s'\n", filename);
        exit(1);
    }

    char line[256];
    int  addr = 0;

    while (fgets(line, sizeof(line), fp))
    {
        strip(line);

        /* skip blank lines and comments */
        if (line[0] == '\0' || line[0] == '/' || line[0] == '#' ||
            line[0] == ';'  || line[0] == ' '  || line[0] == '\t')
            continue;

        if (addr >= INST_MEM_SIZE) {
            fprintf(stderr, "Parser warning: instruction memory full at address %d\n", addr);
            break;
        }

        /* tokenise */
        char op[16] = {0}, t1[16] = {0}, t2[16] = {0};
        int  n = sscanf(line, "%15s %15s %15s", op, t1, t2);
        if (n < 1) continue;

        /* convert mnemonic to upper case */
        for (int i = 0; op[i]; i++) op[i] = (char)toupper((unsigned char)op[i]);

        /* determine opcode */
        int opcode = -1;
        if      (strcmp(op, "ADD" ) == 0) opcode = OP_ADD;
        else if (strcmp(op, "SUB" ) == 0) opcode = OP_SUB;
        else if (strcmp(op, "MUL" ) == 0) opcode = OP_MUL;
        else if (strcmp(op, "MOVI") == 0) opcode = OP_MOVI;
        else if (strcmp(op, "BEQZ") == 0) opcode = OP_BEQZ;
        else if (strcmp(op, "ANDI") == 0) opcode = OP_ANDI;
        else if (strcmp(op, "EOR" ) == 0) opcode = OP_EOR;
        else if (strcmp(op, "BR"  ) == 0) opcode = OP_BR;
        else if (strcmp(op, "SLC" ) == 0) opcode = OP_SLC;
        else if (strcmp(op, "SRC" ) == 0) opcode = OP_SRC;
        else if (strcmp(op, "LDR" ) == 0) opcode = OP_LDR;
        else if (strcmp(op, "STR" ) == 0) opcode = OP_STR;
        else {
            fprintf(stderr, "Parser error: unknown mnemonic '%s' on line: %s\n", op, line);
            exit(1);
        }

        int r1 = 0, field2 = 0;

        switch (opcode) {
            /* ---- R-Format instructions ---- */
            case OP_ADD:   /* ADD  R1 R2  */
            case OP_SUB:   /* SUB  R1 R2  */
            case OP_MUL:   /* MUL  R1 R2  */
            case OP_EOR:   /* EOR  R1 R2  */
            case OP_BR:    /* BR   R1 R2  */
                if (n < 3) { fprintf(stderr,"Parser error: '%s' needs 2 register operands\n",op); exit(1); }
                r1     = parse_reg(t1);
                field2 = parse_reg(t2);
                break;

            /* ---- I-Format instructions ---- */
            case OP_MOVI:  /* MOVI R1 IMM  */
            case OP_BEQZ:  /* BEQZ R1 IMM  */
            case OP_ANDI:  /* ANDI R1 IMM  */
            case OP_SLC:   /* SLC  R1 IMM  (unsigned shift amount) */
            case OP_SRC:   /* SRC  R1 IMM  (unsigned shift amount) */
            case OP_LDR:   /* LDR  R1 ADDRESS */
            case OP_STR:   /* STR  R1 ADDRESS */
                if (n < 3) { fprintf(stderr,"Parser error: '%s' needs a register and an immediate\n",op); exit(1); }
                r1     = parse_reg(t1);
                field2 = atoi(t2);     /* immediate (signed or unsigned) */
                /* Clamp to 6 bits */
                field2 &= 0x3F;
                break;

            default:
                fprintf(stderr, "Parser internal error: unhandled opcode %d\n", opcode);
                exit(1);
        }

        uint16_t word = encode(opcode, r1, field2);
        p->inst_mem[addr] = word;

        printf("Parser [%04d]: %-5s -> 0x%04X  (bin: ", addr, op, word);
        for (int b = 15; b >= 0; b--) {
            printf("%d", (word >> b) & 1);
            if (b == 12 || b == 6) printf("|");
        }
        printf(")\n");

        addr++;
    }

    fclose(fp);
    p->num_instructions = addr;
    printf("Parser: %d instruction(s) loaded into Harvard instruction memory.\n\n", addr);
}
