# Feature: Audio analysis, visualisation, tag editor, player

### REQ-ANA-001: Analysis table
The Audio Analysis view shall offer the columns File, Folder, Filename, Artist, Title, Album, Genre, BPM, Key, Energy, Rating, Format, Sample rate, Size, Date, Bitrate, Channels, Duration, Clipping, Silence, Mean(abs.), Step, Max(abs.), Max Freq., Clicks, Spectrogram, Waveform.
- Design: DES-ARCH-001, DES-ARCH-008
- Test: TST-ACC-ANA-001
- [ ] All 21 columns are filled for a decodable file.

### REQ-ANA-002: Signal measurements
Analysis shall decode the whole file and measure: clipped events; silent blocks at start and end; mean absolute amplitude; peak absolute amplitude; smallest amplitude step; highest frequency present; clicks.
- Design: DES-ARCH-008
- Test: TST-ACC-ANA-002
- [ ] Generated signals with known clipping count, silence, mean, peak, bit depth, low-pass frequency and inserted clicks are measured within the tolerances of the test strategy.

### REQ-ANA-004: Warning highlights
Values shall be shown red and bold when: sample rate ≤ 22 050 Hz, bitrate ≤ 64 kbit/s, mono, clipping ≥ 100, mean ≥ 0.1, step ≥ 0.00004, peak ≤ 0.25, highest frequency ≤ 12 000 Hz.
- Design: DES-ARCH-001
- Test: TST-ACC-ANA-004
- [ ] Each rule highlights at the boundary value and not just past it on the good side.

### REQ-ANA-005: Analysis actions
The view shall provide Play, Show in Finder, Spectrogram, Sonogram, Clear, Mark/Unmark, Unmark all, Invert, Ignore, Ignore marked, Move, Move marked, Delete, Delete marked, with the same rules as the results views.
- Design: DES-ARCH-001, DES-ARCH-010
- Test: TST-ACC-ANA-005
- [ ] Each of the 14 actions works.

### REQ-VIS-001: Spectrogram
A window shall plot maximum and average level per frequency, 0 to −150 dB, for each channel.
- Design: DES-ARCH-008
- Test: TST-ACC-VIS-001
- [ ] A 1 kHz full-scale sine peaks at 1 kHz and 0 dB within 1 dB.

### REQ-VIS-002: Sonogram
A window shall show a scrollable time–frequency plot for each channel.
- Design: DES-ARCH-008
- Test: TST-ACC-VIS-002
- [ ] A linear sweep appears as a straight line on the linear axis.

### REQ-VIS-003: Display settings
Both windows shall offer FFT size, overlap, Rebuild, and linear or logarithmic frequency axis, remembered between launches.
- Design: DES-ARCH-008, DES-ARCH-009
- Test: TST-ACC-VIS-003
- [ ] Settings are restored after relaunch.

### REQ-TAG-001: Edit tags
The editor shall change file name, title, artist, album, year, track, genre and comment, and apply them. A failed write leaves the file unchanged and shows the reason.
- Design: DES-ARCH-011
- Test: TST-ACC-TAG-001
- [ ] Round trip on every format of REQ-DEC-001 that carries tags; audio samples are bit-identical afterwards.

### REQ-TAG-002: Copy from duplicates
The editor shall list the file's duplicates (file name, duration, bitrate, size, folder), the edited file in bold, copy a single value by clicking it, and offer Copy Tags (including embedded pictures) and Copy All (tags and file name).
- Design: DES-ARCH-011
- Test: TST-ACC-TAG-002
- [ ] Copy Tags carries cover art; Copy All also copies the name.

### REQ-TAG-003: Actions in the editor
The duplicate list shall offer Show in Finder, Ignore and Delete.
- Design: DES-ARCH-010, DES-ARCH-011
- Test: TST-ACC-TAG-003
- [ ] A deleted file leaves both the editor list and the results.

### REQ-TAG-004: Genre, BPM, rating, key and energy
The results and analysis tables shall show the genre, BPM, rating (stars, 0 to 5), musical key and energy level written in the files, for every format that carries tags. Values are read as written: genre as text, BPM as a number, key as in the file. The rating is read from RATING (stars, asterisks "****" or a 0–255 value), then FMPS_RATING (0–1, or 0–5), then the ID3 popularimeter. The key comes from INITIALKEY, otherwise from KEY unless that holds an encoded block. The columns are sortable, can be hidden and resized. Cache entries written before these fields existed get their tags read again without decoding the audio.
- Design: DES-ARCH-001, DES-ARCH-011
- Test: TST-ACC-TAG-004
- [ ] Genre, BPM and Rating are shown by default; Key and Energy are available.
- [ ] A FLAC with RATING=3 and FMPS_RATING=1.0 shows 3 stars; an MP3 with RATING=**** shows 4 stars; FMPS_RATING 0.8 and 4.0 both show 4 stars.
- [ ] A scan of files already in the cache does not decode them again.

### REQ-PLAY-001: Player
A built-in player shall offer play/pause, seek, volume (remembered), elapsed and total time and file information. A preference selects it or the system's default application.
- Design: DES-ARCH-012
- Test: TST-ACC-PLAY-001
- [ ] Every format of REQ-DEC-001 plays; the preference switches to the external application.
