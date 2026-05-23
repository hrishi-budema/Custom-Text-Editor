# Custom-Text-Editor

A simple GUI-based text editor written in C using GTK.

## Current UI

The app now provides a basic GTK editor window with:

- a simple top bar with only `Read` and `Write`
- a large text area for typing and editing
- a file picker for opening files
- a save dialog for writing files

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

## GTK dependency

You need a working GTK4 development environment available to CMake through `pkg-config`.
