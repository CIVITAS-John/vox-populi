// Installed from simulator/src/execution/scoring/prediction.cpp. Edit that source, then reinstall.

#include "CvGameCoreDLLPCH.h"
#ifdef VOX_SIMULATOR_GENERATED_HEADER
#include "execution/prediction.h"
#else
#include "prediction.h"
#endif

#include <algorithm>
#include <cmath>

// Reward a surplus after paying for losses. Net recovery gets only the defensive factor.
static double ExchangeGrade(double gain, double loss, double cost, double reward)
{
    const double balance = gain - cost * std::max(loss, 0.0);
    return (balance > 0.0 ? reward * balance : balance) + cost * std::max(-loss, 0.0);
}

// Price the entire city exchange once, including any repairs.
// See docs/execution/grading/grade.md#grading-flavors.
double CombineTerms(const GradeTerms& components, const u8 (&flavors)[kGradeFlavorCount],
    const GradeCoefficients& coefficients, double cityUnits)
{
    double weights[kGradeFlavorCount];
    for (int slot = 0; slot < kGradeFlavorCount; ++slot)
    {
        const double offset = static_cast<double>(flavors[slot]) - kMilitaryFlavorNeutral;
        weights[slot] = coefficients.beta[slot] * std::pow(gradeWeightBase,
            coefficients.kappa[slot] * (slot == kMilitaryFlavorRisk ? -offset : offset) / gradeWeightScale);
    }

    const double military = ExchangeGrade(components.enemyLoss, components.ownLoss,
        weights[kMilitaryFlavorRisk], weights[kMilitaryFlavorAttrition]);
    const double city = ExchangeGrade(components.cityGain, components.cityLoss,
        weights[kMilitaryFlavorHoldCity], weights[kMilitaryFlavorOccupation]);
    return military + cityUnits * city -
        weights[kMilitaryFlavorHoldGround] * components.groundLoss +
        weights[kGradeFlavorGold] * components.treasuryChange +
        gradeDestinationProgressWeight * components.destinationProgress;
}

// Discounts progress toward the destination while keeping the full penalty for moving away.
double DiscountDestinationProgress(double progress, double openingOwnLoss, u8 risk)
{
    if (progress <= 0.0) return progress;
    const double surviving = std::min(std::max(1.0 - openingOwnLoss, 0.0), 1.0);
    // RISK changes the exponent so a wiped-out force never earns progress.
    const double exponent = gradeProgressExponent * std::pow(gradeWeightBase, (kMilitaryFlavorNeutral - risk) / gradeWeightScale);
    return progress * std::pow(surviving, exponent);
}

// Accumulate the weighted horizon before deciding whether either exchange earned a surplus.
double PredictedGrade(const std::vector<double>& cells, double receipts, double planEndProgress,
    const u8 (&flavors)[kGradeFlavorCount],
    const GradeCoefficients& coefficients, const std::vector<double>& intervalWeights, bool progressDiscounted,
    double cityUnits)
{
    GradeTerms total = {};
    for (int interval = 0; interval < kPredictedIntervals; ++interval)
    {
        const size_t first = static_cast<size_t>(interval * kPredictedComponents);
        if (first + kPredictedComponents > cells.size()) break;
        const double weight = intervalWeights.empty() ? 1.0 :
            (static_cast<size_t>(interval) < intervalWeights.size() ? intervalWeights[interval] : 0.0);
        total.ownLoss += weight * cells[first];
        total.enemyLoss += weight * cells[first + 1U];
        total.cityGain += weight * cells[first + 2U];
        total.cityLoss += weight * cells[first + 3U];
        total.groundLoss += weight * cells[first + 4U];
        total.treasuryChange += weight * cells[first + 5U];
        if (interval == 0)
        {
            total.treasuryChange += weight * receipts;
            total.destinationProgress = weight * (progressDiscounted ? planEndProgress :
                DiscountDestinationProgress(planEndProgress, cells[first], flavors[kMilitaryFlavorRisk]));
        }
    }
    return CombineTerms(total, flavors, coefficients, cityUnits);
}

// Grades an outcome reading using the flavors frozen on its tactical request.
double PredictedGrade(const localTokens::DecisionRow& decision, const std::vector<double>& cells, double receipts,
    double planEndProgress,
    const GradeCoefficients& coefficients, const std::vector<double>& intervalWeights, bool progressDiscounted)
{
    const u8 flavors[kGradeFlavorCount] = { decision.flavor_risk, decision.flavor_occupation, decision.flavor_attrition,
        decision.flavor_hold_city, decision.flavor_hold_ground, decision.flavor_gold };
    return PredictedGrade(cells, receipts, planEndProgress, flavors, coefficients, intervalWeights,
        progressDiscounted, decision.city_units);
}
