# Famous locomotive sound packs (updated 2026-12-30)

Nineteen packs for the sound decoder, made from ElevenLabs Sound Effects v3 takes. Each folder is a complete sound set
(20 WAVs, mono 16-bit 22050 Hz, plus `pack.json`), 3.4 to 3.9 MB. The 16 MB chip holds one pack at a time.
Load a folder with `tools/web/sound-uploader.html`. No firmware change is needed.

## Steam
| Folder | Why it is here | Sound |
|---|---|---|
| `steam/up-big-boy-4014` | Union Pacific 4-8-8-4 | Two engines drifting in and out of step, deep 3-chime 270 / 330 / 390 Hz |
| `steam/co-greenbrier-614` | C&O 4-8-4 | Crisp single exhaust, chime tuned towards a recording of 614 |
| `steam/usra-mikado` | The common 2-8-2 freight engine | Heavy chuff, 4-note chime |
| `canadian-steam/cpr-374` | Pulled the first transcontinental passenger train into Vancouver, 23 May 1887 | Light soft chuff, single-note whistle 615 Hz |
| `canadian-steam/cpr-royal-hudson-2860` | Royal Hudson class: 2850 pulled the 1939 royal train | Snappy exhaust, deep 5-note whistle |
| `canadian-steam/cpr-selkirk-5935` | Selkirk class, the last standard-gauge steam built in Canada for a Canadian railway (1949) | Heavy chuff, same whistle as 2860 (the real ones shared the type) |
| `canadian-steam/cn-6060` | First CN U-1-f "Mountain", given to the people of Alberta in 1980 | Passenger exhaust, chime at 427, 494 and 590 Hz |

## Diesel
| Folder | Engine | Horn |
|---|---|---|
| `diesel-first-generation/emd-f7` | EMD 567 V16 | Nathan M5 |
| `diesel-first-generation/emd-gp9` | EMD 567C V16 | Nathan P3 |
| `diesel-first-generation/alco-rs3` | ALCO 244 V12 | Leslie A-200 single note, 156 Hz |
| `diesel-second-generation/emd-sd40-2` | EMD 645 V16 | Leslie S-3L |
| `diesel-second-generation/emd-gp38-2` | EMD 645 V16, no turbo | Leslie S-5T |
| `diesel-modern/ge-dash9` | GE 7FDL V16 | Nathan K3LA |
| `diesel-modern/ge-es44ac` | GE GEVO V12 | Nathan K5H |
| `diesel-modern/emd-sd70ace` | EMD 710 V16 | Nathan K5LA |
| `diesel-passenger/emd-e8` | Two EMD 567 V12s, slightly out of step | Nathan P5a |
| `diesel-passenger/amtrak-p42` | GE 7FDL V16 | Nathan K5LA |
| `canadian-diesel/mlw-fpa4` | Montreal-built, ALCO-type 251 V12; every one went to CN, then VIA | Nathan K3L |
| `canadian-diesel/gmd-gmd1` | EMD 567C V12; built only in Canada for CN and Northern Alberta Railways | Nathan M3H |

CN 9000 (1929 main-line diesel) was left out: no recording or sound description was found, so it would be a guess.

