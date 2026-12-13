# BobOS SysEx protocol (companion)

The contract between the BobOS firmware and the companion app (`estacion/`). The app talks to the device only through what this document says. If it needs something that is not here, a change to this document is requested before it is programmed.

The names of commands, statuses and fields (`INFO`, `ESCUCHA`, `NO_ENTIENDO`, …) are the identifiers used in the code, so they stay as they are; the prose around them is English.

- **Protocol version:** 1, revision 9 (13 Dec 2026). It is the one the firmware implements; the changes against revision 1 are in the History, at the end.
- **Firmware that implements it:** 0.10 with project names (project format 9; revision 7 was format 8; revision 9 adds names and changes nothing in the format but a trailer old firmware skips). 0.9 implements up to revision 6. The beta's 0.8.7 only has the mirror (section 9).
- **Owner:** the firmware session (`motores/src/fg_box.c`, `vendor/Felucca/firmware/src/fgbox.c`). The companion session does not touch firmware.
- **When the version number changes:** a new command does not change it, because the app discovers it with `INFO`. Changing the meaning of a command that already exists does raise it.

---

## 1. Shape of the messages

Everything travels over USB-MIDI as SysEx with the mirror's header:

```
F0 7D 46 47 cmd id data… F7
```

- `7D` is the non-commercial ID. `46 47` are the letters «FG».
- `cmd` says which command it is (section 4). Types 1 and 2 are already used by the mirror. The companion's commands start at `0x10`.
- `id` is a number from 1 to 127 that the app sets and the device repeats in the reply. That way the app knows which reply belongs to which question. The notices the device sends on its own carry `id = 0`, so the app does not use 0.
- Between `F0` and `F7` every byte has bit 7 at zero.

### Reply

Each question from the app has exactly one reply, with the same `cmd` and the same `id`:

```
F0 7D 46 47 cmd id status data… F7
```

`status` (`estado`) is 0 if it went well. If not, it is a code from section 3, and in that case the data may be empty.

### Numbers

| Name | Bytes | What it is |
|---|---|---|
| `u7` | 1 | 0..127 |
| `u14` | 2 | 0..16383, the low 7 bits first |
| `s14` | 2 | −8192..8191: `value + 8192` is sent as a `u14` (same as the Felucca editor) |
| `u21` | 3 | 0..2 097 151, the low 7 bits first |
| `u32` | 5 | 32 bits (CRC), the low 7 bits first |

### Byte blocks (7-in-8 packing)

What is not a loose number (steps, names, pieces of a file) goes packed in the same format Felucca uses (`ed_unpack7`):

- Each group of up to 7 bytes is sent as 1 byte with the high bits and then the 7 bytes without their high bit.
- In the high-bits byte, bit `j` is bit 7 of byte `j` of the group.
- The last group can be shorter. The bits of the high-bits byte that are not used are zero; if not, the device rejects the message.
- 512 packed bytes take up 586.

### Size

