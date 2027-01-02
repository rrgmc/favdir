# Changelog

All notable changes to this project are documented here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and versions follow
[Semantic Versioning](https://semver.org/).

## [1.20.0] - 2027-01-02

### Added

- The right-click menu of a folder in a git repository has **Copy GitHub URL** (or GitLab, Bitbucket,
  Azure DevOps, or the remote's host), which copies the address of the repository's web page. With
  several remotes, **Copy source page URL** lists each one.

## [1.19.1] - 2027-01-01

### Changed

- **Find in folder…** and **Find missing icons…** now put a folder's `docs/icon.png` or `docs/icon.svg` first.

## [1.19.0] - 2026-12-31

### Changed

- On macOS a click on the Dock icon and Cmd+Tab go to the desktop that the window is on, as for other apps. The menu bar icon and the hotkey still bring the window to the desktop you are on.

### Fixed

- **Tools > Find missing icons…** also looks in folders that show a bundled icon. They start unchecked,
  so a folder keeps its bundled icon unless you check it.

## [1.18.0] - 2026-12-30

### Added

- Folders can show one of the bundled icons that actions have: general icons and brand logos, with a
  search. Press F2 on a folder and click **Bundled…**, next to **Choose file…** (formerly
  **Choose…**).

## [1.17.0] - 2026-12-22

### Added

- Actions can have an icon, shown with the name or instead of it. Pick one from more than 5,000 bundled icons, which include the logos of AI tools such as Claude, ChatGPT, Gemini and Antigravity.
- The right-click menu of a folder in a git repository has **Git pull**, which updates the folder in the background and shows the result in the status bar. It also works on several selected folders.

## [1.16.0] - 2026-12-21

### Fixed

- The window hidden to the tray comes back on its own monitor after a monitor was switched off or taken by a KVM switch while it was hidden.
- The Action library dialog opens tall enough for its text, table and buttons with larger text, as on macOS.

## [1.15.2] - 2026-12-17

### Changed

- Move to no longer scrolls the list to the moved folders; the list stays where it was.

## [1.15.1] - 2026-12-17

### Added

- Select several folders with Ctrl+click (⌘-click on macOS), Shift+click, Shift+arrows or Ctrl+A,
  and run an action, move, make inactive, copy the paths of or remove all of them at once. The
  right-click menu lists the actions they all share.

## [1.15.0] - 2026-12-17

### Added

- `favdir --select <path>` brings favdir forward with that folder selected, and offers to add it
  when it is not in the list yet. Other programs and scripts can use it, such as a **Send to**
  shortcut in Explorer.

## [1.14.2] - 2026-12-16

### Fixed

- The window remembers where it was for each monitor setup, so it no longer opens on another
  monitor after one was switched to another computer (a KVM or HDMI switcher) or had not woken
  yet. A place saved for monitors that are gone is moved onto the ones there are.

## [1.14.1] - 2026-12-16

### Fixed

- On macOS, folder icons from Android XML files (vector drawables and adaptive icons) and SVG
  files show again: the app now includes the image plugin that reads them.

## [1.14.0] - 2026-12-16

### Added

- **Tools > Find missing icons…** looks for an icon in every folder that has none and lists the
  suggestions, all checked: uncheck the ones you do not want, or choose another of the images
  found in a folder, then set them all at once.

## [1.13.2] - 2026-12-16

### Added

- Test mode: `favdir --data <folder>` runs a copy beside the installed favdir, with its own
  data and settings in that folder, "test" and the folder in its title and tray, and no change
  to starting at sign-in.

### Changed

- The default global hotkey is now Ctrl+Shift+F on Windows (was Alt+Shift+F) and Control+Shift+F
  on macOS (was Control+Option+F). It applies to new installations; a hotkey already saved in
  Settings is kept.

## [1.13.1] - 2026-12-16

### Added

- **Find in folder…** finds an Android app's launcher icon (`ic_launcher` in `res/mipmap-*`), and
  favdir draws Android's XML icons: vector drawables, and adaptive icons with rounded corners.

### Changed

- The placeholder box colour is now set per folder, under the icon in the folder dialog (F2),
  instead of once for all folders in Settings. A colour chosen in Settings carries over to every
  folder that has none of its own.

### Fixed

- An `.icns` icon showed blurred on Windows: favdir drew its smallest image scaled up. It also
  ranked above the project's `.ico` in **Find in folder…**; now each system's own format comes
  first (`.ico` on Windows, `.icns` on macOS).

## [1.13.0] - 2026-12-16

### Added

- Each folder can show an icon at the start of its row: choose an image file, or let **Find in
  folder…** list the images in the folder that look like its icon (named like `icon`, `logo` or
  after the folder). Folders without one show a placeholder box, whose colour Settings can change.
- Folder icons can also be SVG, ICNS or WebP files, so **Find in folder…** lists them too.

## [1.12.1] - 2026-12-15

### Added

- Ctrl+click (Cmd+click on macOS) on a folder's action button runs the action and hides the
  favdir window, like a middle click.

## [1.12.0] - 2026-12-14

### Added

- A middle click on a folder's action button runs the action and hides the favdir window.

## [1.11.0] - 2026-12-11

### Added

- Right-clicking a folder inside a git repository offers to open its page on GitHub, GitLab,
  Bitbucket, Azure DevOps or another host in the browser.

### Fixed

- On Windows with several monitors, dialogs open on the monitor of the favdir window, and the
  window reopens on the monitor it was on, also after favdir started at sign-in before every
  monitor was on.

## [1.10.0] - 2026-11-28

### Added

- favdir tells you when a new version is out: it checks once a day (Settings can turn this off), and Help > Check for updates checks now. The notice links to the download for your platform and can skip a version.
