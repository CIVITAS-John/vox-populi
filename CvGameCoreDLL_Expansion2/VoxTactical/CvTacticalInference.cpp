#include "CvGameCoreDLLPCH.h"
#include "CvTacticalInference.h"
#include "VoxDeorumRL/inference/decoder_walk.h"
#include "VoxDeorumRL/inference/recovery.h"
#include "CvTacticalExecutionReport.h"
#include "CvTacticalOperationalLoop.h"
#include "VoxDeorumRL/inference/vox_scorer.h"
#include "VoxDeorumRL/VoxRlCapture.h"
#include "VoxDeorumRL/VoxRlCaptureMilitaryEvents.h"
#include <algorithm>
#include <sstream>
#include <windows.h>

namespace TacticalInference
{
namespace
{
	// Vox Deorum: the loader exclusively owns this state until its thread signals completion.
	struct Scorer
	{
		HMODULE module;
		VoxScorer* handle;
		decltype(&VoxScorerScore) score;
		decltype(&VoxScorerScoreBatch) scoreBatch;
		decltype(&VoxScorerGetInfo) getInfo;
		bool loggedDevice;
		bool loggedBatch;
		decltype(&VoxScorerRelease) release;
		VoxScorerInfo info;
		int32_t scoreStatus;
		char error[1024];
	};
	Scorer scorer = {};
	HANDLE loader = NULL;

	// Vox Deorum: keep the module loaded until its last owned session is gone.
	void Release()
	{
		if (scorer.handle) scorer.release(scorer.handle);
		if (scorer.module) FreeLibrary(scorer.module);
		scorer = {};
	}

	// Vox Deorum: pass absolute paths to the scorer in its UTF-8 contract.
	std::string Utf8(const std::wstring& path)
	{
		const int length = static_cast<int>(path.size());
		int bytes = WideCharToMultiByte(CP_UTF8, 0, path.data(), length, NULL, 0, NULL, NULL);
		std::string result(bytes, '\0');
		if (bytes) WideCharToMultiByte(CP_UTF8, 0, path.data(), length, &result[0], bytes, NULL, NULL);
		return result;
	}

	// Vox Deorum: locate both packages beside this DLL without touching game objects or logging.
	DWORD WINAPI Load(void*)
	{
		HMODULE gamecore = NULL;
		wchar_t path[32768];
		if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
			reinterpret_cast<LPCWSTR>(&scorer), &gamecore))
			return 1;
		const DWORD length = GetModuleFileNameW(gamecore, path, _countof(path));
		if (!length || length >= _countof(path)) return 1;
		std::wstring directory(path, length);
		directory.resize(directory.find_last_of(L'\\') + 1);
		directory += L"inference\\";
		scorer.module = LoadLibraryExW((directory + L"vox_scorer.dll").c_str(), NULL,
			LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
		if (!scorer.module)
		{
			sprintf_s(scorer.error, "vox_scorer.dll load error %lu", GetLastError());
			return 1;
		}
		const auto load = reinterpret_cast<decltype(&VoxScorerLoad)>(GetProcAddress(scorer.module, "VoxScorerLoad"));
		scorer.score = reinterpret_cast<decltype(scorer.score)>(GetProcAddress(scorer.module, "VoxScorerScore"));
		// Vox Deorum: either the native scorer or a proxy can offer this optional v1 export.
		scorer.scoreBatch = reinterpret_cast<decltype(scorer.scoreBatch)>(GetProcAddress(scorer.module, "VoxScorerScoreBatch"));
		// Vox Deorum: DirectML can defer selecting the GPU until the first graph loads.
		scorer.getInfo = reinterpret_cast<decltype(scorer.getInfo)>(GetProcAddress(scorer.module, "VoxScorerGetInfo"));
		scorer.release = reinterpret_cast<decltype(scorer.release)>(GetProcAddress(scorer.module, "VoxScorerRelease"));
		if (!load || !scorer.score || !scorer.release)
		{
			strcpy_s(scorer.error, "missing scorer exports");
			return 1;
		}
		if (load(VOX_SCORER_VERSION, localTokens::kAdapterVersion, Utf8(directory + L"model").c_str(),
			Utf8(directory + L"onnxruntime.dll").c_str(), &scorer.handle, &scorer.info,
			scorer.error, sizeof(scorer.error)) != 0) return 1;
		return 0;
	}

