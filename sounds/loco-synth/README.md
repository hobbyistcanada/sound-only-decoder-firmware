# Loco synth sounds (2026-12-25)
Calculated horns, bells, whistles and steam/air sounds from the "AI automation for train run" project. No recordings.
Extra files only: they are not in any sound pack and not on the decoder.

Format: WAV, mono, 16-bit, 22050 Hz. Each sound peaks at 0.7 of full scale.
Rebuild: `node make-wavs.js wav` (no packages needed). Expected checksums (SHA-256, first 16 digits) are in `checksums.txt`.

## Files
- EMD, GE and ALCO: `<maker>-horn-start/loop/end`, `<maker>-bell-loop/end`
- Steam: `steam-whistle-deep-*` and `steam-whistle-high-*` (start/loop/end), `steam-bell-loop/end`, `steam-cylinder-loop`
- `diesel-air-release`: one shot, the same for all three diesels

## How they play
- Start, then loop while the key is held, then end. The pieces join at the loop's first sample. To stop at once, fade the loop out over about 0.1 s.
- Bells have no start piece; the end piece is only the ring-out after the last strike.
- `steam-cylinder-loop` is steady hiss for a standing loco. When moving, pulse its loudness four times per wheel turn: up to full in about 0.03 s, hold for 40% of the gap between beats, then down to about a tenth.
