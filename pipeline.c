/*
 * pipeline.c  -  Package 3 three-stage pipeline
 *
 * Stages: IF -> ID -> EX
 * EX is the final stage: executes ALU, accesses data memory, writes back.
 *
 * Pipeline timing: 3 + (n-1)*1 total cycles for n instructions.
 * Each instruction spends exactly 1 cycle per stage.
 *
 * Data hazard:   forwarding from EX result to next ID register reads.
 * Control hazard: on taken branch/jump flush IF+ID, fetch target next cycle.
 */

#include "processor.h"
#include <stdio.h>
#include <string.h>

/* -------------------------------------------------------
 * Globals defined here, declared extern in processor.h
 * ------------------------------------------------------- */
IF_ID_Buffer IF_ID      = {0};
ID_EX_Buffer ID_EX      = {0};
IF_ID_Buffer next_IF_ID = {0};
ID_EX_Buffer next_ID_EX = {0};
ForwardEntry forward    = {0};

/* Set by EX when branch/jump taken; causes ID and IF to produce NOPs */
static bool control_flush = false;

/* ============================================================
 * Helper: is this opcode R-format?
 * R-format: ADD, SUB, MUL, EOR, BR
 * ============================================================ */
static bool is_r_format(uint8_t opcode)
{
    return (opcode == OP_ADD || opcode == OP_SUB || opcode == OP_MUL ||
            opcode == OP_EOR || opcode == OP_BR);
}

/* ============================================================
 * STAGE 1 - Instruction Fetch
 * ============================================================ */
void stage_fetch(void)
{
    extern Processor cpu;

    /* If EX triggered a flush, don't fetch the sequential instruction.
       The branch target PC is already loaded into cpu.PC by EX.
       Skip this cycle's fetch – next cycle will fetch from branch target. */
    if (control_flush) {
        next_IF_ID.valid   = false;
        next_IF_ID.flushed = true;
        printf("  [IF]  Flushed (control hazard – will fetch PC=%d next cycle)\n", cpu.PC);
        return;
    }

    if (cpu.PC < (uint16_t)cpu.num_instructions) {
        next_IF_ID.instruction = cpu.inst_mem[cpu.PC];
        next_IF_ID.pc          = cpu.PC;
        next_IF_ID.valid       = true;
        next_IF_ID.flushed     = false;
        printf("  [IF]  Fetch PC=%d  ->  Instruction word = 0x%04X\n",
               cpu.PC, next_IF_ID.instruction);
        cpu.PC++;
    } else {
        next_IF_ID.valid   = false;
        next_IF_ID.flushed = false;
        printf("  [IF]  Idle (no instruction at PC=%d)\n", cpu.PC);
    }
}

/* ============================================================
 * STAGE 2 - Instruction Decode
 * Decodes ALL fields from the raw 16-bit word.
 * Applies forwarding if an EX result is available.
 * ============================================================ */
