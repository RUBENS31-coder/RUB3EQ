# Validation

Automated checks are reproducible from the committed code. The GitHub Actions run for the exact commit is authoritative for its Windows build result. Regression tests also check finite output under extreme composite gain, nonfinite host input and subsequent recovery. The Windows lifecycle test captures one actual editor image for visual review.

`rub3eq_dsp_tests` checks FFT reconstruction, all ten filter shapes and extreme Q, 44.1/48/96/192 kHz filter stability, unity reconstruction and exact reported latency in all three modes, measured bell gain, Mid/Side separation, dynamic reduction, disconnected/external sidechain, removing dynamic reduction, spectral selectivity for a loud and quiet tone within one broad band, stereo anti-phase analyzer energy, finite output during rapid automation, and exact/corrupt/truncated state handling.

`rub3eq_host_tests` loads the compiled module through the real VST3 factory. It creates and destroys 16 processor/controller pairs, connects them through the SDK host implementation, negotiates mono/stereo and auxiliary buses, processes 32/64-bit audio at 44.1/48/96/192 kHz with blocks of 0, 1, 7, 64, 128, 257, 1024 and 4096, sends timestamped parameter changes, and round-trips component state. On Windows it opens/closes and resizes the custom editor 64 times while pumping native UI messages. Linux is a headless validation build.

The Windows workflow also builds and runs Steinberg's VST3 Validator, uploads its complete report and CTest output, and packages the plugin only on success. Test coverage is bounded and does not prove absence of crashes or audio artifacts in every host scenario.

## Pending manual acceptance in FL Studio

No test in a real FL Studio installation is claimed by this repository. The following acceptance work requires FL Studio on Windows:

1. Scan with Verify plugins, load on a Mixer insert, play audio at 44.1/48/96 kHz.
2. Close/reopen the editor repeatedly, resize/scale and test F11/Esc.
3. Automate frequency/gain/Q; save FLP, close FL Studio and reopen it, checking the recalled state.
4. Route and verify external sidechain; compare normal and spectral dynamics.
5. Stop playback, switch processing modes and confirm host latency compensation with a parallel dry path.
6. Render offline, compare to live playback, check CPU with several active instances, and check silence/disable/re-enable transitions.
7. Test narrow low-frequency filters and extreme automation by listening, because finite FIR resolution and topology switching have documented limits.

Use Clean, Zero Latency and Output at 0 dB for the first host check. Include Windows version, FL Studio build, sample rate, block size, plugin commit and the Plugin Manager report with any issue.
