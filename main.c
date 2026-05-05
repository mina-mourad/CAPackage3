/*
 * main.c  –  Package 3: Double Big Harvard combo large arithmetic shifts
 *            CSEN601 – Spring 26
 *
 * Simulation loop for the 3-stage Harvard pipeline.
 *
 * Pipeline pattern (each instruction spends 1 cycle per stage):
 *   Cycle 1:  I1-IF
 *   Cycle 2:  I2-IF   I1-ID
 *   Cycle 3:  I3-IF   I2-ID  I1-EX
 *   Cycle 4:  I4-IF   I3-ID  I2-EX
 *   ...
 *
 * Stopping condition: no more instructions to fetch AND both pipeline
 * buffers are empty (no valid instruction in flight).
 *
 * Important: the cycle counter itself is NOT used as a stopping
 * condition (per spec note 9).
 */

#include "processor.h"
#include <stdio.h>
#include <string.h>

/* -------------------------------------------------------
 * Global processor state (extern'd in processor.h)
 * ------------------------------------------------------- */
Processor    cpu     = {0};

/* Pipeline buffers are defined in pipeline.c and extern'd here */
extern IF_ID_Buffer IF_ID;
extern ID_EX_Buffer ID_EX;
extern IF_ID_Buffer next_IF_ID;
extern ID_EX_Buffer next_ID_EX;
extern ForwardEntry forward;

/* pipeline.c helper (not in header, used only here) */
void pipeline_advance(void);

/* -------------------------------------------------------
 * Main simulation entry point
 * ------------------------------------------------------- */
int main(void)
{
    /* Zero-initialise everything */
    memset(&cpu, 0, sizeof(cpu));

    /* ---- Load program ---- */
    parse_instructions(&cpu, "instructions.txt");

    if (cpu.num_instructions == 0) {
        printf("No instructions loaded. Exiting.\n");
        return 1;
    }

    /* ---- Reset pipeline buffers ---- */
    memset(&IF_ID,      0, sizeof(IF_ID));
    memset(&ID_EX,      0, sizeof(ID_EX));
    memset(&next_IF_ID, 0, sizeof(next_IF_ID));
    memset(&next_ID_EX, 0, sizeof(next_ID_EX));
    memset(&forward,    0, sizeof(forward));

    cpu.PC = 0;

    int  cycle     = 1;
    bool more_work = true;

    /* ---- Simulation loop ---- */
    /*
     * Each iteration represents one clock cycle.
     * We call stages in REVERSE order so that:
     *   EX reads the current ID_EX buffer  (from previous cycle)
     *   ID reads the current IF_ID buffer  (from previous cycle)
     *   IF  writes into next_IF_ID
     *   ID  writes into next_ID_EX
     * Then we advance the pipeline (next_ -> current_).
     *
     * This models real pipeline registers correctly.
     */
    while (more_work)
    {
        print_cycle_header(cycle);

        /* 
         * Prepare next_ buffers as invalid before each stage populates them.
         * (EX may override next_IF_ID / next_ID_EX on a flush.)
         */
        memset(&next_IF_ID, 0, sizeof(next_IF_ID));
        memset(&next_ID_EX, 0, sizeof(next_ID_EX));

        /* Execute first (reads current ID_EX) */
        stage_execute(cycle);

        /* Decode second (reads current IF_ID, writes next_ID_EX) */
        stage_decode();

        /* Fetch last (reads cpu.PC, writes next_IF_ID) */
        stage_fetch();

        /* Advance pipeline registers */
        pipeline_advance();

        /* ---- Stopping condition ----
         * Stop when there is nothing left to process:
         *   - No instruction currently in IF_ID or ID_EX after the advance
         *   - And cpu.PC has moved past the last instruction
         */
        bool if_active  = IF_ID.valid;
        bool id_active  = ID_EX.valid;
        bool fetch_more = (cpu.PC < (uint16_t)cpu.num_instructions);

        if (!if_active && !id_active && !fetch_more) {
            more_work = false;
        }

        cycle++;

        /* Safety valve: avoid infinite loops on badly-behaved programs */
        if (cycle > 100000) {
            printf("\nWARNING: cycle limit reached – aborting simulation.\n");
            break;
        }
    }

    printf("\nSimulation complete. Total clock cycles used: %d\n", cycle - 1);

    /* ---- Print final state ---- */
    print_final_state(&cpu);

    return 0;
}
