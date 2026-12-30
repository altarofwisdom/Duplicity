# Phase 3: Implementation

## Entry criteria
- [ ] Phase 2 exit criteria met

## Status

A macOS build runs with: folders, groups and folder drop; scanning with pause and cache; Tags and Content (basic and advanced); results with grouping, pre-selection, mark, ignore, move, delete, swap; automark; tag editor; player; analysis view, spectrogram, sonogram; save, open, export; preferences and cache relocation.

Remaining:
- GPU acceleration (DES-ARCH-006, REQ-PREF-003).
- Decoder settings tab (REQ-DEC-002).
- Monkey's Audio, Musepack and TTA decoding (REQ-DEC-001).
- Windows build and continuous integration (REQ-PLAT-001).
- Detection quality measured on a large labelled corpus and on real-world music libraries (REQ-PERF-001–003).

## Increments

Each ends with a runnable application on macOS and Windows and its unit tests passing.

- [ ] **M1 Foundations:** CMake and JUCE project, CI on both platforms, decoder worker, database, folders view. REQ-LIB-001, 005, 010–012, REQ-DEC-001–003, REQ-PLAT-001, REQ-SAFE-001.
- [ ] **M2 First useful release:** scan control and progress, cache, Tags and Content methods, duration check, audio results table, ignore, move, delete, player. REQ-LIB-002, 003, REQ-AUD-001, 002, 004, 005, 007–010, REQ-RES-001–009, 011, REQ-MARK-004, REQ-PLAY-001, REQ-RT-001, REQ-PREF-002, 005, 006.
- [ ] **M3 Advanced comparison:** alignment scoring on CPU, then Metal and Direct3D 12, swap. REQ-AUD-003, REQ-PREF-003, REQ-RES-010.
- [ ] **M4 Quality analysis:** measurements, analysis view, spectrogram, sonogram. REQ-LIB-013, REQ-ANA-001, 002, 004, 005, REQ-VIS-001–003.
- [ ] **M5 Cleaning tools:** automark, tag editor. REQ-MARK-001, 002, REQ-TAG-001–004.
- [ ] **M6 Completion:** save/open, restore, export, all preferences, help. REQ-SAVE-001–003, REQ-PREF-001, 004, REQ-LIB-004.

## Exit criteria
- [ ] All increments complete
- [ ] Builds without warnings on both platforms
- [ ] Unit tests pass
