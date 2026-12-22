# LinMerge

Native Linux C++20 / Qt6 file, folder, image, hex, and table comparison and merge tool inspired by WinMerge.

## Features

- **2-Way & 3-Way File Diff:** `FileDiffWidget` and `ThreeWayDiffWidget` backed by `DiffEngine`.
- **2-Way & 3-Way Directory Compare:** `DirDiffWidget` and `ThreeWayDirDiffWidget` backed by `DirCompareEngine`.
- **Image, Hex & Table Diffs:** `ImageDiffWidget`, `HexDiffWidget`, and `TableDiffWidget`.
- **Color Schemes:** `ColorScheme` support with bundled themes in `resources/ColorSchemes/` (`Default`, `Dracula`, `Midnight`, `Modern`, `Monokai`, `One Dark`, `Solarized Dark`, `Solarized Light`, `Twilight`, `VS Dark`).
- **Native Qt6 UI:** Light/Dark styling with `MainWindow` and `PaneHeaderBar`.

## Requirements

- CMake `>= 3.20`
- C++20 compiler (`g++` or `clang++`)
- Ninja (optional, recommended)
- Qt6 (`Widgets`, `Concurrent`, `Test`)

## Build & Test

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"
ctest --test-dir build --output-on-failure
```

## Install

```bash
cmake --install build --prefix ~/.local
```
