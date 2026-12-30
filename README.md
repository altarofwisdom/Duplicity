# Duplicity

Finds duplicate music files and pre-selects lower-quality copies for review. Cross-platform JUCE desktop application with a web interface.

![Duplicity — Duplicates view](docs/screenshots/duplicates.png)

Groups matching tracks around a base file, displays acoustic content and tag similarity scores alongside bitrate, format, genre, BPM, rating, miniature spectrogram and peak/RMS waveform, and automatically pre-selects lower-quality copies (deletion always goes to the Trash / Recycle Bin).

## Screenshots

### Audio Analysis
Measures signal quality across the library — clipping, silence, mean and peak amplitude, minimum amplitude step, highest frequency and clicks — highlighting poor-quality indicators in red.

![Audio Analysis view](docs/screenshots/analysis.png)

### Folders & Groups
Manage scanned folders and assign comparison groups so files in the same numbered group are never compared against each other.

![Folders view](docs/screenshots/folders.png)

### Tag Editor
Compare metadata across duplicates side by side and click any value to copy it, or copy all tags (including embedded cover art) in one click.

![Tag Editor dialog](docs/screenshots/tag-editor.png)

### Sonogram & Spectrogram
Inspect per-channel time–frequency sonograms and maximum/average spectrograms with configurable FFT size, overlap and linear/logarithmic frequency scales.

![Sonogram analysis window](docs/screenshots/sonogram.png)

### Preferences & Light Theme
Configure matching methods, thresholds, basic/advanced comparison, persistent compressed cache location, per-drive read limits, and switch between dark and light themes.

![Preferences in light theme](docs/screenshots/preferences-light.png)

## Build (macOS)

```bash
git submodule update --init --recursive
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target Duplicity -j 10
open build/Duplicity_artefacts/Release/Duplicity.app
```

## Windows

Built by `.github/workflows/build.yml` and packaged with Inno Setup (`installer/windows/Duplicity.iss`).

## Linux

Built by `.github/workflows/build.yml` and packaged as a `.deb` (`installer/linux/make-deb.sh`).

## Test

The end-to-end tests create audio files with the `ffmpeg` command (a test tool, never linked; `DUPLICITY_FFMPEG` overrides its path).

```bash
cmake --build build --target duplicity-tests -j 10
build/duplicity-tests_artefacts/Release/duplicity-tests
```

## Documentation

`docs/` holds the requirements, architecture, test strategy and phase plan.

## License

Copyright (C) 2026 Altar of Wisdom.

Duplicity is licensed under the [GNU Affero General Public License v3.0](LICENSE), version 3 only (`AGPL-3.0-only`). Third-party software notices are listed in [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md).
