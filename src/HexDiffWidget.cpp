#include "HexDiffWidget.hpp"

#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QMap>
#include <QPushButton>
#include <QScrollBar>
#include <QSplitter>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextStream>
#include <QVBoxLayout>
#include <algorithm>

namespace winmerge {

static bool isIntelHexExt(const QString& path) {
    const QString ext = QFileInfo(path).suffix().toLower();
    return ext == QStringLiteral("hex") || ext == QStringLiteral("ihex");
}

bool HexDiffWidget::isBinaryFile(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return false;
    const QByteArray sample = f.read(4096);
    if (sample.contains('\0')) return true;
    if (isIntelHexExt(path) && sample.trimmed().startsWith(':')) return true;
    return false;
}

QByteArray HexDiffWidget::loadFirmwareBytes(const QString& path, bool& ok, quint32& baseAddrOut, bool& isIntelHexOut) {
    baseAddrOut = 0;
    isIntelHexOut = false;
    constexpr qint64 kMaxBytes = 2 * 1024 * 1024;

    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        ok = false;
        return {};
    }
    ok = true;

    if (!isIntelHexExt(path)) {
        return f.read(kMaxBytes);
    }

    // Parse Intel HEX (:LLAAAATTDD...CC) into contiguous Flash image (0xFF-filled gaps)
    QTextStream in(&f);
    quint32 upperAddr = 0;
    QMap<quint32, unsigned char> mem;
    quint32 minAddr = UINT32_MAX;
    quint32 maxAddr = 0;

    while (!in.atEnd()) {
        const QString line = in.readLine().trimmed();
        if (!line.startsWith(':') || line.length() < 11) continue;
        bool pOk = false;
        const int len = line.mid(1, 2).toInt(&pOk, 16);
        const quint32 addr = line.mid(3, 4).toUInt(&pOk, 16);
        const int type = line.mid(7, 2).toInt(&pOk, 16);
        if (!pOk || line.length() < 11 + len * 2) continue;

        if (type == 0x00) {
            for (int i = 0; i < len; ++i) {
                const quint32 fullAddr = upperAddr + addr + static_cast<quint32>(i);
                const unsigned char b = static_cast<unsigned char>(line.mid(9 + i * 2, 2).toInt(nullptr, 16));
                mem.insert(fullAddr, b);
                minAddr = std::min(minAddr, fullAddr);
                maxAddr = std::max(maxAddr, fullAddr);
            }
        } else if (type == 0x01) {
            break;
        } else if (type == 0x02 && len >= 2) {
            upperAddr = line.mid(9, 4).toUInt(nullptr, 16) << 4;
        } else if (type == 0x04 && len >= 2) {
            upperAddr = line.mid(9, 4).toUInt(nullptr, 16) << 16;
        }
    }

    if (mem.isEmpty() || maxAddr < minAddr) {
        f.seek(0);
        return f.read(kMaxBytes);
    }

    isIntelHexOut = true;
    baseAddrOut = minAddr & ~0x0FU;
    const quint64 span = std::min<quint64>(static_cast<quint64>(maxAddr - baseAddrOut + 1), static_cast<quint64>(kMaxBytes));
    QByteArray out(static_cast<int>(span), static_cast<char>(0xFF));
    for (auto it = mem.cbegin(); it != mem.cend(); ++it) {
        const quint64 off = it.key() - baseAddrOut;
        if (off < span) out[static_cast<int>(off)] = static_cast<char>(it.value());
    }
    return out;
}

HexDiffWidget::HexDiffWidget(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(4, 4, 4, 4);
    root->setSpacing(4);

    auto* nav = new QHBoxLayout();
    auto* btnPrev = new QPushButton("Prev Hex Diff", this);
    auto* btnNext = new QPushButton("Next Hex Diff", this);
    connect(btnPrev, &QPushButton::clicked, this, &HexDiffWidget::prevDiff);
    connect(btnNext, &QPushButton::clicked, this, &HexDiffWidget::nextDiff);
    nav->addWidget(btnPrev);
    nav->addWidget(btnNext);
    nav->addStretch(1);
    root->addLayout(nav);

    auto* splitter = new QSplitter(Qt::Horizontal, this);
    for (int i = 0; i < 3; ++i) {
        auto* box = new QWidget(this);
        auto* v = new QVBoxLayout(box);
        v->setContentsMargins(0, 0, 0, 0);
        v->setSpacing(2);

        m_lblHeader[i] = new QLabel(box);
        m_lblHeader[i]->setMinimumWidth(0);
        m_lblHeader[i]->setFixedHeight(22);
        m_lblHeader[i]->setStyleSheet("padding: 2px 6px; font-weight: bold;");
        v->addWidget(m_lblHeader[i]);

        m_editors[i] = new QPlainTextEdit(box);
        m_editors[i]->setReadOnly(true);
        m_editors[i]->setLineWrapMode(QPlainTextEdit::NoWrap);
        m_editors[i]->setFont(QFont("Ubuntu Mono", 10));
        v->addWidget(m_editors[i], 1);

        splitter->addWidget(box);
    }
    root->addWidget(splitter, 1);

    for (int i = 0; i < 3; ++i) {
        connect(m_editors[i]->verticalScrollBar(), &QScrollBar::valueChanged, this, [this, i](int v) {
            if (m_syncing) return;
            m_syncing = true;
            for (int j = 0; j < 3; ++j) {
                if (j != i && m_editors[j]->isVisible()) m_editors[j]->verticalScrollBar()->setValue(v);
            }
            m_syncing = false;
        });
    }
}