## Comparison with real recordings
These are measurements, not a listening test. Real recordings on Freesound and YouTube were used.
Their audio was only measured. None of it is in the packs, except the approved GP38-2 bell used in the SD40-2 and GP38-2.
- **GE engines:** a real GE-powered freight under load (the engine type is a listener's guess) pulses 8.5 times a second and at multiples of that, 10 to 16 % deep.
  That is half crank speed near 1,025 rpm. The first ES44AC and P42 packs had almost none of it (5 % at most at full throttle), so this "chug" was added
  to both, and to the Dash 9. At full throttle they now pulse at 8.8 a second, 14 to 15 % deep.
- **ES44AC idle:** three YouTube recordings of real ones pulse in steps of 3.66 a second, which is 439 rpm (the pack idles at 440). The strongest pulses
  were at 11, 22 and 33 a second in the clearest recording. The pack's idle had the wrong rhythm, so this pattern was added. A fourth recording was unclear.
- **RS-3:** two real ones idle near 330 and 365 rpm (worked out from the pulses); the pack idles at 350. The tone balance is similar. No change needed.
- **CN 6060 whistle:** a real recording sounds 427, 494 and 590 Hz, and a second one is close to that. The pack was about 20 % too low, so it was raised to match.
- **Royal Hudson 2860 whistle:** real recordings disagree with each other. The pack is in the same range, but its exact notes could not be confirmed.
- **P42:** the tone balance is close to a real P42 passing (Amtrak 171). A YouTube idle loop turns near 450 rpm; the pack idles at 440.
- **SD70ACe:** compared with a real SD70M-2, the same engine family. The real one has more deep rumble below 120 Hz, which a small decoder speaker
  can't play. Its engine was turning near 345 rpm, and two YouTube SD70ACe idles near 370; the pack idles at 269. Left unchanged because it was approved.
- **Steam chuffs:** a real GWR 4-6-0 starting away has nearly the same tone balance and a similar fade (about 100 ms, packs 70 to 85 ms). No change needed.
- **GP9 and GMD1 speeds:** 275 to 835 rpm in 80 rpm steps, from the Western Pacific GP9 operating manual.
- **Horns:** every note is within 1 % of the listed note.
- **Decoder:** all 19 packs pass the firmware simulator's 110 s run.

## Not verified
- No real E8, GP9, Dash 9 or GMD1 engine, or Canadian steam exhaust, was compared. An FPA idle was measured but its pulses were unclear.
- The RS-3 and ES44AC under heavy load were not matched to a recording of a known throttle notch.
- The firing tone is weak in the RS-3 and SD70ACe at low notches, the Dash 9 at full throttle, the FPA-4 in the middle notches and the E8 at idle.
- Whistle notes of 374, 2860, 5935 and the Mikado are plausible, not matched to a source. Horn choices are typical ones; real units varied.
- Notch speeds other than the SD40-2, GP38-2, GP9 and GMD1 are approximate.

## Good to know
- Diesel horns: one ElevenLabs horn note re-pitched to each real chime and stacked, because the AI's own chords had wrong notes.
- Steam: chuff rate follows the notch, so it steps with speed and is not locked to the wheels.
- Not ElevenLabs: brake squeal in all packs (OpenArt, already approved) and the real bell in the SD40-2 and GP38-2.
- Real modern units often use electronic bells. A real-style bell is used here because the e-bell was rejected before.
- Railroad and locomotive names are descriptive labels. Check trademarks before selling anything with them.

## Real recordings used for measuring
- GE freight, Purcell: https://freesound.org/people/Wildhorsemann/sounds/133728/ (CC BY)
- Amtrak 171, P42: https://freesound.org/people/Railsoundz/sounds/271207/ (CC BY-NC)
- NS SD70M-2: https://freesound.org/people/BWSmithATL/sounds/234677/ (CC BY-NC)
- GWR Hall class starting: https://freesound.org/people/keithpeter/sounds/125211/ (CC0)
- US steam engine passing, TVRM 610: https://freesound.org/people/boteman/sounds/57195/ (CC BY-NC)
- Narrow-gauge steam: https://freesound.org/people/Benboncan/packs/4117/
- C&O 614: https://freesound.org/people/knufds/sounds/78778 (CC BY)
- New Hope & Ivyland 40: https://freesound.org/people/Mark_MPT/sounds/574922/ (CC0)
- GE 7FDL idle: https://freesound.org/people/WeenyBeany/sounds/773336 (CC BY)
- YouTube, measured only: ES44AC [1](https://www.youtube.com/watch?v=eZ626WvKXuo) [2](https://www.youtube.com/watch?v=Q5ixhp-SBLE) [3](https://www.youtube.com/watch?v=s0hdoqtOTV0) [unclear one](https://www.youtube.com/watch?v=uw1PKEZnXW0),
  RS-3 [1](https://www.youtube.com/watch?v=EAOZTV6Dkzc) [2](https://www.youtube.com/watch?v=oeG2Ejj-bNc), SD70ACe [1](https://www.youtube.com/watch?v=Dd8ETgkQK0w) [2](https://www.youtube.com/watch?v=3DolAB5bvDY), P42 [1](https://www.youtube.com/watch?v=7STBqsK6tH0), FPA [1](https://www.youtube.com/watch?v=NFF5iA8BcC8),
  CN 6060 whistle [1](https://www.youtube.com/watch?v=ibJgMlsXpYw) [2](https://www.youtube.com/watch?v=RJj6eG6KTUA), 2860 whistle [1](https://www.youtube.com/watch?v=bssWLOk8eUo) [2](https://www.youtube.com/watch?v=ZmWzsxnL8EI)
- EMD V16 and yard horn: see `../emd-diesel/real-recordings/SOURCES.md` in the project files
- Big Boy 4014 whistle notes: https://train-horn.com/sounds/library/steam/

## Rebuild
`source/build.py TAKES_DIR EMD_FINAL_DIR OUT_DIR [filter]` (takes as 44.1 kHz mono WAV). The FLAC takes and MP3 previews are in the project files only.
