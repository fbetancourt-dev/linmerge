#include "ThreeWayDiffWidget.hpp"

#include <QApplication>
#include <QClipboard>
#include <QFile>
#include <QHBoxLayout>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QScrollBar>
#include <QSplitter>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextStream>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>

namespace winmerge {

// --- LocationBar3Widget (3-Column Location Pane) ---

LocationBar3Widget::LocationBar3Widget(QWidget* parent) : QWidget(parent) {
    setFixedWidth(56);
    setCursor(Qt::PointingHandCursor);
}

void LocationBar3Widget::setData(const QVector<Row3>& rows, int activeHunk, const ColorScheme& scheme) {
    m_rows = rows;
    m_activeHunk = activeHunk;
    m_scheme = scheme;
    update();
}

void LocationBar3Widget::setViewportRange(int firstVisibleRow, int visibleRows) {
    m_firstVisible = firstVisibleRow;
    m_visibleRows = std::max(1, visibleRows);
    update();
}

void LocationBar3Widget::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, false);

    const QColor paneBg = m_scheme.isDark ? QColor("#25252b") : QColor("#eaedf4");
    const QColor hdrBg = m_scheme.isDark ? QColor("#3a3b42") : QColor("#8e939e");
    const QColor colBg = m_scheme.isDark ? QColor("#1e1f1c") : QColor("#f7f8fa");
    p.fillRect(rect(), paneBg);

    p.fillRect(2, 2, width() - 4, 16, hdrBg);
    p.setPen(Qt::white);
    QFont f = font();
    f.setPointSize(7);
    f.setBold(true);
    p.setFont(f);
    p.drawText(2, 2, width() - 4, 16, Qt::AlignCenter, QStringLiteral("Loc 3W"));

    const int topY = 22;
    const int mapH = std::max(20, height() - topY - 8);
    const int colW = 12;
    const int x0 = 6;
    const int x1 = 22;
    const int x2 = 38;

    p.fillRect(x0, topY, colW, mapH, colBg);
    p.fillRect(x1, topY, colW, mapH, colBg);
    p.fillRect(x2, topY, colW, mapH, colBg);

    if (m_rows.isEmpty()) return;
    const int total = m_rows.size();
    const QColor conflictCol("#f85149");
    const QColor chgCol = m_scheme.isDark ? QColor("#d29922") : QColor("#e6b800");
    const QColor midCol = m_scheme.isDark ? QColor("#58a6ff") : QColor("#4d94ff");

    for (int i = 0; i < total; ++i) {
        const auto& r = m_rows[i];
        if (!r.leftChanged && !r.rightChanged && !r.conflict) continue;
        const int y1 = topY + (i * mapH) / total;
        const int y2 = topY + ((i + 1) * mapH) / total;
        const int h = std::max(2, y2 - y1);
        if (r.conflict) {
            p.fillRect(x0, y1, colW, h, conflictCol);
            p.fillRect(x1, y1, colW, h, conflictCol);
            p.fillRect(x2, y1, colW, h, conflictCol);
        } else {
            if (r.leftChanged) p.fillRect(x0, y1, colW, h, chgCol);
            p.fillRect(x1, y1, colW, h, midCol);
            if (r.rightChanged) p.fillRect(x2, y1, colW, h, chgCol);
        }
    }

    if (m_activeHunk >= 0) {
        int firstR = -1, lastR = -1;
        for (int i = 0; i < total; ++i) {
            if (m_rows[i].hunkIndex == m_activeHunk) {
                if (firstR < 0) firstR = i;
                lastR = i;
            }
        }
        if (firstR >= 0) {
            int hy1 = topY + (firstR * mapH) / total;
            int hy2 = topY + ((lastR + 1) * mapH) / total;
            int hh = std::max(5, hy2 - hy1);
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(m_scheme.isDark ? QColor("#fa6400") : QColor("#0078d4"), 2));
            p.drawRoundedRect(x0 - 2, hy1 - 1, (x2 + colW) - x0 + 4, hh + 2, 2, 2);
        }
    }

    int vy = topY + (std::clamp(m_firstVisible, 0, total) * mapH) / total;
    int vh = std::clamp((m_visibleRows * mapH) / total, 14, mapH);
    if (vy + vh > topY + mapH) vh = std::max(8, topY + mapH - vy);
    QColor vpFill = m_scheme.isDark ? QColor(140, 160, 220, 32) : QColor(100, 120, 200, 36);
    QColor vpEdge = m_scheme.isDark ? QColor(160, 180, 240, 110) : QColor(100, 120, 200, 120);
    p.setBrush(vpFill);
    p.setPen(QPen(vpEdge, 1));
    p.drawRoundedRect(3, vy, width() - 6, vh, 4, 4);
}

