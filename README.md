# filetoggler

A file toggler for quickly enabling/disabling files by moving them to a disabled directory, split into:

- **`filetoggler`** (alias **`ft`**): lightweight console-only CLI (package `filetoggler`)
- **`filetoggler-gui`** (alias **`ft-gui`**): BUI GUI app that also supports toggling `FILES` directly on the command line without opening the GUI (package `filetoggler-gui`)

## Features

- **Split CLI & GUI**:
  - `filetoggler` / `ft`: console-only, no GUI dependencies
  - `filetoggler-gui` / `ft-gui`: opens BUI GUI when run without file arguments; toggles files in CLI mode when given `FILES` (just like `ft FILES`)
- **Flexible disabled file storage**:
  - Custom disabled directory (default: `.disable.d`)
  - Optional prefix/suffix for disabled filenames
- **Bash completion**: Completes options, filenames, and original names of disabled files
- **GUI features**:
  - Directory tree + file list view
  - Sort by column (name, last-modified, size, type)
  - Multi-select with Ctrl/Shift
  - Keyboard shortcuts (Enter/Delete/Space with Shift variants)
  - Type-to-find
  - Disabled files marked distinctly
  - Automatic sudo elevation on permission errors

## Installation

### Build from source

```bash
meson setup builddir -Dbui_path=/path/to/BUI
meson compile -C builddir
meson test -C builddir
sudo meson install -C builddir
```

`bui_path` defaults to `/home/github/BUI`. Meson wraps that tree as a CMake subproject and links `bui_kit`.

### Dependencies

- C++20 compiler
- [BUI](https://github.com/ppmpreetham/BUI) source tree (C kit)
- CMake 3.20+ (used by the BUI subproject)
- Meson build system
- X11 headers (native window host); Wayland headers optional

## Usage

### CLI mode

```bash
# Toggle files (default action)
filetoggler file1.txt file2.txt
# or using the alias:
ft file1.txt file2.txt

# Explicitly enable/disable
ft -e file1.txt
ft -d file2.txt

# Change working directory
ft -C /path/to/dir -d demo.txt

# Custom disabled directory and prefix/suffix
ft -D .backup -p "~" -s ".bak" -d file.txt
# Creates: .backup/~file.txt.bak

# Dry run
ft -n -d file.txt
```

### GUI mode

```bash
# Launch GUI (no file arguments)
filetoggler-gui
# or:
ft-gui

# Or explicitly with directory
ft-gui -C /path/to/dir
ft-gui -o /path/to/dir

# Toggle files from command line without launching GUI (same as ft FILES)
ft-gui file1.txt file2.txt
```

#### GUI keyboard shortcuts

**File Operations:**
- **Enter**: Enable selected files, select next
- **Shift+Enter**: Enable selected files, select previous
- **Delete**: Disable selected files, select next
- **Shift+Delete**: Disable selected files, select previous
- **Space**: Toggle selected files, select next
- **Shift+Space**: Toggle selected files, select previous

**Navigation:**
- **Alt+Left**: Go back in directory history
- **Alt+Right**: Go forward in directory history
- **Alt+Up**: Go to parent directory
- **Alt+Down**: Open selected directory

**View:**
- **F5**: Reload file list
- **Ctrl+H**: Show/hide hidden files
- **Ctrl+K**: Show/hide backup files
- **Ctrl++** / **Ctrl+-** / **Ctrl+0**: Zoom in / out / normal (icon view)
- **Ctrl+1** / **Ctrl+2** / **Ctrl+3**: Icons / List / Compact view

**Rename:**
- **F2**: Rename selected item
- **Single click + 1 second**: Start rename (without double-clicking)

**Search:**
- **Alphanumeric**: Type-to-find (prefix search)

**Selection:**
- **Ctrl+Click**: Multi-select
- **Shift+Click**: Range select

#### GUI features

- **Menubar**: File (Select Folder, Exit), Edit (Enable, Disable, Toggle), View (Stop, Reload, Reset view, Show hidden/backup, Arrange Items, Zoom, Icons/List/Compact), Help (Keyboard Shortcuts, About)
- **Statusbar**: Shows selected file info (name, size, count, state)
- **Column sorting**: Click column headers to sort (Name, Size, Type, Last Modified); View → Arrange Items for Name, Size, Size on disk, Type, Modification Date, Emblems, Extension, Compact Layout, Reversed Order
- **File icons**: Theme folder/file icons in Icon and Compact views; Unicode 📁/📄 in List view
- **Disabled files**: Marked with a distinct icon/prefix in the file list
- **Formatted sizes**: Human-readable units (B, KB, MB, GB, TB) with thousands separators
- **View modes**: Icons (medium icon view), List (detailed columns), Compact (small icons with names)
- **Rename**: F2 or single-click then wait ~1 s to rename the selected file or folder

### Options

```
-C/--chdir DIR               Change working directory
-D/--disabled-dir DIR        Disabled directory (default: .disable.d)
-p/--disabled-prefix PREFIX  Prefix for disabled filenames
-s/--disabled-suffix SUFFIX  Suffix for disabled filenames
-e/--enable                  Enable specified files
-d/--disable                 Disable specified files
-t/--toggle                  Toggle files (default action)
-n/--dry-run                 Show what would be done
-v/--verbose                 Verbose output
-q/--quiet                   Suppress output
-h/--help                    Show help
--version                    Show version
```

## Bash completion

Completion is automatically installed to `/usr/share/bash-completion/completions/filetoggler`.

To enable manually:
```bash
source /usr/share/bash-completion/completions/filetoggler
```

## Examples

### Disable a file

```bash
$ ls
demo.txt  other.txt

$ ft -d demo.txt

$ ls
.disable.d/  other.txt

$ ls .disable.d/
demo.txt
```

### Enable it back

```bash
$ ft -e demo.txt

$ ls
demo.txt  other.txt
```

### With prefix/suffix

```bash
$ ft -p "__" -s "~" -d demo.txt

$ ls .disable.d/
__demo.txt~

$ ft -p "__" -s "~" -e demo.txt
# Restores to: demo.txt
```

## Author

Lenik <filetoggler@bodz.net>

## License

GNU General Public License v3.0 or later (GPL-3.0-or-later)

Copyright © 2026 Lenik

This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any later version.

See the [LICENSE](LICENSE) file for details.

## Repository

https://github.com/lenik/filetoggler