bool HexDiffWidget::loadFiles(const QString& leftPath, const QString& rightPath) {
    m_threeWay = false;
    m_editors[1]->parentWidget()->setVisible(false);

    bool okL = true, okR = true;
    quint32 baseL = 0, baseR = 0;
    bool hexL = false, hexR = false;
    m_bytes[0] = leftPath.isEmpty() ? QByteArray{} : loadFirmwareBytes(leftPath, okL, baseL, hexL);
    m_bytes[1].clear();
    m_bytes[2] = rightPath.isEmpty() ? QByteArray{} : loadFirmwareBytes(rightPath, okR, baseR, hexR);
    m_baseAddr = hexL ? baseL : (hexR ? baseR : 0);

    auto fmtHdr = [](const QString& side, const QString& p, int sz, bool isHex) {
        const bool trunc = !isHex && !p.isEmpty() && QFileInfo(p).size() > 2 * 1024 * 1024;
        return QString("%1: %2 (%3 B%4%5)")
            .arg(side, QFileInfo(p).fileName())
            .arg(sz)
            .arg(isHex ? ", Intel HEX" : "", trunc ? ", TRUNCATED >2 MiB" : "");
    };
    m_lblHeader[0]->setText(fmtHdr("Left", leftPath, m_bytes[0].size(), hexL));
    m_lblHeader[0]->setToolTip(leftPath);
    m_lblHeader[2]->setText(fmtHdr("Right", rightPath, m_bytes[2].size(), hexR));
    m_lblHeader[2]->setToolTip(rightPath);

    rebuildViews();
    if ((!hexL && QFileInfo(leftPath).size() > 2 * 1024 * 1024) ||
        (!hexR && QFileInfo(rightPath).size() > 2 * 1024 * 1024)) {
        emit statusChanged("Warning: binary exceeds 2 MiB preview limit; comparison truncated to first 2 MiB.");
    }
    return okL && okR;
}

bool HexDiffWidget::loadThreeFiles(const QString& leftPath, const QString& middlePath, const QString& rightPath) {
    m_threeWay = true;
    m_editors[1]->parentWidget()->setVisible(true);

    bool ok[3] = {true, true, true};
    quint32 bases[3] = {0, 0, 0};
    bool isHex[3] = {false, false, false};
    const QString paths[3] = {leftPath, middlePath, rightPath};
    const QString sides[3] = {"Left", "Middle", "Right"};

    for (int i = 0; i < 3; ++i) {
        m_bytes[i] = paths[i].isEmpty() ? QByteArray{} : loadFirmwareBytes(paths[i], ok[i], bases[i], isHex[i]);
        m_lblHeader[i]->setText(QString("%1: %2 (%3 B%4)")
                                    .arg(sides[i], QFileInfo(paths[i]).fileName())
                                    .arg(m_bytes[i].size())
                                    .arg(isHex[i] ? ", Intel HEX" : ""));
        m_lblHeader[i]->setToolTip(paths[i]);
    }
    m_baseAddr = isHex[1] ? bases[1] : (isHex[0] ? bases[0] : (isHex[2] ? bases[2] : 0));

    rebuildViews();
    return ok[0] && ok[1] && ok[2];
}