void LocationBar3Widget::mousePressEvent(QMouseEvent* event) {
    if (event->button() != Qt::LeftButton || m_rows.isEmpty()) return;
    m_dragging = true;
    const int topY = 22;
    const int mapH = std::max(20, height() - topY - 8);
    int relY = std::clamp(static_cast<int>(event->position().y()) - topY, 0, mapH);
    int row = (relY * m_rows.size()) / mapH;
    row = std::clamp(row, 0, static_cast<int>(m_rows.size()) - 1);
    emit scrollRequested(std::max(0, row - m_visibleRows / 2));
}

void LocationBar3Widget::mouseMoveEvent(QMouseEvent* event) {
    if (!m_dragging || m_rows.isEmpty()) return;
    const int topY = 22;
    const int mapH = std::max(20, height() - topY - 8);
    int relY = std::clamp(static_cast<int>(event->position().y()) - topY, 0, mapH);
    int row = (relY * m_rows.size()) / mapH;
    row = std::clamp(row, 0, static_cast<int>(m_rows.size()) - 1);
    emit scrollRequested(std::max(0, row - m_visibleRows / 2));
}

void LocationBar3Widget::mouseReleaseEvent(QMouseEvent*) {
    m_dragging = false;
}

// --- ThreeWayDiffWidget ---

