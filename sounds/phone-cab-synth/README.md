# Phone cab synth sounds (extra sounds)

Rendered from the Web Audio recipe of the phone cab mockup ("AI automation for train run" project), 2026-12-25.
Extra to the EMD diesel set, which is unchanged.

Format: WAV, mono, 16-bit, 22050 Hz, the decoder's format. Levels are the recipe's own (peak about 0.44 of full scale);
the decoder's horn/bell volume CVs (152/153) set the loudness.

| File | Plays as | Notes |
|---|---|---|
| horn_start.wav | 0.3 s attack (gain to 0.42, time constant 0.05 s) | flows into horn_loop |
| horn_loop.wav | 1.0 s seamless loop while the horn key is held | exact period: partials at 312, 371, 416, 495, 623 Hz |
| horn_end.wav | 0.6 s release (time constant 0.09 s) | starts at the loop's phase |
| horn_full.wav / horn_short.wav | one-shots, 2.0 s / 0.6 s held | |
| bell_loop.wav | 4 strikes, 0.62 s apart, 2.48 s seamless loop | strike tails overlap and wrap around |
| bell_strike.wav | one strike, 0.9 s | spare |
| idle_loop.wav, notch1_loop.wav ... notch8_loop.wav | 2.0 s seamless engine loops (added 2026-12-25) | saw 36+6n Hz, low-pass 170+48n Hz, pulse 6.5+1.5n Hz |
| brake_apply.wav | 0.5 s air hiss, brake applied to full | band-pass 4200 Hz |
| brake_release.wav | 0.9 s air hiss, brake fully released | band-pass 4200 Hz |

Recipe: five band-limited sawtooths (gain 0.2 each) -> horn gain -> low-pass biquad 2300 Hz, Q 0.6 dB.
The recipe detunes each one up by a random 0 to 0.4 %; here each is rounded up to the next whole Hz (0.16 to 0.32 % up),
which keeps the same chord and makes a 1 s loop repeat exactly. Bell: sines 830/1245/1990/2710 Hz at 0.16/0.08/0.09/0.04,
each falling exponentially to 0.0008 over 0.9 s.
Engine recipe: white noise (gain 1) + sawtooth at 36+6n Hz (gain 0.35) -> low-pass biquad 170+48n Hz, Q 1 dB ->
times 0.6 + 0.45 sin(6.5+1.5n Hz) -> gain 0.15+0.028n (n = 0 idle, 1..8 notches; relative levels kept, so these are
much quieter than the EMD recordings: idle peaks at 0.10, notch 8 at 0.32 of full scale). Loops are 2 s so the sawtooth
and the pulse both make whole cycles; the noise is a 2 s tile filtered in steady state, so each loop repeats exactly.
The cab's own glide between notches (frequency time constant 0.35 s, gain 0.15 s) is not baked in; the decoder does its
own crossfade and pitch glide. Brake: white noise -> band-pass biquad 4200 Hz, Q 0.8 -> gain 0.28 falling exponentially
to 0.001 over the length.
Re-render: python3 render_phone_cab.py <folder> (horn, bell) and python3 render_phone_cab_engine.py <folder>
(engine, brake); both need numpy and scipy.

Not part of the decoder release: these are spare files, the release sound pack is the EMD set.
