#include "ColorScheme.hpp"

#include <QDir>
#include <QFile>
#include <QMap>
#include <QTextStream>

namespace winmerge {

QColor ColorSchemeManager::parseBgrHex(const QString& val, const QColor& fallback) {
    QString s = val.trimmed();
    if (s.isEmpty() || s.compare("0xffffffff", Qt::CaseInsensitive) == 0) {
        return fallback;
    }
    bool ok = false;
    uint num = 0;
    if (s.startsWith("0x", Qt::CaseInsensitive)) {
        num = s.mid(2).toUInt(&ok, 16);
        if (!ok) return fallback;
        // WinMerge stores COLORREF in 0xBBGGRR order
        int r = static_cast<int>(num & 0xFF);
        int g = static_cast<int>((num >> 8) & 0xFF);
        int b = static_cast<int>((num >> 16) & 0xFF);
        return QColor(r, g, b);
    }
    QColor c(s);
    return c.isValid() ? c : fallback;
}

QStringList ColorSchemeManager::availableSchemes() {
    return {
        "Monokai",
        "VS Dark",
        "Dracula",
        "One Dark",
        "Solarized Dark",
        "Midnight",
        "Twilight",
        "Default",
        "Modern",
        "Solarized Light"
    };
}

ColorScheme ColorSchemeManager::loadScheme(const QString& name) {
    ColorScheme cs;
    cs.name = name;

    const QString path = QString(":/resources/ColorSchemes/%1.ini").arg(name);
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return cs;
    }

    QMap<QString, QString> kv;
    QTextStream in(&f);
    while (!in.atEnd()) {
        QString line = in.readLine().trimmed();
        if (line.isEmpty() || line.startsWith(';') || line.startsWith('[')) continue;
        int eq = line.indexOf('=');
        if (eq > 0) {
            kv.insert(line.left(eq).trimmed(), line.mid(eq + 1).trimmed());
        }
    }

    // Background & Text (from explicit LinMerge keys or WinMerge DefaultSyntaxColors/Custom Colors)
    QColor bgDefault = (name == "Default" || name == "Modern" || name == "Solarized Light")
        ? QColor("#ffffff") : QColor("#1e1e1e");
    QColor fgDefault = (bgDefault.lightness() > 128) ? QColor("#1e1e1e") : QColor("#e2e2e2");

    if (kv.contains("Settings/BackgroundColor"))
        cs.background = parseBgrHex(kv["Settings/BackgroundColor"], bgDefault);
    else if (kv.contains("DefaultSyntaxColors/Color00"))
        cs.background = parseBgrHex(kv["DefaultSyntaxColors/Color00"], bgDefault);
    else if (kv.contains("Custom Colors/0"))
        cs.background = parseBgrHex(kv["Custom Colors/0"], bgDefault);
    else
        cs.background = bgDefault;

    if (kv.contains("Settings/TextColor"))
        cs.text = parseBgrHex(kv["Settings/TextColor"], fgDefault);
    else if (kv.contains("Custom Colors/1"))
        cs.text = parseBgrHex(kv["Custom Colors/1"], fgDefault);
    else
        cs.text = fgDefault;

    cs.isDark = cs.background.lightness() < 128;
    cs.gutterBg = cs.isDark ? cs.background.darker(118) : cs.background.darker(106);
    cs.gutterText = cs.isDark ? QColor("#8a8a84") : QColor("#666666");

    cs.diffModified = parseBgrHex(kv.value("Settings/DifferenceColor"),
                                  cs.isDark ? QColor("#3e3518") : QColor("#fff3b0"));
    cs.diffDeleted = parseBgrHex(kv.value("Settings/DifferenceDeletedColor"),
                                 cs.isDark ? QColor("#441f22") : QColor("#ffd6d6"));
    cs.diffInserted = parseBgrHex(kv.value("Settings/InsertedColor"),
                                  cs.isDark ? QColor("#1b3a24") : QColor("#d4f8dc"));
    cs.diffGhost = parseBgrHex(kv.value("Settings/GhostColor"),
                               cs.isDark ? QColor("#252528") : QColor("#e6e6ea"));
    cs.wordModified = parseBgrHex(kv.value("Settings/WordDifferenceColor"),
                                  cs.isDark ? QColor("#8f5e00") : QColor("#ffb74d"));
    cs.wordDeleted = parseBgrHex(kv.value("Settings/WordDifferenceDeletedColor"),
                                 cs.isDark ? QColor("#7a2240") : QColor("#ff8a80"));

    return cs;
}

}  // namespace winmerge