ThreeWayDiffWidget::ThreeWayDiffWidget(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    auto* bar = new QHBoxLayout();
    bar->setContentsMargins(6, 4, 6, 4);
    auto* btnPrev = new QPushButton("Prev Conflict", this);
    auto* btnNext = new QPushButton("Next Conflict", this);
    auto* btnUseL = new QPushButton("Use Left -> Middle", this);
    auto* btnUseR = new QPushButton("Use Right -> Middle", this);
    auto* btnSave = new QPushButton("Save Middle", this);
    connect(btnPrev, &QPushButton::clicked, this, &ThreeWayDiffWidget::prevConflict);
    connect(btnNext, &QPushButton::clicked, this, &ThreeWayDiffWidget::nextConflict);
    connect(btnUseL, &QPushButton::clicked, this, &ThreeWayDiffWidget::useLeftForCurrent);
    connect(btnUseR, &QPushButton::clicked, this, &ThreeWayDiffWidget::useRightForCurrent);
    connect(btnSave, &QPushButton::clicked, this, &ThreeWayDiffWidget::saveMiddle);
    bar->addWidget(btnPrev);
    bar->addWidget(btnNext);
    bar->addSpacing(12);
    bar->addWidget(btnUseL);
    bar->addWidget(btnUseR);
    bar->addWidget(btnSave);
    bar->addStretch(1);
    root->addLayout(bar);

    auto* vSplitter = new QSplitter(Qt::Vertical, this);

    auto* topArea = new QWidget(this);
    auto* body = new QHBoxLayout(topArea);
    body->setContentsMargins(0, 0, 0, 0);
    body->setSpacing(0);

    m_locationBar = new LocationBar3Widget(this);
    body->addWidget(m_locationBar);

    auto* hSplitter = new QSplitter(Qt::Horizontal, this);
    const QString titles[3] = {"Left", "Middle (Base)", "Right"};
    for (int i = 0; i < 3; ++i) {
        auto* container = new QWidget(this);
        auto* v = new QVBoxLayout(container);
        v->setContentsMargins(0, 0, 0, 0);
        v->setSpacing(0);

        m_hdrBars[i] = new PaneHeaderBar(titles[i], container);
        m_hdrBars[i]->setActive(i == 0);
        v->addWidget(m_hdrBars[i]);

        m_editors[i] = new DiffEditorPane(container);
        if (i != 1) m_editors[i]->setReadOnly(true);
        v->addWidget(m_editors[i], 1);

        m_statusBars[i] = new QWidget(container);
        m_statusBars[i]->setFixedHeight(20);
        auto* sh = new QHBoxLayout(m_statusBars[i]);
        sh->setContentsMargins(6, 0, 6, 0);
        sh->setSpacing(8);
        m_statusInfo[i] = new QLabel(QStringLiteral("Ln: 1  Col: 1/1  Ch: 1/1"), m_statusBars[i]);
        m_statusMeta[i] = new QLabel(QStringLiteral("UTF-8   Unix"), m_statusBars[i]);
        m_statusMeta[i]->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        sh->addWidget(m_statusInfo[i], 1);
        sh->addWidget(m_statusMeta[i], 0);
        v->addWidget(m_statusBars[i]);

        hSplitter->addWidget(container);
    }
    body->addWidget(hSplitter, 1);

    // Bottom 3-Pane Diff Pane (Left, Middle, Right stacked + side caption bar)
    auto* detailBox = new QWidget(this);
    auto* detailOuter = new QHBoxLayout(detailBox);
    detailOuter->setContentsMargins(0, 2, 0, 0);
    detailOuter->setSpacing(2);

    auto* lblPaneBar = new VerticalCaptionBar("Diff Pane", this);
    detailOuter->addWidget(lblPaneBar);

    auto* detailLayout = new QVBoxLayout();
    detailLayout->setContentsMargins(0, 0, 0, 0);
    detailLayout->setSpacing(2);
    for (int i = 0; i < 3; ++i) {
        m_detailEditors[i] = new QPlainTextEdit(this);
        m_detailEditors[i]->setReadOnly(true);
        m_detailEditors[i]->setLineWrapMode(QPlainTextEdit::NoWrap);
        m_detailEditors[i]->setFont(QFont("Ubuntu Mono", 10));
        m_detailEditors[i]->setMinimumHeight(34);
        m_detailEditors[i]->setMaximumHeight(68);
        m_detailHl[i] = new CodeSyntaxHighlighter(m_detailEditors[i]->document());
        detailLayout->addWidget(m_detailEditors[i]);
    }
    detailOuter->addLayout(detailLayout, 1);

    vSplitter->addWidget(topArea);
    vSplitter->addWidget(detailBox);
    vSplitter->setStretchFactor(0, 1);
    vSplitter->setStretchFactor(1, 0);
    root->addWidget(vSplitter, 1);

    for (int i = 0; i < 3; ++i) {
        connect(m_editors[i], &QPlainTextEdit::cursorPositionChanged, this, [this, i]() {
            if (!m_updatingCursor && m_editors[i]->hasFocus()) {
                const int r = m_editors[i]->textCursor().blockNumber();
                m_updatingCursor = true;
                for (int k = 0; k < 3; ++k) {
                    if (k != i && !m_editors[k]->textCursor().hasSelection() && m_editors[k]->textCursor().blockNumber() != r) {
                        QTextCursor c(m_editors[k]->document()->findBlockByNumber(r));
                        if (!c.isNull()) m_editors[k]->setTextCursor(c);
                    }
                }
                m_updatingCursor = false;
                onCursorRowChanged(r);
            }
            updatePaneStatus(i);
        });
        connect(m_editors[i], &QPlainTextEdit::selectionChanged, this, [this, i]() {
            updatePaneStatus(i);
        });
        connect(m_hdrBars[i], &PaneHeaderBar::activated, this, [this, i]() {
            for (int k = 0; k < 3; ++k) m_hdrBars[k]->setActive(k == i);
        });
        connect(m_hdrBars[i], &PaneHeaderBar::pathChangeRequested, this, [this, i](const QString& np) {
            m_paths[i] = np;
            loadFiles(m_paths[0], m_paths[1], m_paths[2], m_opts);
        });
        connect(m_hdrBars[i], &PaneHeaderBar::clipboardLoadRequested, this, [this, i]() {
            m_lines[i] = QApplication::clipboard()->text().split('\n');
            m_hdrBars[i]->setCaption(QStringLiteral("(Clipboard)"));
            recompute();
        });
        if (i == 1) {
            connect(m_hdrBars[i], &PaneHeaderBar::saveRequested, this, &ThreeWayDiffWidget::saveMiddle);
            connect(m_editors[i], &QPlainTextEdit::modificationChanged, this, [this](bool mod) {
                m_hdrBars[1]->setDirty(mod);
                emit uiStateChanged();
            });
        }
        connect(m_editors[i]->verticalScrollBar(), &QScrollBar::valueChanged, this, [this, i](int v) {
            if (!m_syncing) {
                m_syncing = true;
                for (int j = 0; j < 3; ++j) {
                    if (j != i) m_editors[j]->verticalScrollBar()->setValue(v);
                }
                m_syncing = false;
            }
            if (i == 0) {
                int vis = std::max(1, m_editors[0]->viewport()->height() / std::max(1, m_editors[0]->fontMetrics().height()));
                m_locationBar->setViewportRange(v, vis);
            }
        });
    }

    connect(m_locationBar, &LocationBar3Widget::scrollRequested, this, [this](int firstRow) {
        m_editors[0]->verticalScrollBar()->setValue(firstRow);
    });
    connect(qApp, &QApplication::focusChanged, this, [this](QWidget*, QWidget* now) {
        if (!now) return;
        for (int p = 0; p < 3; ++p) {
            if (now == m_editors[p]) {
                for (int k = 0; k < 3; ++k) m_hdrBars[k]->setActive(k == p);
                break;
            }
        }
    });
}

static QStringList readLinesAndEol(const QString& path, bool& ok, QString& outEol) {
    QFile raw(path);
    if (!raw.open(QIODevice::ReadOnly)) {
        ok = false;
        return {};
    }
    const QByteArray sample = raw.read(65536);
    raw.close();
    if (sample.contains("\r\n")) outEol = QStringLiteral("Windows");
    else if (sample.contains('\r') && !sample.contains('\n')) outEol = QStringLiteral("Mac");
    else outEol = QStringLiteral("Unix");

    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        ok = false;
        return {};
    }
    ok = true;
    QTextStream in(&f);
    QStringList out;
    while (!in.atEnd()) out.append(in.readLine());
    return out;
}

