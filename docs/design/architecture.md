# Architecture

**Status:** Implemented as described, except DES-ARCH-006.

## Overview

```
┌──────────────────────── Duplicity (JUCE application) ────────────────────────┐
│  UI: views, tables, dialogs  (DES-001)          Player (DES-012)             │
│        │ commands            ▲ events                 │                      │
│        ▼                     │                        │                      │
│  Scan scheduler (DES-002) ─► Matching engine (DES-005) ─► GPU backend (006)  │
│        │                     ▲        ▲                                      │
│        │              Audio features                                         │
│        │                (DES-004)     Analysis + plots (DES-008)             │
│        │                     ▲                                               │
│  File actions (DES-010)      │        Tag service (DES-011)                  │
│  Storage: SQLite, results files, log (DES-009)                               │
└────────┼─────────────────────┼───────────────────────────────────────────────┘
         ▼                     │ PCM + metadata over pipes
     User files ◄──────── Decoder worker processes (DES-003)
```

## Repository layout

```
Duplicity/
├── CMakeLists.txt
├── src/
│   ├── core/       # pure C++20: features, comparison, tags, grouping; no JUCE
│   ├── decode/     # audio decoding and tag reading/writing
│   ├── worker/     # decoder process
│   ├── engine/     # database, scanning, file actions, application state
│   └── app/        # window, web view bridge, player, macOS specifics
├── ui/             # HTML, CSS, JavaScript interface
├── tests/          # Catch2, with a generated audio corpus
├── external/       # third-party libraries (git submodules)
└── docs/
```

## Components

### DES-ARCH-001: User interface
Web interface (HTML, CSS, JavaScript) in a JUCE web view: WKWebView on macOS, WebView2 on Windows. Files are served from the application binary. The page calls one native function, `api(method, parameters)`; it holds no business logic. Tables put only the visible rows in the page. Dropped folders are received by the native window, since a web page never gets their path.

### DES-ARCH-002: Scan scheduler
Enumerates the selected folders, applies groups and filters, compares size and modification time against the cache, and queues work on a thread pool sized by the preference. States: idle, running, paused, stopping. Progress is published to the UI.

### DES-ARCH-003: Decoder worker
Separate executable, one file per process: `duplicity-worker <input> <output>`. Decoding by JUCE (WAV, AIFF, FLAC, Ogg Vorbis, MP3) and the system codecs (AAC, ALAC; WMA on Windows), libopusfile and libwavpack; tags by TagLib. The parent kills a worker that hangs and records a crashed or failed file. Opens files read-only.

### DES-ARCH-004: Audio features
One decode pass resampled to 11 025 Hz, frames of 4096 samples every 1024: a 32-bit fingerprint word per frame (sign of energy differences between 33 bands, in time and frequency) and a 32-band log spectrum. Same pass: the signal measurements. Written for this project; stored in the cache.

### DES-ARCH-005: Matching engine
- **Tags:** Unicode folding, removal of punctuation, track numbers and "original mix", then order-independent Jaro-Winkler per field; file name stands in for missing titles.
- **Content, basic:** an inverted index over sampled fingerprint words votes for (file, time offset); the score is the bit agreement at the best offset, weighted by the share of the track covered.
- Basic score: share of one-second windows whose band spectra differ by about 1 dB or less; 99 at most.
- **Content, advanced:** the waveforms of every related pair are aligned to a fraction of a sample; the score comes from the logarithmic distance of REQ-AUD-003. Scale calibrated on real library pairs.
- Duration check, folder groups and ignore list filter candidates.
- Grouping and pre-selection are pure functions over the pair list.

### DES-ARCH-006: GPU backend
Interface `correlate(batch) → scores` with three implementations: CPU (SIMD), Metal, Direct3D 12 compute. The CPU implementation is the reference the others are tested against.

### DES-ARCH-008: Analysis and visualisation
Streaming pass over decoded PCM computing the seven signal measurements (clipping, silence, mean and peak amplitude, minimum step, highest frequency, and clicks). FFT engine shared with spectrogram and sonogram rendering, computed off the message thread.

### DES-ARCH-009: Storage
Two SQLite databases. `duplicity.db`, in the user's application-data folder: folders, groups, ignore list, settings (including the cache location), current session. `cache.db`, in a configurable folder (REQ-AUD-010): one serialised record per file; it can be moved or cleared without touching anything else. Results files are SQLite files with a version number. Exporters for CSV, HTML, M3U. Daily log.

### DES-ARCH-010: File actions
Single owner of every operation that changes user files: trash, move, swap, rename. Never overwrites; cross-volume moves are copy, verify, remove; swap uses a temporary name with rollback. Every operation is logged and reported to the result store.

### DES-ARCH-011: Tag service
TagLib for reading and writing, including pictures. Writes go to a temporary copy that replaces the original once re-read successfully.

### DES-ARCH-012: Player
JUCE audio device and transport; a read-ahead thread decodes, the audio callback only copies from its buffer.

## Threads

- **Message thread:** UI only.
- **Scheduler thread:** owns scan state.
- **Pool threads:** feature extraction, comparison, analysis.
- **Audio thread:** reads the FIFO (REQ-RT-001).

## Third-party libraries

Duplicity is published under the **GNU Affero General Public License v3.0 (AGPL-3.0)**; full notices are in `../../THIRD_PARTY_LICENSES.md`.

- **JUCE 9** (AGPL-3.0): framework, web view, decoders, audio output.
- **libogg, libopus, libopusfile** (BSD-3-Clause): Opus.
- **WavPack** (BSD-3-Clause): WavPack.
- **TagLib** (used under the LGPL 2.1): tags.
- **utfcpp** (Boost Software License 1.0): used by TagLib.
- **FAAD2** (GPL-2.0-or-later, Linux only): AAC decoding.
- **ALAC** (Apache License 2.0, Linux only): ALAC decoding.
- **minimp3** (CC0 1.0, Windows and Linux): MP3 decoding.
- **SQLite** (public domain): storage.
- **Catch2** (Boost Software License 1.0): tests only.

## Design decisions

- **Own fingerprint:** no suitable library under a permissive licence.
- **Decoder in separate processes:** a malformed file must not take down a long scan.
- **Indexed candidate search:** comparing every pair grows with the square of the library size.
- **SQLite rather than custom binary files:** transactions give crash recovery.
