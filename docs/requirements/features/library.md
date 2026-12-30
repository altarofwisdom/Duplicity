# Feature: Application shell, folders and scanning

### REQ-LIB-001: Views and navigation
The application shall provide the views Folders, Duplicates and Audio Analysis, switchable from a toolbar and a View menu.
- Design: DES-ARCH-001
- Test: TST-ACC-LIB-001
- [ ] Each of the three views opens from the toolbar and from the menu.

### REQ-LIB-002: Scan control
The user shall start, pause, resume and stop a scan. Start on the Audio Analysis tab analyses the files; on the Folders and Duplicates tabs it finds duplicates. There is no separate mode menu.
- Design: DES-ARCH-001, DES-ARCH-002
- Test: TST-ACC-LIB-002
- [ ] Pause stops all workers within 2 s; resume continues without redoing finished files.
- [ ] Stop keeps the results found so far.

### REQ-LIB-003: Progress
The application shall show files done, files total, estimated time remaining, and progress on the Dock icon / taskbar button.
- Design: DES-ARCH-001
- Test: TST-ACC-LIB-003
- [ ] All four indicators update at least once per second during a scan.
- [ ] While the Audio Analysis list grows, the interface receives only the rows added since its last request, so the window stays responsive with tens of thousands of files.

### REQ-LIB-004: Help
The Help menu and a help button in each dialog shall open the bundled Duplicity help at the matching page.
- Design: DES-ARCH-001
- Test: TST-ACC-LIB-004
- [ ] Every help button opens an existing page with the network disconnected.

### REQ-LIB-005: Log
The application shall write a daily log file recording scans, errors and every move, delete, rename and swap.
- Design: DES-ARCH-009
- Test: TST-ACC-LIB-005
- [ ] After a move and a delete, both appear in the log with source and destination.

### REQ-LIB-010: Folder selection
The user shall add folders by button, menu and drag and drop, remove one, and clear all. An empty list shows a hint. The list persists between launches.
- Design: DES-ARCH-001, DES-ARCH-009
- Test: TST-ACC-LIB-010
- [ ] Folders added by each of the three methods are present after relaunch.
- [ ] On macOS, access to removable drives persists after relaunch.

### REQ-LIB-011: Folder content
Selecting a folder shall list its files with name, modification date and size; double-click opens a file.
- Design: DES-ARCH-001
- Test: TST-ACC-LIB-011
- [ ] The list matches the folder content on disk.

### REQ-LIB-012: Folder groups
The user shall assign each folder or file to group None or a numbered group. Files in the same numbered group are never compared with each other. Groups are not limited to four.
- Design: DES-ARCH-002, DES-ARCH-005
- Test: TST-ACC-LIB-012
- [ ] Two identical files in group #1 produce no pair; moving one to #2 produces the pair.
- [ ] Two identical files in group None produce a pair.

### REQ-LIB-013: Analyse from the Folders view
The context menu of folders and files shall start audio analysis of the selection.
- Design: DES-ARCH-008
- Test: TST-ACC-LIB-013
- [ ] The selected files, and only those, appear in the Audio Analysis view.