bool ThreeWayDiffWidget::loadFiles(const QString& leftPath, const QString& middlePath, const QString& rightPath, const DiffOptions& opts) {
    m_paths[0] = leftPath;
    m_paths[1] = middlePath;
    m_paths[2] = rightPath;
    m_opts = opts;
    bool ok[3] = {true, true, true};
    m_midEnc = QStringLiteral("UTF-8");
    m_midEolRaw = QStringLiteral("\n");
    m_dirtyMiddle = false;
    for (int i = 0; i < 3; ++i) {
        m_eols[i] = QStringLiteral("Unix");
        if (i == 1 && !m_paths[i].isEmpty()) {
            m_lines[i] = FileDiffWidget::readFileLines(m_paths[i], ok[i], &m_eols[i], &m_midEnc, &m_midEolRaw);
        } else {
            m_lines[i] = m_paths[i].isEmpty() ? QStringList{} : readLinesAndEol(m_paths[i], ok[i], m_eols[i]);
        }
    }
    for (int i = 0; i < 3; ++i) {
        m_hdrBars[i]->setFilePath(m_paths[i]);
    }

    const QString langPath = !middlePath.isEmpty() ? middlePath : (!leftPath.isEmpty() ? leftPath : rightPath);
    for (int i = 0; i < 3; ++i) {
        m_editors[i]->setSyntaxLanguage(langPath, m_scheme.isDark);
        if (m_detailHl[i]) m_detailHl[i]->configure(langPath, m_scheme.isDark);
    }
    recompute();
    return ok[0] && ok[1] && ok[2];
}

void ThreeWayDiffWidget::recompute() {
    const DiffResult dLM = DiffEngine::computeDiff(m_lines[1], m_lines[0], m_opts);
    const DiffResult dMR = DiffEngine::computeDiff(m_lines[1], m_lines[2], m_opts);

    const int nMid = m_lines[1].size();
    QVector<QString> leftByMid(nMid + 1), rightByMid(nMid + 1);
    QVector<int> leftIdxByMid(nMid + 1, -1), rightIdxByMid(nMid + 1, -1);
    QVector<bool> lChg(nMid + 1, false), rChg(nMid + 1, false);

    for (const auto& r : dLM.rows) {
        if (r.leftLine >= 0 && r.leftLine < nMid) {
            leftIdxByMid[r.leftLine] = r.rightLine;
            leftByMid[r.leftLine] = (r.rightLine >= 0 && r.rightLine < m_lines[0].size()) ? m_lines[0][r.rightLine] : QString();
            if (r.op != DiffOp::Equal) lChg[r.leftLine] = true;
        }
    }
    for (const auto& r : dMR.rows) {
        if (r.leftLine >= 0 && r.leftLine < nMid) {
            rightIdxByMid[r.leftLine] = r.rightLine;
            rightByMid[r.leftLine] = (r.rightLine >= 0 && r.rightLine < m_lines[2].size()) ? m_lines[2][r.rightLine] : QString();
            if (r.op != DiffOp::Equal) rChg[r.leftLine] = true;
        }
    }

    const int maxRows = std::max({m_lines[0].size(), m_lines[1].size(), m_lines[2].size()});
    m_rows.clear();
    m_diffHunkStarts.clear();
    m_conflictRows.clear();

    int curHunk = -1;
    bool inDiff = false;
    for (int i = 0; i < maxRows; ++i) {
        Row3 row;
        row.middleLine = (i < m_lines[1].size()) ? i : -1;
        row.middle = (row.middleLine >= 0) ? m_lines[1][row.middleLine] : QString();
        row.leftLine = (i < nMid) ? leftIdxByMid[i] : ((i < m_lines[0].size()) ? i : -1);
        row.left = (row.leftLine >= 0 && row.leftLine < m_lines[0].size()) ? m_lines[0][row.leftLine] : QString();
        row.rightLine = (i < nMid) ? rightIdxByMid[i] : ((i < m_lines[2].size()) ? i : -1);
        row.right = (row.rightLine >= 0 && row.rightLine < m_lines[2].size()) ? m_lines[2][row.rightLine] : QString();
        row.leftChanged = (i < nMid) ? lChg[i] : (row.left != row.middle);
        row.rightChanged = (i < nMid) ? rChg[i] : (row.right != row.middle);
        row.conflict = row.leftChanged && row.rightChanged && (row.left != row.right);

        const bool anyDiff = row.leftChanged || row.rightChanged || row.conflict;
        if (anyDiff) {
            if (!inDiff) {
                curHunk = m_diffHunkStarts.size();
                m_diffHunkStarts.append(i);
                inDiff = true;
            }
            row.hunkIndex = curHunk;
        } else {
            inDiff = false;
        }
        if (row.conflict) m_conflictRows.append(i);
        m_rows.append(row);
    }

    m_currentHunk = m_diffHunkStarts.isEmpty() ? -1 : 0;
    m_curConflict = m_conflictRows.isEmpty() ? -1 : 0;
    m_curWordRow = -1;
    m_curWordSpan = -1;
    applyToPanes();
}