void HexDiffWidget::setColorScheme(const ColorScheme& scheme) {
    m_scheme = scheme;
    const QString borderCol = scheme.isDark ? "#353630" : "#cccccc";
    const QString css = QString("QPlainTextEdit { background: %1; color: %2; border: 1px solid %3; }")
                            .arg(scheme.background.name(), scheme.text.name(), borderCol);
    const QString hdrBg = scheme.isDark ? "#2c2d30" : "#e8eaef";
    const QString hdrCols[3] = {
        scheme.isDark ? "#79c0ff" : "#0969da",
        scheme.isDark ? "#e3b341" : "#9a6700",
        scheme.isDark ? "#7ee787" : "#1a7f37"
    };
    for (int i = 0; i < 3; ++i) {
        m_editors[i]->setStyleSheet(css);
        m_lblHeader[i]->setStyleSheet(
            QString("padding: 2px 6px; font-weight: bold; background: %1; color: %2; border-bottom: 1px solid %3;")
                .arg(hdrBg, hdrCols[i], borderCol));
    }
    highlightDifferences();
}

void HexDiffWidget::rebuildViews() {
    const int maxLen = m_threeWay ? std::max({m_bytes[0].size(), m_bytes[1].size(), m_bytes[2].size()})
                                  : std::max(m_bytes[0].size(), m_bytes[2].size());
    const int totalRows = (maxLen + 15) / 16;
    QStringList lines[3];
    for (int p = 0; p < 3; ++p) lines[p].reserve(totalRows);
    m_diffRows.clear();

    int diffBytes = 0;
    int conflictBytes = 0;
    for (int row = 0; row < totalRows; ++row) {
        const int base = row * 16;
        const quint32 dispAddr = m_baseAddr + static_cast<quint32>(base);
        auto formatRow = [base, dispAddr](const QByteArray& buf) {
            QString hexPart;
            QString asciiPart;
            for (int c = 0; c < 16; ++c) {
                if (c == 8) hexPart += ' ';
                if (base + c < buf.size()) {
                    const unsigned char b = static_cast<unsigned char>(buf[base + c]);
                    hexPart += QString("%1 ").arg(b, 2, 16, QLatin1Char('0')).toUpper();
                    asciiPart += (b >= 32 && b < 127) ? QChar(b) : QChar('.');
                } else {
                    hexPart += QStringLiteral("   ");
                    asciiPart += ' ';
                }
            }
            return QString("%1: %2 |%3|").arg(dispAddr, 8, 16, QLatin1Char('0')).toUpper().arg(hexPart, asciiPart);
        };

        lines[0].append(formatRow(m_bytes[0]));
        if (m_threeWay) lines[1].append(formatRow(m_bytes[1]));
        lines[2].append(formatRow(m_bytes[2]));

        bool rowDiff = false;
        for (int c = 0; c < 16; ++c) {
            const int idx = base + c;
            if (idx >= maxLen) break;
            if (!m_threeWay) {
                const bool inL = idx < m_bytes[0].size();
                const bool inR = idx < m_bytes[2].size();
                if (inL != inR || (inL && m_bytes[0][idx] != m_bytes[2][idx])) {
                    ++diffBytes;
                    rowDiff = true;
                }
            } else {
                const int bL = (idx < m_bytes[0].size()) ? static_cast<unsigned char>(m_bytes[0][idx]) : -1;
                const int bM = (idx < m_bytes[1].size()) ? static_cast<unsigned char>(m_bytes[1][idx]) : -1;
                const int bR = (idx < m_bytes[2].size()) ? static_cast<unsigned char>(m_bytes[2][idx]) : -1;
                if (bL != bM || bM != bR) {
                    ++diffBytes;
                    rowDiff = true;
                    if (bL != bM && bR != bM && bL != bR) ++conflictBytes;
                }
            }
        }
        if (rowDiff) m_diffRows.append(row);
    }

    m_editors[0]->setPlainText(lines[0].join('\n'));
    if (m_threeWay) m_editors[1]->setPlainText(lines[1].join('\n'));
    m_editors[2]->setPlainText(lines[2].join('\n'));
    m_curDiffIdx = m_diffRows.isEmpty() ? -1 : 0;
    highlightDifferences();

    if (m_threeWay) {
        emit statusChanged(QString("3-Way Hex Compare: %1 differing bytes (%2 conflicts) across %3 rows")
                               .arg(diffBytes).arg(conflictBytes).arg(m_diffRows.size()));
    } else {
        emit statusChanged(QString("Hex Compare: %1 differing bytes across %2 rows").arg(diffBytes).arg(m_diffRows.size()));
    }
}