	// Vox Deorum: the tactical game option can enable the loop but never the policy by itself.
	int Mode(const CvGame& game)
	{
		if (!MOD_VOX_TACTICAL_OPERATIONAL_LOOP || game.isNetworkMultiPlayer()) return 0;
		const int mode = gCustomMods.tactics.mode >= 0 ? gCustomMods.tactics.mode : gCustomMods.getOption("VOX_TACTICAL_INFERENCE", 0);
		// Vox Deorum: selective mode 3 selects majors by actual player ID.
		return mode == 1 || mode == 2 || mode == 3 ? mode : 0;
	}

	// Vox Deorum: the shared package rules judge the scorer's own choice before any override can replace it.
	bool PackageDecoder(ResolvedDecoder& choice, std::string& reason)
	{
		const VoxScorerInfo& info = scorer.info;
		const bool diverse = info.decoder == (VOX_OUTCOME_BEAM | VOX_BEAM_DIVERSITY);
		const bool beam = diverse || info.decoder == VOX_OUTCOME_BEAM;
		const char* name = beam ? "outcome-beam" : info.decoder == VOX_ROW_OUTCOME ? "outcome" :
			info.decoder == VOX_GREEDY ? "greedy" : NULL;
		if (!name)
		{
			CvString line;
			line.Format("unsupported scorer decoder %u", static_cast<unsigned>(info.decoder));
			reason = line.c_str();
			return false;
		}
		const double width = info.candidates;
		const std::string selection = beamModes[diverse ? 1 : 0];
		const DecoderError issue = ResolveDecoder(DecoderSource::Package, name, beam ? &width : NULL,
			beam ? &info.temperature : NULL, NULL, beam ? &selection : NULL, choice);
		if (issue) reason = "invalid scorer " + issue.field + ", " + issue.reason;
		return !issue;
	}

	// Vox Deorum: replace the choice with one whole override from the mod database, when it has one. Its
	// codes belong to this reader: 0 is unset and 3 is retired.
	bool ModDecoder(ResolvedDecoder& choice, std::string& reason)
	{
		const double* code = gCustomMods.findOptionNumber("VOX_TACTICAL_DECODER");
		const double* width = gCustomMods.findOptionNumber("VOX_TACTICAL_CANDIDATES");
		const double* temperature = gCustomMods.findOptionNumber("VOX_TACTICAL_TEMPERATURE");
		if ((!code || *code == 0) && !width && !temperature) return true;
		const double value = code ? *code : 0;
		const char* name = value == 1 ? "greedy" : value == 2 ? "outcome" : value == 4 ? "sampled" :
			value == 5 ? "outcome-beam" : NULL;
		if (!name)
		{
			CvString line;
			line.Format("invalid mod VOX_TACTICAL_DECODER %g, expected 1, 2, 4 or 5", value);
			reason = line.c_str();
			return false;
		}
		const DecoderError issue = ResolveGameDecoder(name, width, temperature, NULL, choice);
		if (issue)
		{
			const char* row = issue.field == "candidates" ? "VOX_TACTICAL_CANDIDATES" :
				issue.field == "temperature" ? "VOX_TACTICAL_TEMPERATURE" : "VOX_TACTICAL_DECODER";
			reason = std::string("invalid mod ") + row + ", " + issue.reason;
		}
		return !issue;
	}

	// Vox Deorum: play one whole launch override, else one whole mod override, else the scorer package.
	// A choice this gamecore cannot play returns false with the reason.
	bool GameDecoder(ResolvedDecoder& choice, std::string& reason)
	{
		// Vox Deorum: an override never makes an invalid scorer package usable.
		if (!PackageDecoder(choice, reason)) return false;
		const CustomMods::TacticalSettings& settings = gCustomMods.tactics;
		if (!settings.hasDecoder) return ModDecoder(choice, reason);
		// Vox Deorum: use the complete launch choice resolved by Lua.
		choice = ResolvedDecoder();
		choice.diverse = settings.diverse;
		choice.kind = static_cast<DecoderKind>(settings.decoderKind);
		choice.candidates = settings.candidates;
		choice.temperature = settings.temperature;
		return true;
	}