void ThreeWayDiffWidget::applyToPanes() {
    QStringList disp[3];
    QVector<DiffRow> meta[3];
    QVector<QVector<InlineSpan>> spans[3];
    for (int p = 0; p < 3; ++p) {
        disp[p].reserve(m_rows.size());
        meta[p].reserve(m_rows.size());
        spans[p].resize(m_rows.size());
    }

    for (int i = 0; i < m_rows.size(); ++i) {
        const auto& r = m_rows[i];
        disp[0].append(r.left);
        disp[1].append(r.middle);
        disp[2].append(r.right);

        const bool anyDiff = r.leftChanged || r.rightChanged || r.conflict;
        DiffRow rm;
        rm.hunkIndex = r.hunkIndex;
        rm.op = !anyDiff ? DiffOp::Equal : (r.conflict ? DiffOp::Deleted : DiffOp::Modified);

        DiffRow rmL = rm;
        rmL.leftLine = r.leftLine;
        rmL.rightLine = r.middleLine;
        meta[0].append(rmL);

        DiffRow rmM = rm;
        rmM.leftLine = r.middleLine;
        rmM.rightLine = r.middleLine;
        meta[1].append(rmM);

        DiffRow rmR = rm;
        rmR.leftLine = r.rightLine;
        rmR.rightLine = r.middleLine;
        meta[2].append(rmR);

        if (anyDiff) {
            auto [sL, sML] = DiffEngine::computeInlineDiff(r.left, r.middle);
            auto [sMR, sR] = DiffEngine::computeInlineDiff(r.middle, r.right);
            spans[0][i] = sL;
            spans[1][i] = !sML.isEmpty() ? sML : sMR;
            spans[2][i] = sR;
        }
    }

    for (int p = 0; p < 3; ++p) {
        m_editors[p]->setPlainText(disp[p].join('\n'));
        m_editors[p]->setRowMeta(meta[p], true, m_scheme, m_currentHunk);
        m_editors[p]->setInlineSpans(spans[p]);
        updatePaneStatus(p);
    }
    m_locationBar->setData(m_rows, m_currentHunk, m_scheme);
    syncLocationViewport();
    QTimer::singleShot(0, this, &ThreeWayDiffWidget::syncLocationViewport);
    updateDetailPane(m_editors[1]->textCursor().blockNumber());

    emit statusChanged(QString("3-Way Compare: %1 lines, %2 diff blocks, %3 conflicts")
                           .arg(m_rows.size())
                           .arg(m_diffHunkStarts.size())
                           .arg(m_conflictRows.size()));
    emit uiStateChanged();
}

void ThreeWayDiffWidget::setColorScheme(const ColorScheme& scheme) {
    syncMiddleFromEditor();
    m_scheme = scheme;
    const QString borderCol = scheme.isDark ? "#353630" : "#cccccc";
    const QString selBg = scheme.isDark ? "#264f78" : "#0078d7";
    const QString selFg = QStringLiteral("#ffffff");
    const QString css = QString("QPlainTextEdit { background: %1; color: %2; border: 1px solid %3; "
                                "selection-background-color: %4; selection-color: %5; }")
                            .arg(scheme.background.name(), scheme.text.name(), borderCol, selBg, selFg);
    const QString statusBg = scheme.isDark ? "#252622" : "#f0f0f0";
    const QString statusFg = scheme.isDark ? "#cccccc" : "#222222";
    const QString statusCss = QString("QWidget { background: %1; border-top: 1px solid %2; } "
                                      "QLabel { color: %3; font-size: 11px; border: none; background: transparent; }")
                                  .arg(statusBg, borderCol, statusFg);
    const QString hdrBg = scheme.isDark ? "#2c2d30" : "#e8eaef";
    const QString hdrCols[3] = {
        scheme.isDark ? "#79c0ff" : "#0969da",
        scheme.isDark ? "#e3b341" : "#9a6700",
        scheme.isDark ? "#7ee787" : "#1a7f37"
    };

    for (int p = 0; p < 3; ++p) {
        if (m_hdrBars[p]) m_hdrBars[p]->setColorScheme(scheme);
        m_editors[p]->setStyleSheet(css);
        QPalette pal = m_editors[p]->palette();
        pal.setColor(QPalette::Active, QPalette::Highlight, QColor(selBg));
        pal.setColor(QPalette::Active, QPalette::HighlightedText, QColor(selFg));
        pal.setColor(QPalette::Inactive, QPalette::Highlight, QColor(selBg));
        pal.setColor(QPalette::Inactive, QPalette::HighlightedText, QColor(selFg));
        m_editors[p]->setPalette(pal);
        if (m_detailEditors[p]) m_detailEditors[p]->setStyleSheet(css);
        if (m_statusBars[p]) m_statusBars[p]->setStyleSheet(statusCss);
    }
    if (!m_rows.isEmpty()) {
        if (m_dirtyMiddle) recompute();
        else applyToPanes();
    }
}

