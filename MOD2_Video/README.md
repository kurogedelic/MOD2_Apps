# MOD2 Video — MVP0 (experimental)

Monochrome audio visualizer for HAGIWO MOD2, XIAO RP2350.
**Not a drop-in firmware: a hardware video-output modification is required.**
No changes to the other MOD2 Apps or their browser flasher.

## Hardware

* GP1: raw 1-bit 75 MHz PDM from PIO, not the normal audio OUT.
* GP26 / GP27: time / gain pots.
* GP28: audio input via existing MOD2 input circuit, POT3 bias.
* GP7: external frame strobe; GP0: freeze; GP6: mode button.
* GP5: LED kept off (known ADC noise on the MOD2).
* Modes: test pattern (default), scope, strata, spectrum. Button cycles.
  First active gate on IN1 switches to clocked image updates until the mode
  changes. This strobes the latest captured waveform, not sample-accurate
  external scope triggering. Gate idle levels are measured at boot, so boot
  with both gates inactive. IN2 freezes the displayed frame.
* MOD2 requires Eurorack +/-12 V for the analog input; MCU-side input jumper,
  calibrated bias (compile-time MOD2_BIAS defaults to 1937 for the original
  test unit, not a universal value), attenuate input to MOD2 range (~+/-2.1 V).
  The existing input rolls off near 7.2 kHz. Do not directly apply 10 Vpp.

**Do not connect the existing amplified +/-5 V audio OUT to a TV.**
Disconnect the stock output stage from the video jack. For initial tests
take GP1 directly to a separate RC network and RCA ground; leave the stock
jack disconnected. Candidate network (not bench validated):

    GP1 -- 180R --+-- RCA center -- TV 75R termination
                  |
                 560pF
                  |
    GND ----------+-- RCA shield

First measure with a 75-ohm dummy termination (not a second parallel
termination when a TV is connected). Ideal unloaded GPIO 3.3 V gives
~0.97 V full-scale into 75 ohms, ~0.32 V black; actual pad resistance
and 12 mA nominal drive setting will reduce this. Peak current estimate
~13 mA; use a larger series resistor or a suitable video buffer if the
actual GPIO voltage/current or waveform is outside specification.
The RC is a one-pole starting point, not a validated reconstruction filter.
Do not connect a TV until sync/black/white levels and grounds are checked.

## Engine

C99, no floating-point DSP. One-bit GPIO output uses precomputed 12-bit
density patterns: black is 4/12 ones, white 12/12 (9 physical gray levels).
LSB-first PIO autopull 32, TX FIFO join, chained ping-pong DMA.
At 150 MHz sysclock with integer PIO divider 2:
* 4768 bits/line = 63.5733 us (15.7299 kHz)
* 262 lines/frame = 60.0377 Hz, progressive NTSC-like 240p, no burst.
* 352-bit horizontal sync ~4.69 us; active at bit 800, width 3840 bits =
  51.2 us; 128-bit front porch. Vertical sync uses 6 short / 6 broad /
  6 short half-line pulses. This is a nonstandard progressive approximation,
  not broadcast NTSC or a certified 480i signal.
* 9.375 MB/s video DMA. Core 0 refills an inactive buffer every line;
  the other DMA channel starts automatically. Core 0 FFT is preemptible
  by the higher-priority video DMA interrupt. Video deadline not measured.
* 144 kS/s ADC round robin, 48 kS/s/channel; ADC DMA on core 1, blocks of
  256 samples per channel. FIFO errors stop capture to avoid channel swaps.
* 1024-point scaled Q15 Hann FFT, 512-sample hop (nominal 93.75 windows/s).
  Alternating independent windows dispatched to core 0 and core 1;
  if core 0 still busy, core 1 computes the next window rather than blocking.
  Latest completed result wins. No cross-core butterfly barriers.
* Two 320x240 gray framebuffers; swap on vertical blank. Missed render
  deadlines leave the previous frame displayed.
* Debugger counters video_missed / adc_missed: nonzero is a failure;
  reset after a stream fault. They are not proof that no PIO stall occurred.

## Host (Linux)

    make -C MOD2_Video test all
    cd MOD2_Video
    python3 preview.py
    python3 preview.py --wav input.wav

Requires C compiler, make, Python 3 and SDL2 shared runtime. WAV is
48 kHz mono PCM16; otherwise internal triangle wave. Keys 0–3 select modes,
Esc exits. SDL2 shows the output of C PDM line encoding and fixed-point
one-pole RC model plus pixel aperture averaging, not raw framebuffer.
The decoder knows the nominal raster boundaries; it does not model a real
TV's sync PLL, AGC, clamp, overscan, comb filters or cable ringing.

## RP2350 firmware

Requires Pico SDK 2.2.0 (including submodules), CMake, ARM GNU toolchain.

    export PICO_SDK_PATH=/path/to/pico-sdk
    cmake -S MOD2_Video -B MOD2_Video/build-pico -DPICO_BOARD=seeed_xiao_rp2350
    cmake --build MOD2_Video/build-pico -j

Expected output: build-pico/mod2_video.uf2. BOOTSEL copy as usual,
with MOD2 power ribbon disconnected when connecting USB.

### RP2040 bench test

A plain RP2040 Pico/Pico Zero is useful even without MOD2; compile with
-DPICO_BOARD=pico in a fresh build directory. Raw GPIO mapping is the same.
125 MHz CPU, fractional PIO divider 1+171/256 (~74.94 MHz), same
monochrome bitstream; fractional-clock jitter and smaller RAM need checking.
Test pattern is available with no ADC input; connect only the separate
video RC and ground. To change modes on a Pico, pull GP6 low momentarily.
For audio, use a protected, 0–3.3 V biased input on GP28; GP26 and GP27
need stable voltages (pots). Do not connect Eurorack signals directly.
RP2040 is a video bench target, not a claim of equivalent FFT performance.

## Verification

Host tests check every active pixel's decoded density, horizontal / vertical
sync pulses, nine gray levels through the RC model, Q15 FFT tone and silence,
render modes. SDL2 dummy display can exercise the entire preview path.
Hardware output, PIO/DMA underrun, ADC noise, RP2040 RAM size/timing,
gate polarity, actual TV lock, waveform quality, firmware build and power
behavior remain to be verified. No claim of real-time performance or
commercial readiness is made until measured.

License: repository MIT.
