# favdir

A small desktop app that keeps a list of the folders you use most, and opens each one in the
tool you need with one click or one key. It runs on Windows and macOS.

Website and downloads: <https://rrgmc.github.io/favdir/>

![The favdir window on Windows, with folders in the High, Medium and Low sections](docs/screenshot.png)

![The favdir window on macOS](docs/screenshot-macos.png)

- Folders sit in **High**, **Medium** and **Low** sections, on an **Active** and an
  **Inactive** tab. Move them between sections and tabs by dragging or with the keyboard.
- Each folder shows numbered **actions**. favdir starts with "Explorer" (or "Finder") and
  "Terminal"; add any command you like, such as Claude Code or VS Code. In a command,
  `{path}` and `{name}` are replaced by the folder's path and name, and `{path:url}` and
  `{name:url}` by URL-encoded versions of them. Actions come from a
  shared library, either on all folders or added to chosen ones, or belong to a single
  folder.
- Each folder can show an **icon**, such as a project's logo: pick one of the bundled icons
  or an image file, or let favdir find the likely images in the folder.
  Folders without one show a plain box.
- Closing the window keeps favdir in the system tray (the menu bar on macOS, where it also
  leaves the Dock until the window shows again). A **global hotkey** shows or hides it from
  any application.
- Settings can **start favdir when you sign in** (on macOS 13 and later). It then starts
  hidden in the tray or menu bar.
- favdir **tells you when a new version is out**: it looks once a day (turn it off in
  Settings), and **Help > Check for updates** looks now. It only shows a notice with a download
  link; it never downloads or installs anything by itself.

## Keyboard

| Key | Effect |
|---|---|
| Ctrl+Shift+F (Windows), ⌃⇧F (macOS) | Show or hide favdir from anywhere; change it in Settings |
| Type | Filter by name or path |
| Down (in the filter) | Move into the list |
| Enter (in the filter) | Run the first action of the first match |
| Up, Down | Move through the folders, across sections |
| Shift+Up, Shift+Down | Select several folders |
| Ctrl+A | Select every folder on the tab |
| Enter | Run the first action |
| 1 to 9 | Run that action |
| Ctrl+1, Ctrl+2, Ctrl+3 | Move the folder to High, Medium or Low |
| Ctrl+Shift+Up, Ctrl+Shift+Down | Move the folder up or down in its section |
| Ctrl+I | Move the folder between Active and Inactive |
| Ctrl+Tab (⌃Tab on macOS) | Switch between Active and Inactive |
| Ctrl+N | Add a folder |
| Ctrl+C | Copy the folder's full path to the clipboard |
| F2 | Edit the folder and its actions |
| Delete | Remove the folder from the list (the folder itself is not touched) |
| Esc | Clear the filter, or hide the window |

On macOS, Ctrl in this table means ⌘, except where noted.

You can also drag folders from Explorer or Finder onto a section to add them.

## Several folders at once

Ctrl+click (⌘-click on macOS) adds a folder to the selection or takes it out, also in another
section; Shift+click selects a range. Enter, the number keys and the right-click menu then run an
action on every selected folder; with several, they offer only the actions all of them have.
Moving them (Ctrl+1 to Ctrl+3, Ctrl+I), copying their paths (one per line), removing them and
showing or hiding library actions apply to all of them. Edit and Move up / Move down need a
single folder. Clicking a button on a folder runs that action on that folder alone.

## Actions

Actions live in the **action library** (Tools > Action library). Each library action is
either:

- **All folders**: it appears on every folder. A folder can hide it.
- **Optional**: it appears on no folder until you add it to one. Use this for tools that only
  some folders need, such as "Open in PyCharm" or "Run the dev server".

Click a button on a folder to run its action. A middle click, Ctrl+click on Windows or Cmd+click
on macOS runs it and also hides the favdir window.

Reorder actions in either table by dragging a row, with Move up / Move down, or with
Ctrl+Shift+Up and Ctrl+Shift+Down. The buttons on a folder are numbered in this order:
library actions first, then the folder's own.

To show or hide library actions on one folder, press F2, or right-click the folder and use
**Library actions**. A folder can also have actions of its own, which no other folder sees.

