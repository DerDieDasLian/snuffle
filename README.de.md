<div align="center">

<img src="data/snuffle.svg" width="96" alt="Snuffle-Icon">

# Snuffle

**Ein schneller Dateimanager für Linux im Stil des Finders.**

[![Version](https://img.shields.io/github/v/release/DerDieDasLian/snuffle?label=Version&color=2f9e5b)](https://github.com/DerDieDasLian/snuffle/releases/latest)
[![Tests](https://github.com/DerDieDasLian/snuffle/actions/workflows/tests.yml/badge.svg?branch=main)](https://github.com/DerDieDasLian/snuffle/actions/workflows/tests.yml)
[![Lizenz: GPL-3.0-or-later](https://img.shields.io/badge/Lizenz-GPL--3.0--or--later-2f9e5b)](LICENSE)

[English](README.md)

</div>

## Warum Snuffle

- **Sofort da.** Das Fenster ist in 61 ms da, ein Ordner mit 100.000 Dateien in 0,2 Sekunden fertig. [Vergleich mit Dolphin, Nautilus und anderen](README.md#numbers).
- **Sieht aus wie der Finder, läuft auf Linux.** Aufklappbare Ordner, Pfadleiste, farbige Tags, hell und dunkel.
- **Oder ganz anders.** „Flach“ hat eigene Farben, Linien-Icons und die Fensterknöpfe rechts. „Expressive“ folgt Material 3, mit runden Formen und Farben aus deinem Akzent.
- **Reinschauen mit der Leertaste.** Bilder, Videos, Musik, PDFs und Text öffnen sich in der Schnellvorschau. Mit `E` kannst du zeichnen, markieren, zuschneiden, Formulare ausfüllen oder PDF-Seiten umsortieren. [Grenzen](README.md#quick-look).
- **Zwei Ordner nebeneinander, ganz ohne Maus.** Jede Aktion hat ein Kürzel, das du ändern kannst.
- **Git direkt bei den Dateien.** Repositories klonen, anlegen und auf GitHub hochladen, Branches wechseln, Fetch, Pull, Push, Merge und Konflikte lösen.
- **Server fühlen sich wie Ordner an.** SFTP, FTP, Windows-Freigaben und S3-Speicher wie Hetzner Object Storage öffnen sich in derselben Liste.
- **Datenbanken inklusive.** PostgreSQL, MySQL, MariaDB und SQLite-Dateien. Verbindungs-Link von Neon, Supabase und Co. einfügen, Tabellen ansehen, Zeilen bearbeiten oder SQL ausführen. Schreibgeschützt, bis du Schreiben erlaubst.
- **Dateiauswahl für deine anderen Apps.** Mach Snuffle unter „Standard-App“ zum Standard, dann öffnen und speichern Apps mit Desktop-Portal über sein kleines Auswahlfenster.
- **Vorsichtig mit deinen Daten.** Nichts wird ungefragt überschrieben, halbe Kopien erscheinen nie unter dem echten Namen.
- **Genau einstellbar.** Über 100 Einstellungen und alle Tastenkürzel. Blende aus, was du nicht brauchst, sortiere die Seitenleiste um, wähle eigene Farben und teile das Ergebnis als Datei.
- **KI-Agenten, wenn du willst.** Claude Code und andere MCP-Programme sehen, was du offen hast, und können dir Dateien zeigen. Freigegebene Datenbanken dürfen sie lesen und, wenn du es erlaubst, nach Rückfrage ändern. Von Haus aus aus. [Mehr dazu](README.md#ai-agents).
- **Deutsch und Englisch.** Die Sprache richtet sich nach dem System und lässt sich in den Einstellungen festlegen.
- **Kein Konto, kein Tracking, keine Werbung.**

## Installieren

```sh
curl -fsSL https://snuffle.whirlybyte.dev/install.sh | sh
```

Das installiert mit deinem Paketmanager alle nötigen Pakete und danach Snuffle selbst nach `~/.local`. Nur für die Pakete brauchst du dein Passwort. Noch einmal ausführen aktualisiert Snuffle, mit `| sh -s -- --uninstall` wird es entfernt. Du kannst [das Skript](website/install.sh) vorher lesen.

Es läuft auf x86_64 mit Arch, Debian 12, Ubuntu 24.04, Fedora, openSUSE Tumbleweed oder Verwandten, die mindestens so neu sind.

### Selbst bauen

    git clone https://github.com/DerDieDasLian/snuffle && cd snuffle
    qmake6 && make -j$(nproc)
    make install

Die nötigen Pakete stehen in der [englischen README](README.md#build-it-yourself).

## Bevor du ein Issue öffnest

Snuffle ist ein Nebenprojekt von einer einzelnen Person. Mein Hauptprojekt ist [Since Us](https://github.com/DerDieDasLian/sinceus), dort steckt die meiste Zeit. **Issues kann ich nur bedingt lesen und beantworten, und es kann lange dauern.** Am meisten hilft ein kleiner Pull Request mit klarer Beschreibung. Forks sind immer willkommen.

## Wie diese App entstanden ist

Snuffle wird mit Hilfe eines KI-Programmierassistenten entwickelt. Ich entscheide, was gebaut wird, und probiere es aus, und automatische Tests prüfen die wichtigen Teile.

Trotzdem mache ich das allein in meiner Freizeit, da kann mal ein Fehler durchrutschen. Findest du einen, [öffne bitte ein Issue](https://github.com/DerDieDasLian/snuffle/issues/new/choose).
