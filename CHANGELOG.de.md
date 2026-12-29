# Changelog

## 0.10.0

- **S3-Speicher als Ordner:** Verbinde Hetzner Object Storage, Amazon AWS, Cloudflare R2, Backblaze B2 oder jeden anderen S3-Server unter „Mit Server verbinden“. Deine Buckets öffnen sich in derselben Liste, und Kopieren, Umbenennen und Schnellvorschau klappen wie gewohnt. Dafür braucht es das Programm `rclone`, und Snuffle sagt dir, wie du es installierst.
- **Vorsichtig mit S3:** Eine Datei gilt erst als kopiert oder verschoben, wenn sie vollständig hochgeladen ist. S3 hat keinen Papierkorb, deshalb fragt Snuffle vor jedem Löschen nach, und ganze Buckets löscht es nie. Die Vorschau lädt erst mit der Leertaste, weil viele Anbieter den Datenverkehr berechnen.
- **Dialoge:** keine bunten Symbole vom Desktop mehr auf Knöpfen wie „Abbrechen“.
- **Behoben:** Snuffle konnte abstürzen, wenn du das Fenster zum Hinzufügen oder Veröffentlichen eines Repositorys geschlossen hast, während GitHub noch antwortete.

## 0.9.0

- **Sehen, was sich geändert hat:** Klick in der Git-Leiste auf eine Datei, und du siehst die alten Zeilen rot und die neuen grün, mit markierter Stelle. Ein Klick auf einen Commit im Verlauf zeigt alles, was darin steckt. Das geht auch über das Kontextmenü der Dateiliste.
- **Nur Teile einer Datei committen:** Jede geänderte Stelle hat ein Kästchen. Hak an, was in den nächsten Commit soll, die Datei selbst bleibt, wie sie ist.
- **Konflikte lösen:** Klick auf eine Datei mit Konflikten und wähl an jeder Stelle „Meine“, „Deren“ oder „Beide“. Gespeichert wird erst beim Übernehmen. Das geht auch mit Bildern und gelöschten Dateien.
- **Änderungen verwerfen:** setzt Dateien auf den letzten Commit zurück. Deine jetzigen Fassungen kommen in den Papierkorb, damit nichts aus Versehen verloren geht.
- **Commit rückgängig machen:** Der letzte verschwindet, seine Änderungen bleiben. Ältere oder schon hochgeladene nimmt ein neuer Commit zurück.
- **Letzten Commit ändern:** die Nachricht verbessern oder eine vergessene Datei dazulegen. War der Commit schon hochgeladen, warnt Snuffle, und Push fragt, bevor es auf dem Server etwas ersetzt.
- **Beiseitelegen:** angefangene Arbeit weglegen und später zurückholen (in Git heißt das Stash).
- **Verlauf:** Commits, die noch nicht hochgeladen sind, haben einen Pfeil.

## 0.8.1

- **Deine GitHub-Repositories:** „Hinzufügen …“ zeigt jetzt die Repositories aus deinem GitHub-Konto, auch private und geteilte. Suchen, auswählen, und Snuffle klont es. Das läuft wie das Hochladen über `gh`.
- **Ersetzen ohne Papierkorb:** Kann die alte Version nicht in den Papierkorb, etwa auf manchen Laufwerken und Servern, fragt Snuffle jetzt noch einmal nach, bevor es sie löscht.

## 0.8.0

- **Repositories hinzufügen:** „Hinzufügen …“ unter Git-Repositories (oder `Strg+Umschalt+G`) klont von einem Link, legt ein neues Repository an oder nimmt einen vorhandenen Ordner auf. Auch aus dem Browser kopierte Links gehen, und beim Klonen siehst du den Fortschritt und kannst abbrechen.
- **Direkt zu GitHub:** „Auf GitHub hochladen …“ in der Git-Leiste legt das Repository dort an und lädt deine Commits hoch, privat, wenn du nichts anderes wählst. Neue Repositories können gleich mit dorthin. Dafür nutzt Snuffle `gh`, das Programm von GitHub, und speichert deine Anmeldung nie selbst.
- **Deine eigene Liste:** Hinzugefügte Repositories bleiben in der Seitenleiste, auch wenn die automatische Suche dort nicht nachsieht.

## 0.7.3

- **Papierkorb auf frischen Systemen:** Löschen und Ersetzen nutzt den Papierkorb auch dann, wenn noch keine App seinen Ordner angelegt hat.
- **Dateiauswahl:** Beim Ausschalten bleibt keine leere Einstellungsdatei mehr liegen.
- **PDFs:** Ist Poppler zu alt zum Bearbeiten, sagt Snuffle jetzt, welche Version es braucht. Unter Debian 12, Debian 13 und Ubuntu 24.04 lassen sich PDFs nur ansehen.

## 0.7.2

- **Schnellerer Start:** Das Fenster ist rund ein Fünftel früher da.
- **Schnelleres Kopieren:** Große Dateien landen rund ein Zehntel schneller auf einem anderen Laufwerk.
- **Weniger Speicher:** Nach einem großen Ordner gibt Snuffle Speicher, den es nicht mehr braucht, ans System zurück.

## 0.7.1

- **Schnellvorschau:** Das Fenster passt sich wieder der Größe von Bild oder Video an. Unter Wayland haben manche Desktops, zum Beispiel niri, direkt nach dem Öffnen die alte Größe wiederhergestellt.

## 0.7.0

