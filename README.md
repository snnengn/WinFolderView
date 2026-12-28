<div align="center">

<img src="docs/icon.png" width="96" alt="">

# WinFolderView

**Your folders, notes and photos, right on the Windows desktop.**

[![Latest release](https://img.shields.io/github/v/release/snnengn/WinFolderView)](https://github.com/snnengn/WinFolderView/releases/latest)
[![Build](https://github.com/snnengn/WinFolderView/actions/workflows/build.yml/badge.svg?branch=main)](https://github.com/snnengn/WinFolderView/actions/workflows/build.yml)

**[Download](https://github.com/snnengn/WinFolderView/releases/latest)** · [Features](#features) · [Shortcuts](#shortcuts) · [Building](#building) · [Türkçe](README.tr.md)

</div>

![Folder widgets, sticky notes and taped photos on a desktop](docs/screenshot.png)

WinFolderView replaces the clutter of desktop icons with widgets. Each one shows the live contents of a folder, holds a quick note, or displays a photo stuck on with tape. It is a small native program that needs no installer and no administrator rights.

## Getting started

1. [Download the latest version](https://github.com/snnengn/WinFolderView/releases/latest) and extract the zip file.
2. Run `WinFolderView.exe`. The first widget shows your Desktop folder.
3. Open the widget's **⋯** menu to add more widgets, change the look or open Settings.

**Requirements:** 64-bit Windows. The program is developed and tested on Windows 11.

> [!NOTE]
> The program is not digitally signed, so Windows may show an "unknown publisher" warning.

While it runs, WinFolderView hides the regular desktop icons. They come back when you close it, and you can turn this off in Settings.

## Features

### Folders

- **Live contents.** Browse and open files without leaving the desktop. Rest the pointer on a subfolder to look inside it.
- **Easy to get back.** After opening subfolders in a widget, the home button returns to the folder you added.
- **Two views.** An icon grid, or a list with dates and sizes. Icons range from 16 to 96 px.
- **Folder sizes.** Calculated in the background, and shown or hidden separately for each view.
- **Sorting.** By name, date, size or type, remembered for each widget.
- **Multiple selection.** Use check boxes, `Ctrl`, `Shift` or a selection rectangle, then drag, open or right-click the items together.
- **Works like File Explorer.** Drag files in and out, drop them on a subfolder, or right-click for the classic Windows menu.

### Sticky notes

Click the paper and write. Text is saved as you type, on any of five paper colors.

### Photos

Tilted prints with a white border, a strip of tape and a handwritten-style caption. Photos are turned the right way up using the camera's orientation data.

### Appearance and layout

- Five folder themes: Classic, Mica, Acrylic, Liquid Glass and Glassmorphism
- Adjustable transparency and background blur for folders and notes
- Your own title for every widget
- Alignment while moving, and separate locks for position, size and editing
- A separate layout on every monitor, or the main monitor's layout mirrored on the others
- Widgets that stay on the desktop, behave like normal windows or stay on top

### Languages

WinFolderView follows your Windows language, or you can choose one of 21 in Settings:

Arabic, Bengali, Chinese (Simplified), Dutch, English, French, German, Hindi, Indonesian, Italian, Japanese, Korean, Persian, Polish, Portuguese, Russian, Spanish, Turkish, Ukrainian, Urdu and Vietnamese.

## Shortcuts

| Keys | Action |
| --- | --- |
| `Ctrl+N` | Add folder widgets |
| `Ctrl+Shift+N` | Add a sticky note |
| `Ctrl+Shift+P` | Add photos |
| `Ctrl+O` | Change the widget's folder or photo |
| `F2` | Change the title or caption |
| `Backspace` | Go back |
| `Alt+↑` | Go to the parent folder |
| `Alt+Home` | Return to the widget's own folder |
| `F5` | Refresh, and calculate folder sizes again |
| `Ctrl+A` | Select all items |
| `Ctrl+C` | Copy the paths of the selected items |
| `Ctrl+E` | Open the folder in File Explorer |
| `Ctrl` + mouse wheel | Change the icon size |
| `Ctrl+L` | Lock or unlock the widget |
| `Ctrl+Shift+L` | Lock or unlock all widgets |
| `Shift` while dropping a widget | Place it without aligning it |
| `Ctrl+,` | Settings |
| `Alt+F4` | Exit the app |

## Good to know

- **Moving and copying.** Dropping a file moves it within the same drive and copies it to another one. Hold `Ctrl` to copy or `Shift` to move.
- **Removing widgets.** Removing a note deletes its text. Removing a folder or photo widget leaves your files alone.
- **Photos are not copied.** If you move the file, choose it again.
- **Folder sizes can lag behind.** Changes deep inside a folder may not show at once. Sizes of network folders are not calculated.
- **Hidden and system files** are not shown.
- **Several monitors.** Drag widgets to any monitor. If you unplug it, its widgets move to the main monitor and return when it is back. To show the same widgets everywhere, turn on mirroring in Settings. Changes to a copy also change the original, and the other monitors' own widgets stay hidden until you turn mirroring off.
- **Hover lists** open files and folders, but do not support multiple selection.
- **Your data stays on your computer.** Settings and notes are stored in `%LOCALAPPDATA%\WinFolderView\panel.ini`.

To open folders in temporary widgets that save no settings, pass their paths on the command line:

```bat
WinFolderView.exe "C:\Projects" "D:\Photos"
```

## Building

WinFolderView is written in C++17 with the Win32 API and has no third-party dependencies. You need [Visual Studio 2022 Build Tools](https://visualstudio.microsoft.com/downloads/) with the C++ tools and a Windows SDK.

```bat
git clone https://github.com/snnengn/WinFolderView.git
cd WinFolderView
Kaynak\build.cmd
```

The program is written to `Kaynak\bin`. Run `Kaynak\build.cmd test` to build it and run the tests. The source is in [`Kaynak`](Kaynak), which is Turkish for "source".

A commit hook raises the version number on every commit. Turn it on once in your clone:

```bat
git config core.hooksPath .githooks
```

## Contributing

Bug reports and suggestions are welcome in [Issues](https://github.com/snnengn/WinFolderView/issues). The translations have not been checked by native speakers yet, so corrections are especially useful. All texts are in [`Kaynak/languages.h`](Kaynak/languages.h).
