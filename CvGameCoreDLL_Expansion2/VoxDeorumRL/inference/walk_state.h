// Installed from simulator/include/execution/policy/walk_state.h. Edit that source, then reinstall.

#pragma once

#ifdef VOX_SIMULATOR_GENERATED_HEADER
#include "replica/local_tokens.h"
#else
#include "local_tokens.h"
#endif

#include <algorithm>
#include <array>
#include <cstring>
#include <string>
#include <vector>

// Compare walks within one request and token view. Keys own their bytes across rewinds.
// They are local to the process: the decision, sides and token numbering are fixed by the caller.
namespace walkState {
namespace detail {

// A borrowed byte range over one table of packed, padding-free token rows.
struct Table
{
    // Preserve row order, including the order of the legal mask.
    template<class Row> Table(const std::vector<Row>& rows)
        : data(reinterpret_cast<const char*>(rows.data())), bytes(rows.size() * sizeof(Row)) {}

    const char* data;
    size_t bytes;
};

// Keep one list for direct comparisons and owned keys.
inline std::array<Table, 13> Tables(const localTokens::TokenState& state)
{
    return {{state.tiles, state.units, state.cities, state.reach, state.attackOptions, state.exposure,
        state.optionVictims, state.tradeSteps, state.adjacencyModifiers, state.legal, state.tileTruth,
        state.unitTruth, state.cityTruth}};
}

// Encode lengths and indices at fixed width so adjacent tables cannot run together.
inline void AppendSize(std::string& key, size_t value)
{
    key.append(reinterpret_cast<const char*>(&value), sizeof(value));
}

} // namespace detail

// Check two states directly without building or retaining keys.
inline bool SameState(const localTokens::TokenState& left, const localTokens::TokenState& right)
{
    const auto a = detail::Tables(left);
    const auto b = detail::Tables(right);
    for (size_t i = 0; i < a.size(); ++i)
        if (a[i].bytes != b[i].bytes || (a[i].bytes && std::memcmp(a[i].data, b[i].data, a[i].bytes) != 0))
            return false;
    return true;
}

// Identify the exact actor tables. Only a scorer that ignores command history can share
// predictions across different prefixes, with all other forward inputs held fixed.
inline std::string ActorKey(const localTokens::TokenState& state)
{
    const auto tables = detail::Tables(state);
    size_t bytes = tables.size() * sizeof(size_t);
    for (const auto& table : tables) bytes += table.bytes;
    std::string key;
    // Leave room for the frontier or endpoint suffix without copying the tables again.
    key.reserve(bytes + 3 + 4 * sizeof(int));
    for (const auto& table : tables)
    {
        detail::AppendSize(key, table.bytes);
        if (table.bytes) key.append(table.data, table.bytes);
    }
    return key;
}

// Group live candidates at one depth under a fixed repair list. The first still-matching
// exclusion identifies its entire prefix at this depth, even if the ban is several steps away.
inline std::string FrontierKey(const localTokens::TokenState& state, bool restartPending,
    const std::vector<PolicyCommand>& prefix, const RepairExclusions& exclusions)
{
    std::string key = ActorKey(state);
    key.push_back('F');
    key.push_back(restartPending);
    for (size_t i = 0; i < exclusions.size(); ++i)
    {
        const auto& path = exclusions[i];
        if (path.size() > prefix.size() && std::equal(prefix.begin(), prefix.end(), path.begin()))
        {
            detail::AppendSize(key, i);
            break;
        }
    }
    return key;
}

// List support by action, actor and endpoints, independently of insertion order.
inline std::vector<std::array<int, 4>> SupportRows(const ExpansionResult& result)
{
    std::vector<std::array<int, 4>> rows;
    for (u32 index : result.supportAssignmentIndices)
    {
        const STacticalAssignment& row = result.assignments[index];
        rows.push_back({{static_cast<int>(row.eAssignmentType), row.iUnitID, row.iFromPlotIndex, row.iToPlotIndex}});
    }
    std::sort(rows.begin(), rows.end());
    return rows;
}

// Group checked plans by their final walk, completion, restart and support placement.
// Keep the original paths for replay: a matching forecast does not guarantee the same combat.
inline std::string EndpointKey(const localTokens::TokenState& state, bool endsPlan, const ExpansionResult& expansion)
{
    std::string key = ActorKey(state);
    key.push_back('E');
    key.push_back(endsPlan);
    key.push_back(expansion.restartRequired);
    for (const auto& row : SupportRows(expansion))
        key.append(reinterpret_cast<const char*>(row.data()), row.size() * sizeof(int));
    return key;
}

} // namespace walkState