- A message coming into the device can have up to **640 bytes** between `F0` and `F7` (Felucca's buffer). A longer one is dropped with no reply.
- The device processes one message at a time. If another arrives while it is processing, it is lost, so the app waits for the reply before sending the next one.
- `INFO` states the maximum piece of data per message (`trozo`, today 512 bytes).

### Integrity

The CRC is the standard CRC-32 (zlib's, polynomial `0xEDB88320`), the same one the device saves its slots with.

---

## 2. Rules of the conversation

1. **`INFO` first.** The app asks `INFO` when it connects and adjusts to what it says: how many patterns, steps, slots, space for samples, and the version.
2. **Wait for the reply.** If it does not arrive within 1 s, the app repeats with the same `id`. If the question that arrives has the same command and the same `id` as the previous one, the device does not apply it again: it repeats its last reply. That is why the app changes the `id` on every new question (also on every piece of a transfer).
3. **`ESCUCHA` for the notices.** The device only sends notices (`CAMBIO`, the mirror) while the app asks `ESCUCHA` at least every 2 s. If it stops asking, after 3 s the device goes quiet.
4. **One transfer at a time.** Reading or writing something big (project, bank, slot, sample) is done in a transfer: `ABRIR`, pieces, `CERRAR`. While one is open, another `ABRIR` replies `OCUPADO`. If 5 s pass with no pieces, the device closes it by itself without applying anything. The transfer uses the same memory space the device saves with: while it is open, autosave waits; if the person saves or opens a slot on the device, the transfer is cancelled and the next piece replies `SIN_TRASLADO`.
5. **Flash is written while stopped.** Erasing the flash stops for a moment the code that runs from it, so while playing a cut would be heard. Writing a slot, the bank or a sample while the device is playing replies `TOCANDO`. The app asks the person to stop, or sends `TRANSPORTE` stop.
6. **The device is in charge.** What the app writes goes through the same path as the device's knob or button: it is clamped the same way, can be undone the same way and is autosaved the same way. If the device clamps a value, the reply carries the value that remained.
7. **Safe mode.** If the device booted in safe mode (an earlier boot failed), it writes nothing to the flash: every write replies `SIN_FLASH`. Reading is still possible, and that is how the app rescues the projects before reinstalling.

---

## 3. Statuses

| Code | Name | When |
|---|---|---|
| 0 | `BIEN` (OK) | |
| 1 | `NO_ENTIENDO` | The command does not exist in this firmware or the message is malformed |
| 2 | `FUERA` | An index out of range (track, pattern, step, slot, sample) |
| 3 | `OCUPADO` | A transfer is already open, or the device is in the middle of an operation |
| 4 | `TOCANDO` | You have to stop to do this (section 2, rule 5) |
| 5 | `NO_CABE` | There is no space; the reply carries how much fits (`u21`) |
| 6 | `CRC` | What was received does not match the announced CRC |
| 7 | `SIN_TRASLADO` | A piece or a `CERRAR` without `ABRIR`, or with another object |
| 8 | `FALLO_FLASH` | The flash did not accept the write |
| 9 | `SIN_FLASH` | Safe mode: nothing is written |
| 10 | `FORMATO` | A project or bank the device does not know how to open (version, size) |
| 11 | `VACIO` | Something was asked to be read that does not exist (empty slot or sample) |

---

## 4. Commands

| cmd | Name | Direction |
|---|---|---|
| 0x01 | `GOLPE` (mirror) | device → app |
| 0x02 | `ESTADO` (mirror) | device → app |
| 0x10 | `INFO` | app → device |
| 0x11 | `ESCUCHA` | app → device |
| 0x12 | `CAMBIO` | device → app (notice) |
| 0x13 | `META` | app → device |
| 0x20 | `ABRIR` | app → device |
| 0x21 | `LEER` | app → device |
| 0x22 | `ESCRIBIR` | app → device |
| 0x23 | `CERRAR` | app → device |
| 0x24 | `BORRAR` | app → device |
| 0x25 | `LISTA` | app → device |
| 0x30 | `PERILLA` | app → device |
| 0x31 | `PERILLAS` | app → device |
| 0x32 | `PASO` | app → device |
| 0x33 | `PISTA` | app → device |
| 0x34 | `TRANSPORTE` | app → device |
| 0x35 | `NOMBRE` | app → device |
| 0x40 | `AJUSTE` | app → device |

### 0x10 INFO

Question: no data.

Reply:

| Field | Type | Today |
|---|---|---|
| protocol | `u7` | 1 |
| project format | `u7` | 8 (0.10); 7 in 0.9 |
| patterns | `u7` | 16 |
| tracks | `u7` | 8 |
| steps per track | `u7` | 32 |
| project slots | `u7` | 16 |
| slot size | `u21` | bytes of project that fit in a slot |
| sounds in the bank | `u7` | at most 96 |
| maximum piece | `u14` | 512 |
| sample area | `u21` | bytes in total |
| sample area free | `u21` | free bytes |
| language | `u7` | 0 Spanish, 1 English, 2 Portuguese |
| change counter | `u14` | the same one as in `CAMBIO` |
| flags | `u7` | bit 0 safe mode, bit 1 playing |
| version | packed text | `"BobOS 0.9"` (UTF-8, no trailing zero) |

### 0x11 ESCUCHA

Question: `what` (`u7`).

- bit 0: the mirror (hits and state of each frame, section 9).
- bit 1: the `CAMBIO` notices.
- 0 stops listening.

It has to be repeated every 2 s or less. CC 119 on channel 16, which the mirror page uses, keeps working the same.

Reply: no data.

### 0x12 CAMBIO (notice)

The device sends it when something changed on its side: the person moved a knob, edited steps, loaded a project or undid.

It has the same shape as a reply: `F0 7D 46 47 12 00 00 data… F7`, that is, `id = 0` and the status byte (always 0) before the fields of the table. It sends it at most once every 100 ms, and merges the changes of that interval into one.

| Field | Type | What it is |
|---|---|---|
| counter | `u14` | goes up with every change (at 16383 it returns to 0) |
| what | `u14` | mask, below |
| pattern | `u7` | the pattern with touched steps; 127 if there were several or none |
| tracks | `u7` | mask of tracks with touched steps in that pattern |

`what` mask:

| bit | What changed |
|---|---|
| 0 | sound knobs, mix, LFO, ARP, RANDOM or models. Since 0.10 the sound belongs to each pattern: changing pattern also turns this bit on |
| 1 | steps or track length |
| 2 | the pattern that is playing, queue, chain, mutes, solos, transport |
| 3 | the whole project (load, new, undo): it has to be read again |
| 4 | the sound bank |
| 5 | the project slots |
| 6 | the user's samples |
| 7 | the device's settings (language) |

What the app changes also raises the counter, and the reply to each write carries the new counter. That way the app tells its own changes from the device's: if the counter of a `CAMBIO` is the same as that of its last reply, there is nothing to read again.

What to do with each bit:

- bit 3: read the complete project again.
- bit 1: `PISTA` read of the tracks that `tracks` names.
- bit 0: `PERILLAS` of whatever the app has in view.

### 0x13 META

The names of things, in the device's language, taken from the same tables the screen draws. The app builds its interface from this and does not copy the tables by hand.

Question: `type` (`u7`) and then arguments.

| type | Arguments (`u7` each, except the value) | Reply |
|---|---|---|
| 0 tracks | | 8 texts |
| 1 models | track | how many (1 byte) and their names, by place (rev. 8: the ones that were removed go with an empty name; see 6.2, v9) |
| 2 knobs | track, page, subpage | 4 groups: name, minimum and maximum (`int16` little endian each). Empty name: that knob does nothing there (minimum and maximum at 0) |
| 3 values | track, page, subpage, knob, value `s14` | the text the screen would show for that value («1/16», «MINOR», «−3 ST») |
| 4 presets | track, model | how many (1 byte) and their names, in the order of the PRESET knob: EDITED (if there is one), INITIAL, the factory ones, in SAMPLE all the samples (factory and YOURS, in order of place), those of the bank |
| 5 samples | bank (0 KICKS, 1 SNARES, 2 TEXTURES, 3 YOURS) | how many (1 byte) and, per sample, its place (1 byte: the value of the SAMPLE knob) and its name |
| 6 lists | 0 conditions, 1 scales, 2 LFO shapes, 3 LFO destinations (+ track), 4 performance effects | how many (1 byte) and their names |

The whole reply is a single packed block (7-in-8). Inside, the texts go in UTF-8, each ended with a 0, and the numbers in binary as the table says. The pages are those of `PERILLA`; page 7 (ARP) only has knobs on the synths (tracks 4..7).

The approved rule still holds: the names of engines and presets are not translated, in any language.

### 0x20 ABRIR

Opens a transfer of an object (section 5).

Question:

| Field | Type |
|---|---|
| object | `u7` |
| index | `u7` (slot or sample; 0 if it does not apply) |
| mode | `u7`: 0 read, 1 write |
| length | `u21` (only when writing) |
| CRC | `u32` (only when writing) |
| extra | depends on the object (only samples when writing, section 8) |
| name | packed text, at the end (only samples when writing) |

Reply when reading: `length` (`u21`) and `CRC` (`u32`).

- When opening to read, the device takes a snapshot of the object. The pieces are read from that snapshot, even if the person keeps editing. That way what arrives is consistent.

Reply when writing: no data, or `NO_CABE` with what fits.

- For a sample, the device sets the space aside when opening.

### 0x21 LEER

Question: `from` (`u21`) and `how many` (`u14`, up to the maximum piece).

Reply: `from` (`u21`) and the packed piece.

### 0x22 ESCRIBIR

Question: `from` (`u21`) and the packed piece.

The pieces go in order and with no gaps: `from` has to be what has already arrived. If it is not, the reply is `FUERA` and carries what has already arrived (`u21`), so the app continues from there.

Reply: `arrived` (`u21`), the total received.

### 0x23 CERRAR

Question: `apply` (`u7`). 1 applies what was written; 0 cancels, and it is the normal way to end a read.

When writing, the device checks the length and the CRC and applies:

- **project:** opens it as if it were loaded from a slot;
- **bank:** replaces it;
- **slot:** writes it to the flash;
- **sample:** writes its entry in the index at the end, so a cut halfway does not leave a broken sample.

Reply: change counter (`u14`).

### 0x24 BORRAR

Question: `object`, `index`.

It works for slots, bank sounds (index = place in the bank) and user samples (with the flash, only while stopped).

When a sample is deleted, whatever was sounding from YOURS goes quiet. The project stores the number of the place. While that place is empty, the track plays the nearest sample downwards that does exist: it is the same rule the device uses when RANDOM or a lock lands on an empty place. If the place is filled again, the new one sounds.

Reply: change counter.

### 0x25 LISTA

Question: `object`.

Reply for slots: `how many` (`u7`, today 17) and, per slot, `length` (`u21`: bytes of the project, 0 = empty) and `CRC` (`u32`). Slot 16 is the autosave.

Since revision 9, after those 17 pairs come the details of the 16 project slots, and then the project the device has in memory. Each slot has: `tempo` (`u14`, 0 = a project saved before names, details unknown), `patterns in use` (`u7`), `tracks in use` (`u14`, bit n = track n has steps), `name length` (`u7`) and the name (packed, `length + ⌈length / 7⌉` bytes, UTF-8 capitals; as in samples, its length goes before it because the next field follows). Empty slots send zeros and an empty name. The project in memory sends `slot` (`u7`, the slot it came from + 1; 0 = none), `changed` (`u7`, 1 = unsaved changes) and its name the same way. A client that stops reading after the 17 pairs still works.

Reply for samples: `free` (`u21`), `how many` (`u7`) and, per sample:

| Field | Type |
|---|---|
| index | `u7` |
| length in samples | `u21` |
| bytes | `u21` |
| CRC | `u32` |
| rate | `u21` |
| MIDI root | `u7` |
| loop | `u7` |
| loop start | `u21` |
| loop end | `u21` |
| name length | `u7` (bytes, no trailing 0) |
| name | the packed text (takes `length + ⌈length / 7⌉` bytes) |

Reply for the bank: `how many` (`u7`) and the packed names (each ended with a 0).

### 0x30 PERILLA

Moves a knob as if the person turned it with that track and that page in view, but with an absolute value.

Question:

| Field | Type |
|---|---|
| track | `u7` (0..7; in CHAIN, the row 0..15) |
| page | `u7`: 0 EDIT, 1 ENV, 2 FX, 3 SCL, 4 LFO, 5 GLO, 6 CHAIN, 7 ARP |
| subpage | `u7` (0 or 1, the second press of the button) |
| knob | `u7` (0..3, K1..K4) |
| value | `s14` |

Reply: the value that remained (`s14`) and the change counter.

What is on each page: `META` type 2 gives it. Today:

| Page | Subpage 0 | Subpage 1 |
|---|---|---|
| EDIT | knobs 1–4 of the engine | knobs 5–7 of the engine and RANDOM |
| ENV | VOLUME, PAN, DELAY, REVERB | FILTER, WIDTH, SATURATE, SIDECHAIN |
| FX (global) | DELAY TIME, DELAY REPEAT, REVERB SIZE, FILTER | DELAY TONE, REVERB TONE, DRIVE, COMPRESSION |
| SCL | LENGTH, SPEED, HITS, ROTATE (of the pattern that is playing) | SHIFT, TRANSPOSE, HUMAN, DENSITY |
| LFO | TARGET, SPEED, DEPTH, SHAPE | the same for LFO 2 |
| GLO (global) | TEMPO, SWING, ROOT, SCALE | MUTES, CLOCK, LANGUAGE, NOTES & CC (0.9) |
| CHAIN | PATTERN, TIMES, (nothing), CHAIN | |
| ARP (synths) | MODE, SPEED, OCTAVES, HOLD | LENGTH, REPEAT, PROBABILITY, ACCENT (0.10) |

Since 0.10 (revision 7):

- **The sound belongs to each pattern.** EDIT (the 8 knobs and the model), ENV (both pages), LFO (both), SCL page 2 (TRANSPOSE, HUMAN, DENSITY), RANDOM and ARP (both pages) belong to the pattern in view, which is the one that is playing. `PERILLA` changes that pattern's. When the pattern changes, they all change, on the first step of the new pattern, and `CAMBIO` announces it with bit 0. FX, GLO, the chain and the mutes are still for the whole project.
- **ARP MODE** goes from 0 to 5: 0 is OFF (the arpeggiator off) and 1 to 5 are UP, DOWN, UP & DOWN, RANDOM and AS PLAYED. Turning the arpeggiator on is setting MODE to 1 or more; there is no separate button any more. In the project it stays the same: `arp[t][0]` stores the mode 0..4 and `arp_on` the bit.
- **ARP subpage 1:** LENGTH 0..127 (64 = as always; below it shorter, above it longer), REPEAT 0..3 (each note 1 to 4 times), PROBABILITY 0..100 (that each note sounds), ACCENT 0..3 (none, or the first of every 2, 3 or 4 notes louder).

HOLD (page 7, knob 3, 0 or 1, per track) also applies with the arpeggiator off: the notes that are released keep sounding until another note or chord is played (a pad), and turning it off silences them. It is the app's HOLD. What is recorded with REC sounds until the next hit of the track, so a held note is recorded the same way.

Notes:

- SHIFT is an action, not a stored value: it moves the steps of the track `value` places.
- LANGUAGE is a device setting. It is also changed with `AJUSTE`.
- To change the model, the page is 0 and the knob is 4 (the device's ALGO knob). For the preset, the knob is 5 (PRESET): the value is the preset number from `META` type 4, and loading it overwrites the engine's 8 knobs. If the current sound is not that of the chosen preset, it is first saved as EDITED, the same as when turning PRESET.
- The SAMPLE knob (page 0, knob 1 on SAMPLE) only accepts places with a sample. If an empty place arrives, the device sets the nearest one downwards (or upwards, if there is none below) and the reply carries which one remained.

### 0x31 PERILLAS

Question: `track`, `page`, `subpage`.

Reply: the 4 values (`s14`). Knobs with no function give 0.

### 0x32 PASO

Writes a complete step. What is not in the record is left as an empty step.

Question: `pattern`, `track`, `step` (`u7` each) and the packed **step record** (format in section 6.3, from the flags byte).

Reply: change counter.

To delete a step the record `00` is sent (flags at zero). A record with an engine's locks is applied as it is, even if the track has another engine (as on the device: the lock belongs to the knob, not to the engine).

### 0x33 PISTA

Reads or writes a whole track of a pattern.

Question: `pattern`, `track`, `mode` (0 read, 1 write) and, when writing, the track packed in the format of section 6.3 (length, speed, masks, steps, `FF`).

Reply when reading: `hits` and `rotate` of the Euclidean (`u7` each) and then the track packed in that same format. A track of more than 512 bytes (many steps with many locks) does not fit in a message: it replies `NO_CABE` with its size, and the app reads it with the whole project.

Reply when writing: change counter.

### 0x34 TRANSPORTE

Question: `what` (`u7`) and `value` (`u7`).

| what | value |
|---|---|
| 0 play / stop | 1 play, 0 stop |
| 1 pattern | 0..15. While playing, it comes in when the pattern that is playing ends, like the program change; stopped, it becomes the current pattern. It turns the CHAIN off if it was on |
| 2 mute | mask of 8 tracks (2 bytes: bits 0–6 and bit 7) |
| 3 solo | the same |

Reply: change counter.

### 0x35 NOMBRE

Renames a sound of the bank, or (revision 9) a project.

Question: `place` (`u7`) and the packed name (up to 10 bytes for a sound, cut if there are more; up to 12 for a project). For a project, `place` 127 is the project the device has in memory (it is marked as unsaved) and 100 + n (n = 0 to 15) is the project saved in slot n + 1: it is rewritten in the flash, so it needs the device stopped (`TOCANDO`), the slot filled (`VACIO` if not) and no transfer open (`OCUPADO`). Letters are made capitals and what the font does not have becomes `?`. An empty name is `NO_ENTIENDO`. A project saved before names gets the trailer added if it has room.

The letters the screen font does not have come out as a space. In 0.9 the font adds Ã, Õ, Â, Ê, Ô and Ç for Portuguese.

Reply: change counter.

### 0x40 AJUSTE

Question: `which` (`u7`), `mode` (0 read, 1 write) and `value` (`s14`, only when writing).

| which | What | Values |
|---|---|---|
| 0 | LANGUAGE | 0 Spanish, 1 English, 2 Portuguese |

The device's settings are stored apart from the projects. If going back to V15 erases them, the language goes back to Spanish. CLOCK and NOTES & CC belong to the project and are changed with `PERILLA` on GLO.

Reply: the value (`s14`).

---

## 5. Transfer objects

| object | What | Read | Write |
|---|---|---|---|
| 0 | The project in memory (what is sounding), format of section 6 | yes | yes: it opens it, like loading a slot (the device stops a block) |
| 1 | The user's sound bank, section 7 | yes | yes: it replaces it whole (stopped) |
| 2 | A project slot (index 0..15), format of section 6 | yes | yes (stopped) |
| 3 | The autosave | yes | no |
| 4 | A user sample (index), section 8 | yes | yes (stopped) |

With these objects the following are solved:

- **Full backup:** the app reads the bank, the 16 slots and the samples.
- **Giving a backup back to the device:** the app writes the slots and the bank. Today there is no way to do it.
- **Moving a project from one FM-1 to another.**

---

## 6. Project format

It is exactly what the device stores in a slot, without the slot's header (`FGS1`, length, CRC). All numbers of more than one byte are little endian.

### 6.1 Header (8 bytes)

| Bytes | What |
|---|---|
| 0–3 | `46 47 42 31` («FGB1») |
| 4 | format version (6 in 0.8.6 and 0.8.7; 7 in 0.9; 8 in the first 0.10; **9 in 0.10 with the new engines**) |
| 5 | patterns (16) |
| 6–7 | `sizeof` of the song (6052 in v6 and v7; 6084 in v8; **6724 in v9**) |

The device opens versions 1 to 9. The app only needs to understand 9 (and, if it wants, 8): if it reads an old slot, it asks the device for it as object 2 and receives it just as it is stored. If it wants it in v8, it loads it (object 0, write) and reads it again. 0.9 does not open v8.

### 6.2 The song

This is how it is in v6. v7 and v8 change what is marked.

First go bytes 0 to 1069 of the table. Then bytes 5166 to 6051 (v8: 5166 to 6083).

In v8 the song carries the sound of pattern `cur` (the one in view when saving). The knobs `p[t][m]` of the models that this pattern does not use belong to the whole project: they are the ones that appear when changing model. The sound of each pattern goes at the end (section 6.5).

| From | Bytes | Field | What it is |
|---|---|---|---|
| 0 | 8 | `model[8]` | the model of each track (index in the list of `META` type 1) |
| 8 | 704 | `p[8][11][8]` | the 8 knobs of each model of each track (0..127); the 8th is the engine's LEVEL (by MIDI CC), not RANDOM |
| 712 | 32 | `mix[8][4]` | ENV page 1: VOLUME, PAN, DELAY, REVERB |
| 744 | 8 | `fx[8]` | global FX, in the order of the FX table |
| 752 | 32 | `lfo[8][4]` | TARGET, SPEED, DEPTH, SHAPE |
| 784 | 8 | `azar[8]` | RANDOM of each track (the 8th knob of EDIT) |
| 792 | 1 | `bpm` | 40..250 |
| 793 | 1 | `swing` | 0..75 |
| 794 | 1 | `scale` | 0..7 |
| 795 | 1 | `muteq` | MUTES on the bar |
| 796 | 1 | `cur` | the pattern that is playing |
| 797 | 1 | `transp` | ROOT, signed −12..12 |
| 798 | 256 | `eu[16][8][2]` | Euclidean: hits, rotate |
| 1054 | 16 | `has_hand[16]` | bit `t`: track `t` of that pattern carries hand-made steps that were saved |
| (1070) | — | `hand` | does not travel here: it goes in 6.4 |
| 5166 | 704 | `edited[8][11][8]` | the user's version of each preset (PRESETS, the first of the list) |
| 5870 | 16 | `has_edited[8]` | 16 bits per track |
| 5886 | 16 | `crow[16]` | CHAIN: pattern of each row (255 = empty) |
| 5902 | 16 | `crep[16]` | times of each row (1..16) |
| 5918 | 1 | `chain_on` | |
| 5919 | 1 | `mclk_in` | v6: CLOCK IN. **v7: `reloj`**: 0 NO, 1 IN, 2 OUT, 3 IN AND OUT (factory, 3) |
| 5920 | 1 | `mclk_out` | v6: CLOCK OUT. **v7: unused** (0) |
| 5921 | 1 | `mnotes` | NOTES & CC: 0 no, 1 in, 2 out, 3 both |
| 5922 | 32 | `mix2[8][4]` | ENV page 2: FILTER, WIDTH, SATURATE, SIDECHAIN |
| 5954 | 32 | `scl2[8][4]` | SCL page 2: (SHIFT, unused), TRANSPOSE (64 = 0), HUMAN, DENSITY |
| 5986 | 32 | `lfo2[8][4]` | LFO 2 |
| 6018 | 32 | `arp[8][4]` | MODE, SPEED, OCTAVES, HOLD |
| 6050 | 1 | `arp_on` | bit `t`: the ARP of track `t` is on |
| 6051 | 1 | — | v6 and v7: padding |
| 6051 | 32 | `arp2[8][4]` | **v8:** ARP page 2: LENGTH (64 = as always), REPEAT, PROBABILITY, ACCENT |
| 6083 | 1 | — | v8: padding |

**v9: 16 engines per track.** The song is the same with `p` and `edited` of `[8][16][8]` (1024 bytes each) instead of `[8][11][8]`: everything that comes after `p` moves 320 bytes, and what comes after `edited`, 640. Bytes 0 to 1389 travel and then 5486 to 6723. The fields in v9:

| From | Bytes | Field |
|---|---|---|
| 0 | 8 | `model[8]` |
| 8 | 1024 | `p[8][16][8]` |
| 1032 | 32 | `mix[8][4]` |
| 1064 | 8 | `fx[8]` |
| 1072 | 32 | `lfo[8][4]` |
| 1104 | 8 | `azar[8]` |
| 1112 | 6 | `bpm`, `swing`, `scale`, `muteq`, `cur`, `transp` |
| 1118 | 256 | `eu[16][8][2]` |
| 1374 | 16 | `has_hand[16]` |
| (1390) | — | `hand` (goes in 6.4) |
| 5486 | 1024 | `edited[8][16][8]` |
| 6510 | 16 | `has_edited[8]` |
| 6526 | 36 | `crow`, `crep`, `chain_on`, `reloj`, `rsv_clk`, `mnotes` |
| 6562 | 128 | `mix2`, `scl2`, `lfo2`, `arp` (32 each) |
| 6690 | 1 | `arp_on` |
| 6691 | 32 | `arp2[8][4]` |
| 6723 | 1 | padding |

**v9, engines.** The index of `model` is the engine's place in the track, which does not move between versions: the usual ones stay at the same number and the new ones come after. The ones that were removed keep their number, but the device no longer chooses them: when a project is opened it swaps them for their replacement.

| Track | Places (in v9) | ALGO order | Removed (replacement) |
|---|---|---|---|
| KICK | 0 SWEEP, 1 MEMBRANE, 2 SAMPLE, 3 IMPACT | 0, 3, 1, 2 | — |
| SNARE | 0 SNARE, 1 CLAP, 2 SAMPLE, 3 909 SNARE, 4 CLAPS | 0, 3, 4, 2 | 1 CLAP (→ 4) |
| METAL | 0 HAIL, 1 PLATE, 2 SAMPLE, 3 METALLIC | 0, 3, 1, 2 | — |
| PERC | 0 DROP, 1 SCRAP, 2 SAMPLE, 3 DRUMHEAD, 4 PLATE | 0, 1, 3, 4, 2 | — |
| SYNTHS | 0 SH, 1 ACID, 2 FM, 3 STRINGS, 4 TEXTURE, 5 DRONE, 6 DUB, 7 RESONATOR, 8 SAMPLE, 9 FOUR, 10 FOLD, 11 TABLE, 12 RUST, 13 SWARM, 14 PHASE, 15 ORGAN | 0, 1, 2, 9, 13, 14, 10, 11, 12, 15, 5, 6, 7, 8 | 3 STRINGS and 4 TEXTURE (→ 11) |

The knobs of the new engines (`META` type 2) and their names (`META` type 1) come from the device; the new engines play one note at a time. The TEXTURES bank of SAMPLE was left empty (its places, 48 to 95, say «NONE»); YOURS did not move.

**v7, models.** MUESTRA (the old sample engine) disappears and SAMPLE is added:

| Track | Models in v7 |
|---|---|
| kick | 0 SWEEP, 1 MEMBRANE, 2 SAMPLE |
| snare | 0 SNARE, 1 CLAP, 2 SAMPLE |
| metal | 0 HAIL, 1 PLATE, 2 SAMPLE |
| perc | 0 DROP, 1 SCRAP, 2 SAMPLE |
| synths | 0..7 as today, 8 SAMPLE |

The 8 knobs of SAMPLE, in `p[t][SAMPLE model]`. TUNE goes first because on the synths knob 0 is always the note: the keys and the steps move it, and that way SAMPLE is played chromatically. It is the same order that MUESTRA (PITCH, SAMPLE) and TEXTURE (NOTE, SAMPLE) had.

| # | Knob | What it does |
|---|---|---|
| 0 | TUNE | percussion: 40..88, 64 = as it is (±24 st). Synths: the note, like the NOTE of the other synths; 76 (C4) = as it is |
| 1 | SAMPLE | the place of the sample: KICKS 0–23, SNARES 24–47, TEXTURES 48–95, YOURS 96–127 (place 96 + n is YOURS n). The places are fixed: adding a sample does not change the others |
| 2 | START | from where: 0..127 is the fraction of the length |
| 3 | DECAY | shortens it; from 120 up it sounds whole |
| 4 | CUTOFF | 63..65 open; below it removes highs (low pass), above it removes lows (high pass) |
| 5 | CRUSH | 0 clean; higher means fewer bits and fewer samples |
| 6 | MODE | 0–42 HIT, 43–85 LOOP (on the synths, while the note is held), 86–127 REVERSE |
| 7 | LEVEL | the engine's volume: 64 = as it is; above it saturates softly. It is not on the EDIT pages (it arrives by MIDI CC, the same as the LEVEL of the other engines) |

On the device, EDIT page 1 is TUNE, SAMPLE, START, DECAY and page 2 is CUTOFF, CRUSH, MODE and RANDOM. On the synths, SAMPLE plays up to 2 notes at a time.

A project from before (v1 to v6) is migrated by itself when opened:

- CLOCK: `reloj = mclk_in + 2 × mclk_out`.
- The kick and the snare with MUESTRA become SAMPLE: the same sample, the same pitch (PITCH), the same filter (FILTER → CUTOFF) and the same start (START). PUNCH used to sustain the hit: that sustain becomes a longer DECAY, and its push, together with SATURATE (and the snare's LEVEL), goes to LEVEL. Measured with a test project, the kick ends up within 0.7 dB of 0.8 and the snare 2.5 dB below on the hit. The locks and automation of MUESTRA are converted the same way; the MUESTRA sounds of the bank and of the project, too.
- METAL, PERC and the synths receive SAMPLE with its factory values.

### 6.3 Tracks (128, at the end of the project)

The 128 tracks go in order, pattern by pattern and within each pattern track by track (0..7). Each track is:

| Bytes | What |
|---|---|
| 1 | length (1..32) |
| 1 | speed: 0 ½, 1 normal, 2 double |
| 1 | masks: bit 0 = the hits mask is present, bit 1 = the accents mask is present |
| 4 | hits mask (bit `s` = step `s` is a hit and has nothing else), if bit 0 |
| 4 | accents mask, the same, if bit 1 |
| … | the other steps with something in them: one **step record** for each |
| 1 | `FF`: end of the track |

Step record:

| Bytes | What |
|---|---|
| 1 | step number (0..31). It does not go inside `PASO`, because there the step is already in the question. |
| 1 | flags: 1 hit, 2 condition, 4 probability, 8 ratchet, 16 micro, 32 locks, 64 automation |
| 1 | hit: 1 hit, 2 accent (if flag 1) |
| 1 | condition 0..11 (if 2) |
| 1 | probability 0..100 (if 4) |
| 1 | ratchet 1..4 (if 8) |
| 1 | micro, signed −8..7 (if 16) |
| 2 + n | locks (if 32): a 12-bit mask (2 bytes, little endian) and one byte for each lock that is on. Locks 0..7 are the engine's knobs (on synths, 0 is the relative NOTE: 64 = not moved); 8..11 are VOLUME, PAN, DELAY and REVERB |
| 1 + n | automation (if 64): an 8-bit mask and one byte for each recorded knob (at most 2) |

What does not come in the record is worth:

- hit 0, condition 0 (ALWAYS), probability 100, ratchet 1, micro 0;
- no locks and no automation.

### 6.4 Hand-made steps, old sounds

After the song, and before the tracks, go:

1. For each bit that is on in `has_hand`, in order of pattern and track: 32 bytes. These are the steps the person drew with HITS at 0.
2. `nupre` (1 byte) and `nupre × 21` bytes of sounds saved inside the project. It is a format from before 0.7: when opening, the device moves them to the bank. The app writes `nupre = 0`.

### 6.5 The sound of each pattern (v8)

After the 128 tracks, at the end:

1. `kit_own` (2 bytes, little endian): bit `p` = pattern `p` has its own sound. An empty pattern without its own sound takes that of the one that is playing when it is chosen.
2. 16 records, one per pattern in order. Each one states the pattern's sound against that of the previous record; that of pattern 0, against the one the song carries. The first byte says how:
   - `0`: the same as the previous one (1 byte in total).
   - `1`: a map of 35 bytes (bit `i` = byte `i` of the sound changes) and, in order, the bytes that change.
   - `2`: the whole sound (273 bytes).

The sound of a pattern (273 bytes):

| From | Bytes | Field | What it is |
|---|---|---|---|
| 0 | 8 | `model[8]` | the model of each track |
| 8 | 64 | `kp[8][8]` | the 8 knobs of the model of each track |
| 72 | 32 | `mix[8][4]` | ENV page 1 |
| 104 | 32 | `mix2[8][4]` | ENV page 2 |
| 136 | 32 | `lfo[8][4]` | LFO 1 |
| 168 | 32 | `lfo2[8][4]` | LFO 2 |
| 200 | 32 | `scl2[8][4]` | SCL page 2 |
| 232 | 8 | `azar[8]` | RANDOM |
| 240 | 16 | `arp[4][4]` | ARP page 1 of the synths (tracks 4..7) |
| 256 | 16 | `arp2[4][4]` | ARP page 2 of the synths |
| 272 | 1 | `arp_on` | bit `t`: the ARP of track `t` is on (only 4..7) |

A project from 0.9 (v7 or earlier) opens with its single sound in the 16 patterns, and the patterns with steps are left with their own sound.

After the 16 sounds, optional (0.10, release; since revision 9, `A6` follows it): `A5`, the project's slot (1..16; 0 = none) and 1 if it had unsaved changes in that slot. The autosave uses it to remember where you were; when a slot is opened it is ignored. Whoever does not know it skips it (nobody reads past the sounds).

### 6.6 How much it weighs

| Project | Bytes |
|---|---|
| empty | 2 650 (v8: 2 668, with the 16 patterns with the same sound) |
| typical real one (Cris's backups) | 3 100 |
| 16 patterns × 8 tracks × 32 hits | 3 655 |
| worst case (every step with everything) | ≈ 130 000: it fits in no slot |

A step with 4 locks takes 9 bytes. In v8, each pattern with a sound different from the previous one adds 36 to 274 bytes; in the worst case (16 sounds that look nothing alike) a real project weighs about 7 500 bytes and fits in the slot. What does not fit in the slot replies `NO_CABE`, the same as SAVE on the device («DOESN'T FIT»).

---

## 7. Sound bank format

| Bytes | What |
|---|---|
| 1 | `0x82` (version 2) |
| 1 | how many (0..96) |
| 21 × n | each sound |

Each sound (21 bytes):

| Bytes | What |
|---|---|
| 1 | track |
| 1 | model |
| 11 | name, ended with 0 |
| 8 | knobs |

In 0.9 the model uses the v7 numbering, and the bank goes up to version 3 (`0x83`). The device opens 1, 2 and 3; when opening a 1 or a 2, the MUESTRA sounds become SAMPLE. The app writes 3. The names end in 0 within their 11 bytes.

---

## 8. User samples

### Audio format

It is the same as the factory samples (`motores/src/fg_samples.h`):

- mono IMA ADPCM, in blocks of 64 samples;
- each block takes 36 bytes: 4 of header (the previous sample as signed 16 bits and the step index in 1 byte, plus 1 of padding) and 32 of data;
- each block's header lets playback start, or run backwards, from any block.

The app converts the audio before sending it: it makes it mono, brings it to 44.1 kHz (or another rate, if it announces it) and encodes it.

Each block of 64 samples takes 36 bytes, so about 1 800 samples fit per KB. With 140 KB of area (136 KB for data) about **5.6 s** fit in total, at 44.1 kHz: for example, about 40 short hits of 0.14 s.

The device checks on opening: `bytes` ≥ `⌈length / 64⌉ × 36`, rate between 4 000 and 96 000 and, with a loop, `start < end ≤ length`. If not, it replies `FORMATO`. The MIDI root is the note at which the sample sounds as it is on the synths (60 = C4).

### Writing one

`ABRIR` with object 4, write mode and this data:

- index: the place in YOURS, 0..31;
- length and CRC of the data;
- name (up to 11 bytes; packed, at the end of the question, after the extra);
- extra: rate (`u21`), length in samples (`u21`), MIDI root (`u7`), loop (`u7`: 0 no, 1 yes), loop start and end (`u21` each).

The device:

- sets space aside in 4 KB sectors, all contiguous (if there is no contiguous gap of that size, it replies `NO_CABE` with the biggest contiguous gap);
- silences whatever is sounding from YOURS;
- erases each sector when its first piece arrives;
- on `CERRAR`, reads back what was written, checks the CRC and writes the entry in the index.

Until that moment the sample does not exist for the SAMPLE engine.

Writing to a place that already has a sample replaces it: the old one is erased when `CERRAR` goes well.

### The area

It goes after the slots (section 10). It has:

- a 4 KB index sector: a log of 48-byte entries (place, position, bytes, CRC, length, rate, root, loop and name). Each entry is written complete with its mark at the end; a new entry for the same place wins over the previous one, which is then voided. A power cut halfway leaves the sample from before or the new one, never a broken one. When the log fills up (85 entries), the device rewrites it with what is still alive;
- 34 sectors of 4 KB (136 KB) for the data.

Going back to V15 erases the area, the same as the slots. The app keeps a copy of everything it sent, to give it back after reinstalling.

---

## 9. The mirror (already exists, 0.8.x)

It is used by `espejo/index.html` and stays the same. The app receives it with `ESCUCHA` bit 0, or by asking CC 119 = 127 on channel 16 every second.

**Type 1, `GOLPE`:**

```
F0 7D 46 47 01 track model velocity p0..p7 F7
```

Each hit arrives as soon as it sounds.

**Type 2, `ESTADO`:**

```
F0 7D 46 47 02 … F7
```

It arrives once per frame, about 30 per second, with these fields in order:

- view;
- tempo (2 bytes);
- track;
- pattern;
- queued (127 = nothing);
- patterns with steps (3 bytes);
- mutes (2);
- solos (2);
- on the bar (2);
- has on the bar (1);
- performance effects (3);
- levels of the 8 tracks;
- mix 8 × 4;
- since 0.9: the step that is sounding on each track (8 bytes; 127 = stopped), because each track can have another length and another speed;
- since 0.9: playing (1 byte: 0 or 1).

The whole message measures 74 bytes from `F0` to `F7` (65 in 0.8). Whoever reads only the first fields does not break.

The two types carry no `id` or `estado`, because they are mirror notices, from before this protocol.

---

## 10. Flash map

**0.8.x:** 18 slots of 16 KB from `0x97000` (0..15 projects, 16 autosave, 17 bank), with the header «FGS1». They reach `0xDF000`. At `0xE0000` the update area begins.

**0.9 (decided by Cris on 29 Oct: 8 KB slots):**

| From | Area | Size |
|---|---|---|
| `0x97000` | 16 project slots | 8 KB each (128 KB): 8 180 bytes of project fit |
| `0xB7000` | autosave | 16 KB |
| `0xBB000` | sound bank | 4 KB (96 × 21 + 2 = 2 018 bytes) |
| `0xBC000` | user samples: index | 4 KB |
| `0xBD000` | user samples: data | 136 KB |
| `0xDF000` | device settings (language) | 4 KB |

The 0.9 headers say «FGS0». The app does not depend on the map: it reads the sizes from `INFO` and `LISTA`.

**When going from 0.8 to 0.9** the device rearranges the old slots on the first boot: it copies each slot, the autosave and the bank to their new place and at the end writes the samples index, which marks that it is done. A power cut halfway loses nothing: the next boot continues where it was (tested with a cut at each of the 285 writes). A 0.8 project that goes over 8 KB does not fit in its new slot: it is lost, and the screen says so at boot («DIDN'T FIT IN 8 KB»). Real projects weigh about 3 KB; before installing it is advisable to back up the slots.

With 8 KB slots about 5 500 bytes of steps fit above the empty project: the real projects (3.1 KB), all the hits in the 16 patterns (3.7 KB) or about 600 steps with 4 locks. A heavier project stays in the autosave (16 KB) and SAVE to a slot says DOESN'T FIT. When the 64 steps arrive, this has to be measured again.

---

## History

- 1 (29 Oct 2026): first version, before programming the 0.9 firmware.
- 1, revision 2 (29 Oct 2026), while programming it:
  - SAMPLE: TUNE is knob 0 and SAMPLE is 1 (before, the other way round). The 8th knob of `p` is LEVEL, not RANDOM. Fixed places of each bank on the SAMPLE knob.
  - `META`: the reply is a single packed block; minimum and maximum of the knobs in `int16`; the samples carry their place; the LFO targets ask for the track.
  - `id` from 1 to 127, and a repeated question is one that repeats the command and `id` of the previous one.
  - In a reply, what is packed always goes at the end: `PISTA` (read) carries the Euclidean first; `LISTA` of samples carries the length of each name before the name; in `ABRIR` of a sample the name goes after the extra.
  - Deleting a sample: the track plays the nearest one downwards while the place is empty.
  - Transfers: they share memory with the device's saving (the autosave waits; saving or opening on the device cancels the transfer).
  - YOURS: contiguous sectors, `NO_CABE` with the biggest contiguous gap, format check on opening, index as a log.
  - Flash map decided (section 10) and the move from 0.8.
- 1, revision 9 (13 Dec 2026), firmware 0.10 with project names (Save, phase 2): every project has a two-word name (or one typed in Estación, up to 12 characters). It travels as an `A6` trailer after the `A5` one: `A6`, the name (12 bytes, padded with 0), the tempo (`u16` little endian, 1 byte used today), the patterns in use and the tracks in use (a bit each): 17 bytes. Firmware that does not know it stops reading at the end of `A5`. `LISTA` of slots carries the details and the project in memory (above); `NOMBRE` takes a project (places 127 and 100 to 115).
- 1, revision 8 (2 Nov 2026), firmware 0.10 with the new engines: format 9 (16 engines per track; table in 6.2), `META` type 1 by place with the removed ones empty, `PERILLA` of ALGO accepts the place and swaps one that was removed for its replacement. The TEXTURES bank was left empty.
- 1, revision 7 (1 Nov 2026), firmware 0.10, at Cris's request: the sound belongs to each pattern (format 8, section 6.5); `PERILLA` changes that of the pattern that is playing and changing pattern announces it with `CAMBIO` bit 0. ARP: MODE 0 = OFF (turns the arpeggiator on and off) and subpage 1 with LENGTH, REPEAT, PROBABILITY and ACCENT (`arp2`, at the end of the song).
- 1, revision 6 (30 Oct 2026), at Cris's request: HOLD sustains notes also without the arpeggiator (the HOLD). There is no new command: it is `PERILLA` page 7 knob 3, and it announces with `CAMBIO` bit 0.
- 1, revision 5 (30 Oct 2026): the `CAMBIO` notice carries the status byte (0) after the `id` 0, the same as a reply. The firmware always sent it that way; the document did not say so.
- 1, revision 4 (30 Oct 2026), at Cris's request: on SAMPLE, the PRESET knob also walks through the samples. Each one is the current sound with that sample on the SAMPLE knob. `META` 4 lists them after the factory ones; `PERILLA` knob 5 chooses them by their number in that list.
- 1, revision 3 (29 Oct 2026), at the companion's request:
  - The mirror's `ESTADO` adds at the end the step of each track and the byte «playing».
  - Texts inside a list: they stay as in revision 2. `META` replies a single packed block with the texts ended with 0 inside (it is unpacked whole and then split at the 0s). In `LISTA` of samples each name carries its length (`u7`) before it and goes packed on its own, without 0. The companion had implemented separately packed names with their 0 at the end; the rule here is the one that holds.
