# Handoff: personal FNTSMG-1 fork

This is the state of the work so far, written so a new chat can pick it up without reading the old one.

FNTSMG-1 is a groovebox firmware for the M-VAVE FM-1, written by fantasmogenesis and licensed GPL-3.0. Its project page is https://fantasmogenesis.art/fm1.

## Repos and branches

| What | Where | Branch |
|---|---|---|
| Main repo | `nickypaolino/fntsmg-1` (remote `origin`); the author's repo is remote `upstream` | `claude/determined-pascal-wz7jjl` (this work; `claude/improvements`, tip `8b1c559`, is an ancestor) |
| Felucca submodule (`vendor/Felucca`) | `nickypaolino/Felucca` (remote `origin`); the author's repo is remote `upstream` | `claude/key-lighting`, pinned at `b9c5550` (pushed) |

- Felucca is the base firmware: boot, USB, update, flash, display and keys. The submodule follows the author's own Felucca fork, not `hugelton/Felucca`.
- `.gitmodules` points to the user's Felucca fork and branch.

**Rules:**
- Never push to an `upstream` remote, which belongs to the author.
- No pull requests unless the user asks.
- No model names in commits or code. The session reminder's suggested `Co-Authored-By` line names a model, so leave it out. Use only the `Claude-Session:` line.
- Commits made in the BobOS work once carried a model-name `Co-Authored-By` line. A force-push removed it, which changed their hashes; this file uses the new hashes.

## Setting up a fresh container

The Default cloud environment already allows these hosts: fantasmogenesis.art, pkgman.jieliapp.com, gitee.com and jl-update.oss-cn-shenzhen.aliyuncs.com.

```sh
git clone https://github.com/nickypaolino/fntsmg-1 && cd fntsmg-1
git checkout claude/determined-pascal-wz7jjl
git submodule update --init --recursive vendor/Felucca   # (its firmware/engines submodule too)
(cd vendor/Felucca && git checkout claude/key-lighting)

# JieLi toolchain: installs to ~/.jieli/toolchain. Retry if the download drops.
pip install fonttools pillow numpy   # (the build's icon and font generators)
sh vendor/Felucca/tools/get_toolchain.sh

# AC79 SDK
git clone --depth 1 --branch AC79NN_SDK_V1.2.1_2023-12-13 \
  https://gitee.com/Jieli-Tech/fw-AC79_AIoT_SDK.git ~/fw-AC79_AIoT_SDK
```

The environment variables `JIELI_TOOLCHAIN` and `AC79_SDK` override those two install paths.

## Building and testing

| Command | What it does |
|---|---|
| `cd firmware && ./build.sh` | Builds the device firmware at `firmware/out/fntsmg-1.fwsc`, plus the installer site at `out/sitio`. |
| `cd firmware && ./build.sh mt` | Builds the 8-channel USB audio variant at `out/fntsmg-1-8pistas.fwsc`. Exits 0. |
| `sh firmware/host/build.sh` | Runs the host simulator, which writes screenshots (`.ppm`) and `pantallas.wav` to `firmware/host/out/`. **Exit 127 is expected on Linux**: it only means `sips`, the Mac image converter, is missing. |
| `FG_PRESETS_BIN=/tmp/presets_oir python3 -I motores/tools/presets.py` | Re-measures and re-levels all presets. **This rewrites source files** (see the preset tool section). |
| `sh firmware/host/pruebas.sh [names]` | Builds and runs the host tests with ASan and UBSan. No names: the default list (fase1, hold, notas, samp, proto, usr, lang, v9). |
| `node motores/test/seq_compare.mjs` | The sequencer golden test. |

The firmware build checks its own size limits:
- **Pool memory:** it fails if free space in the `.pool` region drops below 8 KiB.
- **Measured in the last pass:** image 387,368 B; RAM `.data`+`.bss` 60,256 B of 73,728 B; pool 354,652 B of 368,640 B. That leaves 5,796 B above the 8 KiB reserve.
  - The 8-channel variant (`./build.sh mt`): image 379,336 B, RAM 66,688 B of 73,728 B, the same pool.