void ThreeWayDiffWidget::syncLocationViewport() {
    if (!m_editors[0] || !m_locationBar) return;
    const int vis = std::max(1, m_editors[0]->viewport()->height() / std::max(1, m_editors[0]->fontMetrics().height()));
    m_locationBar->setViewportRange(m_editors[0]->verticalScrollBar()->value(), vis);
}

void ThreeWayDiffWidget::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    syncLocationViewport();
}

void ThreeWayDiffWidget::updateDetailPane(int rowIndex) {
    if (m_rows.isEmpty() || rowIndex < 0 || rowIndex >= m_rows.size()) {
        for (int p = 0; p < 3; ++p) {
            m_detailEditors[p]->clear();
            m_detailEditors[p]->setExtraSelections({});
        }
        return;
    }
    const int targetHunk = m_rows[rowIndex].hunkIndex;
    if (targetHunk < 0) {
        for (int p = 0; p < 3; ++p) {
            m_detailEditors[p]->clear();
            m_detailEditors[p]->setExtraSelections({});
        }
        return;
    }

    QStringList hL, hM, hR;
    QVector<Row3> hunkRows;
    for (const auto& r : m_rows) {
        if (r.hunkIndex == targetHunk) {
            hL.append(r.left);
            hM.append(r.middle);
            hR.append(r.right);
            hunkRows.append(r);
        }
    }
    m_detailEditors[0]->setPlainText(hL.join('\n'));
    m_detailEditors[1]->setPlainText(hM.join('\n'));
    m_detailEditors[2]->setPlainText(hR.join('\n'));

    QList<QTextEdit::ExtraSelection> dex[3];
    for (int idx = 0; idx < hunkRows.size(); ++idx) {
        const auto& r = hunkRows[idx];
        const bool anyDiff = r.leftChanged || r.rightChanged || r.conflict;
        if (!anyDiff) continue;
        const QColor lineBg = r.conflict ? m_scheme.diffDeleted : m_scheme.diffModified;
        const QColor wordBg = r.conflict ? m_scheme.wordDeleted : m_scheme.wordModified;
        auto [spL, spML] = DiffEngine::computeInlineDiff(r.left, r.middle);
        auto [spMR, spR] = DiffEngine::computeInlineDiff(r.middle, r.right);
        const QVector<InlineSpan> sp[3] = {spL, !spML.isEmpty() ? spML : spMR, spR};

        for (int p = 0; p < 3; ++p) {
            QTextBlock blk = m_detailEditors[p]->document()->findBlockByNumber(idx);
            if (!blk.isValid()) continue;
            QTextEdit::ExtraSelection lineSel;
            lineSel.format.setBackground(lineBg);
            lineSel.format.setProperty(QTextFormat::FullWidthSelection, true);
            lineSel.cursor = QTextCursor(blk);
            dex[p].append(lineSel);
            for (const auto& s : sp[p]) {
                if (s.start + s.length > blk.text().length()) continue;
                QTextEdit::ExtraSelection wsel;
                wsel.format.setBackground(wordBg);
                wsel.cursor = QTextCursor(blk);
                wsel.cursor.setPosition(blk.position() + s.start);
                wsel.cursor.setPosition(blk.position() + s.start + s.length, QTextCursor::KeepAnchor);
                dex[p].append(wsel);
            }
        }
    }
    for (int p = 0; p < 3; ++p) m_detailEditors[p]->setExtraSelections(dex[p]);
}

void ThreeWayDiffWidget::updatePaneStatus(int paneIdx) {
    if (paneIdx < 0 || paneIdx >= 3) return;
    auto* ed = m_editors[paneIdx];
    const QTextCursor cur = ed->textCursor();
    const int rowIdx = cur.blockNumber();
    QString lineStr = QString::number(rowIdx + 1);
    if (rowIdx >= 0 && rowIdx < m_rows.size()) {
        const int rl = (paneIdx == 0) ? m_rows[rowIdx].leftLine : (paneIdx == 1 ? m_rows[rowIdx].middleLine : m_rows[rowIdx].rightLine);
        lineStr = (rl >= 0) ? QString::number(rl + 1) : QStringLiteral("-");
    }
    const QString lineText = cur.block().text();
    const int posInBlock = cur.positionInBlock();
    const int lineLen = lineText.length();
    auto calcCol = [&lineText](int upTo) {
        int col = 0;
        const int n = std::min(upTo, static_cast<int>(lineText.length()));
        for (int i = 0; i < n; ++i) col += (lineText[i] == '\t') ? (4 - (col % 4)) : 1;
        return col + 1;
    };
    QString status = QStringLiteral("Ln: %1  Col: %2/%3  Ch: %4/%5")
                         .arg(lineStr)
                         .arg(calcCol(posInBlock))
                         .arg(calcCol(lineLen))
                         .arg(posInBlock + 1)
                         .arg(lineLen + 1);
    if (cur.hasSelection()) {
        const QTextDocument* doc = ed->document();
        const int selStart = cur.selectionStart();
        const int selEnd = cur.selectionEnd();
        const int startBlk = doc->findBlock(selStart).blockNumber();
        const QTextBlock endTextBlk = doc->findBlock(selEnd);
        int endBlk = endTextBlk.blockNumber();
        if (selEnd > selStart && endTextBlk.position() == selEnd && endBlk > startBlk) --endBlk;
        status += QStringLiteral("  Sel: %1 | %2").arg(std::max(1, endBlk - startBlk + 1)).arg(selEnd - selStart);
    }
    m_statusInfo[paneIdx]->setText(status);
    m_statusMeta[paneIdx]->setText(QStringLiteral("UTF-8   %1").arg(m_eols[paneIdx]));
}