	// Vox Deorum: wait for one load attempt before deciding whether this engagement needs native search.
	bool Ready(std::string& reason)
	{
		Start(GC.getGame());
		if (loader)
		{
			if (WaitForSingleObject(loader, INFINITE) != WAIT_OBJECT_0)
			{
				reason = "scorer loader wait failed";
				return false;
			}
			CloseHandle(loader);
			loader = NULL;
			if (!scorer.handle)
			{
				reason = scorer.error[0] ? scorer.error : "gamecore path unavailable";
				Release();
				Start(GC.getGame());
				return false;
			}
			else
			{
				ResolvedDecoder decoder;
				std::string invalid;
				CvString line;
				if (!GameDecoder(decoder, invalid))
					line.Format("Tactical scorer unusable: %s (%d) %s", scorer.info.adapter, scorer.info.device, invalid.c_str());
				else if (decoder.kind == DECODER_OUTCOME_BEAM)
					line.Format("Tactical scorer ready: %s (%d) decoder=%s candidates=%u temperature=%g batchAPI=%d beamSelection=%s",
						scorer.info.adapter, scorer.info.device, DecoderKindName(decoder.kind),
						static_cast<unsigned>(decoder.candidates), decoder.temperature, scorer.scoreBatch != nullptr,
						beamModes[decoder.diverse ? 1 : 0]);
				else if (decoder.kind == DECODER_ROW_OUTCOME || decoder.kind == DECODER_SAMPLED)
					line.Format("Tactical scorer ready: %s (%d) decoder=%s temperature=%g",
						scorer.info.adapter, scorer.info.device, DecoderKindName(decoder.kind), decoder.temperature);
				else
					line.Format("Tactical scorer ready: %s (%d) decoder=%s", scorer.info.adapter, scorer.info.device,
						DecoderKindName(decoder.kind));
				if (FILogFile* log = LOGFILEMGR.GetLog("TacticalInference.log", FILogFile::kDontTimeStamp))
					log->Msg("%s", line.c_str());
			}
		}
		if (scorer.handle)
		{
			// Vox Deorum: settings can change between searches, so check them before any inference.
			ResolvedDecoder decoder;
			return GameDecoder(decoder, reason);
		}
		reason = "cannot start loader";
		return false;
	}

	// Vox Deorum: borrow one packed table for the duration of a synchronous score.
	template<class Row>
	VoxRuntimeTable Table(const std::vector<Row>& rows)
	{
		return {rows.data(), static_cast<uint32_t>(rows.size()), sizeof(Row)};
	}

	// Vox Deorum: borrow the actor view until the synchronous call returns.
	VoxForwardExample Input(const ForwardExample& example)
	{
		const auto& s = example.state;
		return {
			{&example.decision, 1, sizeof(example.decision)},
			{Table(example.sides), Table(s.tiles), Table(s.units), Table(s.cities), Table(s.reach),
			 Table(s.attackOptions), Table(s.exposure), Table(s.interceptors), Table(s.tradeSteps),
			 Table(s.adjacencyModifiers), Table(s.legal)},
			0, 0, example.rows
		};
	}

	// Vox Deorum: count the score and optional predictions for each legal row.
	size_t CellCount(const ForwardExample& example)
	{
		return example.state.legal.size() * (example.rows ? FORWARD_ROW_STRIDE : 1);
	}

	// Vox Deorum: submit distinct states at one depth and keep the first failure across draws.
	bool ScoreFrontier(const std::vector<ForwardExample>& examples, ForwardResult* result, std::string* reason)
	{
		std::vector<double> cells;
		if (!scorer.scoreStatus && scorer.scoreBatch && examples.size() > 1)
		{
			std::vector<VoxForwardExample> inputs;
			inputs.reserve(examples.size());
			size_t count = 0;
			for (const auto& example : examples)
			{
				inputs.push_back(Input(example));
				count += CellCount(example);
			}
			cells.resize(count);
			scorer.error[0] = '\0';
			scorer.scoreStatus = scorer.scoreBatch(scorer.handle, inputs.data(),
				static_cast<uint32_t>(inputs.size()), cells.data(), static_cast<uint32_t>(count),
				scorer.error, sizeof(scorer.error));
			if (!scorer.scoreStatus && !scorer.loggedBatch)
			{
				scorer.loggedBatch = true;
				if (FILogFile* log = LOGFILEMGR.GetLog("TacticalInference.log", FILogFile::kDontTimeStamp))
					log->Msg("Tactical scorer: first successful batch states=%u", static_cast<unsigned>(inputs.size()));
			}
		}
		else if (!scorer.scoreStatus)
		{
			for (const auto& example : examples)
			{
				const auto input = Input(example);
				const size_t offset = cells.size();
				const size_t count = CellCount(example);
				cells.resize(offset + count);
				scorer.error[0] = '\0';
				scorer.scoreStatus = scorer.score(scorer.handle, &input, cells.data() + offset,
					static_cast<uint32_t>(count), scorer.error, sizeof(scorer.error));
				if (scorer.scoreStatus) break;
			}
		}
		if (scorer.scoreStatus)
		{
			*reason = scorer.error;
			return false;
		}
		// Vox Deorum: the first prediction confirms which device accepted the graph.
		if (!scorer.loggedDevice)
		{
			VoxScorerInfo info = scorer.info;
			if (!scorer.getInfo || !scorer.getInfo(scorer.handle, &info))
			{
				scorer.loggedDevice = true;
				if (FILogFile* log = LOGFILEMGR.GetLog("TacticalInference.log", FILogFile::kDontTimeStamp))
					log->Msg("Tactical scorer device: %s (%d)", info.adapter, info.device);
			}
		}
		// Vox Deorum: both calls concatenate rows in input order, without padding.
		size_t offset = 0;
		for (const auto& example : examples)
		{
			const size_t rows = example.state.legal.size();
			result->scores.emplace_back(rows);
			if (example.rows) result->rowPredictions.emplace_back(rows);
			for (size_t i = 0; i < rows; ++i)
			{
				result->scores.back()[i] = cells[offset++];
				if (example.rows)
				{
					auto& prediction = result->rowPredictions.back()[i];
					std::copy_n(cells.data() + offset, prediction.size(), prediction.begin());
					offset += prediction.size();
				}
			}
		}
		return true;
	}

