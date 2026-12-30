# Feature: Persistence, export and preferences

### REQ-SAVE-001: Results files
File > Open, Save and Save As shall store and restore results, including marks, in a versioned Duplicity file.
- Design: DES-ARCH-009
- Test: TST-ACC-SAVE-001
- [ ] Save then Open restores an identical table.

### REQ-SAVE-002: Automatic restore
Results and scan progress shall be saved continuously and restored at launch, including after a crash.
- Design: DES-ARCH-009
- Test: TST-ACC-SAVE-002
- [ ] Killing the application mid-scan and relaunching allows the scan to resume.

### REQ-SAVE-003: Export
Results shall export to CSV, HTML and M3U (UTF-8).
- Design: DES-ARCH-009
- Test: TST-ACC-SAVE-003
- [ ] Names containing commas, quotes, `<`, `&` and non-Latin characters survive all three formats.

### REQ-PREF-001: General preferences
Preferences shall hold the comparison methods with their thresholds, the basic or advanced comparison choice, duration check, exhaustive comparison, caches, flat mode, deletion confirmation, move folder and player choice, with Restore defaults per tab.
Defaults: Tags and Content on at 75%; Content comparison Advanced; duration check on at 70%; exhaustive comparison off; deletion confirmation on; preset move folder off; thread limit off; flat mode off; built-in player on. Thresholds of the new methods are recalibrated on the test corpus in phase 2 and these values updated.
- Design: DES-ARCH-001, DES-ARCH-009
- Test: TST-ACC-PREF-001
- [ ] Every setting persists and has the documented default after Restore defaults.

### REQ-PREF-002: Worker threads
The user may limit the number of work threads.
- Design: DES-ARCH-002
- Test: TST-ACC-PREF-002
- [ ] With the limit at 2, no more than 2 files are processed at once.

### REQ-PREF-003: GPU acceleration
The user shall enable GPU acceleration of the advanced comparison, choose the device and run a benchmark comparing CPU and GPU time.
- Design: DES-ARCH-006
- Test: TST-ACC-PREF-003
- [ ] CPU and GPU scores differ by less than 0.5 points on the test corpus, with Metal and with Direct3D 12.

### REQ-PREF-004: Dark and light theme
An icon button in the toolbar shall switch between a dark theme (default) and a light theme: a sun is shown in the dark theme, a moon in the light theme. The choice persists and also applies to the title bar and system dialogs.
- Design: DES-ARCH-001, DES-ARCH-009
- Test: TST-ACC-PREF-004
- [ ] Each click switches the theme and the icon.
- [ ] The chosen theme is restored after relaunch.

### REQ-PREF-005: Simultaneous reads per drive
The user may limit how many files are read at the same time on one drive (Preferences, Miscellaneous, Performance). The limit is off by default and its value is chosen by the user; nothing limits reads unless the user turns it on.
- Design: DES-ARCH-002
- Test: TST-ACC-PREF-005
- [ ] With the limit at 1 and 6 work threads, a scan on one drive reads one file at a time and still processes every file.
- [ ] The checkbox and the number persist and return to off and 2 after Restore defaults.

### REQ-PREF-006: Scanned folder no longer reachable
A scan shall stop when a scanned folder is no longer reachable (drive ejected or disconnected); there is no setting for it, since the remaining files cannot be read. The list of failed files names the folder and says "The folder is no longer reachable. The scan was stopped."; no worker is started for the remaining files.
- Design: DES-ARCH-002
- Test: TST-ACC-PREF-006
- [ ] A scan whose folder has vanished ends and reports the folder.
