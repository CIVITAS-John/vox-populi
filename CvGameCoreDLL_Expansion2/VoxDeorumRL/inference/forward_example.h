// Installed from simulator/include/clients/forward_example.h. Edit that source, then reinstall.

#pragma once

#include <stdint.h>

/* One table as packed rows in the CONTRACT layout, the bytes a TABLE chunk holds. */
typedef struct VoxRuntimeTable
{
    const void* rows;
    uint32_t count;
    uint32_t rowBytes;
} VoxRuntimeTable;

/* The state tables a forward carries, in CONTRACT order: sides, tiles, units, cities, reach,
   attack_options, exposure, interceptors, trade_steps, adjacency_modifiers, legal. */
#define VOX_FORWARD_TABLES 11

/* One state to submit directly, with its tables in node order: one decision row, the state tables in
   VOX_FORWARD_TABLES order, and its prefix. A nonzero outcome submits it as an outcome query with
   planComplete as its plan-complete input. */
typedef struct VoxForwardExample
{
    VoxRuntimeTable decision;
    VoxRuntimeTable tables[VOX_FORWARD_TABLES];
    const int64_t* prefixKind;
    const int64_t* prefixActor;
    const int64_t* prefixOperand;
    uint32_t prefixLength;
    uint8_t outcome;
    uint8_t planComplete;
    uint8_t rows; /* Requests per-row predictions with the same layout as VoxForwardBatch. */
} VoxForwardExample;
