# Custom Text Editor

A native GTK4 desktop text editor written in C, built around a piece-table document model with lazy chunk-based file loading, multi-tab editing, and a broad set of editor amenities.

## Features

### File Management
- **New / Open / Save / Save As / Quit** via toolbar buttons and keyboard shortcuts
- Native file-picker dialogs for open and save
- Unsaved-change protection before closing or replacing the current document
- **Drag-and-drop** — drop a file anywhere on the window to open it
- **Recent files** — last 10 files stored in `~/.cache/custom-text-editor/recent.txt`; reopening respects unsaved-change protection

### Multi-Tab Editing
- **Ctrl+T** — new tab; **Ctrl+W** — close tab; click **×** on any tab header
- **Tab rename** — double-click a tab label or press **F2**; Enter confirms, Escape cancels
- Each tab maintains its own document, history, lazy-load stream, and syntax highlighting state
- Switching tabs saves and restores all per-document state instantly

### Editing Model
- **Piece table** data structure — insertions and deletions never copy the full document
- **Lazy loading** — opens the first 200-line chunk and appends more on demand via the Load More button
- **Auto-close brackets / quotes** — typing `(`, `[`, `{`, `"`, `'`, or `` ` `` inserts the matching close character and positions the cursor between them; wraps selected text when a selection is active; skips over an existing close character rather than inserting a duplicate; Backspace between a matched pair deletes both
- **Block indent / dedent** — Tab with a selection indents every selected line by one tab stop; Shift+Tab dedents (removes one leading tab or up to four spaces); Shift+Tab with no selection dedents the current line
- **Comment toggle** — Ctrl+/ adds or removes `// ` (or `# ` for Python/Shell) on every selected line; detects whether all lines are already commented and toggles accordingly
- **Bracket match highlight** — when the cursor rests on or just after `(`, `)`, `[`, `]`, `{`, or `}`, both the bracket under the cursor and its matching partner are highlighted in gold; handles arbitrary nesting depth
- **Auto-indent** — Enter copies the leading whitespace of the current line
- **Undo / Redo** — Ctrl+Z / Ctrl+Shift+Z; per-tab history; 500-entry cap

### Auto-Save
- Saves automatically every 30 seconds when the document has a file path and unsaved changes
- Toggle on/off from **☰ → Auto-Save**; status shown in the status bar

### Find & Replace
- Collapsible search bar (Ctrl+F) with yellow highlights on all matches
- Step forward (Ctrl+G) and backward (Ctrl+Shift+G); wrap-around
- Replace current match or Replace All
- Case-insensitive toggle (Aa button)

### Autocorrect
- Checks each completed word against ~250 common typos on space, Enter, or punctuation
- Covers transpositions (`teh` → `the`) and classic misspellings (`restaraunt` → `restaurant`)
- Preserves capitalisation — `Teh` → `The`
- Toggle from **☰ → Autocorrect**; corrections are undoable with Ctrl+Z

### Syntax Highlighting
- **Languages**: C/C++, Python, JavaScript/TypeScript, Java, CSS, HTML, Shell
- Auto-detected from file extension on open
- Toggle from **☰ → Syntax Highlighting** (on by default)
- Color scheme adapts to dark/light mode; 150 ms debounce after the last keystroke
- Pure C state-machine tokenizer — no external libraries

| Language | What's highlighted |
|---|---|
| C / C++ | Keywords, GLib types, strings, char literals, block/line comments, preprocessor, hex/float literals |
| Python | Keywords, single/double/triple-quoted strings, comments, decorators, numbers |
| JavaScript / TypeScript | Keywords, `"` `'` and template literal strings, block/line comments, numbers |
| Java | Keywords, primitive + common class types, strings (incl. text blocks), comments, annotations |
| CSS | Properties, values, selectors, at-rules, strings, comments, hex colours, numbers |
| HTML | Tags, attributes, strings, comments, entities, embedded `<style>` and `<script>` |
| Shell | Keywords, single/double-quoted strings, comments, numbers |

### View & Appearance
- **Dark mode** — toggle from **☰ → Dark Mode**
- **Font picker** — **☰ → Font…** opens the system font dialog; applied instantly
- **Zoom** — Ctrl+= / Ctrl+- from 6 pt to 72 pt
- **Word wrap** — toggle between word-boundary wrapping and horizontal scroll
- **Highlight current line** — subtle background behind the cursor row; adapts to dark/light theme
- **Line numbers** — gutter drawn alongside every tab's text view

