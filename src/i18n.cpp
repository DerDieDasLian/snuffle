#include "i18n.h"
#include "settings.h"
#include <QFile>
#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
static QHash<QByteArray, QString> table;
static QString lang = "en";
static QLocale loc(QLocale::English);
void initLanguage() {
    QString want = cfgS("language");
    lang = want == "auto" ? QLocale::system().name().left(2) : want;
    table.clear();
    QFile f(":/i18n/" + lang + ".json");
    if (!f.open(QIODevice::ReadOnly)) lang = "en";
    else { const auto o = QJsonDocument::fromJson(f.readAll()).object(); for (auto it = o.begin(); it != o.end(); ++it) if (!it.value().toString().isEmpty()) table.insert(it.key().toUtf8(), it.value().toString()); }
    loc = QLocale::system().name().startsWith(lang) ? QLocale::system() : QLocale(lang);
}
QString L(const char *en) {
    auto it = table.constFind(QByteArray::fromRawData(en, qstrlen(en))); QString t = it == table.cend() ? QString::fromUtf8(en) : *it;
#ifdef __APPLE__
    t.replace("Ctrl+", "⌘").replace("Strg+", "⌘").replace("⌘Enter", "⌘↩"); // Qt tauscht die Tasten selbst, die Texte nicht
#endif
    return t;
}
const QLocale &uiLocale() { return loc; }
QString uiLanguage() { return lang; }
