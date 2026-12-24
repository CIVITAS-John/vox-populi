// Installed from simulator/include/clients/vox_scorer.h. Edit that source, then reinstall.

#pragma once

#include "forward_example.h"

#ifdef VOX_SCORER_BUILD
#define VOX_SCORER_API __declspec(dllexport)
#else
#define VOX_SCORER_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define VOX_SCORER_VERSION 1
#define VOX_SCORER_CAPACITY (-2)
#define VOX_GREEDY 0
#define VOX_ROW_OUTCOME 1
/* Decoder value 2 is retired and stays unused. */
#define VOX_OUTCOME_BEAM 3
/* Added to VOX_OUTCOME_BEAM in VoxScorerInfo.decoder for a quality-diversity beam. A caller that
   does not know the flag sees an unsupported decoder, so it never plays the package as quality. */
#define VOX_BEAM_DIVERSITY 0x100

typedef struct VoxScorer VoxScorer;

typedef struct VoxScorerInfo
{
    uint32_t decoder;
    uint32_t candidates;
    double temperature;
    int32_t device;
    char adapter[512];
} VoxScorerInfo;

/* Load eager graphs from a UTF-8 package directory. Load and Score return zero on success or
   a negative status with a terminated reason if errorBytes allows. Caller owns all buffers for the call. */
VOX_SCORER_API int32_t VoxScorerLoad(uint32_t version, uint32_t adapterVersion, const char* package,
    const char* runtime, VoxScorer** handle, VoxScorerInfo* info, char* error, uint32_t errorBytes);

/* Score serially. Capacity counts doubles: 18 for outcome, otherwise 1 per legal row
   (21 with rows: log probability then 20 predictions), in the original legal order.
   VOX_SCORER_CAPACITY means no graph fits or a lazy load failed. Reuse the handle for the next engagement. */
VOX_SCORER_API int32_t VoxScorerScore(VoxScorer* handle, const VoxForwardExample* input,
    double* output, uint32_t capacity, char* error, uint32_t errorBytes);

/* Optional v1 symbol. Fall back to serial Score if absent. Borrow count nodes for one
   synchronous call. Concatenate Score layouts in input order, with total capacity in doubles.
   On failure discard the whole frontier. Batch graphs are lazy siblings of matching singles;
   each group uses the widest available batch that fits the remaining node count. */
#ifdef VOX_SCORER_BATCH_BUILD
VOX_SCORER_API
#endif
int32_t VoxScorerScoreBatch(VoxScorer* handle, const VoxForwardExample* inputs,
    uint32_t count, double* output, uint32_t capacity, char* error, uint32_t errorBytes);

/* Optional v1 symbol. Only a positive answer allows merging different command orders. */
#ifdef VOX_SCORER_BATCH_BUILD
VOX_SCORER_API
#endif
int32_t VoxScorerPrefixIndependent(VoxScorer* handle);

/* Release after the last call. */
VOX_SCORER_API void VoxScorerRelease(VoxScorer* handle);

#ifdef __cplusplus
}
#endif
