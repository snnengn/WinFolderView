# WinFolderView

**Your folders, notes and photos, right on the Windows desktop.**

English · [Türkçe](README.tr.md)

![Folder widgets, sticky notes and taped photos on a desktop](docs/screenshot.png)

WinFolderView replaces the clutter of desktop icons with widgets. Each one shows the live contents of a folder, holds a quick note, or displays a photo stuck on with tape. It is a small native program with no installer and no administrator rights needed.

## Widgets

**Folders**
- Browse and open files without leaving the desktop. Changes in the folder appear on their own.
- Rest the pointer on a subfolder to look inside it.
- Icon grid or compact list, with icons from 16 to 96 px.
- Drag files in and out, just like in File Explorer, or drop them on a subfolder.
- Select several items with `Ctrl`, `Shift`, `Ctrl+A` or a selection rectangle, then drag, open or right-click them together.
- Right-click a file for the classic Windows menu.

**Sticky notes**
- Click the paper and write. Text is saved as you type.
- Five paper colors.

**Photos**
- Tilted prints with a white border, a strip of tape and a handwritten-style caption.
- Turned the right way up automatically, using the camera's orientation data.

## Make it yours

- Five folder themes: Classic, Mica, Acrylic, Liquid Glass and Glassmorphism
- Adjustable transparency, with or without background blur, for folders and notes
- Your own title for every widget: just click it
- Widgets line up with each other as you move them, and can be locked in place
- Separate locks for position, size and editing, for one widget or all of them
- Each widget sits on the desktop, behaves like a normal window, or stays on top
- Optional start with Windows
- 11 languages: English, Chinese (Simplified), Hindi, Spanish, Arabic, French, Bengali, Portuguese, Indonesian, Urdu and Turkish

## Get started

1. **[Download the latest version](https://github.com/snnengn/WinFolderView/releases/latest)** and extract the zip file.
2. Run `WinFolderView.exe`.

You need 64-bit Windows. The program is developed and tested on Windows 11. It is not digitally signed, so Windows may show an "unknown publisher" warning.

The first widget shows your Desktop folder. Everything else is in its **⋯** menu.

While the program runs, it hides the regular desktop icons. They come back when you close it, and you can turn this off in Settings.

## Shortcuts

| Keys | Action |
| --- | --- |
| `Ctrl+N` | Add folder widgets |
| `Ctrl+Shift+N` | Add a sticky note |
| `Ctrl+Shift+P` | Add photos |
| `F2` | Change the title or caption |
| `Ctrl+L` | Lock or unlock the widget |
| `Ctrl+Shift+L` | Lock or unlock all widgets |
| `Ctrl+A` | Select all items |
| `Ctrl+E` | Open the folder in File Explorer |
| `Ctrl` + mouse wheel | Change the icon size |
| `Shift` while dropping | Place a widget without aligning it |
| `Ctrl+,` | Settings |
| `Alt+F4` | Close all widgets |

## Good to know

- Dropping a file moves it within the same drive and copies it to another one. Hold `Ctrl` to copy or `Shift` to move.
- Selecting several items works in the widget itself, not in the lists that open on hover. Hidden and system files are not shown.
- Photos are not copied. If you move the file, choose it again.
- Removing a note widget deletes its text. Removing a folder or photo widget leaves your files alone.
- Settings and notes are stored in `%LOCALAPPDATA%\WinFolderView\panel.ini`.

## Development

The program is written in C++17 with the Win32 API and has no third-party dependencies. The source is in [`Kaynak`](Kaynak) (Turkish for "source"). To build it, you need [Visual Studio 2022 Build Tools](https://visualstudio.microsoft.com/downloads/) with the C++ tools and a Windows SDK:

```bat
git clone https://github.com/snnengn/WinFolderView.git
cd WinFolderView
Kaynak\build.cmd
```

The program is written to `Kaynak\bin`. Use `Kaynak\build.cmd test` to run the tests as well.

A commit hook raises the version number on every commit. Turn it on once in your clone:

```bat
git config core.hooksPath .githooks
```

The translations have not been checked by native speakers yet, so corrections are welcome. All texts are in [`Kaynak/languages.h`](Kaynak/languages.h).
