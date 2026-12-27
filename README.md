# MacroWorks

**A lightweight, offline macro recorder for Windows.**

MacroWorks records mouse and keyboard activity and plays it back with the original timing. It is a portable Windows 10/11 x64 app: extract the ZIP, double-click `MacroWorks.exe`, and start recording. There is no installer, no account, and no extra runtime to install. The executable depends only on built-in Windows system libraries.

Made by [pixelat3](https://github.com/pixelat3).

## Features

- Compact Direct2D interface with a custom top bar, Light and Dark themes, and outline-only button feedback.
- Low-level mouse and keyboard recording (`WH_MOUSE_LL` and `WH_KEYBOARD_LL`) with `QueryPerformanceCounter` microsecond timestamps.
- Playback that preserves event order and delays, with a configurable repeat count (default 10) and infinite playback.
- **Precision Mode** for higher-resolution playback timing. A pink **Precision** label appears in the main-window footer while it is on.
- Dedicated `.mwr` recording format with a CRC32 checksum and optional lossless Zstandard compression.
- Global, customizable Record and Play hotkeys (defaults **F8** and **F9**) that work even when MacroWorks is minimized.
- Behavior options: **Always on Top**, **Record Mouse Movement**, and **Minimize on Playback**.
- Settings and a log saved in a Desktop `MacroWorks` data folder, remembered even if `MacroWorks.exe` is moved.

## Getting Started

1. Download the latest `MacroWorks-Portable.zip` from [Releases](https://github.com/pixelat3/macroworks/releases).
2. Extract the ZIP.
3. Open the extracted folder.
4. Double-click `MacroWorks.exe`.

No installer, command line, Python, Node.js, or manual dependency install is required.

## Controls

| Control | What it does |
| --- | --- |
| **Record** | Starts recording. Click it again, or press the recording hotkey, to stop. |
| **Play** | Plays the current recording. Click it again, or press the playback hotkey, to stop. |
| **Import** | Opens a file dialog and loads a `.mwr` recording. |
| **Export** | Saves the current recording as a `.mwr` file. Compression is used when **Lossless Compression** is on. |
| **Options** | Opens the Options window. Click it again to close Options. |

### Shortcuts

| Shortcut | Action |
| --- | --- |
| **F8** | Start or stop recording (default) |
| **F9** | Start or stop playback (default) |
| **Ctrl+O** | Import a recording |
| **Ctrl+S** or **Ctrl+E** | Export a recording |

Clicks inside the MacroWorks windows, and the Record/Play hotkeys themselves, are not recorded. Holding a key records one press and one release, not repeated presses.

If playback is stopped partway through, any keys or mouse buttons it was holding down are released.

## Options

| Setting | Default | Description |
| --- | --- | --- |
| Recording Hotkey | F8 | Starts or stops recording. |
| Playback Hotkey | F9 | Starts or stops playback. |
| Playback Amount | 10 | How many times to play the recording (1–99999). Disabled while Infinite Playback is on. |
| Infinite Playback | OFF | Repeats playback until you stop it. |
| Always on Top | OFF | Keeps the main window and the Options window above other windows. |
| Record Mouse Movement | ON | When off, mouse movement is skipped, but clicks, scrolling, and keyboard input are still recorded. |
| Minimize on Playback | OFF | Minimizes MacroWorks when playback starts and restores it when playback finishes or is stopped. |
| Precision Mode | OFF | Uses high-resolution timing during playback. |
| Lossless Compression | OFF | Compresses exported `.mwr` files with Zstandard without changing recorded events. |
| Dark Theme | OFF | Switches the interface between light and dark. |

Hover the **i** icon beside an option to see what it does.

## Data folder

The first time MacroWorks starts, it creates `MacroWorks` on your Desktop and stores `settings.ini` and `macroworks.log` there.

The active folder is remembered in `%LOCALAPPDATA%\MacroWorks\data_dir.txt`, so moving `MacroWorks.exe` does not lose your settings. If the saved folder was deleted, MacroWorks recreates it. If that drive is unavailable, it falls back to `Desktop\MacroWorks`. If an older `settings.ini` is still sitting next to `MacroWorks.exe`, MacroWorks copies it into the data folder on first launch.

Options has a **Data Folder** card at the bottom, above the version button. **Change...** opens a folder picker. The current path is shown when you hover **Change...**. Choosing a new folder copies `settings.ini` and `macroworks.log` there and uses it immediately.

Settings are written as soon as an option changes, when the Playback Amount box is edited or loses focus, and again when MacroWorks exits.

The version button at the bottom of Options opens the matching GitHub release on the [Releases](https://github.com/pixelat3/macroworks/releases) page.

## File format (`.mwr`)

Each file starts with a 32-byte header:

- Magic `MWR1`
- Format version
- Flags (bit 0 means the payload is Zstandard-compressed)
- Event count
- Uncompressed payload size
- CRC32 of the uncompressed payload

Each event is 24 bytes and stores a microsecond timestamp, event type, keyboard virtual-key and scan code, extended-key flag, and mouse coordinates or wheel delta. Damaged, truncated, or unsupported files are rejected instead of being played.

## Architecture

| File | Role |
| --- | --- |
| `src/main.cpp` | Application startup, Direct2D and DirectWrite factories |
| `src/main_window.*` | Main window, buttons, footer, global hotkeys |
| `src/options_window.*` | Options window, toggles, hotkey capture, version link |
| `src/chrome.h` | Custom title bar, dragging, window sizing |
| `src/theme.h` | Light and Dark palettes |
| `src/recorder.*` | Low-level input hooks and timestamps |
| `src/player.*` | Playback thread, repeats, Precision Mode, held-input release |
| `src/macro_format.*` | `.mwr` serialization, CRC32, Zstandard |
| `src/macro_io.*` | File dialogs and file read/write |
| `src/settings.*` | `settings.ini` parsing and defaults |
| `src/data_folder.*` | Desktop data folder and saved folder pointer |
| `src/logger.*` | Timestamped `macroworks.log` |
| `src/version.h` | App version and release URL |
| `resources/` | Application icon, manifest, and version resource |
| `tests/test_suite.cpp` | Native unit tests for format, settings, and data-folder helpers |
| `third_party/zstd/` | Vendored Zstandard library |

## Building from source

Zstandard is vendored in `third_party/zstd`, so a system Zstandard install is not required.

### Cross-compile on Linux (MinGW-w64)

```bash
cmake -S . -B build-win64 -G Ninja \
      -DCMAKE_TOOLCHAIN_FILE=toolchain-mingw.cmake \
      -DCMAKE_BUILD_TYPE=Release
cmake --build build-win64
```

The result is `build-win64/MacroWorks.exe`.

### Native Windows (Visual Studio 2022)

```bat
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

## Unit tests

The format, settings, and data-folder tests run natively and do not need Windows. They require a C++17 compiler.

```bash
g++ -std=c++17 -O2 -Wall -Wextra -Isrc -Ithird_party/zstd/lib -Ithird_party/zstd/lib/common \
    tests/test_suite.cpp src/macro_format.cpp src/settings.cpp src/data_folder.cpp \
    third_party/zstd/lib/common/*.c third_party/zstd/lib/compress/*.c third_party/zstd/lib/decompress/*.c \
    -DZSTD_DISABLE_ASM=1 -o test_suite && ./test_suite
```

## System Requirements

| Requirement | Specification |
| --- | --- |
| Operating System | Windows 10 / Windows 11 |
| Architecture | x64 |
| Internet Connection | Not required |
| Installation | Portable; no installer |
| Administrator Access | Not required for standard desktop use |

## Contributing

Suggestions, bug reports, and contributions are welcome. If you find an issue or have an idea for improving MacroWorks, open a [GitHub Issue](https://github.com/pixelat3/macroworks/issues).

## License

MIT License. See [LICENSE](LICENSE).

---

**MacroWorks**

Made by **pixelat3**
