# Feature: Duplicate detection

Scores are percentages from 0 to 100. Each method has an enable switch and a threshold.

### REQ-AUD-001: Tags method
The application shall score a pair of audio files from artist, title, album and file name, insensitive to case, accents, punctuation, word order and common suffixes such as "(Original Mix)" or a leading track number.
- Design: DES-ARCH-005, DES-ARCH-011
- Test: TST-ACC-AUD-001
- [ ] "01 - Artist - Title.mp3" and "title – ARTIST (Original Mix).flac" with matching tags score at least 90.
- [ ] Two different titles by the same artist score below 70.

### REQ-AUD-002: Content comparison
The application shall score a pair from acoustic fingerprints, robust to format, bitrate, sample rate and level changes. No minimum duration.
- Design: DES-ARCH-004, DES-ARCH-005
- Test: TST-ACC-AUD-002
- [ ] A FLAC file and its 128 kbit/s MP3 score at least 90.
- [ ] A 10 s sample and its transcode are detected.

### REQ-AUD-003: Basic or advanced comparison
Preferences shall let the user choose how Content is compared. Advanced (default) measures a distance between the aligned waveforms: the energy of the difference relative to the signal, averaged second by second, D in dB. The score is `100 × (1 − 10^(D/20))`, never rounded up: −40 dB gives 99, −30 dB 97, −18 dB 87, −10 dB 68. **100 is shown only when every second differs by −60 dB or less, that is, the same sound from start to end.** Basic compares the stored spectra and never exceeds 99.
- Design: DES-ARCH-004, DES-ARCH-005, DES-ARCH-006
- Test: TST-ACC-AUD-003
- [ ] The results show a single "% content" column in both modes.
- [ ] FLAC against the WAV or ALAC of the same master: 100.
- [ ] An MP3 128 or AAC copy scores at least 95 and never 100.
- [ ] A version with a voice or an ambience layer added scores below 95.
- [ ] A copy with silence added at the start scores at least 95.

### REQ-AUD-004: Combining methods
A pair shall be reported only when every enabled method reaches its threshold.
- Design: DES-ARCH-005
- Test: TST-ACC-AUD-004
- [ ] With Tags and Content enabled, a pair passing only one threshold is not listed.
- [ ] With a single method enabled, its threshold alone decides.

### REQ-AUD-005: Duration check
When enabled with ratio r, two files shall be compared only if shorter / longer is at least r.
- Design: DES-ARCH-005
- Test: TST-ACC-AUD-005
- [ ] With r = 80%, durations of 120 min and 96 min are compared; 120 min and 95 min are not.

### REQ-AUD-007: Live results
Pairs shall appear in the results view while the scan runs.
- Design: DES-ARCH-005
- Test: TST-ACC-AUD-007
- [ ] The first pair is visible before the scan ends and the table stays usable.

### REQ-AUD-008: Cache
Fingerprints, tags and analysis values shall be cached and reused while a file's size and modification time are unchanged. Preferences shows the cache size and clears it.
- Design: DES-ARCH-009
- Test: TST-ACC-AUD-008
- [ ] A second scan of unchanged files decodes none of them.
- [ ] After "Clear cache" the next scan decodes all of them.

### REQ-AUD-010: Cache location
The cache shall be stored by default in `~/Library/Application Support/Duplicity/Cache` on macOS and `%LOCALAPPDATA%\Duplicity\Cache` on Windows. Preferences shall show the location, let the user choose another folder, and return to the default. Changing it moves the existing cache: copy, verify, switch, then remove the old files. On any failure or cancellation the old cache stays in place and in use. If the chosen folder already holds a Duplicity cache, the user chooses between using it and replacing it. If the configured folder is unreachable at launch (drive unplugged), the application says so and asks the user to reconnect it or choose another; it never creates a new cache elsewhere on its own. The location cannot be changed during a scan. Entries are stored compressed; the Caches section of Preferences has a "Compress the cache" command that stores the entries written before compression in the compressed form and gives the space back to the disk (not available during a scan).
- Design: DES-ARCH-009
- Test: TST-ACC-AUD-010
- [ ] A new installation creates the cache in the default folder.
- [ ] After a move to another drive, a rescan of unchanged files decodes none of them and the old folder holds no cache.
- [ ] A move interrupted by a full disk, an unplugged drive or a killed application leaves the old cache usable.
- [ ] Choosing a folder with an existing cache never overwrites it without confirmation.
- [ ] An entry read back from the compressed cache equals the one stored, and an entry cut short is refused.
- [ ] "Compress the cache" shrinks a cache written without compression, loses no entry, and a second run rewrites nothing.
- [ ] Launching with the cache drive unplugged shows the message and creates no file.

### REQ-AUD-009: Library-wide optimisation
Comparison shall use an index over fingerprints so that scan time grows far more slowly than the number of pairs, with a setting to force exhaustive comparison.
- Design: DES-ARCH-005
- Test: TST-ACC-AUD-009
- [ ] Indexed and exhaustive scans of the test corpus report the same pairs.

### REQ-DEC-001: Audio formats
The application shall decode FLAC, Ogg Vorbis, Opus, Monkey's Audio, WavPack, Musepack, TTA, MP3, AAC, ALAC, WAV, AIFF and WMA on both platforms.
- Design: DES-ARCH-003
- Test: TST-ACC-DEC-001
- [ ] One file of each format decodes with the correct duration on both platforms.

### REQ-DEC-002: Decoder settings
The user shall enable, reorder and edit the extensions of the available decoders, and restore defaults. "*" accepts every file.
- Design: DES-ARCH-003
- Test: TST-ACC-DEC-002
- [ ] Disabling every decoder for an extension excludes those files; Defaults brings them back.

### REQ-DEC-003: Decoder isolation
Decoding shall run in separate processes. A crash or hang on one file shall be logged, the file reported as failed, and the scan shall continue.
- Design: DES-ARCH-003
- Test: TST-ACC-DEC-003
- [ ] Killing or freezing a decoder process mid-scan loses only the current file.