	using namespace policyRecovery;
	int commandId = -1, operationId = -1, zoneId = 0, engagement = 0;
	// Vox Deorum: the player whose running command ran a recorded Reinforce request, or NO_PLAYER.
	PlayerTypes reinforcing = NO_PLAYER;
	// Vox Deorum: the TacticalPredictions.csv header. Every row has these columns.
	const char* const kPredictionColumns =
		"turn,player,command,engagement,attempt,status,decoder,purpose,target,operation,zone,before,after,victory,"
		"grade,risk,occupation,attrition,holdCity,holdGround,gold,"
		"t0Own,t0Enemy,t0Gain,t0Loss,t0Ground,t0Gold,t1Own,t1Enemy,t1Gain,t1Loss,t1Ground,t1Gold,"
		"t2Own,t2Enemy,t2Gain,t2Loss,t2Ground,t2Gold,progress,receipts,participants,grammar,commands,area,tracked,cityUnits";

	// Vox Deorum: record decisions without requiring RL capture.
	void Log(const LiveEngagement& request, int attempt, const char* event, const std::string& reason)
	{
		CvString line;
		line.Format("turn %d player %d target %d command %d engagement %d attempt %d %s %s",
			GC.getGame().getGameTurn(), request.player, request.RequestTargetPlotIndex(),
			commandId, engagement, attempt, event, reason.c_str());
		if (FILogFile* log = LOGFILEMGR.GetLog("TacticalInference.log", FILogFile::kDontTimeStamp))
			log->Msg("%s", line.c_str());
	}

	// Vox Deorum: the plot each defender moved by an earlier certain escape of the plan is predicted to stand on,
	// keyed by its owner and unit id.
	typedef map<pair<int, int>, int> PlannedRetreats;

	// Vox Deorum: match visible defenders, at their places after the plan's earlier rows, to the actor's root without
	// consulting hidden enemies.
	bool SameTarget(const LiveEngagement& request, const localTokens::RootEncoding& root, CvPlot& plot,
		const PlannedRetreats& retreats)
	{
		const auto& player = GET_PLAYER(request.player);
		if (!plot.isVisible(player.getTeam())) return false;
		const int tile = root.map.TileOf(plot.GetPlotIndex());
		if (tile < 0) return false;
		if (plot.isCity() && player.IsAtWarWith(plot.getOwner()))
		{
			int index = root.map.CityOf({static_cast<i8>(plot.getOwner()), plot.getPlotCity()->GetID()});
			return index >= 0 && root.state.cities[index].tile == tile;
		}
		bool found = false;
		for (int i = 0; i < plot.getNumUnits(); ++i)
		{
			const CvUnit* enemy = plot.getUnitByIndex(i);
			if (!enemy || enemy->isDelayedDeath() || enemy->IsDead() || !player.IsAtWarWith(enemy->getOwner()) ||
				enemy->isInvisible(player.getTeam(), false, false) || !enemy->IsCanDefend()) continue;
			if (retreats.count(make_pair(static_cast<int>(enemy->getOwner()), enemy->GetID()))) continue;
			int index = root.map.UnitOf({static_cast<i8>(enemy->getOwner()), enemy->GetID()});
			if (index < 0 || root.state.units[index].tile != tile) return false;
			found = true;
		}
		for (PlannedRetreats::const_iterator it = retreats.begin(); it != retreats.end(); ++it)
			if (it->second == plot.GetPlotIndex()) found = true;
		return found;
	}