void ThreeWayDiffWidget::onCursorRowChanged(int rowIndex) {
    if (m_updatingCursor) return;
    if (rowIndex >= 0 && rowIndex < m_rows.size()) {
        const int hIdx = m_rows[rowIndex].hunkIndex;
        if (hIdx != m_currentHunk) {
            m_currentHunk = hIdx;
            m_locationBar->setData(m_rows, m_currentHunk, m_scheme);
        }
    }
    updateDetailPane(rowIndex);
    emit uiStateChanged();
}

void ThreeWayDiffWidget::scrollToHunk(int hunkIdx) {
    if (hunkIdx < 0 || hunkIdx >= m_diffHunkStarts.size()) return;
    m_currentHunk = hunkIdx;
    const int row = m_diffHunkStarts[hunkIdx];
    m_updatingCursor = true;
    for (int p = 0; p < 3; ++p) {
        QTextCursor c(m_editors[p]->document()->findBlockByNumber(row));
        m_editors[p]->setTextCursor(c);
        m_editors[p]->centerCursor();
    }
    m_updatingCursor = false;
    m_locationBar->setData(m_rows, m_currentHunk, m_scheme);
    updateDetailPane(row);
}

void ThreeWayDiffWidget::nextDiff() {
    if (m_diffHunkStarts.isEmpty()) return;
    const int next = (m_currentHunk + 1) % m_diffHunkStarts.size();
    scrollToHunk(next);
}

void ThreeWayDiffWidget::prevDiff() {
    if (m_diffHunkStarts.isEmpty()) return;
    const int prev = (m_currentHunk <= 0) ? (m_diffHunkStarts.size() - 1) : (m_currentHunk - 1);
    scrollToHunk(prev);
}

void ThreeWayDiffWidget::firstDiff() {
    if (!m_diffHunkStarts.isEmpty()) scrollToHunk(0);
}

void ThreeWayDiffWidget::lastDiff() {
    if (!m_diffHunkStarts.isEmpty()) scrollToHunk(m_diffHunkStarts.size() - 1);
}

void ThreeWayDiffWidget::currentDiff() {
    if (m_currentHunk >= 0) scrollToHunk(m_currentHunk);
}

void ThreeWayDiffWidget::selectLineDiff() {
    const int totalRows = m_rows.size();
    if (totalRows == 0 || m_diffHunkStarts.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("Line difference"), QStringLiteral("No differences found to select"));
        return;
    }

    int activePane = 1;
    if (m_editors[0]->hasFocus()) activePane = 0;
    else if (m_editors[2]->hasFocus()) activePane = 2;

    const QTextCursor cur = m_editors[activePane]->textCursor();
    const int curRow = std::clamp(cur.blockNumber(), 0, totalRows - 1);

    auto selectInPane = [](DiffEditorPane* pane, int row, int startCol, int len) {
        QTextBlock blk = pane->document()->findBlockByNumber(row);
        if (!blk.isValid()) return;
        QTextCursor c(blk);
        const int maxLen = blk.text().length();
        const int s = std::clamp(startCol, 0, maxLen);
        const int e = std::clamp(startCol + len, s, maxLen);
        c.setPosition(blk.position() + s);
        if (e > s) c.setPosition(blk.position() + e, QTextCursor::KeepAnchor);
        pane->setTextCursor(c);
        pane->centerCursor();
    };

    for (int offset = 0; offset <= totalRows; ++offset) {
        const int r = (curRow + offset) % totalRows;
        const auto& row = m_rows[r];
        if (!row.leftChanged && !row.rightChanged && !row.conflict) continue;

        auto [spL, spML] = DiffEngine::computeInlineDiff(row.left, row.middle);
        auto [spMR, spR] = DiffEngine::computeInlineDiff(row.middle, row.right);
        const auto& spM = !spML.isEmpty() ? spML : spMR;
        const int spanCount = std::max({spL.size(), spM.size(), spR.size()});

        if (spanCount > 0) {
            int chosenIdx = -1;
            if (offset == 0 && r == m_curWordRow && m_curWordSpan >= 0) {
                if (m_curWordSpan + 1 < spanCount) chosenIdx = m_curWordSpan + 1;
            } else {
                chosenIdx = 0;
            }
            if (chosenIdx >= 0) {
                m_curWordRow = r;
                m_curWordSpan = chosenIdx;
                const InlineSpan sL = (chosenIdx < spL.size()) ? spL[chosenIdx] : InlineSpan{0, 0};
                const InlineSpan sM = (chosenIdx < spM.size()) ? spM[chosenIdx] : InlineSpan{0, 0};
                const InlineSpan sR = (chosenIdx < spR.size()) ? spR[chosenIdx] : InlineSpan{0, 0};
                selectInPane(m_editors[0], r, sL.start, sL.length);
                selectInPane(m_editors[1], r, sM.start, sM.length);
                selectInPane(m_editors[2], r, sR.start, sR.length);
                onCursorRowChanged(r);
                return;
            }
            continue;
        }

        if (offset > 0 || r != m_curWordRow) {
            m_curWordRow = r;
            m_curWordSpan = 0;
            selectInPane(m_editors[0], r, 0, row.left.length());
            selectInPane(m_editors[1], r, 0, row.middle.length());
            selectInPane(m_editors[2], r, 0, row.right.length());
            onCursorRowChanged(r);
            return;
        }
    }

    QMessageBox::information(this, QStringLiteral("Line difference"), QStringLiteral("No differences found to select"));
}

