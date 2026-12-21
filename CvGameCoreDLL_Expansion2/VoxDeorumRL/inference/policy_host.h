// Installed from simulator/src/replica/commands/policy_host.h. Edit that source, then reinstall.

#pragma once

#ifdef VOX_SIMULATOR_GENERATED_HEADER
#include "replica/commands.h"
#include "replica/observation.h"
using PolicyContext = SimulatorContext;
#else
#include "live_engagement.h"
using PolicyContext = LiveEngagement;
#endif