	// Vox Deorum: check the combined stream before issuing even its first mission.
	bool Preflight(const LiveEngagement& request, const localTokens::RootEncoding& root,
		const vector<STacticalAssignment>& rows)
	{
		map<int, int> locations;
		PlannedRetreats retreats;
		for (size_t i = 0; i < rows.size(); ++i)
		{
			const auto& row = rows[i];
			const auto type = row.eAssignmentType;
			if (type == A_RESTART) continue; // Handbacks may follow a restart.
			CvUnit* unit = GET_PLAYER(request.player).getUnit(row.iUnitID);
			if (!unit || unit->getOwner() != request.player || unit->isDelayedDeath() || unit->IsDead() ||
				!unit->plot()) return false;
			auto entry = locations.emplace(row.iUnitID, unit->plot()->GetPlotIndex());
			int& plot = entry.first->second;
			if (entry.second)
			{
				const int token = root.map.UnitOf({static_cast<i8>(request.player), row.iUnitID});
				if (token >= 0 && (root.state.units[token].tile != root.map.TileOf(plot) ||
					root.state.units[token].moves != unit->getMoves())) return false;
			}
			if (type == A_INITIAL) continue;
			// Vox Deorum: aircraft start each action at their carrier's latest planned plot.
			if (unit->getDomainType() == DOMAIN_AIR)
			{
				const CvUnit* carrier = unit->getTransportUnit();
				if (carrier && carrier->getOwner() == request.player)
				{
					const auto base = locations.find(carrier->GetID());
					if (base != locations.end()) plot = base->second;
				}
			}
			const int to = row.iToPlotIndex;
			CvPlot* destination = request.FindPlot(to);
			if (plot != row.iFromPlotIndex || !destination) return false;
			if (type == A_MOVE_SWAP)
			{
				size_t j = i + 1;
				while (j < rows.size() && rows[j].eAssignmentType != A_MOVE_SWAP_REVERSE) ++j;
				if (j == rows.size() || rows[j].iUnitID == row.iUnitID ||
					rows[j].iFromPlotIndex != to || rows[j].iToPlotIndex != plot ||
					(request.movement && j != i + 1)) return false;
			}
			if (type == A_RANGEATTACK || type == A_RANGEKILL || type == A_MELEEATTACK ||
				type == A_MELEEKILL || type == A_MELEEKILL_NO_ADVANCE)
			{
				if (!SameTarget(request, root, *destination, retreats)) return false;
				if (row.escape != STacticalAssignment::NONE && row.iEscapePlotIndex >= 0)
					retreats[make_pair(static_cast<int>(row.escapeOwner), row.escapeID)] = row.iEscapePlotIndex;
			}
			const bool moves = type == A_MOVE || type == A_MOVE_FORCED || type == A_CAPTURE ||
				type == A_MOVE_SWAP || type == A_MOVE_SWAP_REVERSE || row.advances();
			if (request.movement && (!request.movement->AllowsSearchStop(row.iUnitID, plot) ||
				((moves || type == A_MELEEATTACK || type == A_MELEEKILL_NO_ADVANCE) &&
				!request.movement->AllowsSearchStop(row.iUnitID, to)))) return false;
			if (moves) plot = to;
		}
		return true;
	}

	// Vox Deorum: only visible state and exact refused paths survive an unchanged repair.
	struct Repair
	{
		RepairExclusions exclusions;
		localTokens::RootEncoding root;
		vector<UnitRef> participants;
	};

	// Vox Deorum: keep only the selected plan's final reading, never the other beam candidates.
	struct Prediction
	{
		DecoderValue<double> grade;
		RowPrediction row = {};
		const char* decoder = NULL;
		int flavors[kGradeFlavorCount] = {};
		// Vox Deorum: the request area and tracked participants at the root, blank without RL capture.
		std::string area, tracked;
		// Vox Deorum: preserve the decoder price even if the army or city count changed since turn start.
		float cityUnits = 0;
	};

	// Vox Deorum: an empty key means capture could not establish this boundary.
	std::string Boundary(PlayerTypes player)
	{
		unsigned int world, sequence;
		if (!VoxRlCapture::GetInstance().CapturePolicyBoundary(player, world, sequence)) return "";
		return std::to_string(world) + ":" + std::to_string(sequence);
	}

	// Vox Deorum: open the prediction CSV, writing its header the first time.
	FILogFile* PredictionLog()
	{
		FILogFile* log = LOGFILEMGR.GetLog("TacticalPredictions.csv", FILogFile::kDontTimeStamp);
		static bool header = false;
		if (log && !header)
		{
			log->Msg("%s", kPredictionColumns);
			header = true;
		}
		return log;
	}