void ThreeWayDiffWidget::nextConflict() {
    if (m_conflictRows.isEmpty()) return;
    m_curConflict = (m_curConflict + 1) % m_conflictRows.size();
    const int r = m_conflictRows[m_curConflict];
    for (int p = 0; p < 3; ++p) {
        m_editors[p]->setTextCursor(QTextCursor(m_editors[p]->document()->findBlockByNumber(r)));
        m_editors[p]->centerCursor();
    }
    onCursorRowChanged(r);
}

void ThreeWayDiffWidget::prevConflict() {
    if (m_conflictRows.isEmpty()) return;
    m_curConflict = (m_curConflict - 1 + m_conflictRows.size()) % m_conflictRows.size();
    const int r = m_conflictRows[m_curConflict];
    for (int p = 0; p < 3; ++p) {
        m_editors[p]->setTextCursor(QTextCursor(m_editors[p]->document()->findBlockByNumber(r)));
        m_editors[p]->centerCursor();
    }
    onCursorRowChanged(r);
}

void ThreeWayDiffWidget::syncMiddleFromEditor() {
    if (!m_editors[1] || !m_editors[1]->document()->isModified()) return;
    m_dirtyMiddle = true;
    const QStringList vis = m_editors[1]->toPlainText().split(QLatin1Char('\n'));
    QStringList synced;
    synced.reserve(vis.size());
    for (int i = 0; i < vis.size(); ++i) {
        if (i < m_rows.size()) {
            if (m_rows[i].middleLine >= 0 || !vis[i].isEmpty()) synced.append(vis[i]);
        } else {
            synced.append(vis[i]);
        }
    }
    m_lines[1] = synced;
}

void ThreeWayDiffWidget::useLeftForCurrent() {
    syncMiddleFromEditor();
    const int r = m_editors[1]->textCursor().blockNumber();
    if (r < 0 || r >= m_rows.size()) return;
    const int midIdx = m_rows[r].middleLine;
    if (midIdx < 0 || midIdx >= m_lines[1].size()) return;
    m_lines[1][midIdx] = m_rows[r].left;
    m_dirtyMiddle = true;
    recompute();
    if (m_editors[1]) m_editors[1]->document()->setModified(true);
    if (m_hdrBars[1]) m_hdrBars[1]->setDirty(true);
    emit uiStateChanged();
}

void ThreeWayDiffWidget::useRightForCurrent() {
    syncMiddleFromEditor();
    const int r = m_editors[1]->textCursor().blockNumber();
    if (r < 0 || r >= m_rows.size()) return;
    const int midIdx = m_rows[r].middleLine;
    if (midIdx < 0 || midIdx >= m_lines[1].size()) return;
    m_lines[1][midIdx] = m_rows[r].right;
    m_dirtyMiddle = true;
    recompute();
    if (m_editors[1]) m_editors[1]->document()->setModified(true);
    if (m_hdrBars[1]) m_hdrBars[1]->setDirty(true);
    emit uiStateChanged();
}

bool ThreeWayDiffWidget::saveMiddle() {
    if (m_paths[1].isEmpty()) return false;
    syncMiddleFromEditor();
    if (!FileDiffWidget::writeFileLines(m_paths[1], m_lines[1], m_midEnc, m_midEolRaw)) return false;
    m_dirtyMiddle = false;
    if (m_editors[1]) m_editors[1]->document()->setModified(false);
    if (m_hdrBars[1]) m_hdrBars[1]->setDirty(false);
    emit uiStateChanged();
    emit statusChanged("Saved middle file: " + m_paths[1]);
    return true;
}

}  // namespace winmerge
