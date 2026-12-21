#pragma once
#include "VoxDeorumRL/schema/SearchIntent.h"
struct SOperationalEngagementReport;
struct STacticalMovementGate;

// Vox Deorum: game-thread entry points for VP64's optional tactical policy.
namespace TacticalInference
{
	void Start(const CvGame& game);
	void Shutdown();
	void Command(int command, int operation, int zone);
	bool Search(PlayerTypes player, vector<int>& ids, CvPlot* target, SearchIntent intent,
		bool distance, SOperationalEngagementReport& report, STacticalMovementGate* gate);
}
