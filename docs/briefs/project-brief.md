# Project Brief: Duplicity

## Vision

A native desktop application for finding duplicate music files and judging which copy to keep. Duplicity focuses on audio libraries and runs natively on macOS (Apple Silicon and Intel), Windows, and Linux.

## Decisions taken

- **Platforms:** macOS, Windows, and Linux.
- **Framework:** JUCE, C++20, CMake; the whole interface in a web view.
- **Matching:** modern acoustic fingerprinting, waveform alignment, and tag matching.
- **Library integration:** plain files and folders only; independent of any external media or DJ library manager.

## Scope

**In scope**
- Folder selection with comparison groups and persistent access.
- Duplicate detection by metadata tags and acoustic content (basic spectral comparison and advanced waveform alignment), with duration filtering and a persistent compressed cache.
- Live results view with grouping, automatic pre-selection of lower-quality copies, configurable automark priorities, and non-destructive file actions (Trash / Recycle Bin, move, swap).
- Signal quality analysis (clipping, silence, amplitude statistics, bit-depth step, max frequency, clicks), spectrogram and sonogram visualisations.
- Tag editor with duplicate comparison and cover-art copying.
- Built-in real-time audio player.
- Session save/restore, CSV/HTML/M3U export, and full preferences.
- All features available to every user, with no tiers.

**Out of scope**
- Online update servers, licence activation, or tiered feature gating.
- Embedded scripting engine.
- Third-party DJ library database coupling.

## Constraints

- No product limits on number of files, folders, groups or results.
- Files are never destroyed: deletion always goes to the Trash / Recycle Bin.
- Real-time audio rules apply to the player's audio callback only.
- Licences: published under the GNU Affero General Public License v3.0 (AGPL-3.0); all third-party libraries must be AGPL-3.0 compatible.

## Success criteria

- [ ] Every requirement in `../requirements/REQ-INDEX.md` passes its acceptance test.
- [ ] Duplicate detection meets REQ-PERF-002 (precision and recall) on the labelled test corpus.
- [ ] A complete scan of a large real-world music library runs reliably and produces accurate duplicate groups.
- [ ] The build passes the acceptance suite on macOS, Windows, and Linux.
