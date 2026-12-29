// srv_model_left_out.h - one model file through ModelRenderer::prepare, and the LOUD line for a file the server leaves
// out because prepare failed on it (ticket 5862, D377). Header only, included by the layer (srv_model_layer_c5r.cpp,
// prepare) and by server/tests/render/landmarks/left_out_test.cpp (the layer is not in that test's link). Written
// 2026-12-20 for this repository (GPL-3.0-or-later); research/06-tooling-and-workflows/live-options.md 6.15.
//
// The layer makes a file drawable only when its buffers are made and every t0 / t1 of its parts loads; a file that fails
// stays out of the drawable set, so its keys are not in the identity set and the game goes on drawing it (no white or
// black stand-in). Before 5862 such a failure was only counted ("N prepare failures" in the models line), so a player's
// report did not say which file. Now the first failure of each file in the layer's life (the session: the layer is made
// once per server, and a new device prepares every file again) gives one LOUD line with the file's name and prepare's
// reason, which names the texture ("<file>.gr2: texture <name> not drawable"). The count is unchanged: every failed
// prepare, as before. A broken install (a missing pack) fails thousands of files: kNamed lines at most, then one line that
// says the rest are counted only.
#pragma once

#include "c5r/status.h"

#include <cstddef>
#include <cstdint>
#include <set>
#include <string>

namespace srvmodels {

class ModelLeftOut
{
public:
	static constexpr size_t kNamed = 32;

	// A file whose prepare failed (file: its lower-case .gr2 name; why: prepare's Status::str()). Returns the line to write
	// (RNote) or "" when this file was named already, or when kNamed files were and the "more" line was given.
	std::string line(const std::string& file, const std::string& why)
	{
		if(!m_told.insert(file).second)
			return std::string();
		if(m_told.size() > kNamed)
		{
			if(m_moreSaid)
				return std::string();
			m_moreSaid = true;
			return "LOUD: models: more than " + std::to_string(kNamed) +
			       " model files are left out (the install may be broken); the rest are counted only (\"prepare failures\" in "
			       "the models line), not named (ticket 5862)";
		}
		return "LOUD: models: the model file '" + file + "' is left out (the server does not draw it; the game draws it as "
		       "before): " + why + " (said once per file; ticket 5862)";
	}
	size_t files() const { return m_told.size(); }   // distinct files that failed

private:
	std::set<std::string> m_told;
	bool m_moreSaid = false;
};

// The layer's prepare step for one file: prepare(file) -> c5r::Status. True when the file is drawable. A failure is
// counted in `failed` (every failure, as before 5862) and, the first time for the file, said through note(line).
template <class Prepare, class Note>
bool PrepareModelFile(uint32_t file, const std::string& gr2, Prepare prepare, uint32_t& failed, ModelLeftOut& leftOut,
                      Note note)
{
	const c5r::Status st = prepare(file);
	if(st.ok())
		return true;
	failed++;
	const std::string l = leftOut.line(gr2, st.str());
	if(!l.empty())
		note(l);
	return false;
}

}   // namespace srvmodels