- **Standard-App:** Unter Einstellungen → Standard-App kann Snuffle Ordner für andere Apps öffnen, „Im Ordner zeigen“ übernehmen und das Fenster zur Dateiauswahl stellen.
- **Dateiauswahl:** Ein kleines Fenster mit Seitenleiste, Vorschau, Suche und Dateifiltern zum Öffnen und Speichern. Es klappt mit Apps, die das Desktop-Portal nutzen.
- **Näher am Finder:** Mehrere ausgewählte Zeilen sind ein Block, die Streifen laufen bis unten, Knöpfe sitzen in runden Gruppen, und beim Ziehen siehst du Namen und Anzahl. Das Fenster nimmt etwas von deiner Akzentfarbe an, das lässt sich abschalten.
- **Schnellvorschau:** Die Leertaste öffnet Bilder, Videos, Musik, PDFs und Text in einem eigenen Fenster. Mit den Pfeiltasten geht es zur nächsten Datei, Videos und Musik haben einen Lautstärkeregler.
- **Direkt dort bearbeiten:** Mit E kannst du zeichnen, markieren und Pfeile, Formen und Text einfügen. Bilder lassen sich zuschneiden, drehen, spiegeln und in der Größe ändern. In PDFs kannst du Text suchen und kopieren, Formulare ausfüllen und Seiten verschieben, entfernen oder anhängen. Die alte Version kommt in den Papierkorb.
- **Dritter Stil:** „Expressive“ folgt Material 3, mit Farben aus deiner Akzentfarbe, runden Formen und Knöpfen, die ihre Form ändern.
- **Neues Icon:** Dasselbe Tier in seinem Ordner, neu gezeichnet ohne dicken Rand und mit eigener Version für kleine Größen.
- **Auswahlmenüs:** Sie sehen jetzt aus wie in macOS und passen zu jedem Stil.
- **Dialoge:** Einstellungen und alle anderen Fenster haben jetzt einen Knopf zum Schließen, Esc geht auch. Dialoge, Menüs und die Kürzel-Übersicht sind neu gestaltet.
- **KI-Agenten dürfen Datenbanken ändern:** Nur in Datenbanken, bei denen du es erlaubst, und Snuffle fragt vor jeder Änderung. Das kannst du lockern oder Änderungen ganz abschalten.
- **Skill für Agenten:** Ein Klick bringt Claude Code bei, wann und wie es Snuffle nutzt.
- **Seitenbereich rechts:** Die Git-Leiste erscheint nur in Git-Repositories und die Vorschau nur, wenn etwas ausgewählt ist. In Datenbanken bleibt beides weg.
- **Committen:** Ein Haken wählt alle geänderten Dateien, ein Klick auf einen Haken gilt für die ganze Auswahl, und ohne Haken committest du alles.
- **Installation mit einem Befehl:** Er installiert auch die Pakete, die Snuffle braucht. Derselbe Download läuft auf Arch, Debian 12, Ubuntu 24.04, Fedora, openSUSE und allem Neueren.

## 0.6.0

- **Mehr Datenbanken:** Neben PostgreSQL öffnet Snuffle jetzt auch MySQL, MariaDB und SQLite-Dateien.
- **Verbindungs-Links:** Füge den Link von Neon, Supabase, PlanetScale, Railway und anderen ein, Snuffle trägt den Rest ein.
- **Zeilen bearbeiten:** Zeilen hinzufügen, ändern und löschen, ganz ohne SQL, sobald „Schreiben erlauben“ an ist.
- **Passwörter:** Wenn du willst, speichert Snuffle Datenbank-Passwörter im Schlüsselbund des Systems, nie in der eigenen Einstellungsdatei.
- **Ausblenden und umsortieren:** Bereiche und Einträge der Seitenleiste, Knöpfe der Werkzeugleiste, Punkte im Kontextmenü und mehr. Einträge der Seitenleiste lassen sich auch umbenennen.
- **Dein eigenes Aussehen:** Eigene Farben für Hintergrund, Seitenleiste, Text und Ordner oder eine eigene Stildatei. Einstellungen lassen sich exportieren und teilen.
- **KI-Agenten:** Claude Code und andere MCP-Programme können sehen, was du offen hast, dir Dateien zeigen und freigegebene Datenbanken lesen. Aus, bis du es einschaltest.

## 0.5.0

- **Neuer Name:** Flott heißt jetzt Snuffle und hat ein neues Icon.

## 0.4.0

- **Zweiter Stil:** „Flach“ hat eigene Farben und Linien-Icons, der Pfad steht oben und die Fensterknöpfe sind rechts. Du findest ihn unter „Darstellung“.
- **Erst mal ein Ordner:** Snuffle startet jetzt ohne geteilte Ansicht. Das änderst du unter „Allgemein“ oder mit Strg+T.

## 0.3.0

- **Updates:** Snuffle kann einmal am Tag nach neuen Versionen suchen und sie einspielen. In den Einstellungen legst du fest: vorher fragen, automatisch oder aus.
- **Was ist neu:** Nach einem Update zeigt Snuffle, was sich geändert hat.
- **Englisch:** Die ganze App gibt es jetzt auf Englisch und Deutsch.
- Tags werden mit englischen Namen gespeichert. Bereits gesetzte Tags funktionieren weiter.

## 0.2.0

- **Neues Design:** viel näher am Finder, mit Fensterknöpfen, Seitenleiste über die volle Höhe, aufklappbaren Ordnern und neuen Datei-Icons.
- **Git-Leiste:** Branches, Fetch, Pull, Push, Merge, Konflikte, Commits und Verlauf.
- **Einstellungen:** über 80 Optionen, und jedes Tastenkürzel lässt sich ändern.
- Musikdateien zeigen Cover, Titel und Länge.

## 0.1.0

- Erste Version: Listen- und geteilte Ansicht, Vorschau, Suche, Tags, Archive, Git-Status, Server und PostgreSQL.
