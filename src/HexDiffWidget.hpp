#pragma once

#include "ColorScheme.hpp"

#include <QByteArray>
#include <QLabel>
#include <QPlainTextEdit>
#include <QVector>
#include <QWidget>
#include <cstdint>

namespace winmerge {

class HexDiffWidget : public QWidget {
    Q_OBJECT
public:
    explicit HexDiffWidget(QWidget* parent = nullptr);

    bool loadFiles(const QString& leftPath, const QString& rightPath);
    bool loadThreeFiles(const QString& leftPath, const QString& middlePath, const QString& rightPath);
    void setColorScheme(const ColorScheme& scheme);
    void nextDiff();
    void prevDiff();
    static bool isBinaryFile(const QString& path);

signals:
    void statusChanged(const QString& summary);

private:
    static QByteArray loadFirmwareBytes(const QString& path, bool& ok, quint32& baseAddrOut, bool& isIntelHexOut);
    void rebuildViews();
    void highlightDifferences();

    bool m_threeWay = false;
    QByteArray m_bytes[3];
    quint32 m_baseAddr = 0;
    QVector<int> m_diffRows;
    int m_curDiffIdx = -1;
    bool m_syncing = false;
    ColorScheme m_scheme;

    QLabel* m_lblHeader[3] = {};
    QPlainTextEdit* m_editors[3] = {};
};

}  // namespace winmerge
