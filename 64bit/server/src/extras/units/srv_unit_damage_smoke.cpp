// srv_unit_damage_smoke.cpp - AircraftDamageSmoke (epic 0455, ticket 4989). See srv_unit_damage_smoke.h.
// Written 2026-12-08 for this repository. SPDX-License-Identifier: GPL-3.0-or-later
#include "srv_unit_damage_smoke.h"

#include <cstring>

#include "c5r/units/unit_scene.h"
#include "srv_unit_airbases.h"   // kDomainAir, IsLiveAircraft

namespace srvextras {

using srvunits::UnitExtraUnit;
using srvunits::UnitExtrasFrame;
using srvunits::UnitOverride;

bool DamagedForSmoke(int16_t damage, int16_t maxHP)
{
	return damage > 0 && maxHP > 0 && 2 * (int32_t)damage >= (int32_t)maxHP;
}

DamageSmokeChoice ChooseDamageSmoke(const UnitExtraUnit& u, bool flying, bool shown)
{
	DamageSmokeChoice c;
	if(!u.rec || u.rec->domain != kDomainAir)
		return c;
	if(!IsLiveAircraft(*u.rec))
	{
		c.kind = DamageSmokeChoice::Dead;
		return c;
	}
	if(!u.listed && !shown)
	{
		c.kind = DamageSmokeChoice::NotDrawn;
		return c;
	}
	if(!DamagedForSmoke(u.rec->damage, u.rec->maxHP))
	{
		c.kind = DamageSmokeChoice::Healthy;
		return c;
	}
	if(u.heldInFight)
	{
		c.kind = DamageSmokeChoice::Held;
		c.smoke = true;
		return c;
	}
	if(flying)
	{
		c.kind = DamageSmokeChoice::Flying;
		c.smoke = true;
		return c;
	}
	c.kind = DamageSmokeChoice::Parked;
	return c;
}

namespace {

class AircraftDamageSmoke : public UnitExtra
{
public:
	explicit AircraftDamageSmoke(Vp64Opt::Id id) : m_id(id) {}

	const char* name() const override { return "AircraftDamageSmoke"; }
	Vp64Opt::Id id() const override { return m_id; }
	Vp64Opt::ExtraState state(const Vp64Opt::Options& o) const override { return Vp64Opt::Extra(o, m_id); }
	bool wantsParticles() const override { return true; }
	const char* particleEffect() const override { return kDamageSmokeEffect; }

	bool configure(const Vp64Opt::Options& o, std::string& why) override
	{
		(void)o;
		// the row it is made with must be its own (a maker given another id is a programming error, said once)
		if(m_id >= Vp64Opt::kCount || strcmp(Vp64Opt::Definition(m_id).key, name()) != 0)
		{
			why = "its option row is not AircraftDamageSmoke";
			return false;
		}
		return true;
	}

	bool beginFrame(const UnitExtrasFrame& f, std::string& why) override
	{
		(void)f;
		(void)why;
		m_c.frames++;
		return true;
	}

	bool unit(const UnitExtraUnit& u, UnitOverride& io, std::string& why) override
	{
		(void)why;
		if(!u.rec || u.rec->domain != kDomainAir)
			return true;
		m_c.aircraft++;
		const DamageSmokeChoice c = ChooseDamageSmoke(u, io.flying, io.show);
		switch(c.kind)
		{
		case DamageSmokeChoice::Dead: m_c.dead++; break;
		case DamageSmokeChoice::NotDrawn: m_c.notDrawn++; break;
		case DamageSmokeChoice::Healthy: m_c.healthy++; break;
		case DamageSmokeChoice::Parked: m_c.parked++; break;
		case DamageSmokeChoice::Flying: m_c.flying++; break;
		case DamageSmokeChoice::Held: m_c.held++; break;
		default: break;
		}
		io.smoke = c.smoke;   // a level: an earlier extra's smoke (none sets one) is this extra's to decide
		return true;
	}

	DamageSmokeCounts m_c;

private:
	Vp64Opt::Id m_id;
};

}  // namespace

std::unique_ptr<UnitExtra> MakeAircraftDamageSmoke(Vp64Opt::Id id) { return std::unique_ptr<UnitExtra>(new AircraftDamageSmoke(id)); }

bool DamageSmokeCountsOf(const UnitExtra& x, DamageSmokeCounts& out)
{
	const AircraftDamageSmoke* p = dynamic_cast<const AircraftDamageSmoke*>(&x);
	if(!p)
		return false;
	out = p->m_c;
	return true;
}

}  // namespace srvextras
