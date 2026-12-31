# gtk3-qt-file-picker

GTK 3.24.52 with the file dialog of a Qt desktop: KDE's on Plasma, LXQt's on LXQt,
Qt's own where there is no other.

This is a fork of [GTK](https://gitlab.gnome.org/GNOME/gtk), from its release 3.24.52. GTK's own README
is [here](../README.md). Where GTK would show its file dialog, this one starts a small program,
`gtk-qt-file-dialog`, which shows Qt's and hands the result to the application. The applications need no
change and notice nothing.

| Branch | |
| --- | --- |
| `theme-engine` (default) | the file dialogs, and theme engines for GTK 3 |
| `file-dialogs` | the file dialogs only |
| `gtk-3-24` | GTK's own branch, unchanged |

The changes to GTK are in [gtk/gtkqtfiledialog.c](../gtk/gtkqtfiledialog.c); the rest is in
[file-picker](../file-picker). The same for GTK 2 is in gtk2-qt-file-picker.

## Try it

```
file-picker/try PROGRAM
```

Close the program first if it is running. The first time, this builds GTK and `gtk-qt-file-dialog` in
`file-picker/build`. It installs nothing. It shows Qt's dialog on any desktop. It needs a C++ compiler, cmake and the headers of Qt
and GTK, meson and ninja.

## Install

Build GTK as your distribution does, from this source instead of the release:

```
meson setup build --prefix=/usr --buildtype=release
meson compile -C build
sudo meson install -C build
```

This replaces the system's GTK 3. It is safer to build it as a package of your distribution, which can be
removed again. To use it for some programs only, install it elsewhere and set `LD_LIBRARY_PATH` for them.

Then the program:

```
cmake -S file-picker/helper -B file-picker/build/program -DCMAKE_INSTALL_PREFIX=/usr
cmake --build file-picker/build/program
sudo cmake --install file-picker/build/program
```

It should use the Qt that the desktop uses: `-DQT_MAJOR=5` or `6`. Without it, it is Qt 6 if that is
installed. On Wayland, KDE's KWindowSystem for Qt 6 is needed to tie the dialog to the application's window.

## When it is used

On desktops that are mostly Qt. The first of these that applies decides:

1. `GTK_QT_FILE_DIALOG`: `0` never, `1` always.
2. `QT_QPA_PLATFORMTHEME` is `gtk2`, `gtk3`, `gnome` or `qgnomeplatform`: no, as
   Qt applications show GTK's dialog there.
3. The desktop's `portals.conf` (of xdg-desktop-portal): yes if its file chooser
   is that of KDE, LXQt, Deepin, UKUI or Lomiri, no if it is another one.
4. `XDG_CURRENT_DESKTOP`: yes for KDE, LXQt, Deepin, UKUI, Lomiri, Cutefish, Liri,
   Lumina and Trinity.

For any other desktop with a Qt file dialog, set `GTK_QT_FILE_DIALOG=1` for the
session, for example in `~/.config/environment.d/gtk.conf`.

GTK's own dialog still appears if the program is missing or fails, and when an
application has put its own buttons or widgets into the dialog.

## What it covers

`GtkFileChooserDialog`, `GtkFileChooserNative` and `GtkFileChooserButton`: opening
and saving, one or several files, folders, filters (patterns and file types),
suggested names, the question before a file is overwritten, places added by the
application.

An application's own options below the file list (`extra_widget`, or the choices
of `GtkFileChooserNative`) cannot be part of Qt's dialog. They appear in a small
window after it. `GTK_QT_FILE_DIALOG_EXTRAS` changes that: `skip` leaves them as
they are, `gtk` shows GTK's dialog for such applications.

Not covered:

- GTK 4. It asks xdg-desktop-portal, which has a Qt dialog on Plasma and LXQt.
- Applications with a file chooser built into a window of their own
  (`GtkFileChooserWidget`), such as GIMP.
- Previews that an application draws in the dialog.
- Applications that bring their own GTK (Flatpak, Snap, AppImage).

## Theme engines

GTK 3 has only CSS themes since 3.14. The branch `theme-engine` lets a module draw instead: with
`GTK3_THEME_ENGINE=FILE.so`, that module supplies the theme's CSS (sizes, colors, fonts) and is offered each
box before GTK draws it. The interface is described in [gtk/gtkthemeengine.h](../gtk/gtkthemeengine.h). Without
that variable, GTK draws as ever. No module is included here.

## Tests

```
file-picker/tests/run 3 file-picker/build/lib
```

They put a script in place of the Qt program, and check what it is asked and what the application gets, for each
way of showing a file dialog. They need Xvfb and do not touch the desktop.

## How the two talk

GTK starts `gtk-qt-file-dialog` (or `GTK_QT_FILE_DIALOG_PROGRAM`) with a socket
as its standard input. Each line is a key, or a key and a value with URI escapes.

| From GTK | |
| --- | --- |
| `mode=` | `open`, `save`, `folder` or `create-folder` |
| `title=`, `accept=` | of the window and its button |
| `name=`, `class=` | of the application |
| `parent=` | `x11:` and the window in hexadecimal, or `wayland:` and an xdg-foreign handle |
| `folder=`, `file-name=`, `select=` | where to start |
| `filter=`, then `glob=` and `mime=` | one for each filter; `selected-filter=` by number |
| `shortcut=`, `scheme=` | places; URI schemes the application can open |
| `modal`, `multiple`, `hidden`, `confirm`, `no-new-folders` | `=1` if so |
| `show` | the end of the request |
| `raise` | later: bring the dialog to the front |

The answer is `file=` for each file, `folder=` and `filter=`, then `accept`; or
`cancel`. If the socket closes, the program ends.

## License

LGPL-2.1-or-later, as GTK ([COPYING](../COPYING)).