To check for memory errors, run `sh firmware/host/pruebas.sh`. It builds each host test with `-fsanitize=address,undefined` against the simulator sources and runs it. The default list passes this way (see the last section).

## What's done (in commit order; all of these are on `claude/determined-pascal-wz7jjl`)

1. **`a5458e2`**
   - Portable root `build.sh`.
   - A new project starts blank.
   - Pressing a performance FX shows its name.
   - The bit-crusher rounds to nearest.
2. **`6e7e0e3`**
   - Key-lighting setting: GLO page 3, "TECLAS". It needs the Felucca change `8c18774` (`fg_box_keys_half`). The Felucca branch also carries the `make_site.py` fix.
   - DC blocker on the master output.
3. **`8d7d287`**
   - Smoothed, interpolated synth cutoff and a ramped mixer filter, so no zipper noise.
   - Delay: interpolation, a feedback high-pass and soft saturation.
4. **`c6ad073`**
   - Hold-to-confirm for long-press resets:
     - The warning shows at 400 ms.
     - The reset happens at 1.5 s (SCL, EDIT, REC) or 1 s (everything else).
     - Releasing early shows "CANCELADO".
     - The undo hint is "HOME + OCT-".
   - English is the default language. Portuguese is still an option.
   - 246 engine, preset and sample names translated from Spanish to English.
5. **`77013a7`**
   - Sequencer steps packed more tightly, freeing 8.3 KB of pool memory.
   - Saved songs and the simulator's audio came out byte-identical before and after.
6. **`33adb2f`** Engines:
   - PolyBLEP oscillators for SH, ACIDO (including hard sync), CUERDAS and DUB.
   - Antiderivative antialiasing (ADAA) on the BARRIDO kick's fold.
   - The filter's hard clamp replaced by a soft knee.
   - Fix: filter and pitch settings went stale for up to 15 samples after each sequencer event.
   - Fix: TABLA read past the end of `FG_DECAY` when its envelope knob was above 115.
7. **`ffe91a9`** Mixer:
   - Pan, send and drive changes ramp smoothly.
   - Output limiter: ceiling 31500, about 2.9 ms of added latency.
   - Reverb: pre-delay of up to about 20 ms tied to SIZE, plus slow comb modulation.
8. **`d5c3e5d`** Preset levels:
   - Each engine's default level moves toward its track's median K-weighted loudness, by at most 4 dB. An engine's presets move together with it.
   - Also fixed a buffer overflow in the measuring tool that made TABLA measure as silent.

## How translation works

- The UI source strings are English. They are translated to Spanish or Portuguese at draw time by `fg_tr`, using `motores/tools/lang.tsv` (columns: English, español, português). English draws the source as is.
- `motores/tools/gen_lang.py` turns that file into `fg_lang_tab.h`, keyed by the hash of the English text. `--missing` lists source texts that aren't in the table.
- A string starting with `\1` is a raw name, such as an engine, preset or sample name. It is looked up in the table and shown unchanged if there's no entry.
- A `\3x` tag at the end of a word (written `\3b` in the `.tsv` and in C) separates source texts that read the same in English but differ in Spanish or Portuguese (AGUDO/AGUDA). `fg_tr` never draws it. If the table has "A\3b", the plain "A" is the first variant.
- Strings assembled from fragments at run time (`slot_name`, `undo_hint`, "CLEAR " + name) need fragments that line up with the table's keys.
- The display font has no "−" (Unicode minus), so use ASCII "-".

## The preset tool (`motores/tools/presets.py`)

- **What it rewrites:**
  - `src/fg_presets.h`.
  - The `INICIAL` dictionary inside `presets.py` itself.
  - The DEF rows in the engine `.c` files.