	// Vox Deorum: mark the board a Reinforce command leaves. Turn, player and command join it to the request.
	void LogCommandEnd(PlayerTypes player)
	{
		const std::string after = Boundary(player);
		FILogFile* log = PredictionLog();
		if (!log) return;
		std::ostringstream line;
		line.imbue(std::locale::classic());
		line << GC.getGame().getGameTurn() << ',' << int(player) << ',' << commandId << ",,,command-end,,,,,,," << after;
		// The line holds twelve separators so far; the remaining columns stay blank.
		const std::string columns(kPredictionColumns);
		line << std::string(std::count(columns.begin(), columns.end(), ',') - 12, ',');
		log->Msg("%s", line.str().c_str());
	}

	// Vox Deorum: keep raw evidence in one CSV row per executed plan, separate from the readable log.
	void LogPrediction(const LiveEngagement& request, int attempt, const Prediction& prediction,
		const vector<UnitRef>& participants, const PolicyCommandList& commands,
		const std::string& before, const std::string& after, const char* status)
	{
		FILogFile* log = PredictionLog();
		if (!log) return;
		std::ostringstream line;
		line.imbue(std::locale::classic());
		line.precision(9);
		line << GC.getGame().getGameTurn() << ',' << int(request.player) << ',' << commandId << ',' << engagement
			<< ',' << attempt << ',' << status << ',' << prediction.decoder << ',' << SearchIntentName(request.intent)
			<< ',' << request.RequestTargetPlotIndex() << ',' << request.operationId << ',' << request.battlefieldZoneId
			<< ',' << before << ',' << after << ',' << (GC.getGame().getWinner() != NO_TEAM) << ',';
		if (prediction.grade) line << *prediction.grade;
		for (int flavor : prediction.flavors) line << ',' << flavor;
		for (double value : prediction.row)
		{
			line << ',';
			if (prediction.grade) line << value;
		}
		line << ',';
		for (size_t i = 0; i < participants.size(); ++i)
			line << (i ? ";" : "") << participants[i].id;
		line << ',' << commands.grammarVersion << ',';
		for (size_t i = 0; i < commands.commands.size(); ++i)
		{
			const PolicyCommand& c = commands.commands[i];
			line << (i ? ";" : "") << int(c.kind) << ':' << c.actor.id << ':' << c.destinationPlot
				<< ':' << c.swapPartner.id << ':' << c.swapPartnerDestination << ':' << c.targetPlot;
		}
		line << ',' << prediction.area << ',' << prediction.tracked << ',';
		if (prediction.grade) line << prediction.cityUnits;
		log->Msg("%s", line.str().c_str());
	}

