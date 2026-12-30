# Feature: Non-functional requirements

Reference machine for timing: Apple M4 Pro, library on an internal SSD.

### REQ-PERF-001: Scan speed
On the reference machine a first scan with Tags and basic Content comparison shall process at least 20 five-minute FLAC files per second; a cached rescan of 10 000 files shall finish within 60 s.
- Design: DES-ARCH-002, DES-ARCH-004, DES-ARCH-005
- Test: TST-ACC-PERF-001
- [ ] Both timings met.

### REQ-PERF-002: Detection quality
At default thresholds, on the labelled corpus of the test strategy: precision at least 99%, recall at least 98% for transcodes and level changes, recall at least 90% for trims and edits.
- Design: DES-ARCH-004, DES-ARCH-005
- Test: TST-ACC-PERF-002
- [ ] All three figures met.

### REQ-PERF-003: Responsiveness
During a scan the interface shall respond within 100 ms, with 100 000 rows in a table.
- Design: DES-ARCH-001
- Test: TST-ACC-PERF-003
- [ ] No message-thread stall above 100 ms in an instrumented run.

### REQ-RT-001: Player audio thread
The player's audio callback shall not allocate, lock, or perform file or network access, at buffers of 64 to 2048 samples and rates of 44.1 to 192 kHz. Decoding runs on a read-ahead thread.
- Design: DES-ARCH-012
- Test: TST-ACC-RT-001
- [ ] An instrumented run reports no allocation or lock in the callback and no underrun during a scan.

### REQ-PLAT-001: Platforms
The application shall run natively on macOS 13 or later (arm64 and x86_64) and on Windows 10 22H2 or later (x64).
- Design: DES-ARCH-001
- Test: TST-ACC-PLAT-001
- [ ] The acceptance suite passes on both systems.

### REQ-SAFE-001: File safety
The application shall change a user file only on an explicit action (move, delete, swap, rename, tag edit). Scanning opens files read-only.
- Design: DES-ARCH-010, DES-ARCH-003
- Test: TST-ACC-SAFE-001
- [ ] Checksums of the test corpus are unchanged after a full scan and analysis.
