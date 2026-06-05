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

### View & Appearance
- **Dark mode** — toggle from ☰ → Dark Mode; switches the GTK theme and recolours the text view
- **Font picker** — ☰ → Font… opens the system font dialog; family and size are applied instantly
- **Zoom** — Ctrl+= / Ctrl+- (or ☰ → Zoom In/Out) to resize text from 6 pt to 72 pt
- **Word wrap** — ☰ → Word Wrap toggles between wrapping at word boundaries and horizontal scroll
- **Highlight current line** — ☰ → Highlight Current Line draws a subtle background behind the cursor row; colour adapts to dark/light theme

### Read-only Mode
- ☰ → Read Only makes the buffer non-editable without closing the file
- Cursor is hidden while read-only is active; toggling off restores full editing

### Recent Files
- The last 10 opened files are stored in `~/.cache/custom-text-editor/recent.txt`
- Reopening a file from ☰ → Recent Files respects unsaved-change protection the same as a normal Open

### Print
- Ctrl+P (or ☰ → Print…) opens the system print dialog
- Text is paginated with Monospace 10 pt; page count adjusts automatically to paper size

### Syntax Highlighting

- **Languages**: C/C++, Python, JavaScript/TypeScript, Shell
- Auto-detected from file extension on open (`.c`, `.h`, `.cpp`, `.py`, `.js`, `.ts`, `.sh`, …)
- Toggle on/off from ☰ → Syntax Highlighting (on by default)
- Color scheme adapts automatically to dark/light mode
- Highlights: keywords, types, strings, comments, numbers, preprocessor directives (`#include`, `#define`), decorators (`@`)
- 150 ms debounce — re-highlights 150 ms after the last keystroke to stay responsive while typing
- No external libraries — written as a pure C state-machine tokenizer in `highlight.c`

| Language | What's highlighted |
|---|---|
| C / C++ | Keywords, primitive + GLib types, strings, char literals, block + line comments, preprocessor, hex/float literals |
| Python | Keywords, single/double/triple-quoted strings, comments, decorators, numbers |
| JavaScript / TypeScript | Keywords, `"` `'` and template literal strings, block + line comments, numeric literals |
| Shell | Keywords, single + double quoted strings, comments, numbers |

### Source Layout
| File | Responsibility |
|---|---|
| `main.c` | Entry point, GTK application setup |
| `ui.c` | Window construction, widget wiring, signal connections |
| `editor.c` | Buffer↔piece-table sync, file I/O, undo/redo dispatch |
| `features.c/h` | Dark mode, font/zoom, word wrap, highlight, recent files, print |
| `highlight.c/h` | Syntax highlighting — language detection, tokenizers, tag management |
| `piece_table.c/h` | Core piece table data structure |
| `history.c/h` | Undo/redo stacks (GQueue, 500-entry cap) |
| `search.c/h` | Find/replace logic and GtkSearchBar integration |
| `autocorrect.c/h` | Typo lookup table and idle-scheduled word replacement |
| `dialogs.c` | Open/Save dialogs, unsaved-change protection, pending-action dispatch |
| `system_info.c/h` | File size and RAM reporting |

## Keyboard Shortcuts

| Shortcut | Action |
|---|---|
| Ctrl+N | New file |
| Ctrl+O | Open file |
| Ctrl+S | Save |
| Ctrl+Shift+S | Save As |
| Ctrl+P | Print |
| Ctrl+Q | Quit |
| Ctrl+Z | Undo |
| Ctrl+Shift+Z / Ctrl+Y | Redo |
| Ctrl+F | Open Find bar |
| Ctrl+G | Next match |
| Ctrl+Shift+G | Previous match |
| Escape | Close Find bar |
| Ctrl+L | Go to line |
| Ctrl+= | Zoom in |
| Ctrl+- | Zoom out |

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
