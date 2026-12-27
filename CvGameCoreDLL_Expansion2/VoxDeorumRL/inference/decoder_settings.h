// Installed from simulator/include/execution/policy/decoder_settings.h. Edit that source, then reinstall.

#pragma once

#include <cmath>
#include <cstdint>
#include <string>

// Internal walk slots only. Slot 4 is retired.
enum DecoderKind { DECODER_GREEDY, DECODER_SAMPLED, DECODER_NULL, DECODER_TEACHER,
    DECODER_ROW_OUTCOME = 5, DECODER_OUTCOME_BEAM };

struct DecoderRule
{
    const char* name;
    DecoderKind kind;
    bool game, exported, model, rows, beam, temperature;
};

struct DecoderLimits
{
    std::uint32_t minimumWidth, maximumWidth, gameWidth;
    double temperatureFloor, temperature, shareFloor, shareCeiling, share;
};

// Literal rows read by learning/inference/decoder_settings.py. Floors are exclusive.
constexpr DecoderRule decoderRules[] = {
    {"greedy", DECODER_GREEDY, true, true, true, false, false, false},
    {"sampled", DECODER_SAMPLED, true, false, true, false, false, true},
    {"outcome", DECODER_ROW_OUTCOME, true, true, true, true, false, true},
    {"outcome-beam", DECODER_OUTCOME_BEAM, true, true, true, true, true, true},
    {"teacher", DECODER_TEACHER, false, false, false, false, false, false},
    {"null", DECODER_NULL, false, false, false, false, false, false},
};
constexpr const char* beamModes[] = {"quality", "quality-diversity"};
constexpr bool defaultDiverse = {true};
constexpr DecoderLimits decoderLimits = {1, 4294967295, 4, 0.0, 1.0, 0.0, 1.0, 0.9};

constexpr double kDefaultPlausibleShare = decoderLimits.share;

// Match an active name without changing the caller's selection on failure.
inline bool ParseDecoderKind(const std::string& name, DecoderKind* kind)
{
    for (const auto& rule : decoderRules)
        if (name == rule.name)
        {
            *kind = rule.kind;
            return true;
        }
    return false;
}

// Look up the capabilities of a walk slot.
inline const DecoderRule& DecoderRuleFor(DecoderKind kind)
{
    for (const auto& rule : decoderRules)
        if (kind == rule.kind) return rule;
    static const DecoderRule unknown = {"unknown", kind, false, false, false, false, false, false};
    return unknown;
}

// Return the active name used in records and logs.
inline const char* DecoderKindName(DecoderKind kind) { return DecoderRuleFor(kind).name; }

// Tell queue setup whether the walk needs model scores.
inline bool DecoderNeedsModel(DecoderKind kind) { return DecoderRuleFor(kind).model; }

enum class DecoderSource { Template, Runtime, Game, Package };

struct ResolvedDecoder
{
    DecoderKind kind = DECODER_GREEDY;
    std::uint32_t candidates = 1;
    double temperature = decoderLimits.temperature;
    double plausibleShare = decoderLimits.share;
    bool diverse = false;
};

struct DecoderError
{
    std::string field, reason;
    // Test whether resolution failed.
    explicit operator bool() const { return !field.empty(); }
};

// Resolve typed input. Null pointers mean absent; callers reject explicit nulls before this step.
inline DecoderError ResolveDecoder(DecoderSource source, const std::string& name, const double* width,
    const double* temperature, const double* share, const std::string* selection, ResolvedDecoder& result)
{
    ResolvedDecoder value;
    const bool game = source == DecoderSource::Game;
    const bool package = source == DecoderSource::Package;
    if (package && name == "row-outcome") value.kind = DECODER_ROW_OUTCOME;
    else if (!ParseDecoderKind(name, &value.kind)) return {"decoder", "unknown decoder '" + name + "'"};
    const auto& rule = DecoderRuleFor(value.kind);
    if ((game && !rule.game) || (package && !rule.exported))
        return {"decoder", "unsupported decoder '" + name + "'"};
    if (width && !rule.beam) return {"candidates", "is only for outcome-beam"};
    if (rule.beam)
    {
        if (!width && !game) return {"candidates", "is required for " + name};
        const double count = width ? *width : decoderLimits.gameWidth;
        if (!(count >= decoderLimits.minimumWidth && count <= decoderLimits.maximumWidth && std::floor(count) == count))
            return {"candidates", "must be a positive 32-bit unsigned integer"};
        value.candidates = static_cast<std::uint32_t>(count);
    }
    if (selection)
    {
        if (!rule.beam) return {"beamSelection", "is only for outcome-beam"};
        if (*selection == beamModes[1]) value.diverse = true;
        else if (*selection != beamModes[0]) return {"beamSelection", "unknown mode '" + *selection + "'"};
    }
    else if (rule.beam) value.diverse = defaultDiverse;
    if (package && rule.beam && !temperature) return {"temperature", "is required for an exported beam"};
    if (temperature)
    {
        if (!rule.temperature || (package && !rule.beam)) return {"temperature", "is unavailable for " + name};
        if (!std::isfinite(*temperature) || *temperature <= decoderLimits.temperatureFloor)
            return {"temperature", "must be a positive finite number"};
        value.temperature = *temperature;
    }
    if (share)
    {
        if (!rule.model || package || game) return {"plausibleShare", "is unavailable for " + name};
        if (!(*share > decoderLimits.shareFloor && *share <= decoderLimits.shareCeiling))
            return {"plausibleShare", "must be in (0, 1]"};
        value.plausibleShare = *share;
    }
    result = value;
    return {};
}

// Resolve one whole game override after Lua or the mod reader has checked types. Only Lua can name a
// beam selection; the mod reader passes null, which leaves a beam on the default.
inline DecoderError ResolveGameDecoder(const std::string& name, const double* width,
    const double* temperature, const std::string* selection, ResolvedDecoder& result)
{
    return ResolveDecoder(DecoderSource::Game, name, width, temperature, nullptr, selection, result);
}

// Validate outcome model facts as they become available, including a sampled opening's continuation.
inline DecoderError CheckDecoderModel(DecoderKind kind, bool continuation, bool separate, const bool* rows)
{
    if (DecoderRuleFor(kind).rows || continuation)
    {
        if (separate) return {"outcomeModel", "cannot be used with outcome or outcome-beam"};
        if (rows && !*rows) return {"rows", std::string(continuation ? "outcome continuation" : DecoderKindName(kind)) +
            " needs a rows head"};
    }
    return {};
}
