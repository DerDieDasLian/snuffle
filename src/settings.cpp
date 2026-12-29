#include "settings.h"
#include "i18n.h"
#include <QColor>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#ifdef __APPLE__
static constexpr double bodySize = 13, codeSize = 12; // auf dem Mac ist ein Punkt genau ein Pixel
#else
static constexpr double bodySize = 9.5, codeSize = 9;
#endif
const QList<Pref> &Settings::prefs() {
    using P = Pref;
    static const QList<Pref> l = {
        // Allgemein
        {"startWhere", "General", "Startup", "Open at startup", P::Choice, "home", 0, 0, "", {{"home", "Home"}, {"last", "Last folder"}, {"custom", "Specific folder"}}},
        {"startPath", "General", "Startup", "Specific folder", P::Folder, ""},
        {"startSplit", "General", "Startup", "Split view", P::Choice, "off", 0, 0, "", {{"off", "Off"}, {"on", "On"}, {"last", "Same as last time"}}},
        {"language", "General", "Language", "Language", P::Choice, "auto", 0, 0, "", {{"auto", "Automatic"}, {"en", "English"}, {"de", "Deutsch"}}, "Takes effect after a restart"},
        {"singleClick", "General", "Open", "Open with a single click", P::Bool, false},
        {"openArchive", "General", "Open", "When opening archives", P::Choice, "extract", 0, 0, "", {{"extract", "Extract"}, {"app", "Open with an app"}}},
        {"terminal", "General", "Open", "Terminal app", P::Text, "", 0, 0, "", {}, "Leave empty to choose automatically"},
        {"dropAction", "General", "Files", "Dragging inside Snuffle", P::Choice, "move", 0, 0, "", {{"move", "Moves (Ctrl copies)"}, {"copy", "Copies (Shift moves)"}}},
        {"confirmTrash", "General", "Files", "Ask before moving to the trash", P::Bool, false},
        {"syncMove", "General", "Files", "Write safely when moving to another drive", P::Bool, true, 0, 0, "", {}, "Slower, but the original is only deleted once the copy is really on the disk"},
        {"updates", "Updates", "Updates", "New versions", P::Choice, "ask", 0, 0, "", {{"ask", "Tell me and ask"}, {"auto", "Install automatically"}, {"off", "Do not check"}}, "Snuffle asks GitHub once a day. Nothing about you or your files is sent"},
        {"showNews", "Updates", "Updates", "Show what's new after an update", P::Bool, true},
        // Dateiauswahl; die Schalter fuer "Standard-App" stehen in settingsdialog.cpp, weil sie Systemdateien lesen
        {"chooserPreview", "Default app", "File chooser", "Show preview", P::Bool, true, 0, 0, "", {}, "In the small window for opening and saving files"},
        {"revealHere", "", "", "", P::Bool, false},
        // Darstellung
        {"look", "Appearance", "Colors", "Style", P::Choice, "mac", 0, 0, "", {{"mac", "Finder"}, {"flat", "Flat"}, {"expressive", "Expressive"}}, "Expressive builds everything from your accent color, with big round shapes. Flat has its own colors and line icons, with the path at the top and the window buttons on the right"},
        {"theme", "Appearance", "Colors", "Theme", P::Choice, "auto", 0, 0, "", {{"auto", "Automatic"}, {"light", "Light"}, {"dark", "Dark"}}},
        {"accent", "Appearance", "Colors", "Accent color", P::Color, "auto"},
        {"tintWindow", "Appearance", "Colors", "Tint the window with the accent color (Finder style)", P::Bool, true},
        {"bgColor", "Appearance", "Own colors", "Background", P::Color, "auto"},
        {"sideColor", "Appearance", "Own colors", "Sidebar", P::Color, "auto"},
        {"textColor", "Appearance", "Own colors", "Text", P::Color, "auto"},
        {"folderColor", "Appearance", "Own colors", "Folder icons", P::Color, "auto"},
        {"userStyle", "Appearance", "Own colors", "Use my own style file", P::Bool, true, 0, 0, "", {}, "~/.config/snuffle/style.qss, written as a Qt style sheet. Switch off and on to reload it"},
        {"font", "Appearance", "Font", "Typeface", P::Font, "Inter"},
        {"fontSize", "Appearance", "Font", "Font size", P::Real, bodySize, 7, 20, " pt"},
        {"windowStyle", "Appearance", "Window", "Window buttons", P::Choice, "auto", 0, 0, "", {{"auto", "Automatic"}, {"mac", "Like on a Mac"}, {"right", "On the right"}, {"none", "None"}, {"system", "System frame"}}, "Switching to the system frame takes effect after a restart"},
        {"pathBar", "Appearance", "Window", "Path bar", P::Choice, "auto", 0, 0, "", {{"auto", "Automatic"}, {"bottom", "Bottom (Finder)"}, {"top", "Top"}, {"off", "Off"}}},
        {"statusBar", "Appearance", "Window", "Status bar", P::Bool, true},
        {"toolbar", "Appearance", "Toolbar", "Show toolbar", P::Bool, true, 0, 0, "", {}, "Without it, Ctrl+, opens the settings and Ctrl+F the search"},
        {"tbNav", "Appearance", "Toolbar", "Back and forward", P::Bool, true},
        {"tbTitle", "Appearance", "Toolbar", "Folder name", P::Bool, true},
        {"tbSearch", "Appearance", "Toolbar", "Search field", P::Bool, true},
        {"tbIcon", "Appearance", "Toolbar", "Icon size", P::Int, 18, 12, 32, " px"},
        {"tbUp", "Appearance", "Toolbar", "Parent folder", P::Bool, false},
        {"tbMkdir", "Appearance", "Toolbar", "New folder", P::Bool, true},
        {"tbHidden", "Appearance", "Toolbar", "Hidden files", P::Bool, false},
        {"tbTerminal", "Appearance", "Toolbar", "Terminal", P::Bool, false},
        {"tbSplit", "Appearance", "Toolbar", "Split view", P::Bool, true},
        {"tbPreview", "Appearance", "Toolbar", "Preview", P::Bool, true},
        {"tbGit", "Appearance", "Toolbar", "Git", P::Bool, true},
        {"tbSettings", "Appearance", "Toolbar", "Settings", P::Bool, true},
        {"searchWidth", "Appearance", "Toolbar", "Width of the search field", P::Int, 190, 100, 500, " px"},
        // Liste
        {"rowHeight", "List", "Rows", "Row height", P::Int, 24, 16, 60, " px"},
        {"iconSize", "List", "Rows", "Icon size", P::Int, 17, 12, 48, " px"},
        {"rowRadius", "List", "Rows", "Corner radius of the selection", P::Int, 5, 0, 20, " px"},
        {"showIcons", "List", "Rows", "Show file icons", P::Bool, true},
        {"altRows", "List", "Rows", "Alternate row colors", P::Bool, true},
        {"indent", "List", "Rows", "Indent of unfolded folders", P::Int, 16, 4, 48, " px"},
        {"expandable", "List", "Rows", "Folders can be unfolded", P::Bool, true},
        {"listHeader", "List", "Columns", "Show column titles", P::Bool, true},
        {"colDate", "List", "Columns", "Date Modified", P::Bool, true},
        {"colSize", "List", "Columns", "Size", P::Bool, true},
        {"colKind", "List", "Columns", "Kind", P::Bool, true},
        {"colAuto", "List", "Columns", "Hide columns when space is tight", P::Bool, true},
        {"foldersFirst", "List", "Sorting", "Folders first", P::Bool, true},
        {"naturalSort", "List", "Sorting", "Sort numbers in names as numbers", P::Bool, true, 0, 0, "", {}, "Image 2 then comes before Image 10"},
        {"caseSort", "List", "Sorting", "Case-sensitive", P::Bool, false},
        {"hidden", "List", "Display", "Show hidden files", P::Bool, false},
        {"extensions", "List", "Display", "Show file extensions", P::Bool, true},
        {"showTags", "List", "Display", "Show tags in the list", P::Bool, true},
        {"dateStyle", "List", "Display", "Date format", P::Choice, "medium", 0, 0, "", {{"medium", "25 Dec 2026, 22:00"}, {"short", "Short, as set in the system"}, {"iso", "2026-12-25 22:00"}, {"long", "25 December 2026 at 22:00"}}},
        {"dateRelative", "List", "Display", "“Today” and “Yesterday” instead of the date", P::Bool, true},
        {"dateSeconds", "List", "Display", "Time with seconds", P::Bool, false},
        {"sizeUnit", "List", "Display", "Sizes", P::Choice, "dec", 0, 0, "", {{"dec", "KB, MB (1000, like Finder)"}, {"bin", "KiB, MiB (1024)"}, {"bytes", "Exact bytes"}}},
        // Seitenleiste
        {"sideSize", "Sidebar", "Look", "Row height", P::Int, 28, 20, 48, " px"},
        {"sideIcon", "Sidebar", "Look", "Icon size", P::Int, 17, 12, 32, " px"},
        {"sideAdd", "Sidebar", "Look", "Show “Connect …” and “Add …”", P::Bool, true},
        {"sideFav", "Sidebar", "Sections", "Favorites", P::Bool, true},
        {"sideDrives", "Sidebar", "Sections", "Locations", P::Bool, true},
        {"sideServers", "Sidebar", "Sections", "Server", P::Bool, true},
        {"sideDbs", "Sidebar", "Sections", "Databases", P::Bool, true},
        {"sideGit", "Sidebar", "Sections", "Git repositories", P::Bool, true},
        {"sideTags", "Sidebar", "Sections", "Tags", P::Bool, true},
        // Kontextmenue
        {"cmWith", "Context menu", "Entries", "Open with", P::Bool, true},
        {"cmOther", "Context menu", "Entries", "Open on the other side", P::Bool, true},
        {"cmFav", "Context menu", "Entries", "Add to favorites", P::Bool, true},
        {"cmClip", "Context menu", "Entries", "Copy, cut and paste", P::Bool, true},
        {"cmPath", "Context menu", "Entries", "Copy path", P::Bool, true},
        {"cmRename", "Context menu", "Entries", "Rename", P::Bool, true},
        {"cmZip", "Context menu", "Entries", "Compress to ZIP", P::Bool, true},
        {"cmTags", "Context menu", "Entries", "Tags", P::Bool, true},
        {"cmGit", "Context menu", "Entries", "Git", P::Bool, true},
        {"cmTerm", "Context menu", "Entries", "Open terminal here", P::Bool, true},
        {"cmTrash", "Context menu", "Entries", "Move to trash", P::Bool, true},
        {"cmDelete", "Context menu", "Entries", "Delete permanently", P::Bool, true},
        // Tastatur
        {"enterKey", "Keyboard", "Behavior", "Enter", P::Choice, "open", 0, 0, "", {{"open", "Opens"}, {"rename", "Renames (Finder)"}}, "Ctrl+↓ always opens"},
        {"arrowKeys", "Keyboard", "Behavior", "Left and right arrows", P::Choice, "expand", 0, 0, "", {{"expand", "Unfold and fold folders (Finder)"}, {"navigate", "Enter and leave folders"}}},
        {"typing", "Keyboard", "Behavior", "Typing in the list", P::Choice, "filter", 0, 0, "", {{"filter", "Filters the folder"}, {"jump", "Jumps to the name (Finder)"}}},
        {"jumpDelay", "Keyboard", "Behavior", "Pause before a new word", P::Int, 900, 200, 4000, " ms", {}, "Only for “Jumps to the name”"},
        // Vorschau
        {"prevTextKb", "Preview", "Limits", "Read text up to", P::Int, 64, 4, 4096, " KB"},
        {"prevPixels", "Preview", "Limits", "Load images up to", P::Int, 1200, 200, 6000, " px"},
        {"prevRemoteMb", "Preview", "Limits", "On servers up to", P::Int, 20, 0, 2000, " MB"},
        {"prevFont", "Preview", "Text", "Font size for text", P::Real, codeSize, 6, 24, " pt"},
        {"prevWrap", "Preview", "Text", "Wrap long lines", P::Bool, false},
        {"prevInfo", "Preview", "Text", "Name and details below the preview", P::Bool, true},
        {"spaceKey", "Preview", "Space bar", "Space bar opens", P::Choice, "quick", 0, 0, "", {{"quick", "Quick Look in its own window"}, {"panel", "Preview on the right"}}},
        {"qlAutoplay", "Preview", "Space bar", "Play videos and music right away", P::Bool, true},
        {"qlVolume", "Preview", "Space bar", "Volume", P::Int, 100, 0, 100, " %"},
        {"qlMute", "Preview", "Space bar", "Start without sound", P::Bool, false},
        {"prevVideo", "Preview", "Media", "Show video stills", P::Bool, true},
        {"prevPdf", "Preview", "Media", "Show PDF pages", P::Bool, true},
        {"prevAudio", "Preview", "Media", "Show music covers and titles", P::Bool, true},
        // Suche
        {"searchLimit", "Search", "Search in subfolders", "At most", P::Int, 5000, 100, 100000, " results"},
        {"searchDelay", "Search", "Search in subfolders", "Delay after typing", P::Int, 140, 0, 2000, " ms"},
        {"searchHidden", "Search", "Search in subfolders", "Always search hidden files", P::Bool, false},
        {"searchSkip", "Search", "Search in subfolders", "Skip folders", P::Text, "", 0, 0, "", {}, "Separate names with commas, e.g. node_modules, target"},
        // Git
        {"gitBadges", "Git", "Display", "Show status in the list", P::Bool, true},
        {"gitAuto", "Git", "Display", "Open the Git panel when I click a repository in the sidebar", P::Bool, true},
        {"gitButtons", "Git", "Display", "Fetch, pull and push buttons", P::Bool, true},
        {"gitTabBranches", "Git", "Display", "Branches", P::Bool, true},
        {"gitTabChanges", "Git", "Display", "Changes", P::Bool, true},
        {"gitTabLog", "Git", "Display", "History", P::Bool, true},
        {"gitLog", "Git", "Display", "Commits in the history", P::Int, 50, 5, 1000},
        {"gitContext", "Git", "Viewing changes", "Unchanged lines around a change", P::Int, 3, 0, 50},
        {"gitWrap", "Git", "Viewing changes", "Wrap long lines", P::Bool, false},
        {"gitNoSpace", "Git", "Viewing changes", "Ignore changes that are only spaces", P::Bool, false},
        {"gitPull", "Git", "Pull, push and fetch", "Pull when both sides have new commits", P::Choice, "ask", 0, 0, "", {{"ask", "Ask"}, {"merge", "Merge"}, {"rebase", "Rebase"}, {"ff", "Never combine"}}},
        {"gitFetch", "Git", "Pull, push and fetch", "Fetch automatically every", P::Int, 0, 0, 240, " min", {}, "0 turns off fetching in the background"},
        {"gitPrune", "Git", "Pull, push and fetch", "Remove deleted remote branches when fetching", P::Bool, false},
        {"gitNoFf", "Git", "Merge", "Always create a merge commit", P::Bool, false},
        {"gitScanRoot", "Git", "Finding repositories", "Search in", P::Folder, "", 0, 0, "", {}, "Leave empty for your home folder"},
        {"gitScanDepth", "Git", "Finding repositories", "Folder depth", P::Int, 3, 1, 8, " levels"},
        {"gitScanMax", "Git", "Finding repositories", "Show at most", P::Int, 30, 1, 200},
        // Datenbanken
        {"openSqlite", "Databases", "Files", "When opening SQLite files", P::Choice, "here", 0, 0, "", {{"here", "Show the tables"}, {"app", "Open with an app"}}},
        {"dbTables", "Databases", "Tables", "Show list of tables", P::Bool, true},
        {"dbNumbers", "Databases", "Tables", "Show row numbers", P::Bool, true},
        {"dbPage", "Databases", "Tables", "Rows per page", P::Int, 200, 10, 5000},
        {"dbSql", "Databases", "SQL", "Show SQL field", P::Bool, true},
        {"dbMax", "Databases", "SQL", "Load at most", P::Int, 5000, 100, 200000, " rows"},
        {"dbTimeout", "Databases", "Connection", "Connection timeout", P::Int, 8, 2, 120, " s"},
        // KI-Agenten
        {"agent", "AI agents", "Access", "Let AI agents connect", P::Bool, false, 0, 0, "", {}, "For Claude Code and other programs that speak MCP. Only works while Snuffle is open"},
        {"agentView", "AI agents", "Access", "See open folders, selection and tags", P::Bool, true},
        {"agentShow", "AI agents", "Access", "Show files in Snuffle", P::Bool, true, 0, 0, "", {}, "Agents can go to a folder and select a file, but not open it"},
        {"agentDb", "AI agents", "Access", "Use databases", P::Bool, false, 0, 0, "", {}, "Only databases you share with a right-click in the sidebar. You decide there whether agents may only read or also change data. They never see passwords"},
        {"agentChange", "AI agents", "Access", "When agents want to change data", P::Choice, "ask", 0, 0, "", {{"ask", "Always ask me"}, {"risky", "Ask before deleting"}, {"auto", "Never ask"}, {"off", "Never allow"}}, "Before asking, Snuffle shows the exact command and how many rows it affects. Changes cannot be undone"},
    };
    return l;
}
Settings *Settings::self() { static Settings *s = new Settings; return s; }
// Handbearbeitete, eingelesene oder veraltete Werte duerfen nichts kaputt machen
static QVariant clean(const Pref &p, QVariant v) {
        if (p.type == Pref::Int || p.type == Pref::Real) { bool ok; double d = v.toDouble(&ok); v = ok ? qBound(p.min, d, p.max) : p.def.toDouble(); if (p.type == Pref::Int) v = int(v.toDouble()); }
        if (p.type == Pref::Choice && std::none_of(p.choices.begin(), p.choices.end(), [&](auto &c) { return c.first == v.toString(); })) v = p.def;
        if (p.type == Pref::Color && v.toString() != "auto" && !QColor::isValidColorName(v.toString())) v = p.def;
        if (p.type == Pref::Bool) v = v.toBool();
        return v;
}
Settings::Settings() { QSettings s; for (auto &p : prefs()) m_v.insert(p.key, clean(p, s.value(p.key, p.def))); }
// Eine weitergegebene Datei soll nur das Aussehen und Verhalten aendern: keine Programme, Ordner oder Zugriffsrechte
static bool shared(const Pref &p) { return p.key != "terminal" && p.type != Pref::Folder && !p.key.startsWith("agent") && p.key != "updates" && !p.page.isEmpty(); }
QByteArray Settings::exportAll() const {
    QJsonObject o, keys; for (auto &p : prefs()) if (shared(p) && value(p.key) != p.def) o[p.key] = QJsonValue::fromVariant(value(p.key));
    QSettings s; s.beginGroup("keys"); for (auto &k : s.childKeys()) keys[k] = s.value(k).toString();
    return QJsonDocument(QJsonObject{{"snuffle", 1}, {"settings", o}, {"keys", keys}}).toJson();
}
QString Settings::importAll(const QByteArray &d) {
    const QJsonObject o = QJsonDocument::fromJson(d).object();
    if (o["snuffle"].toInt() != 1) return L("This is not a Snuffle settings file.");
    const QJsonObject v = o["settings"].toObject(), k = o["keys"].toObject();
    for (auto &p : prefs()) if (shared(p)) set(p.key, v.contains(p.key) ? clean(p, v[p.key].toVariant()) : p.def);
    QSettings s; s.remove("keys"); for (auto i = k.begin(); i != k.end(); ++i) if (!i.key().contains('/')) s.setValue("keys/" + i.key(), i.value().toString().left(60));
    return {};
}
QVariant Settings::value(const QString &k) const { QReadLocker l(&m_l); return m_v.value(k); }
void Settings::set(const QString &k, const QVariant &v) {
    { QWriteLocker l(&m_l); if (m_v.value(k) == v) return; m_v[k] = v; }
    QSettings().setValue(k, v);
    emit changed(k);
}
void Settings::resetPage(const QString &page) { for (auto &p : prefs()) if (p.page == page) set(p.key, p.def); }
