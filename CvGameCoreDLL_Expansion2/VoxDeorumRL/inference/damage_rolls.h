// Installed from simulator/include/replica/damage_rolls.h. Edit that source, then reinstall.

#ifndef VOX_SIMULATOR_DAMAGE_ROLLS_H
#define VOX_SIMULATOR_DAMAGE_ROLLS_H

// Native damage evaluation at chosen rolls, shared by the local token adapter's kill and death
// probabilities and the luck seam's expected outcomes. Both install a scoped SVoxDamageRolls
// override (generated header prologue), so each no-draw call of CvUnitCombat::DoDamageMath takes the
// roll listed for its call index, and both split a call's roll range into classes of rolls that give
// the call the same whole hit points.

#include <cstddef>
#include <map>
#include <vector>

#ifdef VOX_SIMULATOR_GENERATED_HEADER
struct SVoxDamageRolls;
using DamageProbe = SVoxDamageRolls;
#else
#include "damage_probe.h"
#endif

// The damage classes of one native DoDamageMath call, by its arguments and roll range: the first
// roll of each class of rolls that give the same whole hit points, then the end of the range.
typedef std::map<std::vector<int>, std::vector<int> > DamageClassMemo;

// Builds an override that lists the first count rolls; a missing roll is zero.
DamageProbe MakeDamageRolls(const std::vector<int>& rolls, size_t count);

// Returns the class starts of one call, given its recorded SVoxDamageRolls arguments and its roll
// range size, plus the end of the range. Every caller of DoDamageMath reads its result divided by
// 100, so rolls in one class give the call, and so its whole damage helper, the same result. The
// classes depend only on the arguments, so they come from and go to the memo.
const std::vector<int>& DamageClasses(DamageClassMemo& memo, const int* args, int size);

// Merges the class starts of two calls over one roll range that one shared roll drives, so rolls in
// one merged class give both calls the same whole hit points.
std::vector<int> MergeDamageClasses(const std::vector<int>& first, const std::vector<int>& second);

#endif
