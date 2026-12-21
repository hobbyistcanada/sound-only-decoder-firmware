# HO DCC Sound Decoder firmware (ESP32-C3)

Firmware for the Hobbyist Canada HO DCC sound decoder: a 32 x 16 mm board with
a bare ESP32-C3FH4, a MAX98357A I2S amplifier and a 16 MB W25Q128 flash chip
for sounds. It runs next to a LaisDCC motor decoder in the same loco, on the
same DCC address. It plays a full EMD diesel sound set: start-up, idle, notches
1 to 8 with an rpm glide between them, horn, bell, brake squeal, air release,
coupler and shutdown.

- **DCC**: 14/28/128 speed steps, F0 to F31, short and long addresses, ops mode
  (POM) CV writes, service mode on the programming track (direct mode,
  byte and bit, with ACK), NMRA decoder lock (CV15/CV16).
- **Sound**: 5 voices mixed at 22 050 Hz with crossfades, pitch glides between
  notch loops, momentum that follows the motor decoder, automatic brake
  squeal and air release, volume per sound, speaker protection limit.
- **Sound packs are swappable**: build a pack from a folder of WAV files and
  load it over USB from a web page. No reflashing needed.
- **Tested on the PC**: the DCC decoder and the sound engine run in host tests
  on every push (see [Testing](#testing)).

## Contents

1. [Flash the firmware](#1-flash-the-firmware)
2. [Load the sounds](#2-load-the-sounds)
3. [Use it](#3-use-it): function keys, CVs, sharing the address with LaisDCC
4. [Try it on a breadboard](#4-try-it-on-a-breadboard) before the boards arrive
5. [Make your own sound sets](#5-make-your-own-sound-sets)
6. [How the firmware fits the hardware](#6-how-the-firmware-fits-the-hardware)
7. [Building from source](#7-building-from-source) and [testing](#testing)

---

## 1. Flash the firmware

Download from the latest [Release](../../releases) (or from the **firmware**
artifact of the newest [Actions](../../actions) run):

| File | Use it for |
|---|---|
| `dcc-sound-decoder-firmware.bin` | The decoder board. Firmware only; the sounds go onto the W25Q128 in step 2. |
| `devboard-firmware-with-emd-sounds.bin` | An ESP32-C3 dev board **without** a W25Q128. Firmware and the EMD sounds (compressed) in one file. |
| `emd-diesel-pcm.bin` / `emd-diesel-adpcm.bin` | Ready sound packs for step 2. |
| `sound-uploader.html` | The sound loading page for step 2. |

Both firmware files are complete images: they are written at address **0x0**.

### Easiest: in the browser (Chrome or Edge), step by step

**Which file?**

| You are flashing | Download this file | Then |
|---|---|---|
| **Breadboard**: ESP32-C3 dev board + MAX98357A, no W25Q128 chip | `devboard-firmware-with-emd-sounds.bin` | Nothing else. The EMD sounds are already inside. |
| **Breadboard with a W25Q128 module** wired to GPIO0/1/4/5 | `dcc-sound-decoder-firmware.bin` | Load `emd-diesel-pcm.bin` with the uploader page (step 2). |
| **The decoder board** | `dcc-sound-decoder-firmware.bin` | Load `emd-diesel-pcm.bin` with the uploader page (step 2). |

**A. Download**

1. Open the [latest release](../../releases/latest) (sign in to GitHub first, the repo is private).
2. Scroll down to **Assets** and click the file name from the table above. It saves to your Downloads folder.
   Also download `sound-uploader.html` and `emd-diesel-pcm.bin` if you need step 2.

**B. Flash**

1. Plug the dev board into the computer with a USB **data** cable (for the decoder board: wire its USB pads D+, D-, 5 V, GND to a USB cable).
2. In Chrome or Edge open **https://espressif.github.io/esptool-js/**.
3. Under *Program*, set **Baudrate** to `921600` and click **Connect**.
4. A list of ports pops up. Pick the one called **USB JTAG/serial debug unit** (on Windows it shows a COM number, e.g. COM5) and click **Connect**. The log shows `Chip is ESP32-C3`.
   - Port not in the list, or connecting fails? Unplug, **hold the BOOT button** (on the decoder board: short the BOOT pad TP11 to GND), plug back in, release BOOT, and click Connect again.
5. In the **Flash Address** box replace the default `0x1000` with **`0x0`** (zero x zero). This matters: the file is a full image that starts at address 0.
6. Click **Choose File** next to it and select the `.bin` you downloaded.
7. Click **Program**. The progress goes to 100 % and the log ends with *Leaving...* (about 10 s for the firmware, about 40 s for the dev board file with sounds).
8. Click **Disconnect**, then unplug and plug the board back in (or press its RESET / EN button).

**C. Check it**

Open `sound-uploader.html`, click **Connect**, pick the same port. The console prints the decoder status.
On the dev board file it says `pack: ok 'EMD diesel', 21 sounds`. Type `f 8` and press Enter: the engine starts up.
Type `s 60` to throttle up, `f 2` for the horn, `f 8` again to shut down.

### Other ways

- **Espressif Flash Download Tool** (Windows): chip ESP32-C3, mode USB, one
  line with the `.bin` at `0x0`, SPI mode DIO, 40 MHz, then Start.
- **esptool** (any OS): `esptool.py --chip esp32c3 write_flash 0x0 dcc-sound-decoder-firmware.bin`
- **PlatformIO** (if you change the code): `pio run -t upload`, see section 7.

## 2. Load the sounds

1. Open `sound-uploader.html` (from the release, or `tools/web/` in this
   repo) in Chrome or Edge. It runs from your disk; nothing is uploaded to
   the internet.
2. **Choose a ready pack** (`emd-diesel-pcm.bin` for the decoder board) or
   **choose a folder of WAV files** (for example `sounds/emd-diesel`). For a
   folder, pick *Full quality* for the decoder board or *Compressed* for a dev
   board without a W25Q128.
3. **Connect**, then **Upload sounds**. A full EMD set (3.5 MB) takes about a
   minute. The decoder checks the data and answers *Done*.

The page also has a console: type `status`, `f 8` (start the engine),
`s 60` (set speed), `f 2` (horn) to try the sounds without DCC.

Command line alternative (Python 3 with pyserial):

```
python tools/soundpack.py build sounds/emd-diesel -o emd.bin
python tools/soundpack.py upload emd.bin            # finds the port itself, or --port COM5
```

## 3. Use it

### Function keys (defaults)

| Key | Sound | CV to change it |
|---|---|---|
| F1 | Bell (on/off) | CV160 |
| F2 | Horn, plays as long as the key is held | CV161 |
| F3 | Short horn | CV162 |
| F4 | Coupler | CV163 |
| F5 | Air release | CV164 |
| F6 | Brake squeal (manual) | CV165 |
| F8 | Engine start / shutdown | CV166 |
| F9 | Mute | CV167 |

Set a function CV to 255 to disable that sound key. F0 (lights) is left to
the motor decoder.

The engine notches up and down by itself from the throttle: one notch at a
time, with the rpm gliding between the notch recordings. While the loco is
accelerating it runs one notch higher (CV173), and while slowing it eases off.
Brake squeal comes in automatically when slowing below speed step 30 of 126
(CV174), and the air brakes release 1.5 s after stopping (CV175).

### Sharing the address with the LaisDCC motor decoder

Both decoders listen to the same address, so every **POM** (programming on
the main) write reaches both. That is handy for the address and for momentum,
and it is why the sound CVs sit at CV150 to CV176, a range LaisDCC does not use
(its highest CV is 140).

- **Momentum**: the sound decoder reads CV3 / CV4 to know how fast the loco
  really speeds up and slows down, so the engine sound matches the motor.
  Writing CV3/CV4 with POM sets both decoders at once. Brake squeal only
  happens with some deceleration momentum (CV4 > 0).
- **Decoder lock** (NMRA CV15/CV16): the sound decoder has CV16 = 2, LaisDCC
  has CV16 = 1. Write **CV15 = 2** and from then on only the sound decoder
  accepts CV writes; **CV15 = 1** for only the motor decoder; **CV15 = 0** for
  both. This is also the way to *read* CVs on the programming track, because
  both decoders would answer at the same time otherwise.
- **Factory reset**: CV8 = 8 resets the decoder that is unlocked. Lock first
  (CV15 = 2) to reset only the sound decoder.
- **Programming track**: the decoder stays silent there (amplifier off) so the
  current pulses of the ACK are clean. If reading fails, take off a stay-alive
  capacitor for programming, since it draws a charging current that can look
  like an ACK.

### CV table

| CV | Default | What it does |
|---|---|---|
| 1 | 3 | Short address |
| 3 / 4 | 0 / 0 | Acceleration / deceleration momentum (copy the motor decoder's values) |
| 7 | 10 | Version (read only) |
| 8 | 13 | Manufacturer (read only). Write 8 = factory reset |
| 15 / 16 | 0 / 2 | Decoder lock key / lock ID |
| 17 / 18 | 192 / 3 | Long address |
| 29 | 2 | Configuration (bit 1: 28/128 steps, bit 5: long address) |
| 150 | 128 | Master volume (0 to 255) |
| 151 | 200 | Engine volume |
| 152 | 230 | Horn volume |
| 153 | 170 | Bell volume |
| 154 | 190 | Air release + coupler volume |
| 155 | 150 | Brake squeal volume |
| 156 | 160 | Output limit (speaker protection), see below |
| 160 to 167 | see above | Function key for each sound (255 = none) |
| 170 | 20 | Minimum time per notch going up, x 0.1 s |
| 171 | 12 | Minimum time per notch going down, x 0.1 s |
| 172 | 15 | Rpm glide time between notches, x 0.1 s |
| 173 | 1 | Extra notches while accelerating |
| 174 | 30 | Automatic brake squeal below this speed step (of 126), 0 = off |
| 175 | 15 | Air release after stopping, x 0.1 s, 0 = off |
| 176 | 0 | 1 = engine runs from power-on and F8 shuts it down |

**Output limit (CV156)**: with GAIN_SLOT left open the MAX98357A has 9 dB gain,
so a full-scale signal would be about 3.6 V rms, around 1.5 W into an 8 ohm
speaker. Small phone speakers (like the iPhone 7 modules) are rated well
below that. CV156 = 160 caps the peak at 63 % of full scale (about 0.6 W),
and the master volume of 128 keeps normal playback far below that. Raise it
only with a bigger speaker.

## 4. Try it on a breadboard

Wire a dev board exactly like the decoder board, so the same firmware runs
unchanged:

| ESP32-C3 dev board | Goes to |
|---|---|
| GPIO6 | MAX98357A **DIN** |
| GPIO7 | MAX98357A **BCLK** |
| GPIO10 | MAX98357A **LRC** |
| GPIO21 | MAX98357A **SD** (through 100 k, or leave SD unconnected) |
| 5V / GND | MAX98357A **Vin** / **GND** |
| GPIO3 | DCC signal (see below) |
| GPIO0 / 1 / 4 / 5 | optional W25Q128 module: DO / CS / CLK / DI (3.3 V, GND; tie WP and HOLD to 3.3 V) |
| GPIO20 | ACK, leave free on a breadboard |

Speaker on the amp's + and - terminals. Many C3 "SuperMini" boards use GPIO8
for an LED and GPIO9 for BOOT; neither is used here.

- **Without any DCC**: use the console (web page or `pio device monitor`):
  `f 8` starts the engine, `s 0` to `s 126` sets the speed, `f 2` horn,
  `f 1` bell. Set `cv 3 40` and `cv 4 30` to hear slow, heavy notching.
- **With your command station**: never connect a rail straight to the dev
  board while it is on USB. Use an optocoupler: rail A through a 1 k
  resistor to the anode of a 6N137 (or H11L1) LED, cathode to rail B, plus a
  1N4148 across the LED in reverse. The output (pin 6) with a 4.7 k pull-up to
  3.3 V goes to GPIO3. The decoder doesn't care that the signal is inverted.
- **Without a W25Q128 module**: flash `devboard-firmware-with-emd-sounds.bin`,
  or load a *Compressed* pack with the uploader page.

## 5. Make your own sound sets

A sound set is a folder of WAV files (16-bit, mono or stereo, any sample rate;
22 050 Hz mono is what the EMD set uses) with these names. Any file can be
missing; the decoder skips that sound.

| File | Plays as |
|---|---|
| `startup.wav` | one-shot, flows into the idle loop |
| `idle_loop.wav`, `notch1_loop.wav` ... `notch8_loop.wav` | seamless loops |
| `shutdown.wav` | one-shot |
| `horn_start.wav`, `horn_loop.wav`, `horn_end.wav` | start, loop while F2 is held, end |
| `horn_full.wav` | used for F2 if there are no start/loop/end parts |
| `horn_short.wav` | F3 |
| `bell_loop.wav` | loop |
| `brake_squeal_loop.wav` | loop while braking |
| `air_release.wav`, `coupler.wav` | one-shots |

Add a `pack.json` to tell the decoder about the engine:

```json
{
  "name": "EMD GP38-2",
  "rpm": [315, 315, 399, 483, 567, 652, 736, 820, 904],
  "cv": { "151": 210, "172": 20 }
}
```

`rpm` is the engine speed in each loop (idle, notch 1 to 8). The decoder uses
the ratio between two notches for the pitch glide, so a GE or an Alco set just
needs its own table. `cv` (up to 16 entries) is written once when the decoder
first sees the pack, for volumes or timings that suit that loco.

Then load the folder with the uploader page. The 16 MB chip holds about 13 MB
of sounds at full quality, over 3 times the EMD set.

## 6. How the firmware fits the hardware

Checked against the board's KiCad netlist:

| Part | Net / pin | What the firmware does |
|---|---|---|
| ESP32-C3FH4 | 4 MB in-package flash | Holds the firmware (one 1.75 MB app slot) plus a 2.1 MB `sounds` partition used only on dev boards without a W25Q128. |
| Rail A, 33 k / 10 k divider, BAT54S clamp | GPIO3 | Interrupt on both edges; half-bit timing decoder that syncs on the preamble, so the polarity doesn't matter. Wide timing windows (35 to 77 us, 82 us+) and an 8 us spike filter for motor noise. |
| W25Q128JVSIQ | GPIO0 DO, GPIO1 CS, GPIO4 CLK, GPIO5 DI | General purpose SPI at 20 MHz (it is not the boot flash). Detected by JEDEC ID at start. Sounds are streamed from it in 512-byte reads. |
| MAX98357A, GAIN_SLOT open (9 dB) | GPIO7 BCLK, GPIO10 LRC, GPIO6 DIN | I2S at 22 050 Hz, 16-bit, same sample on both channels. Output limit CV protects small speakers. |
| AMP_EN -> 100 k -> SD_MODE | GPIO21 | High = amp on (left-channel mode via the internal 100 k pull-down), low = shutdown. Off when nothing plays and on the programming track. |
| 2N7002 + 2 x 330 R ACK load | GPIO20 | 6 ms pulse only (about 85 mA at 14 V). Low at boot via the 100 k gate pull-down. |
| Native USB (22 R series) | GPIO18 / 19 | Flashing, console and sound upload, all over USB. |
| Stay-alive input (100 R charge, B5819W) | not wired to the MCU | No power-loss sensing, so CVs are written to flash in batches (1.5 s after the last change) to protect it, and at once on the programming track. |
| BOOT (GPIO9, TP11), EN (TP12) | strapping | Only for forcing download mode. |

## 7. Building from source

Install [PlatformIO](https://platformio.org/) (the VS Code extension is the
easiest), open this folder, then:

```
pio run                 # build
pio run -t upload       # flash over USB
pio device monitor      # console, type 'help'
```

### Code layout

```
lib/DccCore/     DCC bit decoder and packet parser             (hardware independent)
lib/SoundCore/   CVs, sound pack reader, mixer, sound logic    (hardware independent)
src/             ESP32-C3 layer: DCC interrupt, I2S, W25Q128, ACK, NVS, USB console
tools/           soundpack.py (build / upload packs), web/sound-uploader.html
sounds/          sound sets (WAV + pack.json)
test/host/       PC tests: DCC decoder unit tests and the sound engine simulator
```

`lib/` has no ESP32 code, so the same DCC decoding, CV handling and sound
engine can move to the all-in-one decoder (STM32G431) with only a new
hardware layer (timer capture for DCC, I2S, SPI flash, motor control).

### Testing

```
make -C test/host test      # DCC decoder: 42 checks on simulated track signals
make -C test/host simrun    # sound engine: 110 s scripted run, writes sim_pcm.wav / sim_adpcm.wav
```

The DCC tests build real waveforms (with timing jitter, both polarities,
glitches, corrupted bits) and check speed steps, functions, long addresses,
POM writes, service mode reads and writes with ACK, and the decoder lock. The
simulator plays a start-up, notches to 8, horn, bell, a stop with brake
squeal and air release, and a shutdown, checks each step and writes the
speaker output to a WAV file you can listen to. GitHub Actions runs both and
builds the firmware on every push; the WAVs are in the run's artifacts.

## Sound credits

See `sounds/emd-diesel/README.md` and `SOURCES.md`. The real recordings are
CC0 from Freesound; start-up, shutdown and brake squeal were generated on
OpenArt.