- To undo a bad run, restore those from git.
- **Can't be measured here:** `src/fg_samples.c` is an empty stub, so KMUESTRA, SMUESTRA and TEXTURA can't be measured. The tool keeps their levels (the `SIN_MUESTRAS` set).
- `TOPE_DB = 4.0` caps how far an engine's default level can move.

## Skipped on purpose

- **Rounding in `fg_mul15` and `fg_mul30`:** long envelope decays would stall around 19k and never reach the voice-off level.
- **Stereo chorus:** the synth tracks are mono.
- **Higher-rate sample re-encoding:** needs the original source samples. `firmware/samples/` and `banco.json` haven't been checked.
- **Ladder filter retuning and CHATARRA aliasing:** left alone to keep their character.
- **ADAA on the FM fold:** it would cost a division per FM voice.

## Known issues and next steps

- **Nothing has been tested on real hardware.**
  - DUB uses about 40% more CPU and CUERDAS about 20% more. The firmware has an automatic load limit at 78%.
  - Listen to the preset level changes (`d5c3e5d`) first: that's the commit most likely to need reverting.
- **Host tests outside the default list:** `crash_test` and `perf_test` pass (run with `sh firmware/host/pruebas.sh crash_test perf_test`). `mig_test` and `mig8_test` can't run here: they need `out/v6.bin` / `out/v7.bin` from a `-DVIEJO` build with the old 0.8 engines, which aren't in the repo (without them `mig_test` crashes reading a missing file). `box_sim.c` is the simulator behind `host/build.sh`.
- **The web builds are rebuilt from the current code**:
  - **Files:** `caja/fntsmg1.wasm`, `caja/motores.wasm`, `motores/lab/motores.wasm`, `motores/test/{seq,vis}.wasm` and `espejo/espejo.wasm`.
  - **Rebuild:** `sh motores/build.sh && sh caja/build.sh && sh espejo/build.sh`. They need Docker with `emscripten/emsdk:4.0.10`.
  - **Starting Docker in a cloud container:** run `dockerd &` first.
  - **Sequencer test:** `motores/build.sh` ends with `node motores/test/seq_compare.mjs`.
    - It's a regression test against `motores/test/seq_golden.json.gz`: the event log of the author's original `fg_seq.c` and `fg_seq.h`, built from source.
    - The old JavaScript reference sequencer no longer exists.
    - After a deliberate sequencer change, re-record the log with `--update`.
- **Flashing:** see the project page and `firmware/tools/fm1.py`. For development, `FELUCCA_CDC_DEFAULT=1 ./build.sh mt` turns on the USB serial console.

## Plan (done)

The three decisions from the user, all carried out:
- **Rename:** FNTSMG-1 became **BobOS** everywhere users see it (boot screen, version string, web pages, docs). Felucca stays the platform name. Original credits, internal code names and the update package ID `FM-1_368764` stay, so updates keep working.
- **Translation:** all repos are English: comments, docs, web UI source strings, build and tool messages. Code identifiers and file/folder names stay.
- **Languages:** Spanish, English and Portuguese stay as options in the device and Estación, with English as the default.

Verification for every phase: comment-only changes must leave the firmware and wasm files byte-identical (hashes recorded before the work). Phases that change strings are checked by a clean build plus the host simulator and the sequencer golden test.

## Where the last chat stopped

The plan is finished. Commits on `claude/determined-pascal-wz7jjl`, in order:

1. **BobOS rename** (`51d5388`, and `8216e1a` points the Felucca submodule at its version-string commit). Boot screen, version strings, web pages, docs and protocol. The Felucca fork's `b9c5550` (product string "BobOS 0.10") is pushed to `nickypaolino/Felucca`.
2. **English source strings** (`2623af4`). The device's UI literals are English; ES and PT come from `lang.tsv`. Checked against 2,224 screen texts in the three languages. Accepted differences: ACID 1/2 (a user-bank name) is English in every language; BREAK, COWBELL and CROSS now translate in ES and PT.
3. **Comments in C and JS** (`7ac8172`, `2198d2f`, `c808002`, `591a70e`). All Spanish comments in `motores/src`, `caja`, `espejo`, `estacion`, `firmware/host`, `motores/test` and the build and tool scripts are English. Checked earlier: with comments stripped, the code is identical.
4. **Web pages** (`591a70e`): Espejo, Estación shell and CSS, Caja and the engine lab. Caja's default language is English.
5. **README and PROTOCOLO.md** (`db89add`). Translated. Command, status and field names keep their code spelling (`INFO`, `ESCUCHA`, `NO_CABE`, `PISTA`, ...).
6. **Estación and tests** (`b0315fc`, `6bd8b60`). Its local name table (`meta-datos.js`, generated by `estacion/tools/gen-meta.mjs`) and `meta.js` use the firmware's English names. `i18n.js` has English first and as the fallback. The client tests are in English. Host test, simulator and tool messages are English (`ok` / `FAIL`, `all ok` / `FAILS n`).
7. **Test fixes and this handoff** (the commit that adds this section). The known test failures are fixed, and this file matches the repo. Details below.

**Deliberate changes that alter binaries:**
- Preset names `3 EIGHTHS` (was THREE EIGHTHS, 13 characters, over the 12-character limit) and `COWBELL 2` (a duplicate of COWBELL) in `fg_presets.h`. The preset generator reproduces the file except for these two lines.
- Because of them, `caja/fntsmg1.wasm` changed in `c808002`. Its hash is now `20a97a96…`; the other wasm hashes (`motores.wasm`, `espejo.wasm`, `seq.wasm`, `vis.wasm`) match the baseline.
- The firmware image changed with the source-string phase (`2623af4`), not with the comment phases. Its hash is now `7d48bb83…` (`firmware/out/fntsmg-1.fwsc`); the pre-work hash was `4e97c7cc…`. The earlier check that comment commits leave the code unchanged is recorded in item 3.

**Checks in the last pass:**
- `./build.sh` and `./build.sh mt` both exit 0, and both pass the build's own checks. The numbers are under "Building and testing".
- `sh firmware/host/pruebas.sh` (default list): all eight tests print `all ok` and the script exits 0, under ASan and UBSan.
- `node motores/test/seq_compare.mjs`: both cases `OK`, LFO identical.
- Host simulator: its 42 screenshots are byte-identical to the build at `b0315fc`, the commit before the host-only string changes.
- Not run in the last pass; they last passed earlier in the session: `prueba.mjs` (39 checks), `puente.sh` with `prueba-caja.mjs` (38 checks), the wasm rebuilds and the `node --check` syntax checks. The last pass changed none of those files.

**Test fixes in the last pass:**
- `fase1_test`: the REC check holds for 1.6 s. REC needs 1.5 s, and the check held for 1.1 s. The label is now "REC 1.5 s". Four Spanish labels are now English.
- `v9_test`: the sweep measured from 30 ms to 630 ms after each audition note. A closed hat is over in about 30 ms, so HAIL (METAL) read as silent: 4.7e5, against a threshold of 1e6. Its first 30 ms are 1.7e9, so it sounds. The sweep now measures the first 120 ms, the attack. All eight tracks pass with 0 mutes.
- `samp_test`: it looked for the preset `CINTA`, but the preset is `TAPE`. It also linked without `-lm`, which `pruebas.sh` now passes.
- `usr_test`: the CRC buffer was 60,000 bytes, but the "does not fit" case checks 140,000 bytes, so ASan reported a read past the buffer. The buffer is now 140,000 bytes. It also needed the `fg_now` and core-1 stubs that the other tests define.
- `lang_test`: the same stubs. It prints "the whole table is fine", not "all ok".
- `pruebas.sh`: `-lm` added, and `usr_test` and `lang_test` join the default list. The header said "(no names: all)", which was wrong; it now says "the default list".
- `seq_compare.mjs`: the printed status `MAL` is now `BAD`. The case names stay, because `golden[name]` uses them as keys in `seq_golden.json.gz`.