void stage_decode(void)
{
    extern Processor cpu;

    /* If EX just triggered a flush this same cycle, produce a bubble */
    if (control_flush) {
        next_ID_EX.valid   = false;
        next_ID_EX.flushed = true;
        printf("  [ID]  Flushed (control hazard)\n");
        return;
    }

    if (!IF_ID.valid || IF_ID.flushed) {
        next_ID_EX.valid = false;
        printf("  [ID]  Idle (no valid instruction)\n");
        return;
    }

    uint16_t instr  = IF_ID.instruction;

    /* Decode ALL possible fields from the 16-bit word */
    uint8_t opcode  = (instr >> 12) & 0x0F;
    uint8_t r1_addr = (instr >>  6) & 0x3F;
    uint8_t r2_addr =  instr        & 0x3F;   /* raw 6 bits = R2 or IMM */

    /* Sign-extend 6-bit immediate for I-format instructions */
    int8_t  imm_signed = (int8_t)((r2_addr & 0x20) ? (r2_addr | 0xC0) : r2_addr);
    uint8_t imm_raw    = r2_addr;

    /* Read register values */
    uint8_t r1_val = cpu.R[r1_addr];
    uint8_t r2_val = cpu.R[r2_addr];

    /* ---- Data hazard: forward from last EX result ---- */
    bool fwd_r1 = false, fwd_r2 = false;
    if (forward.has_result) {
        if (r1_addr == forward.reg_addr) {
            r1_val  = forward.value;
            fwd_r1  = true;
        }
        if (is_r_format(opcode) && r2_addr == forward.reg_addr) {
            r2_val  = forward.value;
            fwd_r2  = true;
        }
    }

    /* Fill next ID/EX buffer */
    next_ID_EX.opcode      = opcode;
    next_ID_EX.r1_addr     = r1_addr;
    next_ID_EX.r2_addr     = r2_addr;
    next_ID_EX.r1_val      = r1_val;
    next_ID_EX.r2_val      = r2_val;
    next_ID_EX.immediate   = imm_signed;
    next_ID_EX.imm_raw     = imm_raw;
    next_ID_EX.pc          = IF_ID.pc;
    next_ID_EX.valid       = true;
    next_ID_EX.flushed     = false;
    next_ID_EX.is_r_format = is_r_format(opcode);

    /* Print forwarding notices BEFORE the decode summary */
    if (fwd_r1)
        printf("  [FWD] R%d: forwarded value %d -> used as R1 in next EX\n",
               forward.reg_addr, forward.value);
    if (fwd_r2)
        printf("  [FWD] R%d: forwarded value %d -> used as R2 in next EX\n",
               forward.reg_addr, forward.value);

    /* Decode summary */
    if (next_ID_EX.is_r_format)
        printf("  [ID]  Decode PC=%d  opcode=%d  R1=R%d(val=%d)  R2=R%d(val=%d)\n",
               IF_ID.pc, opcode, r1_addr, r1_val, r2_addr, r2_val);
    else
        printf("  [ID]  Decode PC=%d  opcode=%d  R1=R%d(val=%d)  IMM=%d (raw=0x%02X)\n",
               IF_ID.pc, opcode, r1_addr, r1_val, (int)imm_signed, imm_raw);
}

/* ============================================================
 * STAGE 3 - Execute  (also handles Memory and Write-Back)
 * This is the final stage.
 * ============================================================ */
