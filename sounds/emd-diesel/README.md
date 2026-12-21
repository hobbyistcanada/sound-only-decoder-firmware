# EMD diesel sound set (final)

WAV, mono, 16-bit, 22050 Hz. Built from the parts you approved.

| File | Plays as | Source |
|---|---|---|
| startup | one-shot, then start idle_loop right after (the end flows into it) | First 3.7 s (cranking + catch) from OpenArt, then the real idle recording sped up and settled (flare to ~500 rpm for 2 s, eases to ~410 rpm held 3.5 s, then settles to idle over 3.5 s), with a touch of notch 3 |
| idle_loop, notch1_loop ... notch8_loop | loops, crossfade ~0.5-1 s on throttle change | Real CC0 recordings (EMD V16 load test + yard idle) |
| shutdown | one-shot, its start flows from idle_loop | OpenArt AI, level-matched |
| horn_start / horn_loop / horn_end | start, repeat loop while held, end | Real CC0 recording, freight yard horn |
| horn_full, horn_short | one-shots | same |
| bell_loop | loop (4 strikes, ~0.57 s apart) | Real CC0 recording of a CP GP38-2 bronze bell, engine filtered out |
| brake_squeal_loop / brake_squeal_full | loop while braking / one-shot | OpenArt AI |
| air_release, coupler | one-shots | Real CC0 recordings |

Notch rpm model (EMD governor): 315, 315, 399, 483, 567, 652, 736, 820, 904.
Freesound links and authors: ../real-recordings/SOURCES.md. OpenArt clips were generated on your OpenArt account (Personal Project).
