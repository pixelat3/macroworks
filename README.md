# MacroWorks

**A lightweight, offline macro recorder for Windows.**

MacroWorks records mouse and keyboard activity and plays it back with the original timing. It is a portable Windows 10/11 x64 app: extract the ZIP, double-click `MacroWorks.exe`, and start recording. There is no installer, no account, and no extra runtime to install.

Made by [pixelat3](https://github.com/pixelat3).

## Features

- Compact custom-drawn interface with Light and Dark themes.
- Low-level mouse and keyboard recording with high-resolution timestamps.
- Playback that preserves event order and delays, with a configurable repeat count and infinite playback.
- **Precision Mode** for higher-resolution playback timing. A pink **Precision** label appears in the footer while it is on.
- Dedicated `.mwr` recording format with an integrity checksum and optional lossless Zstandard compression.
- Global Record and Play hotkeys (defaults **F8** and **F9**) that can be changed in Settings.
- Settings saved in `settings.ini` next to `MacroWorks.exe`.

## Getting Started

1. Download the latest `MacroWorks-Portable.zip` from [Releases](https://github.com/pixelat3/macroworks/releases).
2. Extract the ZIP.
3. Open the extracted folder.
4. Double-click `MacroWorks.exe`.

No installer, command line, Python, Node.js, or manual dependency install is required. `MacroWorks.exe` uses only built-in Windows system libraries.

## Controls

| Control | What it does |
| --- | --- |
| **Record** | Starts recording. Click it again, or press the recording hotkey, to stop. |
| **Play** | Plays the current recording. Click it again, or press the playback hotkey, to stop. |
| **Save** | Saves the current recording as an uncompressed `.mwr` file. |
| **Export** | Saves the current recording as a `.mwr` file. Compression is used when **Lossless Compression** is on. |
| **Settings** | Opens the Settings window. If Settings is already open, clicking it again brings that window to the front. |

Load a saved macro with **Ctrl+O**.

### Shortcuts

| Shortcut | Action |
| --- | --- |
| **F8** | Start or stop recording (default) |
| **F9** | Start or stop playback (default) |
| **Ctrl+O** | Open a `.mwr` recording |
| **Ctrl+S** | Save a recording |
| **Ctrl+E** | Export a recording |

Clicks inside the MacroWorks window are not recorded, so you can stop a recording by clicking **Record**. The Record and Play hotkeys themselves are not recorded either. Holding a key records one press and one release, not repeated presses.

If playback is stopped partway through, any keys or mouse buttons it was holding down are released.

Mouse position is replayed for desktop apps. Some games read raw mouse input and may not respond to replayed movement.

## Settings

| Setting | Default | Description |
| --- | --- | --- |
| Recording Hotkey | F8 | Starts or stops recording. Choose any key from F1 to F12. |
| Playback Hotkey | F9 | Starts or stops playback. Choose any key from F1 to F12. |
| Playback Amount | 1 | How many times to play the recording (1–99999). Unused while Infinite Playback is on. |
| Infinite Playback | OFF | Repeats playback until you stop it. |
| Precision Mode | OFF | Uses high-resolution timing during playback. |
| Lossless Compression | OFF | Compresses exported `.mwr` files with Zstandard without changing recorded events. |
| Dark Theme | OFF | Switches the interface between light and dark. |

Settings are written to `settings.ini` in the same folder as `MacroWorks.exe`.

## File format (`.mwr`)

Each `.mwr` file starts with a header that identifies it as a MacroWorks macro (`MWRK`), followed by the recorded events. The header stores the format version, compression flag, event count, payload sizes, and an integrity checksum.

When **Lossless Compression** is on, **Export** writes a Zstandard-compressed payload. **Save** always writes an uncompressed file. Damaged, truncated, or unsupported files are rejected instead of being played.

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

MIT License.

---

**MacroWorks**

Made by **pixelat3** ❤️