void stage_execute(int cycle)
{
    extern Processor cpu;

    /* control_flush is reset by pipeline_advance after each cycle */
    forward.has_result = false;

    (void)cycle;

    if (!ID_EX.valid || ID_EX.flushed) {
        printf("  [EX]  Idle (no valid instruction)\n");
        return;
    }

    uint8_t  op    = ID_EX.opcode;
    uint8_t  r1    = ID_EX.r1_addr;
    uint8_t  r2    = ID_EX.r2_addr;
    uint8_t  v1    = ID_EX.r1_val;
    uint8_t  v2    = ID_EX.r2_val;
    int8_t   imm   = ID_EX.immediate;
    uint8_t  iraw  = ID_EX.imm_raw;
    uint16_t pc_of = ID_EX.pc;

    uint8_t  result    = 0;
    bool     write_reg = false;
    bool     write_mem = false;
    uint16_t mem_addr  = 0;
    uint8_t  mem_val   = 0;

    uint8_t  old_sreg  = cpu.SREG;

    const char *mn[] = {
        "ADD","SUB","MUL","MOVI","BEQZ","ANDI",
        "EOR","BR" ,"SLC","SRC" ,"LDR" ,"STR"
    };

    /* Print stage header */
    if (ID_EX.is_r_format)
        printf("  [EX]  Execute PC=%d  [%s]  R%d(=%d), R%d(=%d)\n",
               pc_of, (op <= OP_STR) ? mn[op] : "?", r1, v1, r2, v2);
    else
        printf("  [EX]  Execute PC=%d  [%s]  R%d(=%d), IMM=%d\n",
               pc_of, (op <= OP_STR) ? mn[op] : "?", r1, v1, (int)imm);

    switch (op) {

        /* ADD R1 R2  ->  R1 = R1 + R2 */
        case OP_ADD:
            result    = v1 + v2;
            write_reg = true;
            sreg_update_add(v1, v2, result);
            break;

        /* SUB R1 R2  ->  R1 = R1 - R2 */
        case OP_SUB:
            result    = v1 - v2;
            write_reg = true;
            sreg_update_sub(v1, v2, result);
            break;

        /* MUL R1 R2  ->  R1 = R1 * R2  (lower 8 bits) */
        case OP_MUL:
            result    = (uint8_t)(v1 * v2);
            write_reg = true;
            sreg_update_nz(result);
            break;

        /* MOVI R1 IMM  ->  R1 = IMM */
        case OP_MOVI:
            result    = (uint8_t)imm;
            write_reg = true;
            /* MOVI does NOT update SREG */
            break;

        /* BEQZ R1 IMM  ->  if (R1==0) PC = pc_of + 1 + IMM */
        case OP_BEQZ:
            printf("        BEQZ check: R%d = %d  ->  %s\n",
                   r1, v1, (v1 == 0) ? "TAKEN (branch)" : "NOT TAKEN");
            if (v1 == 0) {
                cpu.PC        = (uint16_t)(pc_of + 1 + (int16_t)imm);
                control_flush = true;
                printf("        New PC = %d\n", cpu.PC);
            }
            break;

        /* ANDI R1 IMM  ->  R1 = R1 & IMM */
        case OP_ANDI:
            result    = v1 & (uint8_t)imm;
            write_reg = true;
            sreg_update_nz(result);
            break;

        /* EOR R1 R2  ->  R1 = R1 XOR R2 */
        case OP_EOR:
            result    = v1 ^ v2;
            write_reg = true;
            sreg_update_nz(result);
            break;

        /* BR R1 R2  ->  PC = R1(MSByte) || R2(LSByte) */
        case OP_BR:
            cpu.PC        = (uint16_t)(((uint16_t)v1 << 8) | v2);
            control_flush = true;
            printf("        BR: PC = R%d(0x%02X) || R%d(0x%02X) = 0x%04X = %d\n",
                   r1, v1, r2, v2, cpu.PC, cpu.PC);
            break;

        /* SLC R1 IMM  ->  R1 = circular_left(R1, IMM) */
        case OP_SLC: {
            uint8_t sh = iraw & 0x07;
            result    = (sh == 0) ? v1 : (uint8_t)((v1 << sh) | (v1 >> (8 - sh)));
            write_reg = true;
            sreg_update_nz(result);
            printf("        SLC: rotate_left(R%d=%d, %d) = %d\n", r1, v1, sh, result);
            break;
        }

        /* SRC R1 IMM  ->  R1 = circular_right(R1, IMM) */
        case OP_SRC: {
            uint8_t sh = iraw & 0x07;
            result    = (sh == 0) ? v1 : (uint8_t)((v1 >> sh) | (v1 << (8 - sh)));
            write_reg = true;
            sreg_update_nz(result);
            printf("        SRC: rotate_right(R%d=%d, %d) = %d\n", r1, v1, sh, result);
            break;
        }

        /* LDR R1 ADDRESS  ->  R1 = MEM[ADDRESS] */
        case OP_LDR: {
            uint16_t addr = (uint16_t)iraw;
            result    = cpu.data_mem[addr];
            write_reg = true;
            printf("        LDR: R%d = data_mem[%d] = %d\n", r1, addr, result);
            break;
        }

        /* STR R1 ADDRESS  ->  MEM[ADDRESS] = R1 */
        case OP_STR: {
            uint16_t addr = (uint16_t)iraw;
            write_mem = true;
            mem_addr  = addr;
            mem_val   = v1;
            printf("        STR: data_mem[%d] = R%d = %d\n", addr, r1, v1);
            break;
        }

        default:
            printf("        UNKNOWN opcode %d - skipped\n", op);
            break;
    }

    /* ---- Write-back to register file ---- */
    if (write_reg) {
        cpu.R[r1] = result;
        printf("  >>> REGISTER UPDATE: R%d = %d (0x%02X)\n", r1, result, result);
        /* Set forwarding entry for next cycle's ID stage */
        forward.has_result = true;
        forward.reg_addr   = r1;
        forward.value      = result;
    }

    /* ---- Write to data memory ---- */
    if (write_mem) {
        cpu.data_mem[mem_addr] = mem_val;
        printf("  >>> MEMORY UPDATE: data_mem[%d] = %d (0x%02X)\n",
               mem_addr, mem_val, mem_val);
    }

    /* ---- Print SREG if it changed ---- */
    if (cpu.SREG != old_sreg)
        print_sreg_update(cpu.SREG);

    /* ---- Control hazard flush ---- */
    if (control_flush) {
        printf("  >>> CONTROL HAZARD: PC updated to %d, flushing IF and ID this cycle\n",
               cpu.PC);
        /* next_IF_ID and next_ID_EX will be set to flushed bubbles
           by stage_fetch and stage_decode (they check control_flush) */
    }
}

/* ============================================================
 * Advance pipeline: copy next_ buffers into current buffers.
 * Call at the END of each clock cycle.
 * ============================================================ */
void pipeline_advance(void)
{
    IF_ID = next_IF_ID;
    ID_EX = next_ID_EX;
    /* control_flush is consumed within the cycle by decode/fetch;
       reset it here so it doesn't bleed into the next cycle */
    control_flush = false;
}
