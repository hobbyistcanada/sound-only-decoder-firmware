# Sources and licenses (real-recordings set)

Every source below is Creative Commons 0 (public domain dedication) on Freesound, checked on its page on 2026-12-20.
No attribution is legally required; credits are kept here anyway. Files were taken from Freesound's HQ MP3 previews,
then cut, looped, mixed down to mono and converted to 16-bit 22050 Hz.

| Output file(s) | Source | Author | What it is |
|---|---|---|---|
| idle_loop, notch1-4 (idle part) | https://freesound.org/people/themanitou/sounds/146325/ | themanitou | Three diesel locomotives idling in a yard (type not stated) |
| notch5-8, notch1-4 (load part) | https://freesound.org/people/kicknit79/sounds/135700/ | kicknit79 | EMD V16 locomotive on load test, ramping up to notch 8 |
| horn_start/loop/end/full, horn_short | https://freesound.org/people/reg7783/sounds/727711/ | reg7783 | Locomotive horn blasts at a freight yard in Chesapeake, VA |
| bell_loop, bell_ringing_full | https://freesound.org/people/chungus43A/sounds/843359/ | chungus43A | CP freight leaving a siding, two EMD GP38-2s, bronze locomotive bell ringing. Bell isolated by filtering out the engine (noise reduction + band-pass on the bell's partials: 916, 1746, 1988, 3354, 4974 Hz), 4 strikes per loop at ~0.57 s |
| air_release | https://freesound.org/people/totalcult/sounds/388568/ | totalcult | Train at a platform releasing its air brake |
| coupler, coupling_full | https://freesound.org/people/craigsmith/sounds/480819/ | craigsmith | Two train cars coupling |

Rejected: Freesound clips labelled CC0 but described as cut from YouTube videos (FunWithSound), and clips that are synthesized rather than recorded.

## Specs used
- EMD notch speeds (rpm): idle/N1 315, N2 399, N3 483, N4 567, N5 652, N6 736, N7 820, N8 904. Derived from the Woodward governor
  solenoid table (A=+1, B=+4, C=+2, D=-2 steps; N2 A, N3 C, N4 AC, N5 BCD, N6 ABCD, N7 BC, N8 ABC) with 315 idle and 904 max:
  https://forum.trains.com/t/diesel-notch-power-settings/315159?page=2 and https://en.wikipedia.org/wiki/EMD_645
- Nathan K5LA notes: D#4 311, F#4 370, G#4 415, B4 494, D#5 622 Hz: https://train-horn.pages.dev/glossary/k5la/
