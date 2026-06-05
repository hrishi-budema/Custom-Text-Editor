# Custom Text Editor

A lightweight GUI text editor written in C with GTK4, built around a piece-table data structure for efficient editing of large files.

## Scope Adjustment

Based on TA feedback, the project scope was reduced to a single GTK4 interface.
The following ideas from the original proposal are intentionally deferred and are
not part of the current implementation:

- an `ncurses` terminal interface
- syntax highlighting
- simultaneous editing across terminal and GUI interfaces

## Final Scope

This project focuses on a single GTK4 interface for editing plain text files.

## Features

### File Management
- `New`, `Open`, `Save`, `Save As`, and `Quit` actions
- File picker dialogs for opening and saving files
- Unsaved-change protection before replacing or closing the current document

### Editing Model
- **Piece table** data structure backing all edits — insertions and deletions never copy the full document
- **Lazy loading** for large files — opens the first chunk and lets you append more with `Load More`
- Linux/WSL/macOS file-size and RAM-aware status messages via `stat`, `sysinfo`, `/proc`, and `sysconf`

### Undo / Redo
- Full undo and redo with a 500-entry history per session
- History stored as byte-level diffs (offset, deleted bytes, inserted text)
- Undo collapses autocorrect replacements into a single step

### Find & Replace
- Collapsible search bar (Ctrl+F) with yellow highlights on all matches
- Step forward (Ctrl+G) and backward (Ctrl+Shift+G) through results
- Wrap-around search
- Replace current match or Replace All

### Autocorrect
- Checks each completed word (on space, Enter, or punctuation) against ~250 common typos
- Covers finger-swap transpositions (`teh` → `the`, `shoudl` → `should`) and classic misspellings (`restaraunt` → `restaurant`, `embarrasment` → `embarrassment`)
- Preserves capitalisation — `Teh` → `The`
- Toggle on/off from the hamburger menu (☰ → Autocorrect)
- Corrections are undoable with Ctrl+Z

### Source Layout
| File | Responsibility |
|---|---|
| `main.c` | Entry point, GTK application setup |
| `ui.c` | Window construction, widget wiring, signal connections |
| `editor.c` | Buffer↔piece-table sync, file I/O, undo/redo dispatch |
| `piece_table.c/h` | Core piece table data structure |
| `history.c/h` | Undo/redo stacks (GQueue, 500-entry cap) |
| `search.c/h` | Find/replace logic and GtkSearchBar integration |
| `autocorrect.c/h` | Typo lookup table and idle-scheduled word replacement |
| `dialogs.c` | Open/Save file chooser dialogs |
| `system_info.c/h` | File size and RAM reporting |

## Keyboard Shortcuts

| Shortcut | Action |
|---|---|
| Ctrl+N | New file |
| Ctrl+O | Open file |
| Ctrl+S | Save |
| Ctrl+Shift+S | Save As |
| Ctrl+Q | Quit |
| Ctrl+Z | Undo |
| Ctrl+Shift+Z / Ctrl+Y | Redo |
| Ctrl+F | Open Find bar |
| Ctrl+G | Next match |
| Ctrl+Shift+G | Previous match |
| Escape | Close Find bar |
| Ctrl+L | Go to line |

## Build

Requires CMake and a working GTK4 development environment available through `pkg-config`.

### macOS (Homebrew)

```bash
brew install gtk4 pkg-config cmake
cmake -S . -B build
cmake --build build
./build/custom_text_editor
```

### Linux / WSL

```bash
cmake -S . -B build
cmake --build build
./build/custom_text_editor
```

For WSL, you can also rebuild and launch everything with:

```bash
./rebuildandrun
```

### Windows (MSYS2 / MinGW)

```powershell
cmake -S . -B build
cmake --build build
.\build\custom_text_editor.exe
```

## Large Files

Files are opened incrementally rather than read fully into memory.
When you open a large CSV or text file the editor loads the first chunk of lines
and enables `Load More` to append the next chunk on demand.

## GTK4 Dependency

You need GTK4 headers and libraries reachable by `pkg-config`. The CMake build
file calls `pkg_check_modules(GTK4 REQUIRED gtk4)` and will fail early with a
clear message if GTK4 is not found.
