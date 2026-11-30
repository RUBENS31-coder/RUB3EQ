#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace rub3eq {
constexpr double pi = 3.1415926535897932384626433832795;
constexpr int maxBands = 24;
constexpr int maxFFT = 8192;
constexpr int spectrumPoints = 512;
constexpr int convolutionHop = 256;
constexpr double minFrequency = 10.0;
constexpr double maxFrequency = 30000.0;
inline double dbToGain(double db) { return std::pow(10.0, db * 0.05); }
inline double gainToDb(double x) { return 20.0 * std::log10(std::max(1.0e-12, x)); }
inline double safe(double x) { return std::isfinite(x) ? x : 0.0; }
inline double clampFrequency(double f, double sr) {
    const double upper=std::min(maxFrequency,sr*0.475);
    const double lower=std::min(minFrequency,sr*0.1);
    return std::clamp(f,lower,upper);
}
enum class Shape : int { Bell, LowShelf, HighShelf, LowCut, HighCut, Notch,
                         BandPass, TiltShelf, FlatTilt, AllPass, Count };
enum class Route : int { Stereo, Left, Right, Mid, Side, Count };
enum class Dynamics : int { Off, Band, Spectral, Count };
enum class Phase : int { ZeroLatency, Smooth2x, LinearFIR, Count };
enum class Character : int { Clean, Gentle, Warm, Count };
inline constexpr const char* shapeNames[] = {"Bell", "Low Shelf", "High Shelf", "Low Cut",
    "High Cut", "Notch", "Band Pass", "Tilt Shelf", "Flat Tilt", "All Pass"};
inline constexpr const char* routeNames[] = {"Stereo", "Left", "Right", "Mid", "Side"};
inline constexpr const char* phaseNames[] = {"Zero Latency", "Smooth 2x", "Linear FIR"};
inline constexpr int slopes[] = {6, 12, 24, 36, 48, 72, 96};
struct Band {
    bool enabled = false;
    Shape shape = Shape::Bell;
    Route route = Route::Stereo;
    double frequency = 1000.0, gain = 0.0, q = 1.0;
    int slope = 1;
    Dynamics dynamics = Dynamics::Off;
    double range = -6.0, threshold = -24.0, attack = 15.0, release = 180.0;
    bool external = false, solo = false;
    double detectorHP = 10.0, detectorLP = 30000.0, density = 0.75;
};
struct Settings {
    std::array<Band, maxBands> bands{};
    double output = 0.0, mix = 1.0;
    bool bypass = false, autoGain = false;
    Phase phase = Phase::ZeroLatency;
    int resolution = 1;
    Character character = Character::Clean;
    bool pre = true, post = true, external = false, freeze = false, collisions = true;
    int analyzerResolution = 1, analyzerSpeed = 1, analyzerRange = 1;
    double analyzerTilt = 3.0;
    int displayRange = 1, scale = 1;
};
inline bool gainShape(Shape s) {
    return s == Shape::Bell || s == Shape::LowShelf || s == Shape::HighShelf ||
           s == Shape::TiltShelf || s == Shape::FlatTilt;
}
inline bool supportsDynamics(Shape s) {
    return s == Shape::Bell || s == Shape::LowShelf || s == Shape::HighShelf;
}
inline bool hasSpectral(const Settings& s) {
    for (const auto& b : s.bands)
        if (b.enabled && supportsDynamics(b.shape) && b.dynamics == Dynamics::Spectral)
            return true;
    return false;
}
inline bool needsSpectralStage(const Settings& s) {
    if (hasSpectral(s)) return true;
    if (s.phase == Phase::LinearFIR)
        for (const auto& b : s.bands)
            if (b.enabled && supportsDynamics(b.shape) && b.dynamics != Dynamics::Off)
                return true;
    return false;
}
inline int fftSize(int resolution) { return 2048 << std::clamp(resolution, 0, 2); }
inline int latencyFor(const Settings& s) {
    return (s.phase == Phase::LinearFIR ? fftSize(s.resolution)/2 + convolutionHop :
            s.phase == Phase::Smooth2x ? 16 : 0) +
           (needsSpectralStage(s) ? fftSize(s.resolution) : 0);
}
struct SpectrumFrame {
    std::array<float, spectrumPoints> pre{}, post{}, external{};
    double sampleRate = 48000.0;
    float inputPeak = 0, outputPeak = 0, autoGainDB = 0;
    bool sidechainActive = false;
};
}