	// Vox Deorum: retain only the checked winner.
	Outcome Propose(LiveEngagement& request, int number, Repair& repair, PolicyCommandList& commands,
		ExpansionResult& expansion, u32& refused, std::string& reason, Prediction& prediction)
	{
		ProviderNodeAccess nodes(request);
		DecisionStatus status = DECISION_OK;
		if (!nodes.Begin(&reason, &status))
		{
			if (status == DECISION_NO_ACTING_UNIT || status == DECISION_ALL_HANDED_BACK) return Outcome::NoActor;
			if (status == DECISION_MISSING_SEARCH_CONTEXT) return Outcome::MissingContext;
			return Outcome::ProviderFailure;
		}
		localTokens::RootEncoding root;
		nodes.FillRoot(&root);
		// Vox Deorum: read the tracked participants while the walk still stands at the root.
		const std::vector<i32> tracked = nodes.TrackedParticipants();
		if (!repair.exclusions.empty() && !SameRepairRoot(repair.participants, repair.root, request.participants, root))
			repair.exclusions.clear();
		repair.root = std::move(root);
		repair.participants = request.participants;
		ResolvedDecoder decoder;
		if (!GameDecoder(decoder, reason)) return Outcome::ProviderFailure;
		DecoderSettings settings;
		settings.exclusions = repair.exclusions;
		settings.kind = decoder.kind;
		settings.rows = settings.kind != DECODER_GREEDY;
		settings.temperature = decoder.temperature;
		settings.beamSelection = decoder.diverse ?
			candidateSelection::Mode::QualityDiversity : candidateSelection::Mode::Quality;
		settings.seed = GC.getGame().randCore(CvSeeder(0x5644504C).mix(request.player)
			.mix(request.RequestTargetPlotIndex()).mix(request.intent).mix(commandId).mix(engagement).mix(number));
		scorer.scoreStatus = 0;
		settings.prefixIndependent = true;
		const DecoderDraw draw = settings.kind == DECODER_OUTCOME_BEAM
			? RunOutcomeBeam(&nodes, settings, ScoreFrontier, decoder.candidates)
			: RunDecoderDraws(&nodes, settings, ScoreFrontier, std::vector<std::uint64_t>(1, settings.seed)).front();
		if (draw.outcome.inferenceFailed)
		{
			reason = draw.outcome.reason.empty() ? scorer.error : draw.outcome.reason;
			// Vox Deorum: reloading the same graphs cannot make this node fit.
			if (scorer.scoreStatus != VOX_SCORER_CAPACITY)
			{
				Release();
				Start(GC.getGame());
			}
			return Outcome::ProviderFailure;
		}
		if (draw.outcome.failed)
		{
			reason = draw.outcome.reason;
			return Outcome::ProviderFailure;
		}
		const auto& d = nodes.Decision();
		prediction = {{}, {}, DecoderKindName(decoder.kind),
			{d.flavor_risk, d.flavor_occupation, d.flavor_attrition, d.flavor_hold_city, d.flavor_hold_ground, d.flavor_gold}};
		if (draw.outcome.lastRow && draw.outcome.rowGrade && std::isfinite(*draw.outcome.rowGrade))
		{
			prediction.cityUnits = d.city_units;
			prediction.grade = draw.outcome.rowGrade;
			prediction.row = *draw.outcome.lastRow;
		}
		// Vox Deorum: keep what a later grade reads from this root, before any mission changes the board.
		if (MOD_IPC_CHANNEL && gVoxRlCaptureEnabled)
		{
			prediction.area = localTokens::RequestAreaField(repair.root);
			prediction.tracked = localTokens::RecordedList(tracked);
		}
		commands = draw.commands;
		nodes.Release();
		if (!nodes.TakeFinalExpansion(commands, &expansion))
		{
			DecisionFailure failure;
			const char* stage = NULL;
			status = CheckSuppliedCommands(request, commands, &expansion, &failure, &stage, &refused);
			if (status != DECISION_OK)
			{
				reason = failure.reason && *failure.reason ? failure.reason : stage;
				return status == DECISION_CAPACITY ? Outcome::ProviderFailure : Outcome::Invalid;
			}
		}
		if (!Preflight(request, repair.root, expansion.assignments))
		{
			reason = "stale assignment";
			return Outcome::Stale;
		}
		return Outcome::Done;
	}