### Read-Only Mode
- **☰ → Read Only** makes the buffer non-editable and suppresses autocorrect; toggling restores full editing

### Status Bar
- Live **line / word / column** counts updated on every cursor move
- File size and available RAM shown when a file is loaded

## Keyboard Shortcuts

| Shortcut | Action |
|---|---|
| Ctrl+N | New file |
| Ctrl+T | New tab |
| Ctrl+W | Close tab |
| Ctrl+O | Open file |
| Ctrl+S | Save |
| Ctrl+Shift+S | Save As |
| Ctrl+Q | Quit |
| Ctrl+Z | Undo |
| Ctrl+Shift+Z | Redo |
| Ctrl+F | Open Find bar |
| Ctrl+G | Next match |
| Ctrl+Shift+G | Previous match |
| Escape | Close Find bar |
| Ctrl+L | Go to line |
| Ctrl+= | Zoom in |
| Ctrl+- | Zoom out |
| Ctrl+/ | Toggle line comment |
| Tab (with selection) | Indent selected lines |
| Shift+Tab | Dedent selected lines / current line |
| F2 | Rename current tab |

## Source Layout

| File | Responsibility |
|---|---|
| `main.c` | GTK application entry point |
| `app.h` | `AppWidgets` global state struct and all function declarations |
| `ui.c` | Window construction, widget wiring, signal connections |
| `ui_callbacks.c/h` | All GTK signal callbacks (keyboard, buttons, drag-drop, buffer) |
| `ui_menu.c/h` | Hamburger popover menu construction |
| `tabs.c/h` | Multi-tab state (`TabData`), tab create/switch/close/rename |
| `editor.c` | Buffer↔piece-table sync, file I/O, undo/redo dispatch |
| `features.c/h` | Zoom, dark mode, word wrap, font picker, line highlight, auto-save, recent files |
| `highlight.c/h` | Syntax highlighting — language detection, tokenizers, tag management |
| `piece_table.c/h` | Piece table document model |
| `history.c/h` | Undo/redo stacks (GQueue, 500-entry cap) |
| `search.c/h` | Find/replace logic and GtkSearchBar integration |
| `autocorrect.c/h` | Typo lookup table and idle-scheduled word replacement |
| `dialogs.c` | Open/Save dialogs, unsaved-change protection, pending-action dispatch |
| `system_info.c/h` | File size and RAM reporting for the status bar |

## Build

Requires CMake ≥ 3.16 and GTK4 reachable via `pkg-config`.

### macOS (Homebrew)

```bash
brew install gtk4 pkg-config cmake
```

Then, from the **project root** (the folder that contains `src/` and the top-level `CMakeLists.txt`):

```bash
mkdir -p build && cd build
cmake ..
make
./custom_text_editor
```

### Linux / WSL

From the **project root** (the folder that contains `src/` and the top-level `CMakeLists.txt`):

```bash
mkdir -p build && cd build
cmake ..
make
./custom_text_editor
```

### Windows (MSYS2 / MinGW)

From the **project root** (the folder that contains `src/` and the top-level `CMakeLists.txt`):

```bash
mkdir build && cd build
cmake ..
make
./custom_text_editor.exe
```

> **Not sure where the project root is?** Run `find ~ -name CMakeLists.txt 2>/dev/null` and use the path that is *not* inside `src/`.

## Tests

The repository includes lightweight non-UI tests that can be run with `ctest`:

- `core_tests`
  Validates the `piece_table` and `history` modules and prints simple timing data for append/build and undo-stack operations.
- `file_io_tests`
  Verifies that a file can be created, written, reopened, and checked for exact content.

From the project root:

```bash
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

To see the timing output from the benchmark-style checks directly:

```bash
./build/tests/core_tests -v
```

Those timing lines are useful for report or presentation screenshots because they show both correctness and a rough performance baseline for the editor's core data structures.

## Large Files

Files are opened incrementally rather than read fully into memory. When you open a large file the editor loads the first 200 lines and shows a **Load More** button to append the next chunk on demand.
