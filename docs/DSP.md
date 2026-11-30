# DSP implementation

The source is original C++17. Standard biquad equations follow the [W3C Audio EQ Cookbook](https://www.w3.org/TR/audio-eq-cookbook/). The external component API uses the MIT-licensed Steinberg VST3 SDK 3.8.0 pinned in CMake.

## Signal path

Input → IIR EQ (Zero Latency / Spectral) or matrix FIR → optional whole-band dynamic IIR → optional per-bin spectral processing → optional character → Auto Gain / Output → latency-aligned Mix → latency-aligned bypass.

IIR filters use transposed direct form II in double precision. Frequency and Q are smoothed in the logarithmic domain; gain in dB. Coefficients update every 32 samples. Cuts cascade 1–8 Butterworth biquads; user Q scales the first section. Mid=(L+R)/2 and Side=(L−R)/2.

Static linear processing samples the magnitude of each band's IIR response, forms a real 2×2 transfer matrix in band order, inverse transforms it, and centers/window-truncates a 2049-tap symmetric FIR. Four FFT convolution paths implement LL/LR/RL/RR; each has the same 1024-sample group delay plus 512-sample block delay. Finite resolution limits narrowband equivalence to the IIR curve. A background worker designs kernels from atomic parameter values; a SPSC triple buffer passes them without locks or allocation on the audio thread. The active frequency response interpolates towards each kernel every block. This interpolation has settling time and is not sample-accurate FIR automation.

Dynamic bands use a filtered, channel-aware RMS envelope. Level above threshold drives a 2:1 gain curve bounded by Range. Negative range reduces gain; positive range adds gain. FIR mode places this gain in a separate minimum-phase bell/shelf, not in the FIR kernel. Its detector is driven by the current pre-EQ signal and has no FIR lookahead alignment guarantee.

Spectral processing uses 2048-point FFTs at a 512-sample hop, periodic square-root Hann analysis/synthesis windows, and overlap-add normalization of 1/2. Magnitudes are measured per bin; attack/release smoothing is at hop rate. Gain is real and nonnegative, preserving bin phase but not making the total IIR+STFT path linear phase. Low/high shelves weight one side of the spectrum; bells weight bins using the corresponding unit-gain bandpass power response. The static signal path remains IIR in this mode.

The analyzer computes stereo energy from both channels separately so opposite-polarity material does not disappear. It shares no editable buffers with the GUI: published bins and meters are atomics. Meter requests and VST messages run on the editor timer, never in process(). No heap allocations, locks, file operations, or host messages occur in the audio processing method.

Parameter IDs and state encoding are stable for version 1. The binary state is explicit little endian, has version/count checks and an FNV-1a integrity check, and validates all values before replacing settings. It is not a security format. Unknown/truncated/corrupted states are rejected transactionally.

Mode is deliberately not automatable. Controller changes notify the processor before restarting host latency compensation. For normal host automation, events split processing at their sample offsets; the frequency/Q/gain smoothing then applies. Topology changes reset section history and can produce a discontinuity; mode switches reset latency buffers. This is a beta limitation rather than an undocumented interpolation guarantee.
