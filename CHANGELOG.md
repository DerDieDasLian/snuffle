# Changelog

## 0.10.0

- **S3 storage as a folder:** connect Hetzner Object Storage, Amazon AWS, Cloudflare R2, Backblaze B2 or any other S3 server under “Connect to server”. Your buckets open in the same list, and copying, renaming and Quick Look work as usual. This needs the program `rclone`, and Snuffle tells you how to install it.
- **Careful with S3:** a file only counts as copied or moved once the upload is complete. S3 has no trash, so Snuffle asks before it deletes anything there, and it never deletes a whole bucket. Previews only load when you press Space, because many providers charge for traffic.
- **Dialogs:** no more colourful symbols from the desktop on buttons such as Cancel.
- **Fixed:** closing the window for adding or publishing a repository while GitHub was still answering could crash Snuffle.

## 0.9.0

- **See what changed:** click a file in the Git panel to see the old lines in red and the new ones in green, with the changed part marked. Click a commit in the history to see everything in it. Also in the context menu of the file list.
- **Commit only parts of a file:** every changed place has a box. Tick what goes into the next commit, the file itself stays as it is.
- **Solve conflicts:** click a file with conflicts and choose mine, theirs or both for every place. Nothing is saved until you apply it. Pictures and deleted files work too.
- **Discard changes:** put files back to the last commit. Your current versions go to the trash, so nothing is lost by accident.
- **Undo a commit:** the last one disappears and its changes stay. Older or uploaded commits are taken back with a new commit.
- **Change the last commit:** fix the message or add a forgotten file. If the commit was already uploaded, Snuffle warns you, and Push asks before it replaces anything on the server.
- **Set aside:** put unfinished work away and get it back later (Git calls this a stash).
- **History:** commits that are not uploaded yet have an arrow.

## 0.8.1

- **Your GitHub repositories:** “Add …” can now list the repositories of your GitHub account, private and shared ones too. Search, pick one, and Snuffle clones it. This uses `gh`, like publishing does.
- **Replacing without a trash:** if the old version cannot go to the trash, for example on some drives and servers, Snuffle now asks again before it deletes it.

## 0.8.0

- **Add repositories:** “Add …” under Git repositories (or `Ctrl+Shift+G`) clones from a link, creates a new repository, or adds a folder you already have. Links copied from the browser work too, and cloning shows its progress and can be cancelled.
- **Straight to GitHub:** “Publish to GitHub …” in the Git panel creates the repository there and uploads your commits, private unless you choose otherwise. New repositories can go there right away. This uses GitHub’s own program `gh`, so Snuffle never stores your sign-in.
- **Your own list:** added repositories stay in the sidebar, even where the automatic search does not look.

## 0.7.3

- **Trash on fresh systems:** deleting and replacing files uses the trash even if no app has created its folder yet.
- **File chooser:** switching it off no longer leaves an empty settings file behind.
- **PDFs:** if Poppler is too old for editing, Snuffle now says which version it needs. Debian 12 and 13 and Ubuntu 24.04 can only view PDFs.

## 0.7.2

- **Faster start:** the window is there about a fifth sooner.
- **Faster copying:** big files get to another drive about a tenth faster.
- **Less memory:** after a big folder, Snuffle gives the memory it no longer needs back to the system.

## 0.7.1

- **Quick Look:** the window takes the size of the picture or video again. Under Wayland some desktops, such as niri, put the old size back right after it opened.

## 0.7.0

- **Default app:** under Settings → Default app, Snuffle can open folders for other apps, answer “Show in folder”, and provide the window for picking files.
- **File chooser:** a small window with sidebar, preview, search and file filters for opening and saving. It works with apps that use the desktop portal.
- **Closer to Finder:** a selection of several rows is one block, stripes run to the bottom, buttons sit in rounded groups, and dragging shows the names and a count. The window takes on a little of your accent colour, which you can turn off.
- **Quick Look:** press Space to open pictures, videos, music, PDFs and text in a window of their own. The arrow keys move on to the next file, and videos and music have a volume slider.
- **Edit right there:** press E to draw, highlight, add arrows, shapes and text. Crop, rotate, mirror and resize pictures. In PDFs, search and copy text, fill in forms, and move, remove or add pages. The old version goes to the trash.
- **Third style:** “Expressive” follows Material 3, with colours made from your accent colour, round shapes and buttons that change shape.
- **New icon:** the same critter in its folder, redrawn without the thick outline and with its own version for small sizes.
- **Dropdowns:** menus for choosing a value now look like the ones in macOS and match every style.
- **Dialogs:** settings and all other windows now have a close button, and Esc closes them too. Dialogs, menus and the shortcut overview are redesigned.
- **AI agents can change databases:** only in databases where you allow it, and Snuffle asks you before each change. You can relax that or turn changes off.
- **Skill for agents:** one click teaches Claude Code when and how to use Snuffle.
- **Side panel:** the Git panel only shows up in Git repositories and the preview only when something is selected. In databases both stay hidden.
- **Committing:** one checkbox ticks all changed files, a click on a checkbox works for the whole selection, and with nothing ticked you commit everything.
- **One command to install:** it also installs the packages Snuffle needs. The same download runs on Arch, Debian 12, Ubuntu 24.04, Fedora, openSUSE and newer.

## 0.6.0

- **More databases:** besides PostgreSQL, Snuffle opens MySQL, MariaDB and SQLite files.
- **Connection links:** paste the link from Neon, Supabase, PlanetScale, Railway and others, and Snuffle fills in the rest.
- **Edit rows:** add, change and delete rows without writing SQL, once you tick “Allow writing”.
- **Passwords:** if you want, Snuffle stores database passwords in your system keyring, never in its own settings file.
- **Hide and rearrange:** sidebar sections and entries, toolbar buttons, context menu items and more. You can also rename sidebar entries.
- **Your own look:** choose colours for background, sidebar, text and folders, or use your own style file. Settings can be exported and shared.
- **AI agents:** Claude Code and other MCP programs can see what you have open, show you files and read databases you share. Off until you turn it on.

## 0.5.0

- **New name:** Flott is now called Snuffle, and it has a new icon.

## 0.4.0

- **Second style:** “Flat” has its own colours and line icons, the path at the top and the window buttons on the right. Choose it under Appearance.
- **One folder at a time:** Snuffle now starts without split view. You can change that under General, or press Ctrl+T.

## 0.3.0

- **Updates:** Snuffle can look for new versions once a day and install them. You decide in the settings: ask first, install automatically, or off.
- **What's new:** after an update, Snuffle shows what changed.
- **English:** the whole app is now available in English and German.
- Tags are stored with English names. Tags you already set still work.

## 0.2.0

- **New look:** much closer to Finder, with window buttons, a full-height sidebar, unfolding folders and new file icons.
- **Git panel:** branches, fetch, pull, push, merge, conflicts, commits and history.
- **Settings:** more than 80 options, and every shortcut can be changed.
- Music files show their cover, title and length.

## 0.1.0

- First version: list and split view, preview, search, tags, archives, Git status, servers and PostgreSQL.