void HexDiffWidget::highlightDifferences() {
    QList<QTextEdit::ExtraSelection> ex[3];
    const QColor rowModBg = m_scheme.diffModified.isValid() ? m_scheme.diffModified : QColor(255, 210, 80, 60);
    const QColor rowConBg = m_scheme.diffDeleted.isValid() ? m_scheme.diffDeleted : QColor(255, 190, 190);
    const QColor byteModBg = m_scheme.wordModified.isValid() ? m_scheme.wordModified : QColor(255, 200, 60, 130);
    const QColor byteConBg = m_scheme.wordDeleted.isValid() ? m_scheme.wordDeleted : QColor(255, 100, 100, 140);

    for (int r : m_diffRows) {
        QTextBlock blks[3] = {
            m_editors[0]->document()->findBlockByNumber(r),
            m_threeWay ? m_editors[1]->document()->findBlockByNumber(r) : QTextBlock(),
            m_editors[2]->document()->findBlockByNumber(r)
        };
        if (!blks[0].isValid() || !blks[2].isValid()) continue;

        bool rowConflict = false;
        const int base = r * 16;
        if (m_threeWay) {
            for (int c = 0; c < 16; ++c) {
                const int idx = base + c;
                const int bL = (idx < m_bytes[0].size()) ? static_cast<unsigned char>(m_bytes[0][idx]) : -1;
                const int bM = (idx < m_bytes[1].size()) ? static_cast<unsigned char>(m_bytes[1][idx]) : -1;
                const int bR = (idx < m_bytes[2].size()) ? static_cast<unsigned char>(m_bytes[2][idx]) : -1;
                if (bL != bM && bR != bM && bL != bR) {
                    rowConflict = true;
                    break;
                }
            }
        }

        const QColor rBg = (m_threeWay && rowConflict) ? rowConBg : rowModBg;
        for (int p = 0; p < 3; ++p) {
            if (p == 1 && !m_threeWay) continue;
            QTextEdit::ExtraSelection s;
            s.format.setBackground(rBg);
            s.format.setProperty(QTextFormat::FullWidthSelection, true);
            s.cursor = QTextCursor(blks[p]);
            ex[p].append(s);
        }

        for (int c = 0; c < 16; ++c) {
            const int idx = base + c;
            const int bL = (idx < m_bytes[0].size()) ? static_cast<unsigned char>(m_bytes[0][idx]) : -1;
            const int bM = (idx < m_bytes[1].size()) ? static_cast<unsigned char>(m_bytes[1][idx]) : -1;
            const int bR = (idx < m_bytes[2].size()) ? static_cast<unsigned char>(m_bytes[2][idx]) : -1;
            const bool diff = m_threeWay ? (bL != bM || bM != bR) : (bL != bR);
            if (!diff) continue;

            const bool isCon = m_threeWay && (bL != bM && bR != bM && bL != bR);
            const QColor bBg = (!m_threeWay || isCon) ? byteConBg : byteModBg;
            const int hexOff = 10 + c * 3 + (c >= 8 ? 1 : 0);
            const int asciiOff = 61 + c;

            auto addByte = [&bBg](QList<QTextEdit::ExtraSelection>& out, const QTextBlock& blk, int pos, int len) {
                if (!blk.isValid() || pos + len > blk.text().length()) return;
                QTextEdit::ExtraSelection sel;
                sel.format.setBackground(bBg);
                sel.cursor = QTextCursor(blk);
                sel.cursor.setPosition(blk.position() + pos);
                sel.cursor.setPosition(blk.position() + pos + len, QTextCursor::KeepAnchor);
                out.append(sel);
            };
            for (int p = 0; p < 3; ++p) {
                if (p == 1 && !m_threeWay) continue;
                addByte(ex[p], blks[p], hexOff, 2);
                addByte(ex[p], blks[p], asciiOff, 1);
            }
        }
    }

    m_editors[0]->setExtraSelections(ex[0]);
    if (m_threeWay) m_editors[1]->setExtraSelections(ex[1]);
    m_editors[2]->setExtraSelections(ex[2]);
}

void HexDiffWidget::nextDiff() {
    if (m_diffRows.isEmpty()) return;
    m_curDiffIdx = (m_curDiffIdx + 1) % m_diffRows.size();
    const int r = m_diffRows[m_curDiffIdx];
    for (int p = 0; p < 3; ++p) {
        if (p == 1 && !m_threeWay) continue;
        m_editors[p]->setTextCursor(QTextCursor(m_editors[p]->document()->findBlockByNumber(r)));
        m_editors[p]->centerCursor();
    }
}

void HexDiffWidget::prevDiff() {
    if (m_diffRows.isEmpty()) return;
    m_curDiffIdx = (m_curDiffIdx - 1 + m_diffRows.size()) % m_diffRows.size();
    const int r = m_diffRows[m_curDiffIdx];
    for (int p = 0; p < 3; ++p) {
        if (p == 1 && !m_threeWay) continue;
        m_editors[p]->setTextCursor(QTextCursor(m_editors[p]->document()->findBlockByNumber(r)));
        m_editors[p]->centerCursor();
    }
}

}  // namespace winmerge