When a folder is in a git repository, its right-click menu also has **Open on GitHub** (or
GitLab, Bitbucket, Azure DevOps, or the remote's host), which opens the repository's page in
your browser, and **Copy GitHub URL**, which copies that page's address to the clipboard. With
several remotes, **Open source page** and **Copy source page URL** list each one, `origin` first.

**Git pull**, in the same menu, runs `git pull --ff-only` in the background, and the status bar shows
what changed or why the pull failed. It only moves the branch forward: when you and the remote both
have new commits, it changes no files and tells you. With several folders selected, it pulls them one
after another. It needs `git`, and cannot ask for a password: use a credential helper or an SSH agent.

Every action has:

- a **name**, shown on its button;
- an optional **icon**. Click the **Icon** cell to pick one of the bundled icons: general icons, and
  the logos of brands and AI tools such as Claude, ChatGPT, Gemini and Antigravity. **Icon only**
  hides the name on the button; pointing at the button still shows it;
- a **command**, for example `code "{path}"`. Commands start in the folder. The command
  `@open` opens the folder in Explorer or Finder;
- a **Shell** option, which runs the command through `cmd /c` (Windows) or `/bin/sh -c`
  (macOS). Use it for scripts, `.cmd` files, pipes or `&&`.

### Placeholders

favdir replaces these placeholders in a command before it runs:

| Placeholder | Replaced by |
|---|---|
| `{path}` | The folder's path, with `\` on Windows and `/` on macOS |
| `{name}` | The folder's name |
| `{path:url}` | The path, URL-encoded |
| `{name:url}` | The name, URL-encoded |

The URL-encoded forms are for links and query strings. They keep letters, digits and
`- . _ ~`, and encode everything else, including `/`, `\`, `:` and spaces. Accented and other
non-ASCII characters are encoded as UTF-8. For example, `C:\Users\me\São Paulo` becomes
`C%3A%5CUsers%5Cme%5CS%C3%A3o%20Paulo`.

favdir replaces placeholders once. If a folder's name contains `{path}`, that text stays as it
is. Other text in braces is left alone.

Examples that use URL-encoded placeholders:

| Name | Windows command | macOS command |
|---|---|---|
| Open in Claude Desktop | `rundll32 url.dll,FileProtocolHandler "claude://code/new?folder={path:url}"` | `open "claude://code/new?folder={path:url}"` |
| Search the folder name | `rundll32 url.dll,FileProtocolHandler "https://www.google.com/search?q={name:url}"` | `open "https://www.google.com/search?q={name:url}"` |

The **Open a link** template in the **Add** menu writes these commands. On Windows, open a
link with `rundll32 url.dll,FileProtocolHandler`, without **Shell**. It
starts the link's app without a console window, including apps installed from the Microsoft
Store, such as Claude Desktop. Do not use `explorer`, which opens a File Explorer window
instead of Store apps' links. Avoid `cmd /c start` with **Shell**: `cmd` treats text between
two `%` signs as an environment variable and can change the encoded link.

On Windows, commands get the environment variables as they are set in Windows when the action
runs. A change to `PATH` therefore takes effect without restarting favdir.

The **Add** button in either table has templates for common commands. Each one asks for what
it needs and fills in an ordinary action, which you can then edit:

- **Open with application**: pick an app (`.app` on macOS, `.exe`, `.cmd` or `.bat` on
  Windows). On macOS this writes `open -na "/Applications/App.app" "{path}"`.
- **Terminal in folder**: Terminal on macOS; Windows Terminal (`wt -d "{path}"`) or `cmd` on
  Windows.
- **Terminal running a command**: opens a terminal in the folder and runs a command in it, such
  as `claude`. On Windows this writes `wt -d "{path}" cmd /k claude`; on macOS, an `osascript`
  command for Terminal.
- **iTerm in folder** and **iTerm running a command**: the same for iTerm2, shown on macOS
  when iTerm2 is in `/Applications` or `~/Applications`.
- **Open a link**: opens a link with the app registered for it, such as
  `claude://code/new?folder={path:url}` for Claude Desktop. On Windows this writes
  `rundll32 url.dll,FileProtocolHandler "<link>"`; on macOS, `open "<link>"`.
- **Run a command in the background**: a **Shell** command with no window, such as
  `./build.sh`.

When an action fails, the status bar shows why. A command that cannot start reports this at
once. A **Shell** command reports its exit code and error output when it exits with an error.
If the window is hidden, the message appears as a tray notification.

On Windows, the default Terminal action opens Windows Terminal (`wt -d "{path}"`) when it is
installed, and a classic `cmd` console otherwise. Windows Terminal ships with Windows 11 and is
a Microsoft Store app on Windows 10.

### Example actions

| Name | Windows command | macOS command | Shell |
|---|---|---|---|
| VS Code | `code "{path}"` | `open -a "Visual Studio Code" "{path}"` | Windows only |
| Git Bash | `"C:\Program Files\Git\git-bash.exe" --cd="{path}"` | | |

The templates above cover terminals and most applications. On Windows, `code` is a `.cmd`
script, so it needs **Shell**. On macOS, apps started from the Dock do not see your shell's
`PATH`, so `open -a` is more reliable than `code`.

## Icons

Press F2 on a folder to set its icon:

- **Bundled…** lists the icons that come with favdir, with a search: general icons, such as a
  briefcase or a camera, and the logos of brands and AI tools. They are the same as for actions.
  General icons take the text color, so they show in light and dark mode.
- **Choose file…** picks any image file, in or outside the folder.
- **Find in folder…** lists the images in the folder that look like its icon, likeliest first:
  `docs/icon.png` or `docs/icon.svg`, the standard place for a copy of a repository's icon, then
  files named like `icon`, `logo` or `favicon`, files in folders named that way (such as
  `assets/icons/`), files named after the folder, and an Android app's launcher icon
  (`ic_launcher` in `res/mipmap-*`). It looks a few levels deep and skips hidden, build and
  dependency folders such as `node_modules`.
- **Remove** goes back to the placeholder box.

**Tools > Find missing icons…** does the same search for every folder that has no icon or shows a
bundled one, and lists the likeliest image for each. Folders with no icon start checked. Those with a
bundled icon start unchecked and keep it unless you check them. To pick another image, select a folder
and press **Choose another…** (or double-click it), which lists the other images found there.
**Set icons** applies the checked ones.

favdir reads SVG, PNG, ICO, ICNS, WebP, JPEG, GIF and BMP files; from an `.ico` or `.icns` with
several sizes it takes the one that fits best. It also draws Android's XML icons: vector
drawables, and adaptive icons, shown with rounded corners as a launcher shows them. An icon inside the folder is saved relative to it, so it follows the folder when
you change its path.

Folders without an icon show a box a shade off the row background. **Placeholder colour**, below
the icon in the same dialog, gives that folder's box another colour, and **Use automatic** brings
the shade back.

## Selecting a folder from other programs

`favdir --select <path>` shows favdir with that folder selected, on its tab, clearing the filter
when it hides the folder. A folder that is not in the list yet is offered to be added, to the
current tab and section. When favdir is already running, the new process passes the path on to
it and exits, so the window comes forward with the folder selected; otherwise favdir starts with
it. A relative path is taken from the current folder.

Any program or script can use it. Some examples:

- On Windows, a shortcut in `shell:sendto` with the target
  `"C:\Program Files\favdir\bin\favdir.exe" --select` adds **Send to > favdir** to folders in
  Explorer.
- On macOS, the program inside the bundle takes the option, not `open -a`, which does not pass
  options on to a running app: `/Applications/favdir.app/Contents/MacOS/favdir --select "$PWD"`.

## Data

Folders, actions and settings are saved as JSON:

- Windows: `%APPDATA%\favdir\favdir\favdir.json`
- macOS: `~/Library/Application Support/favdir/favdir/favdir.json`

### Test mode

`favdir --data <folder>` runs a test copy beside the installed favdir: its data
(`favdir.json`) and its settings (window position, update checks, in an INI file) live in
`<folder>`, its window title and tray say `favdir (test: <folder>)`, and it leaves "Start favdir
when I sign in" alone. `FAVDIR_DATA_FILE` alone does the same, with that file's folder.
`task run` starts a test copy with its data in the build folder. The global hotkey is shared:
while the installed favdir holds it, the test copy reports it as taken.

The update check keeps the time of the last check and a skipped version with the window
position (the registry on Windows, `~/Library/Preferences` on macOS). It fetches
`https://github.com/rrgmc/favdir/releases/latest/download/update.json`, which each release
attaches; `FAVDIR_UPDATE_URL` points it at another URL or a local file, for testing.

## Building

### What you need

| | Windows | macOS |
|---|---|---|
| Compiler | Visual Studio 2022 or its Build Tools, with "Desktop development with C++" | Xcode Command Line Tools (`xcode-select --install`) |
| Tools | CMake 3.25 or later | CMake 3.25 or later and Ninja (`brew install cmake ninja`) |
| Qt download | [uv](https://docs.astral.sh/uv/) | [uv](https://docs.astral.sh/uv/) |

### Steps

1. Download Qt. The script fetches the prebuilt Qt 6.10.3 base module (about 300 MB) into
   `.qt/` with [aqtinstall](https://github.com/miurahr/aqtinstall). It needs no Qt account and
   runs only once.

   To share one Qt between projects, set the `QT_ROOT` environment variable to a folder in
   aqtinstall's layout (`<root>/6.10.3/msvc2022_64` or `<root>/6.10.3/macos`) before you run the
   script and configure. The script then uses Qt from there, or downloads it there.

   ```sh
   scripts/setup.ps1     # Windows (PowerShell)
   sh scripts/setup.sh   # macOS
   ```

2. Configure, build and test. Use the preset `windows` or `macos`.

   ```sh
   cmake --preset windows
   cmake --build --preset windows
   ctest --preset windows
   ```

   The app is in `build/windows/bin/Release/favdir.exe`, or
   `build/macos/bin/Release/favdir.app`.

3. Package. This copies the app and the Qt libraries it needs into one folder. The prefix must
   be an absolute path.

   ```sh
   cmake --install build/windows --config Release --prefix "$PWD/dist"
   ```

The executable icon comes from `resources/favdir.ico` and `resources/favdir.icns`. Both are
generated from the drawing in `src/ui/Icons.cpp`; after changing it, rebuild them with
`cmake --build --preset windows --target make_icons`, then run
`build/windows/bin/Release/make_icons resources`.

The screenshots above are `docs/screenshot.png` (Windows) and `docs/screenshot-macos.png`
(macOS), drawn with made-up folders by the `make_screenshot` target. After changing the look of
the window, rebuild it with `cmake --build --preset windows --target make_screenshot`, then run
`build/windows/bin/Release/make_screenshot docs/screenshot.png`. On macOS, use the `macos`
preset and `docs/screenshot-macos.png`; the tool captures the window with `screencapture`, so
the terminal needs the Screen Recording permission.

### Tasks

`Taskfile.yml` wraps the steps above for [Task](https://taskfile.dev). Each task uses the
preset for the current platform. Run `task --list` to see them all.

```sh
task test         # download Qt if needed, configure, build and test
task run          # start favdir with a scratch data file in the build folder
task install      # copy the app and the Qt libraries into dist/
task package      # make the Windows setup or the macOS disk image
task icons        # regenerate the icon files
task screenshot   # regenerate the screenshot of the current platform
```

### Windows setup

With [NSIS](https://nsis.sourceforge.io/) installed, `cpack` builds `favdir-<version>-win64.exe`
from a Release build:

```sh
cd build/windows
cpack -C Release
```

The setup installs favdir with the Qt and Visual C++ runtime libraries it needs, adds a Start
menu entry, and on its last page offers to run favdir and to start it when you sign in. favdir
then starts hidden in the tray (`favdir --hidden`). The same option is in favdir's Settings.
When you install a new version over an old one, the sign-in option keeps its current setting.

### macOS disk image

`cpack` builds `favdir-<version>-macos.dmg` from a Release build:

```sh
cd build/macos
cpack -C Release
```

The disk image holds `favdir.app`, with the Qt libraries it needs, and a link to the
Applications folder. Drag the app onto the link to install it.

This disk image is signed ad hoc, not with an Apple Developer ID, and it is not notarised. The
first time you start a downloaded copy, macOS refuses to open it. Open System Settings > Privacy &
Security and click **Open Anyway** next to the message about favdir.

### Notarised macOS disk image

`scripts/release-macos.sh` builds a disk image that macOS opens without a warning. It runs on a
Mac with a "Developer ID Application" certificate in the keychain. It builds and tests favdir in
`build/macos-release`, signs the app and the disk image with the certificate, has Apple notarise
the disk image, and staples the notarisation ticket to it.

Store your notarisation credentials once. The password is an app-specific password from
[account.apple.com](https://account.apple.com):

```sh
xcrun notarytool store-credentials favdir --apple-id <Apple ID> --team-id <team ID>
```

Then build the disk image. `--upload` attaches it to the GitHub release `v<version>` and replaces
the one there:

```sh
sh scripts/release-macos.sh 1.0.0 --upload
```

### Releases

Pushing a tag `vX.Y.Z` runs the release workflow. It builds and tests favdir with that version,
makes the Windows setup and the notarised macOS disk image, then publishes a GitHub release for
the tag with both attached. The macOS job runs `scripts/release-macos.sh` with these secrets of the `release`
environment:

| Secret | Value |
|---|---|
| `MACOS_CERTIFICATE_P12` | The Developer ID Application certificate and its private key, exported as a `.p12` file, in base64 |
| `MACOS_CERTIFICATE_PASSWORD` | The password of the `.p12` file |
| `NOTARY_API_KEY` | The contents of an App Store Connect API key file (`AuthKey_<key ID>.p8`) |
| `NOTARY_API_KEY_ID` | The key ID of that API key |
| `NOTARY_API_ISSUER` | The issuer ID shown above the list of API keys in App Store Connect |

The environment accepts only `v*` tags and `master`, so other branches cannot use the secrets.

To change the Qt version, edit the version at the top of both setup scripts and in
`CMakePresets.json`.

## License

favdir is released under the [MIT License](LICENSE).

The bundled icons come from [Lucide](https://lucide.dev), [Simple Icons](https://simpleicons.org) and
[Lobe Icons](https://github.com/lobehub/lobe-icons), under
[their own licences](resources/actionicons/LICENSES.txt). The brand logos are trademarks of their owners.

## Author

Rangel Reale (<realerangel@gmail.com>)
