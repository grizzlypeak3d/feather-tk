# Overview

## Why feather-tk?

**Lightweight and self-contained.** feather-tk has a small, well-defined set of
dependencies, and includes a CMake superbuild for building the dependencies.

**C++ and Python.** The Python bindings follow the C++ API closely, so the
documentation and examples of one read for the other, and they install with
pip on Linux, macOS, and Windows.

**Modern C++ at the core.** Clean ownership model using `std::shared_ptr`, a reactive
observable system for UI state, and a consistent event-driven architecture that makes
writing custom widgets straightforward.

**BSD-3-Clause licensed.** Use it freely in commercial production tools.

## Features

- **Widget toolkit** — full set of UI widgets including layouts, buttons, sliders, numeric
  editors, menus, toolbars, file browsers, dialogs, tab bars, scroll areas, and a MDI canvas.
- **Observable state** — reactive value, list, and map observables with automatic lifetime
  management; widgets subscribe and unsubscribe cleanly without manual bookkeeping.
- **Action system** — commands with text, icon, keyboard shortcut, checked state, and
  enabled state; a single `Action` drives menus, toolbars, and keyboard handling together.
- **Style and theming** — dark, light, and custom color styles; all sizes and colors are
  role-based so themes apply globally without touching widget code.
- **Settings persistence** — JSON-backed settings with typed get/set and automatic save
  on exit.
- **Widgets from JSON** — layouts loaded from data, with behavior attached in code by
  id; a live preview example reloads a layout as the file is edited.
- **OpenGL rendering** — OpenGL 4.1 and OpenGL ES 3 backends in one build, chosen when
  the program starts.
- **HiDPI** — display scale awareness throughout; all size roles scale correctly on
  high-density displays and multi-monitor setups.
- **Python bindings** — the C++ API from Python, installed with
  `pip install feather-tk` (a work in progress; the OpenGL layer is not wrapped).
- **Testable by design** — applications run headless, write screenshots, and drive
  their own UI from scripts; the same machinery tests feather-tk itself.
- **Cross-platform** — works on Linux, macOS, and Windows, and runs in the
  browser with Emscripten.

## Scope

feather-tk is a toolkit for media applications -- players, viewers, review
tools -- not a general application framework. Some things are deliberately
out of scope, and knowing them up front saves an evaluation:

- The menu bar is drawn in the window on every platform; there is no native
  macOS menu bar.
- The file browser is feather-tk's own, for consistency across platforms;
  native file dialogs are available through the optional NFD dependency.
- There is no accessibility tree for screen readers.
- Text is aimed at production UI -- file names, timecode, labels. Complex
  scripts and input methods are untested.

What that buys: a stack small enough to read in a sitting, the same pixels
on every platform, and rendering the application controls end to end.

## Architecture

feather-tk is organised into three layers:

**Core** — context and system management, observable values, math and geometry types,
image I/O, font rendering, string utilities, file I/O, LRU cache, command/undo stack.

**GL** — OpenGL abstraction layer: shaders, textures, meshes, offscreen buffers, and
a render interface used by the UI layer.

**UI** — the widget toolkit: the `IWidget` base class and event system, all built-in
widgets, the style system, action system, settings, and the application event loop.

The observable pattern runs throughout. UI state — numeric model values, action checked
state, style changes, window focus — is all expressed as `Observable<T>` values that
widgets subscribe to. Observers unregister automatically on destruction, so there are
no manual disconnect calls and no dangling callbacks.

Widget callbacks are single-slot: setting a callback replaces the previous one.
When more than one party cares about a change, the state belongs in an observable
— any number of observers can subscribe — and the callback's job is only to write
the change into it.
