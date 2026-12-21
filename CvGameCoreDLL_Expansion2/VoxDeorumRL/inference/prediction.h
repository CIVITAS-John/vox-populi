// Installed from simulator/include/execution/prediction.h. Edit that source, then reinstall.

#pragma once

#include "prediction_tuning.h"
#ifdef VOX_SIMULATOR_GENERATED_HEADER
#include "replica/local_tokens.h"
#include "MilitaryFlavors.h"
#else
#include "local_tokens.h"
#include "../schema/MilitaryFlavors.h"
#endif

// The grading flavor indices: the five military flavor settings in their shared order, then GOLD,
// which weights the treasury term. Each flavor value runs 0 to 100 with neutral 50.
enum GradeFlavorSlot
{
    kGradeFlavorGold = kMilitaryFlavorCount,
    kGradeFlavorCount
};

// Initializes every grading flavor to its neutral value.
inline void InitializeNeutralGradeFlavors(u8 (&flavors)[kGradeFlavorCount])
{
    for (int slot = 0; slot < kGradeFlavorCount; ++slot) flavors[slot] = static_cast<u8>(kMilitaryFlavorNeutral);
}

// Holds the weights that combine the components into one grade. The defaults are uncalibrated
// placeholders; calibrate and freeze them per training round.
struct GradeCoefficients
{
    // Indexed by grading flavor index: RISK scales w_R, OCCUPATION w_O, ATTRITION w_A, HOLD_CITY
    // w_C, HOLD_GROUND w_G, and GOLD w_T. At the GOLD beta of 0.5, gold worth a share of the army
    // counts half as much as that share of the army itself.
    double beta[kGradeFlavorCount] = { gradeMilitaryBeta, gradeMilitaryBeta, gradeMilitaryBeta,
        gradeMilitaryBeta, gradeMilitaryBeta, gradeGoldBeta };
    double kappa[kGradeFlavorCount] = { gradeKappa, gradeKappa, gradeKappa, gradeKappa, gradeKappa, gradeKappa };
};

// Normalized components used by both realized and predicted grades.
struct GradeTerms
{
    double ownLoss, enemyLoss, cityGain, cityLoss, groundLoss, treasuryChange;
    double destinationProgress = 0.0;
};

// Weight the normalized components with the request's flavors.
double CombineTerms(const GradeTerms& components, const u8 (&flavors)[kGradeFlavorCount],
    const GradeCoefficients& coefficients);

// Discounts positive plan-end progress by the surviving share of the opening roster.
double DiscountDestinationProgress(double progress, double openingOwnLoss);

// The outcome head's layout: three intervals, each with six components in the order ownLoss,
// enemyLoss, cityGain, cityLoss, groundLoss, treasuryChange (COMPONENT_NAMES in
// learning/evaluation/rollout_report.py).
const int kPredictedIntervals = 3;
const int kPredictedComponents = 6;

// Returns one grade from the outcome head's cells, interval-major, as the offline reading assembles it
// (scalar_reward in learning/data/examples/targets.py): the plan's receipts join the opening interval's
// treasury change, each interval is graded under the flavors and coefficients, and the intervals are
// summed with intervalWeights. Row predictions supply already-discounted progress. Empty weights count
// every interval once, and a missing weight counts zero.
double PredictedGrade(const std::vector<double>& cells, double receipts, double planEndProgress,
    const u8 (&flavors)[kGradeFlavorCount],
    const GradeCoefficients& coefficients, const std::vector<double>& intervalWeights, bool progressDiscounted = false);

// Grades an outcome reading using the flavors frozen on its tactical request.
double PredictedGrade(const localTokens::DecisionRow& decision, const std::vector<double>& cells, double receipts,
    double planEndProgress,
    const GradeCoefficients& coefficients, const std::vector<double>& intervalWeights, bool progressDiscounted = false);
