#pragma once

#include <QColor>
#include <QString>
#include <QStringList>

namespace winmerge {

struct ColorScheme {
    QString name = "Monokai";
    bool isDark = true;
    QColor background = QColor("#272822");
    QColor text = QColor("#f8f8f2");
    QColor gutterBg = QColor("#1e1f1a");
    QColor gutterText = QColor("#90908a");
    QColor diffModified = QColor("#493e22");
    QColor diffDeleted = QColor("#4d2033");
    QColor diffInserted = QColor("#354220");
    QColor diffGhost = QColor("#2a302e");
    QColor wordModified = QColor("#756b1f");
    QColor wordDeleted = QColor("#8a1d52");
};

class ColorSchemeManager {
public:
    static QStringList availableSchemes();
    static ColorScheme loadScheme(const QString& name);
    static QColor parseBgrHex(const QString& val, const QColor& fallback);
};

}  // namespace winmerge
