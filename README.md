<div align="center">

<img src="data/snuffle.svg" width="96" alt="Snuffle icon">

# Snuffle

**A fast, Finder-style file manager for Linux.**<br>
Snuffle sniffs out your files, repos, servers and databases, all in one small native window.

[![Release](https://img.shields.io/github/v/release/DerDieDasLian/snuffle?label=Release&color=2f9e5b)](https://github.com/DerDieDasLian/snuffle/releases/latest)
[![Tests](https://github.com/DerDieDasLian/snuffle/actions/workflows/tests.yml/badge.svg?branch=main)](https://github.com/DerDieDasLian/snuffle/actions/workflows/tests.yml)
[![License: GPL-3.0-or-later](https://img.shields.io/badge/License-GPL--3.0--or--later-2f9e5b)](LICENSE)

[Why Snuffle](#why-snuffle) · [Install](#install) · [Keyboard](#keyboard) · [Issues](#before-you-open-an-issue) · [Deutsch](README.de.md)

<picture><source media="(prefers-color-scheme: dark)" srcset="docs/img/dark.png"><img src="docs/img/light.png" width="880" alt="Snuffle with two folders side by side, an unfolded folder, Git status and coloured tags"></picture>

</div>

## Why Snuffle

- **It opens right away.** The window is there in 61 ms, and a folder with 100,000 files is ready in 0.2 seconds. [Compared with Dolphin, Nautilus and others](#numbers).
- **It looks like Finder, on Linux.** Unfolding folders, path bar, coloured tags, light and dark. One clean list view instead of five half-used ones.
- **Or not like Finder at all.** “Flat” has its own colours, line icons and window buttons on the right. “Expressive” follows Material 3, with round shapes and colours made from your accent.
- **Look inside with the space bar.** Pictures, videos, music, PDFs and text open in Quick Look. Press `E` to draw, highlight, crop, fill in forms or rearrange PDF pages. [Limits](#quick-look).
- **Two folders, no mouse needed.** Split view is one key away (`Ctrl+T`), and every action has a key you can change.
- **Git where your files are.** Clone or create repositories, publish them to GitHub, see what changed line by line, switch branches, fetch, pull, push, merge and solve conflicts without leaving the folder. Commit single parts of a file, discard changes, undo or change commits, and set unfinished work aside.
- **Servers feel like folders.** SFTP, FTP, Windows shares and S3 storage such as Hetzner Object Storage open in the same list.
- **Databases included.** PostgreSQL, MySQL, MariaDB and SQLite files. Paste a connection link from Neon, Supabase or similar, browse tables, edit rows or run SQL. Connections are read-only until you allow writing.
- **A file chooser for your other apps.** Make Snuffle the default, and apps that use the desktop portal open and save files through its small chooser window. [Details](#use-it-as-your-default).
- **Careful with your data.** Half-copied files never appear under their real name, nothing is overwritten without asking, and replaced files go to the trash where there is one.
- **Yours to adjust.** More than 100 settings plus every shortcut. Hide what you don't need, move and rename sidebar entries, pick your own colours, and share the result as a file.
- **AI agents, if you want them.** Claude Code and other MCP programs can see what you have open and point you to a file. Off by default. [Details](#ai-agents).
- **English and German.** More languages are easy to add, see [CONTRIBUTING.md](CONTRIBUTING.md#translating).
- **No account, no tracking, no ads.** Snuffle only talks to the servers you connect to, and asks GitHub once a day for updates. You can turn that off.

**Snuffle is probably not for you if** you want icon or gallery views, or plugins.

<img src="docs/img/git.png" width="880" alt="Git panel with local and remote branches">

<img src="docs/img/database.png" width="880" alt="A database table opened like a folder">

<img src="docs/img/quicklook.png" width="880" alt="Quick Look in edit mode, with an arrow, a circle and a note drawn on a picture">

<img src="docs/img/expressive.png" width="880" alt="The Expressive style with violet tones and round shapes">

<img src="docs/img/flat.png" width="880" alt="The Flat style with green accents, line icons and the path at the top">

## Install

```sh
curl -fsSL https://snuffle.whirlybyte.dev/install.sh | sh
```

This installs the packages Snuffle needs with your package manager, then Snuffle itself into `~/.local`. Only the packages need your password. Run it again to update, or with `| sh -s -- --uninstall` to remove Snuffle. [Read the script](website/install.sh) first if you like.

It needs x86_64 and Arch, Debian 12, Ubuntu 24.04, Fedora, openSUSE Tumbleweed or a relative that is at least as new.

### Build it yourself

You need Qt 6.4 or newer and a C++20 compiler. On Arch and relatives:

```sh
sudo pacman -S --needed base-devel git qt6-base qt6-svg qt6-translations libarchive postgresql-libs sqlite libsecret glib2 gvfs
git clone https://github.com/DerDieDasLian/snuffle && cd snuffle
qmake6 && make -j$(nproc)
make install      # installs to ~/.local, no root needed
```

On Debian and Ubuntu the packages are `g++ make pkg-config git qmake6 qt6-base-dev libqt6svg6-dev libgl-dev libarchive-dev libpq-dev libsqlite3-dev libsecret-1-dev`.

Optional, for S3 storage: `rclone`. For previews: `poppler` (PDF), `poppler-glib` (edit and search PDFs), `mpv` (play video and music), `ffmpegthumbnailer` (video), `ffmpeg` (music covers). For Windows shares: `gvfs-smb`. To list and create repositories on GitHub: `github-cli` (`gh`). For MySQL and MariaDB: `mariadb-libs`.

Start it with `snuffle`, or `./snuffle` without installing.

### Updates

Installed in your home folder, Snuffle updates itself from the GitHub releases: it checks the file against its checksum, makes sure it starts, and only then replaces the old one. If your package manager installed Snuffle, updates come from there. See the [changelog](CHANGELOG.md).

## Keyboard

| Key | Action |
| --- | --- |
| Type anything | Filter the current folder |
| `→` / `←` | Unfold and fold folders |
| `Enter`, `Backspace` | Open, go up |
| `Tab` | Switch to the other half |
| `Space` | Quick Look |
| `E` | Edit in Quick Look |
| `Ctrl+F` | Search in subfolders |
| `Ctrl+G` | Git panel |
| `Ctrl+Shift+G` | Add a repository |
| `F5` / `F6` | Copy / move to the other half |
| `Ctrl+1` to `Ctrl+7` | Tags |
| `Ctrl+,` | Settings |

`F1` shows all of them.

## Use it as your default

Settings → Default app has three switches, all off at first:

- **Open folders with Snuffle:** when another app opens a folder.
- **“Show in folder” opens Snuffle:** for example after a download.
- **File chooser for other apps:** apps that use `xdg-desktop-portal` show Snuffle's chooser. The portal has to restart once for this, which ends a running screen share, so Snuffle asks first.

Switching one off brings back what was set before. Some apps only use the portal when told to, and apps with their own built-in dialog keep it.

## AI agents

Agents can already read your files through a terminal. What they can't know is what you are looking at. Snuffle fills that gap over [MCP](https://modelcontextprotocol.io):

- see the open folders, the selection and your tags,
- show you a file by selecting it in the window (agents can't open, change or delete files through Snuffle),
- read databases you share by right-click, without ever seeing the password,
- change databases where you allow that too. Snuffle shows you the exact command and, where it can, the number of rows, and waits for your yes. You can also let it ask only for risky changes, never ask, or block changes completely.

Turn it on under Settings → AI agents, then connect Claude Code:

```sh
claude mcp add snuffle -- ~/.local/bin/snuffle --mcp
```

The same page can install a skill that teaches Claude Code when to use Snuffle and how to change data carefully.

It only works while Snuffle is open, and the settings page lists what agents did last. Whatever an agent reads goes to the AI provider it uses, so only share databases where that is fine.

## Good to know

- Settings are stored in `~/.config/snuffle/snuffle.conf`. Snuffle never writes passwords there. Server logins are handled by gvfs. Database passwords are asked for each time or, if you tick the box, stored in your system keyring. `~/.pgpass` works too.
- Editing rows needs a primary key, so Snuffle always knows exactly which row it changes.
- Tags are saved on the file itself (`user.xdg.tags`), in the same place Dolphin uses.
- There is no undo yet. Deleted files can be restored from the trash.

## Before you open an issue

Snuffle is a side project by one person. My main project is [Since Us](https://github.com/DerDieDasLian/sinceus), and that is where most of my time goes. **I can only read and answer some of the issues, and it may take a long time.** Please don't take silence personally.

What helps most: a small pull request with a clear description. And because Snuffle is free software, you are always welcome to fork it. More in [CONTRIBUTING.md](CONTRIBUTING.md).

## Quick Look

Saving replaces the file and moves the old version to the trash. If there is no trash, for example on some network drives, Snuffle changes nothing and you can save a copy instead.

- Searching, filling in and editing PDFs needs Poppler 25.06 or newer. Debian 12 and 13 and Ubuntu 24.04 have an older one, so PDFs can only be viewed there.
- Notes and highlights in PDFs are normal PDF annotations, so other programs can read them.
- Pictures lose their camera details (EXIF) when you save them. Animated pictures can't be edited.
- Moving, removing or adding PDF pages can turn round option buttons in forms into plain pictures. Fill in the form first.
- Digital signatures in a PDF become invalid when you change it.

## Numbers

Snuffle 0.7.2 next to other file managers, measured on 26 December 2026. Less is better, the best value in each column is bold.

| | Start | Memory | Open 100,000 files | Memory with 100,000 files |
| --- | ---: | ---: | ---: | ---: |
| **Snuffle 0.7.2** | 61 ms | 29 MB | **0.20 s** | **64 MB** |
| Dolphin 26.12.0 | 99 ms | 47 MB | 1.2 s | 161 MB |
| Nautilus 51.2 | 289 ms | 96 MB | 1.7 s | 272 MB |
| PCManFM-Qt 2.5.0 | **47 ms** | **20 MB** | 1.7 s | 431 MB |
| Thunar 4.20.11 | 162 ms | 32 MB | 5.5 s | 341 MB |
| Nemo 6.8.7 | 293 ms | 39 MB | 8.1 s | 463 MB |

### Everyday use

The same versions, controlled with real key presses:

| | Open `/usr/bin` by path | Copy 1,000 files | Copy 1 GB to another file system | Move 1,000 files to the trash | Processor time for 20 pages | Memory afterwards |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| **Snuffle** | **13 ms** | 36 ms | 206 ms | **42 ms** | **78 ms** | **39 MB** |
| Dolphin | 241 ms | **29 ms** | **200 ms** | 761 ms | 487 ms | 80 MB |
| Nautilus | 538 ms | 50 ms | **200 ms** | 110 ms | 407 ms | 133 MB |
| PCManFM-Qt | 24 ms | 47 ms | **200 ms** | 114 ms | 139 ms | 64 MB |
| Thunar | 383 ms | 1227 ms | 206 ms | 895 ms | 197 ms | 57 MB |
| Nemo | 775 ms | 56 ms | 203 ms | 102 ms | 218 ms | 70 MB |

Median of 5 runs on an invisible sway desktop. Opening `/usr/bin` (about 3,500 entries) counts from pressing Enter until the program is done, accurate to about 10 ms. The 1,000 files (31 MB) stay on one Btrfs disk, where a program can share the data instead of copying it. The 1 GB file goes to a RAM disk, so a real disk will be slower for all of them. Programs ran with their default view: a list in Snuffle, icons in the others. Searching, renaming, previews and the mouse are not part of this.

### How the first table was measured

- **Computer:** Intel Core i5-13400F, 32 GB of memory, GeForce RTX 4060 Ti, Arch-based Linux 7.3.9, Qt 6.12.1, GTK 4.24.2. Every program ran with fresh settings in its own session on an invisible Wayland desktop (Weston).
- **Start:** from the command to the first drawn frame, in an empty folder. Median of 20 starts, with files already cached by the system.
- **Open 100,000 files:** from the command until the program needed no more processor time. Programs may show the first files earlier. Median of 4 runs with empty files on a RAM disk. The others have an icon and a list view, so I measured both and used the faster one. Snuffle only has a list.
- **Memory:** proportional set size (PSS), which splits shared libraries between the programs that use them. System monitors often show more. For Snuffle that is 67 MB resident memory (RSS) in an empty folder.
- **What it leaves out:** a first start after booting, slow disks, network folders and previews. Other computers and versions will give other numbers.

### Why others win some of these

Snuffle is not first everywhere, and here is why:

- **PCManFM-Qt starts faster (47 against 61 ms).** Even an almost empty Qt window needs 22 ms on this computer, Snuffle 45 ms (both without a screen, so less than in the table). About 6 of the extra 23 ms pass before Snuffle's own code runs. That is where Linux loads it with its libraries, including the ones for databases, archives and passwords. The other 17 ms mostly build its own look and the window. PCManFM-Qt uses the look of the system and has fewer built-in features, which is probably the reason. I did not measure inside it.
- **PCManFM-Qt needs less memory in an empty folder (20 against 29 MB).** Probably for the same reason.
- **Dolphin copies 1,000 small files faster (29 against 36 ms).** Snuffle writes every file under a temporary name first and renames it when it is complete, so an interrupted copy never leaves half a file under the real name. That costs about 9 ms for 1,000 files. I kept it on purpose.
- **Copying 1 GB (200 against 206 ms)** is practically the same for all six.

[tests/why.py](tests/why.py) measures the empty window and the temporary names.

### Check it yourself

| What | Script | Every single result |
| --- | --- | --- |
| Start | [compare.py](tests/compare.py) `start` | [start.jsonl](tests/results/start.jsonl) |
| Memory in an empty folder | [compare.py](tests/compare.py) `empty` | [empty.jsonl](tests/results/empty.jsonl) |
| 100,000 files | [compare.py](tests/compare.py) `many` | [icon view](tests/results/many-icons.jsonl), [list view](tests/results/many-list.jsonl) |
| Everyday use | [everyday.py](tests/everyday.py) | [everyday.jsonl](tests/results/everyday.jsonl) |
| The reasons above | [why.py](tests/why.py) | [why.jsonl](tests/results/why.jsonl) |

Each line is one run, and the top of each script explains the names. In the results of `compare.py`, the lines with `"k": 0` only warm up the caches and do not count. The tables show the median of the rest.

## License

[GPL-3.0-or-later](LICENSE). The bundled font [Inter](https://rsms.me/inter/) is under the [SIL Open Font License](data/fonts/LICENSE.txt). The whirlybyte name, logo and mascot are not covered by the GPL, so please replace them in forks (`src/branding.h` and `data/brand`).

<div align="center">

<a href="https://whirlybyte.dev"><picture><source media="(prefers-color-scheme: dark)" srcset="data/brand/whirlybyte-weiss.png"><img src="data/brand/whirlybyte-dunkel.png" width="240" alt="whirlybyte"></picture></a>

Snuffle is part of whirlybyte, the home of my apps.

</div>

## How this app was made

Snuffle is developed with the help of an AI coding assistant. I decide what gets built and try it out, and automated tests check the important parts.

Still, I'm only one person doing this in my free time, so now and then a bug can slip through. If you find one, please [open an issue](https://github.com/DerDieDasLian/snuffle/issues/new/choose).
