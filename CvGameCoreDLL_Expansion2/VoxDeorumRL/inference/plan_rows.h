// Installed from simulator/include/execution/policy/plan_rows.h. Edit that source, then reinstall.

#pragma once

#ifdef VOX_SIMULATOR_GENERATED_HEADER
#include "replica/local_tokens.h"
#else
#include "local_tokens.h"
#endif

// One sampled choice of a drawn plan: the plan state it was drawn at, as the number of commands before
// it, the chosen legal row, its tempered log-probability, and whether a budget kept it from being applied.
struct PlanChoice
{
    u32 step = 0U;
    localTokens::LegalRow row = {};
    double logProb = 0.0;
    bool cut = false;
};

// A legal row the host rejected at one state of a drawn plan's path, end-of-plan included.
struct PlanRejection
{
    u32 step = 0U;
    localTokens::LegalRow row = {};
};
