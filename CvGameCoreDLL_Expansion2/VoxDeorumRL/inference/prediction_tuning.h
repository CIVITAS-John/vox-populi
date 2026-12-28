// Installed from simulator/include/execution/prediction_tuning.h. Edit that source, then reinstall.

#pragma once

// Identifies paired exchanges separately from the version of the measured components.
const int gradeFormula = 2;
// Neutral cost of own unit losses, followed by the other military factors and GOLD.
const double gradeOwnLossBeta = 1.0;
const double gradeMilitaryBeta = 1.0;
const double gradeGoldBeta = 0.5;
// kappa for every grading slot.
const double gradeKappa = 1.0;
// Destination progress for Gather, Reinforce and Withdraw has a fixed weight independent of flavors.
const double gradeDestinationProgressWeight = 0.5;
// Exponent on the surviving share of the opening force at neutral RISK.
const double gradeProgressExponent = 2.0;
// Rollout workers record both curve parameters for regrading. See docs/execution/grading/grade.md#grading-flavors.
const double gradeWeightBase = 2.0;
const double gradeWeightScale = 50.0;
