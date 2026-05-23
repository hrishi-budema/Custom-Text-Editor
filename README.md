# Custom-Text-Editor

A simple GUI-based text editor written in C with GTK4.

## Final Scope

This project focuses on a single GTK interface for editing plain text files.

The app currently provides:

- `New`, `Open`, `Save`, `Save As`, and `Quit` actions
- a large monospace text editing area
- file picker dialogs for opening and saving files
- lazy loading for large text files, with `Load More` to append the next chunk
- unsaved-change protection before replacing or closing the current document
- keyboard shortcuts for common actions

## Shortcuts

- `Ctrl+N` for a new file
- `Ctrl+O` to open a file
- `Ctrl+S` to save
- `Ctrl+Shift+S` to save as
- `Ctrl+Q` to quit

## Large Files

Files are opened incrementally instead of being read fully into memory at once.
When you open a large CSV or text file, the editor loads the first chunk of lines
and enables `Load More` so you can append the next chunk on demand.

## Build

This project uses CMake and GTK4.

Example build on Windows:

```powershell
cmake -S . -B build
cmake --build build
```

Example build on WSL/Linux:

```bash
cmake -S . -B build-wsl
cmake --build build-wsl
```

## Run

```powershell
.\build\custom_text_editor.exe
```

```bash
./build-wsl/custom_text_editor
```

For WSL, you can also rebuild and launch everything with:

```bash
./rebuildandrun
```

## GTK dependency

You need a working GTK4 development environment available to CMake through `pkg-config`.
