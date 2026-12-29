# Contributing to Snuffle

Thanks for wanting to help! Snuffle is a side project next to [Since Us](https://github.com/DerDieDasLian/sinceus), so issues are only read now and then, and replies can take a long time.

- **Small fixes:** send a pull request right away. One topic per pull request, please.
- **Bigger changes:** they may stay open for a long time or not fit. A fork is a perfectly good way to go.
- **Bugs that lose or damage files:** put `[data loss]` in the title. I look at those first.

## Working on the code

    qmake6 && make -j$(nproc)
    ./tests/run.sh

The tests use a temporary home folder and never touch your files. GitHub runs them for every pull request. If PostgreSQL with PgBouncer and MariaDB are installed, `tests/run.sh` starts small servers of its own for the database tests. `./tests/run.sh sqlite settings` runs only those two. Tests without what they need are skipped. You can also run `tests/test` directly and point it to your own servers: `SNUFFLE_PGSOCK` (folder of a PostgreSQL socket, port 54329), `SNUFFLE_URI` (an FTP or SFTP address), `SNUFFLE_S3` (address of an S3 test server with the keys `test` and `testtest` and one empty bucket `fotos`), `SNUFFLE_MYSQL` (port of a MariaDB server on 127.0.0.1), `SNUFFLE_KEYRING` (`1` stores and `2` reads a test password, so use a separate keyring). `tests/portal.sh` checks the file chooser against the real `xdg-desktop-portal` in its own D-Bus session.

- Anything that can take time runs in the background. The window must never wait for a disk, a server or a database.
- New settings are one line in `src/settings.cpp`. The settings window builds itself from that table.
- No new dependencies without a good reason. No emojis in the app, icons are drawn as vectors.
- Interface texts are written in English inside `L("…")`. Add the German text to `data/i18n/de.json`, then run `python3 tests/check_i18n.py`.

## Translating

Copy `data/i18n/de.json` to your language code, for example `fr.json`, and translate the right-hand side. Then add the file to `data/snuffle.qrc` and the language to the `language` line in `src/settings.cpp`. Texts you leave empty appear in English.

## Releases

Raise the version in `src/branding.h`, add it to both changelogs, then push a tag such as `v0.8.0`. GitHub builds on Debian 12 with `pack.sh`, so the program runs on older systems too. Code that needs a newer Qt than 6.4 has to check for it.

## The website

Both languages come from the same templates in `website/src/`, where `[[English||Deutsch]]` holds the two texts. Don't edit the finished `.html` files. After a change run `python3 website/build.py`. To move the site, run it once with the new address, for example `python3 website/build.py https://example.org/`, which updates every link for search engines too, and change it in `website/install.sh` and the READMEs. Every push to `main` publishes the site on GitHub Pages.
