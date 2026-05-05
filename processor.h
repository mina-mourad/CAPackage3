#ifndef PROCESSOR_H
#define PROCESSOR_H

#include <stdint.h>
#include <stdbool.h>

/* ============================================================
 * Package 3: Double Big Harvard combo large arithmetic shifts
 * Harvard Architecture
 * Instruction Memory: 1024 x 16-bit words
 * Data Memory:        2048 x 8-bit bytes
 * Registers:          R0-R63 (8-bit GPRs) + SREG (8-bit) + PC (16-bit)
 * Pipeline:           3 stages: IF -> ID -> EX
 * Clock cycles:       3 + (n-1)*1
 * ============================================================ */

#define INST_MEM_SIZE  1024   /* 16-bit words */
#define DATA_MEM_SIZE  2048   /* 8-bit bytes  */
#define GPR_COUNT      64     /* R0 to R63    */

/* SREG bit positions (bit 7:5 always 0) */
#define FLAG_Z  0   /* Zero        */
#define FLAG_S  1   /* Sign        */
#define FLAG_N  2   /* Negative    */
#define FLAG_V  3   /* Overflow    */
#define FLAG_C  4   /* Carry       */

/* Instruction opcodes (0-11) */
#define OP_ADD   0
#define OP_SUB   1
#define OP_MUL   2
#define OP_MOVI  3
#define OP_BEQZ  4
#define OP_ANDI  5
#define OP_EOR   6
#define OP_BR    7
#define OP_SLC   8
#define OP_SRC   9
#define OP_LDR   10
#define OP_STR   11

/* -------------------------------------------------------
 * Pipeline inter-stage buffers
 * ------------------------------------------------------- */

/* IF -> ID buffer */
typedef struct {
    uint16_t instruction;   /* raw 16-bit word from instruction memory */
    uint16_t pc;            /* PC value at the time of fetch (before increment) */
    bool     valid;         /* buffer holds a live instruction */
    bool     flushed;       /* was discarded due to control hazard */
} IF_ID_Buffer;

/* ID -> EX buffer */
typedef struct {
    uint8_t  opcode;
    uint8_t  r1_addr;       /* destination / source register index */
    uint8_t  r2_addr;       /* source register index (R-format) */
    uint8_t  r1_val;        /* value read from register file at decode */
    uint8_t  r2_val;        /* value read from register file at decode */
    int8_t   immediate;     /* sign-extended 6-bit immediate */
    uint8_t  imm_raw;       /* raw 6-bit immediate (for shifts, unsigned) */
    uint16_t pc;            /* PC of this instruction (used for BEQZ) */
    bool     valid;
    bool     flushed;
    bool     is_r_format;   /* true = R-format, false = I-format */
} ID_EX_Buffer;

/* -------------------------------------------------------
 * Forwarding / stall support
 * ------------------------------------------------------- */
typedef struct {
    bool     has_result;    /* a valid forwarded value exists */
    uint8_t  reg_addr;      /* which register the result goes to */
    uint8_t  value;         /* the forwarded value */
} ForwardEntry;

/* -------------------------------------------------------
 * Processor state
 * ------------------------------------------------------- */
typedef struct {
    uint16_t inst_mem[INST_MEM_SIZE]; /* instruction memory (16-bit words) */
    uint8_t  data_mem[DATA_MEM_SIZE]; /* data memory (8-bit bytes)          */
    uint8_t  R[GPR_COUNT];            /* general-purpose registers R0-R63   */
    uint16_t PC;                      /* program counter (16-bit)           */
    uint8_t  SREG;                    /* status register (bits 7:5 = 0)     */
    int      num_instructions;        /* how many instructions were loaded  */
} Processor;

/* -------------------------------------------------------
 * Global instances (defined in main.c)
 * ------------------------------------------------------- */
extern Processor    cpu;
extern IF_ID_Buffer IF_ID;          /* current cycle's IF/ID buffer        */
extern ID_EX_Buffer ID_EX;          /* current cycle's ID/EX buffer        */
extern IF_ID_Buffer next_IF_ID;     /* next cycle's IF/ID buffer           */
extern ID_EX_Buffer next_ID_EX;     /* next cycle's ID/EX buffer           */
extern ForwardEntry forward;        /* forwarding register from EX stage   */

/* -------------------------------------------------------
 * Function prototypes
 * ------------------------------------------------------- */
/* parser.c */
void parse_instructions(Processor *p, const char *filename);

/* pipeline.c */
void stage_fetch(void);
void stage_decode(void);
void stage_execute(int cycle);

/* utils.c */
void print_cycle_header(int cycle);
void print_final_state(Processor *p);
void print_sreg_update(uint8_t sreg);

/* sreg.c */
void sreg_update_add(uint8_t a, uint8_t b, uint8_t res);
void sreg_update_sub(uint8_t a, uint8_t b, uint8_t res);
void sreg_update_nz (uint8_t res);

#endif /* PROCESSOR_H */
