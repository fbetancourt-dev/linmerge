#pragma once

#include "ColorScheme.hpp"

#include <QLabel>
#include <QTableWidget>
#include <QWidget>

namespace winmerge {

class TableDiffWidget : public QWidget {
    Q_OBJECT
public:
    explicit TableDiffWidget(QWidget* parent = nullptr);

    bool loadFiles(const QString& leftPath, const QString& rightPath);
    void setColorScheme(const ColorScheme& scheme);
    static bool isTableFile(const QString& path);

signals:
    void statusChanged(const QString& summary);

private:
    static QVector<QStringList> parseCsv(const QString& path, QChar sep, bool& ok);
    void applyTables();

    QVector<QStringList> m_leftRows;
    QVector<QStringList> m_rightRows;
    ColorScheme m_scheme;
    bool m_syncing = false;

    QLabel* m_lblLeft = nullptr;
    QLabel* m_lblRight = nullptr;
    QTableWidget* m_tblLeft = nullptr;
    QTableWidget* m_tblRight = nullptr;
};

}  // namespace winmerge
