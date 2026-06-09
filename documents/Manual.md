# Custom Text Editor — User Manual

A native GTK 4 desktop text editor for macOS, Linux, and Windows (MSYS2).

---

## Table of Contents

1. Installation & Build
2. Opening the Editor
3. Working with Files
4. Multi-Tab Editing
5. Editing Features
6. Find & Replace
7. Syntax Highlighting
8. Autocorrect
9. View & Appearance
10. Keyboard Shortcuts Reference

---

## 1. Installation & Build

### Requirements

| Dependency | Minimum version |
|---|---|
| GTK 4 | 4.12 |
| CMake | 3.16 |
| C compiler (gcc or clang) | C11 support |
| pkg-config | any |

### macOS (Homebrew)

```bash
brew install gtk4 cmake pkg-config
```

### Ubuntu / Debian

```bash
sudo apt install libgtk-4-dev cmake pkg-config build-essential
```

### Windows (MSYS2 MinGW-w64)

```bash
pacman -S mingw-w64-x86_64-gtk4 mingw-w64-x86_64-cmake mingw-w64-x86_64-pkg-config
```

### Build

From the **project root** (the folder that contains `src/` and the top-level `CMakeLists.txt`):

```bash
mkdir -p build && cd build
cmake ..
make
./custom_text_editor        # macOS / Linux
./custom_text_editor.exe    # Windows
```

---

## 2. Opening the Editor

Run the binary produced in the `build/` directory. The editor opens with a single empty **Untitled** tab ready to type in.

---

## 3. Working with Files

### New file

- Click the **New** toolbar button, or press **Ctrl+N**.
- If the current tab has unsaved changes you will be asked whether to save, discard, or cancel before proceeding.

### Open a file

- Click the **Open** toolbar button, or press **Ctrl+O**.
- Use the native file-picker to navigate to any file.
- **Drag and drop** — drag a file from Finder/Explorer and drop it anywhere on the editor window.

### Save

- **Ctrl+S** — saves to the current file path. If the file has never been saved you are prompted for a location.
- **Ctrl+Shift+S** — Save As; always prompts for a new location.

### Recent files

Open **☰ → Recent Files** to see the last 10 files you opened. Click any entry to reopen it. The list is stored in `~/.cache/custom-text-editor/recent.txt`.

### Auto-save

The editor automatically saves every 30 seconds when:
- the document has a file path (has been saved at least once), and
- there are unsaved changes.

Toggle auto-save from **☰ → Auto-Save**. The status bar shows "Auto-saved." when a background save occurs.

### Closing / quitting

- **Ctrl+W** closes the active tab. If it has unsaved changes you are asked to save or discard.
- **Ctrl+Q** quits the application. Unsaved changes in any tab prompt a confirmation.

---

## 4. Multi-Tab Editing

### Opening new tabs

- **Ctrl+T** — open a new empty tab.
- Each tab is independent: its own document, undo/redo history, cursor position, and syntax highlighting state.

### Switching tabs

Click any tab in the tab bar at the top, or use the notebook's built-in keyboard navigation.

### Closing a tab

- Click the **×** button on the tab header.
- Press **Ctrl+W**.

### Renaming a tab

- **Double-click** the tab label.
- Press **F2** (renames the active tab).
- Type the new name, then press **Enter** to confirm or **Escape** to cancel.

---

## 5. Editing Features

### Undo / Redo

- **Ctrl+Z** — undo the last action.
- **Ctrl+Shift+Z** — redo. (**Ctrl+Y** also works.)
- Each tab maintains its own independent undo/redo stack with a 500-action cap.

### Auto-close brackets and quotes

Typing an opening character automatically inserts the matching close character and places the cursor between them:

