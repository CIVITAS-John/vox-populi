// Installed from simulator/include/execution/prediction_tuning.h. Edit that source, then reinstall.

#pragma once

// beta for the five military grading slots and for GOLD.
const double gradeMilitaryBeta = 1.0;
const double gradeGoldBeta = 0.5;
// kappa for every grading slot.
const double gradeKappa = 1.0;
// The fixed weight of destination progress for Gather, Reinforce and Withdraw searches. It is added after the flavor
// rescale, so a label without a march purpose keeps its grade.
const double gradeDestinationProgressWeight = 0.5;
// The flavor weight curve w_j = beta_j base^(kappa_j (f_j - 50) / scale). Rollout workers write both
// into their selection settings, and the report regrades with what each line holds.
const double gradeWeightBase = 2.0;
const double gradeWeightScale = 50.0;
