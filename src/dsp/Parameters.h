#pragma once
#include "Types.h"
#include <atomic>
#include <string>
#include <vector>

namespace rub3eq {
static_assert(std::atomic<double>::is_always_lock_free,"RUB3EQ requires lock-free 64-bit atomics");
enum Global : uint32_t { Output, Mix, Bypass, AutoGain, PhaseMode, Resolution, CharacterMode,
    AnalyzerPre, AnalyzerPost, AnalyzerExternal, AnalyzerFreeze, AnalyzerCollisions,
    AnalyzerResolution, AnalyzerSpeed, AnalyzerRange, AnalyzerTilt, DisplayRange, Scale,
    GlobalCount };
enum Field : uint32_t { Enabled, FilterShape, Frequency, Gain, Q, Slope, Routing,
    DynamicMode, DynamicRange, Threshold, Attack, Release, ExternalTrigger, DetectorHP,
    DetectorLP, Solo, Density, FieldCount };
constexpr uint32_t bandBase = 100, bandStride = 32;
constexpr uint32_t paramStorage = bandBase + maxBands * bandStride;
constexpr uint32_t bandId(int band, Field field) {
    return bandBase + static_cast<uint32_t>(band)*bandStride + field;
}
struct ParamSpec {
    uint32_t id;
    std::string title, unit;
    double lo, hi, initial;
    bool logarithmic = false, integer = false, automate = true;
    std::vector<std::string> choices;
    double plain(double normalized) const;
    double normalized(double plainValue) const;
};
const std::vector<ParamSpec>& parameterSpecs();
const ParamSpec* spec(uint32_t id);
class ParameterStore {
public:
    ParameterStore();
    void set(uint32_t id, double normalized);
    double get(uint32_t id) const;
    void setPlain(uint32_t id, double value);
    double getPlain(uint32_t id) const;
    Settings snapshot() const;
    std::vector<uint8_t> serialize() const;
    bool deserialize(const void* data, size_t size);
private:
    std::array<std::atomic<double>, paramStorage> values{};
};
}
