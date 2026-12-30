# Feature: Results, file actions and automark

### REQ-RES-001: Audio results table
The audio results shall offer these columns: File, Pairs, Folder, Filename, % content, % tags, Duration, Size, Date, Bitrate, Artist, Title, Album, Genre, BPM, Key, Energy, Rating, Format, Group, Sample rate, Channels, Clipping, Mean(abs.), Max(abs.), Step, Max Freq., Silence, Clicks, Spectrogram, Waveform.
- Design: DES-ARCH-001
- Test: TST-ACC-RES-001
- [ ] All 31 columns can be displayed; Genre, BPM and Rating are shown by default, Key and Energy are available; scores are bars; Spectrogram and Waveform are miniature graphs (the waveform shows, for 96 equal parts of the track, the peak level (semi-transparent) behind the RMS level (opaque), both relative to the highest peak over a 40 dB range).

### REQ-RES-002: Table layout
Columns shall be shown, hidden, resized, reordered and sorted; layout and sort persist. This applies to both tables.
- Design: DES-ARCH-001, DES-ARCH-009
- Test: TST-ACC-RES-002
- [ ] A changed layout and sort order are identical after relaunch.

### REQ-RES-003: Grouping
Results shall be grouped around a base file shown in bold; each other member is a duplicate of the base, and groups can be collapsed and expanded. In flat mode every file is its own entry with all its duplicates listed under it.
- Design: DES-ARCH-005
- Test: TST-ACC-RES-003
- [ ] With A–B and B–C but not A–C, no group presents C as a duplicate of A.
- [ ] Switching flat mode changes the presentation without rescanning.

### REQ-RES-004: Selection and marking
Rows shall support multiple selection, Mark/Unmark (Space), Unmark all and Invert marked; the Duplicates view also has "Mark all lower quality" (every copy whose quality is strictly lower than the best of its group, for a recording confirmed at 95 % content: a lossy copy when a lossless one exists, the lower bitrate between lossy ones, a lower sample rate or bit depth; identical copies of one format are never marked by it) and "Mark all newer files" (in every group, every file modified after the oldest one, so the oldest is never marked); marked rows are coloured. Counters show pairs, items and total size.
- Design: DES-ARCH-001
- Test: TST-ACC-RES-004
- [ ] Counters match the table after marking, deleting and clearing.
- [ ] "Mark all lower quality" marks the MP3 of a group that holds a FLAC, whatever the pre-selection setting, and marks no FLAC, WAV or AIFF of a group of equal-quality copies.
- [ ] "Mark all newer files" never marks every file of a group; "Unmark all" clears every mark.

### REQ-RES-005: Open and reveal
Return and double-click shall play or open the file; B shows it in Finder / Explorer.
- Design: DES-ARCH-001, DES-ARCH-012
- Test: TST-ACC-RES-005
- [ ] Each shortcut and its menu item act on the selected file.

### REQ-RES-006: Row tools
From a row the user shall open the tag editor (E), spectrogram (S), sonogram (D), and analyse the selection (Z), the marked files, or all.
- Design: DES-ARCH-008, DES-ARCH-011
- Test: TST-ACC-RES-006
- [ ] Analysis values appear in the results columns after "Analyse all".

### REQ-RES-007: Ignore
Ignore (I) and Ignore marked shall exclude pairs or files from results and future scans. Preferences shows the number of entries and clears them.
- Design: DES-ARCH-009
- Test: TST-ACC-RES-007
- [ ] An ignored pair is absent from the next scan and returns after "Clear ignores list".

### REQ-RES-008: Move
Move (M) and Move marked shall move files to a chosen folder, or always to a preset folder when that option is on. Existing files are never overwritten.
- Design: DES-ARCH-010
- Test: TST-ACC-RES-008
- [ ] A name collision keeps both files.
- [ ] A move across drives verifies the copy before removing the source.

### REQ-RES-009: Delete
Delete (Backspace) and Delete marked shall send files to the Trash / Recycle Bin, with a confirmation that can be switched off. If a drive has no trash, nothing is deleted and the user is told why.
- Design: DES-ARCH-010
- Test: TST-ACC-RES-009
- [ ] A deleted file can be restored from the Trash.
- [ ] No code path deletes a user file permanently.

### REQ-RES-010: Swap files
Swap shall exchange the locations of the two files of a pair, completely or not at all.
- Design: DES-ARCH-010
- Test: TST-ACC-RES-010
- [ ] A failure injected at each step leaves both files at their original paths.

### REQ-RES-011: Clear results
Clear shall empty the current results list without touching files.
- Design: DES-ARCH-001
- Test: TST-ACC-RES-011
- [ ] The table is empty and all files are intact.

### REQ-MARK-001: Audio automark
Automark shall mark the worse file of every pair that meets all enabled thresholds (Tags, Content). It never deletes or moves.
- Design: DES-ARCH-005
- Test: TST-ACC-MARK-001
- [ ] A pair meeting only one of two enabled thresholds is left unmarked.
- [ ] No file on disk changes.

### REQ-MARK-002: Audio priorities
The worse file shall be decided by a reorderable list: Bitrate, Size, Date, Tag completeness, File format, Group, Folder, Duration; a tie passes to the next criterion. Folder order and format order are edited on their own tabs. Defaults restores all.
- Design: DES-ARCH-005
- Test: TST-ACC-MARK-002
- [ ] For each criterion, a pair differing only in it has the expected file marked.
- [ ] A pair equal on every criterion has neither file marked.

### REQ-MARK-004: Pre-selection of lower-quality copies
When results appear, the application shall mark for deletion, without any user action, every lower-quality copy in each group:
- a lossy file (MP3, AAC in M4A, Ogg, Opus, WMA) is marked when a lossless one (FLAC, WAV, AIFF, ALAC) exists; the codec decides, not the extension;
- between lossy files, only the one with the highest bitrate is kept;
- lossless files of different formats and equal resolution (for example FLAC and WAV) are all kept; between lossless files, a lower sample rate or bit depth is marked;
- of several identical copies in the same format, only one is kept;
- only files whose content score confirms the same recording (at least 95%) are marked, and at least one file of a group is always left unmarked.

Marking never deletes anything. A preference, on by default, switches this off.
- Design: DES-ARCH-005
- Test: TST-ACC-MARK-004
- [ ] FLAC + MP3: the MP3 is marked. FLAC + AAC M4A: the M4A is marked.
- [ ] FLAC + WAV: nothing is marked. FLAC + WAV + MP3: only the MP3 is marked.
- [ ] MP3 320 + MP3 128: the 128 is marked.
- [ ] A file scoring below 95% against the base is never marked.