**Known failures:** none in the default host list.

**Left in Spanish on purpose:** `estacion/js/i18n.js`'s ES table (that is the translation); `motores/tools/lang.tsv`'s español column; `gen_lang.py` and `gen_font.py` character sets; `firmware/samples/candidatos.py` and `banco.json`, which hold the user's own library paths; the `"SAMPLE"` input-name match in `midi.js`/`grabar.js`, which still includes the USB name «FNTSMG-1» and «Felucca»; the seq golden case names, which are keys in `seq_golden.json.gz`; the screenshot names in `firmware/host/box_sim.c` (`ranuras-…`, `bateria-baja`), which are output file names.

**Next:**
- Hardware testing (see Known issues).
- Optionally add `crash_test`, `mig_test`, `mig8_test` and `perf_test` to `pruebas.sh`. They were not run in the last pass.

## UX work (Sigil direction) and Save, this branch

Design lives on the canvas artifact (boards Main, Screens, QoL, Sigil*). Decisions from the owner:
- **Banner** layout for v1: the track name on a 48 px strip in the track's ink, engine name under it. Done for the track-chosen screen.
- **1-bit** first pass: the visual keeps the one-tint Bayer dither, tinted with the track's ink. No 16-level ramp yet.
- Track names: TOMB, HEX, KNELL, RITE, WRAITH (not "WRAITH DOG"), COVEN, WARD, OMEN. Names are the same in all languages (rows in `lang.tsv`). Estación shows them too: `meta-datos.js` was regenerated and `gen-meta.mjs` now reads `fbx_tn` (it still looked for `TN` and had been failing). Rerun `node estacion/tools/gen-meta.mjs` after changing names in `fg_box.c`.
- **Sigils: first version built** (`sg_*` in `fg_vis.c`, drawn every frame over the trails for the selected track, 1-bit, stroke 4.5 px, cropped by the screen edges). TOMB triangle, HEX two triangles, KNELL bell, RITE pentagram, WRAITH a dog's head in profile (head tilts and sound arcs appear with the level), COVEN three rings, WARD eye, OMEN moon. Morph drivers: `fbx_morph()` in `fg_box.c` finds the selected track's driver knob by its name in whatever engine the track has (HEX tone: BRIGHT/COLOR/FILTER...; KNELL: DECAY; RITE density: BOUNCE/CHAOS/GRIT; WRAITH howl: FILTER/INDEX/BRIGHT...; COVEN spread: DETUNE/CHORUS/SPREAD...; WARD open: FILTER/BRIGHT...; OMEN phase: MOTION/POSITION/WAVE...) and passes it as `fg_vis_ui_t.morph1` (value + 1; 0 means none). The visual smooths it. TOMB, SAMPLE engines and the engines with no such knob fall back to the track's level; `fase1_test` prints which ones. Step page: skipped for now (owner's call). Host cost: 0.05 to 0.13 ms a frame, on top of about 0.3 to 0.6 ms for the whole picture before; measure on the device. Simulator shots: `sigilo-1..8`.
- **Step page:** the "obelisk" page does not exist in this firmware. Today the steps show only on the 16 key LEDs, and PG_PASO (hold a step) shows its condition, chance, ratchet and nudge. A step has three levels (off / hit / accent), not a velocity. Proposed reconciliation: an obelisk view on the SEQ page with column height 0 / 60% / 100%, a hot playhead column, drawn with rects only. Not built; needs a decision on where it shows (idle SEQ page vs. while holding a step).
- **Save, phase 1 (no format change), partly done:** SAVE then SAVE writes the current project (or the first empty slot if untitled), HOME leaves the Projects page, black key 1 on that page starts an untitled project (asks again if there are unsaved changes), SAVE LED is half-lit with unsaved changes and blinks while a save waits for stop. 1 s holds with a filling bar (releasing early cancels) now guard replace (SAVE + another full slot, or PASTE onto one), delete (REC + key) and opening with unsaved changes; your own slot saves at once; tapping a full slot opens it when nothing is unsaved; tapping an empty slot only says it is empty. Still to do: undo for open/new (needs the A/B flash region, phases 2 and 3), names and the slot index.
- Not run on hardware or through the firmware build (no JieLi toolchain in the session that made this change). Host tests pass.
- Review fixes: NEW with unsaved changes is a 1 s hold of black key 1 (it was a "press again" that never expired); tapping your own slot with nothing unsaved says ALREADY OPEN instead of reloading it and losing undo; the Projects hint says BLACK 1; devices that saw the 0.10 gestures notice get the new SAVE-SAVE one once (settings bit 16).
- `pruebas.sh` compiles the shared sources once, in parallel, and links each test: the whole list runs in about 18 s instead of over 3 minutes.
- Display savings: the sigil only animates while something moves (playing, keys, knobs) and now turns smoothly (~1 turn in 10 s; before, its phase wrapped and snapped back); a screen strip is only resent if a command that touches it changed (each command carries a hash); the visual is not computed under the Projects page, which covers the whole screen. Host bench, strips resent per frame out of 15: HEX idle 10.5 to 3.0; a changing text over HEX 15 to 2.5. Simulator screens are byte-identical to before except the sigil phase and the first screens after the Projects page (the visual's trails weren't advanced under it).
- **Firmware build, measured** (`./build.sh`, Felucca pinned at `b9c5550`; 2026-12-13): image 390,524 B (was 387,368 at `ec5201a`, before the UX work), RAM 60,672 of 73,728 B (was 60,256), pool 354,672 of 368,640 B (was 354,652). Free pool is 13,968 B, so 5,776 B above the 8 KiB reserve: unchanged within 20 B. The image grew about 3 KB (sigils, hold gestures, translation rows); the checks (`.ram_text`, `.c1_text`, register access) pass.
- **Felucca sync:** the fork's `main` is 18 commits ahead of the pin (Felucca 1.7.0, the hardware layer moved to the felucca-bsp submodule, PHASE and ADPCM engines). A trial merge into the pinned branch conflicts in `firmware/src/felucca.c`, `firmware/src/main.c`, `firmware/src/usb.c` (deleted upstream) and `tools/build.py`. It is a port, not a merge: not done, the pin stays at `b9c5550`.
- **Savings done:** the sigil strokes are written straight into the 4-bit buffer (pixel-identical, about 35% less frame time); the morph knob is looked up once per track and engine; one copy of the track names; rectangle bounds clamped once; 35 dead translation rows removed (old confirmation and hint texts; `lang_test` examples updated).

