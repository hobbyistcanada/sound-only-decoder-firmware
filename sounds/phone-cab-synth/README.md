# Phone cab synth horn + bell (extra sounds)

Rendered from the Web Audio recipe of the phone cab mockup ("AI automation for train run" project), 2026-12-25.
Extra to the EMD set (sounds/emd-diesel/), which is unchanged.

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

Recipe: five band-limited sawtooths (gain 0.2 each) -> horn gain -> low-pass biquad 2300 Hz, Q 0.6 dB.
The recipe detunes each one up by a random 0 to 0.4 %; here each is rounded up to the next whole Hz (0.16 to 0.32 % up),
which keeps the same chord and makes a 1 s loop repeat exactly. Bell: sines 830/1245/1990/2710 Hz at 0.16/0.08/0.09/0.04,
each falling exponentially to 0.0008 over 0.9 s.
Re-render: python3 render_phone_cab.py <output folder>  (needs numpy and scipy)

Not part of the decoder release: the firmware plays one horn and one bell per pack, so these are kept as spare files.