	// Vox Deorum: record native rows for the operational caller and use confirmed effects for recovery.
	void Execute(LiveEngagement& request, STacticalMovementGate* gate, SOperationalEngagementReport& report,
		const ExpansionResult& expansion, Attempt& result, u32& refused)
	{
		STacticalExecutionReport effects;
		SOperationalAttempt attempt = {};
		attempt.vRows = expansion.assignments;
		attempt.bCompleted = TacticalAIHelpers::ExecuteUnitAssignments(request.player, attempt.vRows,
			&attempt.nRowsRun, gate, NULL, &effects);
		result.yielded = effects.eStop == TACTICAL_YIELDED || (gate && gate->HasYielded());
		result.restart = effects.eStop == TACTICAL_RESTART;
		result.rowFailure = effects.eStop == TACTICAL_FAILED || effects.eStop == TACTICAL_FORMATION_REFUSED;
		if (result.restart || result.rowFailure) result.outcome = Outcome::Refused;
		if (result.rowFailure) refused = RejectedCommandIndex(expansion, static_cast<u32>(effects.iStopRow));
		std::set<int> finished(effects.processedUnits.begin(), effects.processedUnits.end());
		for (const auto& action : effects.actions)
		{
			const auto& a = action.actor;
			const auto& b = action.partner;
			result.Confirm(attempt.vRows[action.iRow].eAssignmentType, a.iFromPlot != a.iToPlot,
				a.iMovesSpent, b.iMovesSpent, result.restart, b.iFromPlot != b.iToPlot);
			const auto& support = expansion.supportAssignmentIndices;
			if (std::find(support.begin(), support.end(), action.iRow) != support.end())
				finished.insert(a.iUnitID);
		}
		if (result.yielded) attempt.vRows.resize(attempt.nRowsRun);
		report.bSuccess = attempt.bCompleted;
		report.attempts.push_back(std::move(attempt));
		// Resolve IDs again after missions that may delete units or change their owner.
		auto& units = request.participants;
		units.erase(std::remove_if(units.begin(), units.end(), [&](UnitRef ref)
		{
			CvUnit* unit = request.FindUnit(ref);
			return !unit || unit->getOwner() != request.player || unit->isDelayedDeath() || unit->IsDead() ||
				unit->TurnProcessed() || finished.count(ref.id);
		}), units.end());
	}
}

	// Vox Deorum: keep parentage and ordinals independent of capture and backend availability.
	void Command(int command, int operation, int zone)
	{
		// Vox Deorum: a command ends after native positioning, so its final board is captured here.
		if (reinforcing != NO_PLAYER) LogCommandEnd(reinforcing);
		reinforcing = NO_PLAYER;
		commandId = command;
		operationId = operation;
		zoneId = operation >= 0 || zone == -1 ? 0 : zone;
		engagement = 0;
	}

	// Vox Deorum: return false only when native search should take the remaining participants.
	bool Search(PlayerTypes player, vector<int>& ids, CvPlot* target, SearchIntent intent,
		bool distance, SOperationalEngagementReport& report, STacticalMovementGate* gate)
	{
		int mode = Mode(GC.getGame());
		if (!mode) return false;
		const CvPlayer& actor = GET_PLAYER(player);
		if (actor.isHuman() || actor.isBarbarian() || (actor.isMinorCiv() && mode != 2))
			return false;
		// Vox Deorum: the host supports 22 majors, so one integer covers every seat.
		if (mode == 3 && !((gCustomMods.tactics.mode == 3 ? gCustomMods.tactics.mask : gCustomMods.getOption("VOX_TACTICAL_INFERENCE_MASK", 0)) & (1u << player)))
			return false;
		++engagement;
		LiveEngagement request = {};
		request.player = player;
		request.target = target;
		request.intent = intent;
		request.aggression = report.eAggLvl;
		request.flavors = report.flavors;
		request.distanceRelevant = distance;
		request.movement = gate;
		request.operationId = operationId;
		request.battlefieldZoneId = zoneId;
		std::string reason;
		if (!Ready(reason))
		{
			Log(request, 0, "native", reason);
			return false;
		}
		for (int id : ids) request.participants.push_back({static_cast<i8>(player), id});

		Budget budget;
		Repair repair;
		for (int number = 1; !request.participants.empty(); ++number)
		{
			++report.iAttempts;
			Attempt result;
			Prediction prediction;
			PolicyCommandList commands;
			ExpansionResult expansion = {};
			u32 refused = UINT_MAX;
			reason.clear();
			{
				SOperationalTimer timer(report.bTiming ? &report.searchNs : NULL);
				result.outcome = Propose(request, number, repair, commands, expansion, refused, reason, prediction);
			}
			const bool executed = result.outcome == Outcome::Done;
			const bool record = executed && MOD_IPC_CHANNEL && gVoxRlCaptureEnabled;
			const std::string before = record ? Boundary(player) : "";
			if (executed && !expansion.assignments.empty())
			{
				// Vox Deorum: the fights these missions resolve belong to this plan in TacticalCombats.csv.
				VoxRlCombatPlanScope plan(commandId, engagement, number);
				Execute(request, gate, report, expansion, result, refused);
			}
			result.failureReason = reason.c_str();
			const auto decision = Decide(result, budget);
			if (executed)
			{
				const char* status = decision.next == Next::Complete ? "policy" : decision.next == Next::Fallback ? "native" :
					decision.next == Next::Repair ? "repair" : decision.next == Next::Continue ? "continue" : "resolved";
				LogPrediction(request, number, prediction, repair.participants, commands, before, record ? Boundary(player) : "", status);
				// Vox Deorum: a standalone Reinforce ends with its plan, so only a command needs its own end row.
				if (record && request.intent == kSearchIntentReinforce && commandId >= 0) reinforcing = player;
			}
			if (decision.charge) ++budget.failed;
			UpdateExclusions(repair.exclusions, decision.next, result, commands, refused);
			if (decision.next == Next::Fallback)
			{
				Log(request, number, "native", decision.reason ? decision.reason : reason);
				ids.clear();
				for (UnitRef unit : request.participants) ids.push_back(unit.id);
				return ids.empty();
			}
			if (decision.next == Next::Repair || decision.next == Next::Continue)
			{
				Log(request, number, decision.charge ? "repair" : "continue", reason);
				continue;
			}
			if (decision.next != Next::Complete)
				Log(request, number, "resolved", reason);
			return true;
		}
		return true;
	}

	// Vox Deorum: begin package validation before the first tactical engagement.
	void Start(const CvGame& game)
	{
		if (!loader && !scorer.handle && Mode(game) > 0)
			loader = CreateThread(NULL, 0, Load, NULL, 0, NULL);
	}

	// Vox Deorum: finish any pending load before the module can be unloaded.
	void Shutdown()
	{
		if (loader)
		{
			WaitForSingleObject(loader, INFINITE);
			CloseHandle(loader);
			loader = NULL;
		}
		Release();
	}
}