- **Web wasm refreshed after the UX work (`aa8ac33`).** `caja/fntsmg1.wasm`, `espejo/espejo.wasm` and `motores/test/vis.wasm` had been built before the sigil commits, so they didn't show the new visual. They were rebuilt from `192321c`'s sources; the rebuild is deterministic (two runs, same bytes). Hashes: `fntsmg1.wasm` 682ad3b5…, `espejo.wasm` 6449626c…, `vis.wasm` 8dcda7c3…. `motores.wasm` (lab), `seq.wasm` are unchanged. After any change to `fg_vis*` or `fg_box*`, rerun the three build scripts and commit the wasm files.

## Save, phase 2 (names) and phase 3 (flash): where it stands

**Phase 2 is done** (protocol revision 9). Spec: the owner's design canvas, board "Main" (build order) and "Screens".
- **Names:** every project has a two-word name (64 x 64 = 4096; the first word up to 5 letters and the second up to 6, so it always fits in 12; lists `NAME_A` / `NAME_B` in `fg_box.c`). A new project rolls one; PRESET on the Projects page rolls another and turning back restores the last; Estación can type any (up to 12, capitals, characters the font lacks become `?`).
- **Format:** an `0xA6` trailer after the `0xA5` one: the name (12 bytes), tempo, patterns and tracks in use (17 bytes). Older firmware skips it. A project without it gets a name from an FNV hash of its bytes, so it is the same on every device and the slot isn't rewritten.
- **Slot index:** `b->sidx[16]` (name, tempo, patterns, tracks). **Deviation from the spec:** it is not stored with the device settings. It is read from the 16 slots' trailers at boot and kept up to date on save, delete, paste and app writes. That avoids a new stored object and a way for it to disagree with the slots; the cost is 16 slot reads at boot (CRC included), about 30 ms estimated, not measured on the device.
- **Screens:** Projects page shows each slot by its first word with SELECT's ring and a details strip (name, tempo, patterns, tracks); the idle screen shows the project name and a red dot while unsaved; the Projects header shows the name and the dot. Not done: the name in the location strip (the strip's font is digits only).
- **Protocol:** `LISTA` of slots appends, per project, tempo / patterns / tracks / name, then the project in memory (slot, changed, name); `NOMBRE` takes place 127 (the project in memory) or 100 + n (the project saved in slot n + 1, rewritten in flash). Estación shows names, details and a Rename button; the demo device implements the same. `PROTOCOLO.md` is updated.
- **Tests:** `names_test` (new, in the default list), `proto_test` (LISTA details, both NOMBRE targets, errors), `prueba.mjs` (43). `prueba-caja.mjs` passes with the real fg_box (38); its Portuguese track-name check was stale (the sigil names are the same in every language).
- **Cost:** image 394,556 B (+4.0 KB), RAM unchanged, pool 354,988 B (+316 B: the index lives in `fg_box_t`), so the pool is 5,460 B above the 8 KiB reserve. `caja/fntsmg1.wasm` is b6f4cca4…; `espejo.wasm`, `vis.wasm` are unchanged.

