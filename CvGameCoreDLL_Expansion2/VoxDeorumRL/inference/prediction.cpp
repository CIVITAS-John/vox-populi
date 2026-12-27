// Installed from simulator/src/execution/scoring/prediction.cpp. Edit that source, then reinstall.

#include "CvGameCoreDLLPCH.h"
#ifdef VOX_SIMULATOR_GENERATED_HEADER
#include "execution/prediction.h"
#else
#include "prediction.h"
#endif

#include <algorithm>
#include <cmath>

// Apply each objective to both sides of its exchange and each loss modifier to its own term.
// See docs/execution/grading/grade.md#grading-flavors.
double CombineTerms(const GradeTerms& components, const u8 (&flavors)[kGradeFlavorCount],
    const GradeCoefficients& coefficients)
{
    double weights[kGradeFlavorCount];
    for (int slot = 0; slot < kGradeFlavorCount; ++slot)
    {
        const double offset = static_cast<double>(flavors[slot]) - kMilitaryFlavorNeutral;
        weights[slot] = std::pow(gradeWeightBase,
            coefficients.kappa[slot] * (slot == kMilitaryFlavorRisk ? -offset : offset) / gradeWeightScale);
    }
    weights[kMilitaryFlavorRisk] *= weights[kMilitaryFlavorAttrition];
    weights[kMilitaryFlavorHoldCity] *= weights[kMilitaryFlavorOccupation];
    weights[kMilitaryFlavorHoldGround] *= weights[kMilitaryFlavorOccupation];

    for (int slot = 0; slot < kGradeFlavorCount; ++slot)
        weights[slot] *= coefficients.beta[slot];
    return weights[kMilitaryFlavorOccupation] * components.cityGain +
        weights[kMilitaryFlavorAttrition] * components.enemyLoss -
        weights[kMilitaryFlavorRisk] * components.ownLoss -
        weights[kMilitaryFlavorHoldCity] * components.cityLoss -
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
    const double exponent = 2.0 * std::pow(gradeWeightBase, (kMilitaryFlavorNeutral - risk) / gradeWeightScale);
    return progress * std::pow(surviving, exponent);
}

// Blends the cells with receipts and progress at T0, then weights the intervals.
double PredictedGrade(const std::vector<double>& cells, double receipts, double planEndProgress,
    const u8 (&flavors)[kGradeFlavorCount],
    const GradeCoefficients& coefficients, const std::vector<double>& intervalWeights, bool progressDiscounted)
{
    double total = 0.0;
    for (int interval = 0; interval < kPredictedIntervals; ++interval)
    {
        const size_t first = static_cast<size_t>(interval * kPredictedComponents);
        if (first + kPredictedComponents > cells.size()) break;
        const double weight = intervalWeights.empty() ? 1.0 :
            (static_cast<size_t>(interval) < intervalWeights.size() ? intervalWeights[interval] : 0.0);
        GradeTerms components;
        components.ownLoss = cells[first];
        components.enemyLoss = cells[first + 1U];
        components.cityGain = cells[first + 2U];
        components.cityLoss = cells[first + 3U];
        components.groundLoss = cells[first + 4U];
        components.treasuryChange = cells[first + 5U];
        if (interval == 0)
        {
            components.treasuryChange += receipts;
            components.destinationProgress = progressDiscounted ? planEndProgress :
                DiscountDestinationProgress(planEndProgress, components.ownLoss, flavors[kMilitaryFlavorRisk]);
        }
        total += weight * CombineTerms(components, flavors, coefficients);
    }
    return total;
}

// Grades an outcome reading using the flavors frozen on its tactical request.
double PredictedGrade(const localTokens::DecisionRow& decision, const std::vector<double>& cells, double receipts,
    double planEndProgress,
    const GradeCoefficients& coefficients, const std::vector<double>& intervalWeights, bool progressDiscounted)
{
    const u8 flavors[kGradeFlavorCount] = { decision.flavor_risk, decision.flavor_occupation, decision.flavor_attrition,
        decision.flavor_hold_city, decision.flavor_hold_ground, decision.flavor_gold };
    // The heads predict relative city value per local unit. Price only the city terms, leaving ground alone.
    GradeCoefficients priced = coefficients;
    priced.beta[kMilitaryFlavorOccupation] *= decision.city_units;
    priced.beta[kMilitaryFlavorHoldCity] *= decision.city_units;
    return PredictedGrade(cells, receipts, planEndProgress, flavors, priced, intervalWeights, progressDiscounted);
}
