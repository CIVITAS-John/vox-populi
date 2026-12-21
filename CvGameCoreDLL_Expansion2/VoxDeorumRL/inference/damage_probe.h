// Installed from simulator/include/replica/damage_probe.h. Edit that source, then reinstall.

#pragma once

#ifdef VOX_SIMULATOR_GENERATED_HEADER
struct SVoxDamageRolls
#else
#include "CvUnitCombat.h"
struct DamageProbe : SVoxDamageRolls
#endif
{
    enum { MAX_CALLS = 8 };
    enum { ARG_ATTACKER, ARG_DEFENDER, ARG_DEFAULT, ARG_RANGE, ARG_MODIFIER, NUM_ARGS };
    int nRolls;
    int aiRoll[MAX_CALLS];
    int nCalls;
    int aaiArgs[MAX_CALLS][NUM_ARGS];
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    // A DoDamageMath roll, whose hit points change in steps; a direct draw, each value its own outcome; and a gate,
    // whose outcome changes only at its split, the first roll offset past its threshold.
    enum { CALL_DAMAGE, CALL_ROLL, CALL_GATE };
    int bDirect;
    int aiKind[MAX_CALLS];
    int aiSplit[MAX_CALLS];
    unsigned int auSeed[MAX_CALLS];

    // Counts one call and records its kind, roll range, split and seed, with no damage arguments. Returns its index.
    int Record(int iKind, int iRange, int iSplit, unsigned int uSeed)
    {
        int iCall = nCalls++;
        if (iCall < MAX_CALLS)
        {
            for (int iArg = 0; iArg < NUM_ARGS; ++iArg)
                aaiArgs[iCall][iArg] = 0;
            aaiArgs[iCall][ARG_RANGE] = iRange;
            aiKind[iCall] = iKind;
            aiSplit[iCall] = iSplit;
            auSeed[iCall] = uSeed;
        }
        return iCall;
    }

#else
    // Live forecasts only probe damage calls.
    int RecordDamage(int range)
    {
        const int call = nCalls++;
        if (call < MAX_CALLS) aaiArgs[call][ARG_RANGE] = range;
        return call;
    }
#endif

    // Returns the listed roll of one call, capped to its range, or the fallback when none is listed.
    int Roll(int iCall, int iRange, int iFallback) const
    {
        if (iCall < nRolls && iCall < MAX_CALLS && aiRoll[iCall] >= 0 && iRange > 0)
            return aiRoll[iCall] < iRange ? aiRoll[iCall] : iRange - 1;
        return iFallback;
    }

    // Returns the roll of the next DoDamageMath call and records its arguments and seed.
    int Next(int iAttackerStrength100, int iDefenderStrength100, int iDefaultDamage100, int iMaxRandomDamage100, int iModifierPercent, unsigned int uSeed)
    {
#ifdef VOX_SIMULATOR_GENERATED_HEADER
        int iCall = Record(CALL_DAMAGE, iMaxRandomDamage100, 0, uSeed);
#else
        int iCall = RecordDamage(iMaxRandomDamage100);
#endif
        if (iCall < MAX_CALLS)
        {
            aaiArgs[iCall][ARG_ATTACKER] = iAttackerStrength100;
            aaiArgs[iCall][ARG_DEFENDER] = iDefenderStrength100;
            aaiArgs[iCall][ARG_DEFAULT] = iDefaultDamage100;
            aaiArgs[iCall][ARG_MODIFIER] = iModifierPercent;
        }
        return Roll(iCall, iMaxRandomDamage100, iMaxRandomDamage100 * operationalExpectedRollPer200 / 200);
    }

#ifdef VOX_SIMULATOR_GENERATED_HEADER
    // Returns the roll offset of the next direct draw over iRange values and records it.
    int NextDraw(int iKind, int iRange, int iSplit, unsigned int uSeed)
    {
        return Roll(Record(iKind, iRange, iSplit, uSeed), iRange, 0);
    }
#endif
};