**Phase 3 (A/B working copy, undo for open / new / revert) is NOT done, because it needs a decision.** The flash map was checked (`vendor/Felucca/firmware/src/fgbox.c`, `hal/fm1_flash.h`): the store Felucca lets the app write is `0x97000` to `0xE0000`, and BobOS uses all of it: 16 project slots of 8 KB (`0x97000`-`0xB7000`), the 16 KB autosave (`0xB7000`-`0xBB000`), the 4 KB sound bank, 140 KB of user samples (`0xBC000`-`0xDF000`) and the 4 KB settings (`0xDF000`). Above it, `0xE0000`-`0xE5000` is the updater's staging, and `0xE5000`-`0xE8000` is Felucca's own autosave and voice bank. So there is no free 16 KB region. Options:
1. **Take 16 KB from the user-sample area** (140 KB to 124 KB). A second autosave region is then possible. Costs sample capacity, and an index/data layout migration for anyone with samples near the end.
2. **Halve the autosave** into two 8 KB halves (A/B). Free, no layout change, but the autosave could then hold only 8 KB (the same as a slot), so a session that doesn't fit a slot would stop autosaving. Alternating at every write also leaves no place for "the session before the last open", so this gives power-cut safety but not undo-open.
3. **Keep the previous session in RAM only** for undo-open / new / revert. Needs a buffer (a typical project packs to a few KB) from the 5.4 KB of spare pool, so it would eat most of the headroom, and it does not survive a power cut. Sessions that don't fit would keep today's behaviour (the 1 s hold).
4. **Leave phase 1's behaviour** (a 1 s hold to discard unsaved changes) as it is.
Nothing here has been run on hardware, and a flash-layout change should be tested there first.