| You type | Inserted |
|---|---|
| `(` | `()` |
| `[` | `[]` |
| `{` | `{}` |
| `"` | `""` |
| `'` | `''` |
| `` ` `` | ` `` ` `` |

**With a selection active:** the selected text is wrapped by the pair instead of replaced.

**Skipping close characters:** if the cursor is already sitting in front of a close character and you type that same character, the cursor moves past it rather than inserting a duplicate.

**Backspace:** pressing Backspace between a matched empty pair (e.g., `|` between `(` and `)`) deletes both characters at once.

### Block indent / dedent

Select one or more lines, then:

- **Tab** — indents every selected line by one tab stop.
- **Shift+Tab** — dedents every selected line (removes one leading tab, or up to four leading spaces).

Without a selection, **Shift+Tab** dedents the current line; **Tab** inserts a literal tab character at the cursor.

### Comment toggle

- **Ctrl+/** — adds `// ` before the code on every selected line (or the current line if nothing is selected).
- Pressing **Ctrl+/** again removes the comment prefix, toggling the lines back to code.
- Uses `#` as the prefix for Python and Shell files. Has no effect on HTML files (HTML comment syntax is not line-based).

### Auto-indent

Pressing **Enter** copies the leading whitespace (spaces or tabs) of the current line onto the new line, so indentation level is preserved automatically.

### Go to line

**Ctrl+L** opens a small dialog. Enter a line number and press **Enter** to jump directly to that line.

### Read-only mode

**☰ → Read Only** makes the buffer non-editable. Autocorrect is suppressed. Toggling again restores full editing.

---

## 6. Find & Replace

Open the search bar with **Ctrl+F** (or click the search icon in the toolbar). Press **Escape** or click outside to close it.

| Control | Action |
|---|---|
| Search field | Type to highlight all matches in yellow |
| **Ctrl+G** | Jump to the next match (wraps around) |
| **Ctrl+Shift+G** | Jump to the previous match |
| **Aa** button | Toggle case-insensitive matching |
| Replace field | Type a replacement string |
| **Replace** button | Replace the currently highlighted match |
| **Replace All** button | Replace every match in the document at once |

---

## 7. Syntax Highlighting

The editor auto-detects the language from the file extension when a file is opened and applies color-coded highlighting.

| Extension(s) | Language |
|---|---|
| `.c`, `.h`, `.cpp`, `.cc`, `.cxx`, `.hpp` | C / C++ |
| `.py` | Python |
| `.js`, `.ts`, `.jsx`, `.tsx` | JavaScript / TypeScript |
| `.java` | Java |
| `.css` | CSS |
| `.html`, `.htm` | HTML |
| `.sh`, `.bash` | Shell |

Toggle highlighting on/off from **☰ → Syntax Highlighting**. The highlight colors adapt automatically to dark and light mode.

### Bracket match highlight

Whenever the cursor rests on — or just after — a bracket (`(`, `)`, `[`, `]`, `{`, `}`), both that bracket and its matching partner are highlighted in **gold**. This works at any nesting depth and updates instantly as you move the cursor.

---

## 8. Autocorrect

While you type, the editor checks each completed word against a table of ~250 common typos. Corrections are applied automatically on space, Enter, or punctuation.

Examples: `teh` → `the`, `recieve` → `receive`, `Teh` → `The` (capitalisation is preserved).

- Toggle from **☰ → Autocorrect**.
- Every correction is a single undoable action (**Ctrl+Z**).

---

## 9. View & Appearance

| Setting | Where | Notes |
|---|---|---|
| **Dark mode** | ☰ → Dark Mode | Switches the entire UI and syntax colors |
| **Font** | ☰ → Font… | Opens the system font dialog; changes apply instantly |
| **Zoom in** | Ctrl+= | Increases font size by 1 pt |
| **Zoom out** | Ctrl+- | Decreases font size by 1 pt (min 6 pt, max 72 pt) |
| **Word wrap** | ☰ → Word Wrap | Toggles between wrapping at word boundaries and horizontal scroll |
| **Highlight current line** | ☰ → Highlight Current Line | Adds a subtle background tint behind the cursor row |
| **Line numbers** | Always visible | Drawn in the gutter to the left of each tab's text view |

### Large files

Files are loaded in **200-line chunks** to keep startup fast for multi-megabyte files. After the initial load a **Load More** button appears at the bottom; click it to append the next chunk. The editor never loads the entire file into memory at once.

---

## 10. Keyboard Shortcuts Reference

| Shortcut | Action |
|---|---|
| **Ctrl+N** | New file |
| **Ctrl+T** | New tab |
| **Ctrl+W** | Close tab |
| **Ctrl+O** | Open file |
| **Ctrl+S** | Save |
| **Ctrl+Shift+S** | Save As |
| **Ctrl+Q** | Quit |
| **Ctrl+Z** | Undo |
| **Ctrl+Shift+Z** | Redo |
| **Ctrl+Y** | Redo (alternative) |
| **Ctrl+F** | Open Find bar |
| **Ctrl+G** | Next search match |
| **Ctrl+Shift+G** | Previous search match |
| **Escape** | Close Find bar |
| **Ctrl+L** | Go to line |
| **Ctrl+/** | Toggle line comment |
| **Tab** *(with selection)* | Indent selected lines |
| **Shift+Tab** | Dedent selected lines / current line |
| **Ctrl+=** | Zoom in |
| **Ctrl+-** | Zoom out |
| **F2** | Rename current tab |
