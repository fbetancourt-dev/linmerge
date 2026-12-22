#include "FileDiffWidget.hpp"

#include <QJsonDocument>
#include <QJsonParseError>
#include <QProcess>
#include <QSettings>
#include <QStringDecoder>
#include <QStringEncoder>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>

#include <QApplication>
#include <QClipboard>
#include <QFile>
#include <QHBoxLayout>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollBar>
#include <QSplitter>
#include <QTextBlock>
#include <QTextOption>
#include <QTextStream>
#include <QTimer>
#include <QVBoxLayout>

namespace winmerge {

CodeSyntaxHighlighter::CodeSyntaxHighlighter(QTextDocument* parent)
    : QSyntaxHighlighter(parent) {}

void CodeSyntaxHighlighter::configure(const QString& filePath, bool darkTheme) {
    m_rules.clear();
    const QString ext = filePath.section('.', -1).toLower();
    const bool isCpp = (ext == "cpp" || ext == "hpp" || ext == "c" || ext == "h" || ext == "cc");
    const bool isPy = (ext == "py");
    const bool isJson = (ext == "json");
    if (!isCpp && !isPy && !isJson) {
        rehighlight();
        return;
    }

    QTextCharFormat kwFmt, preFmt, strFmt, numFmt, cmtFmt;
    if (darkTheme) {
        kwFmt.setForeground(QColor("#66d9ef"));
        preFmt.setForeground(QColor("#f92672"));
        strFmt.setForeground(QColor("#e6db74"));
        numFmt.setForeground(QColor("#ae81ff"));
        cmtFmt.setForeground(QColor("#75715e"));
    } else {
        kwFmt.setForeground(QColor("#0000ff"));
        preFmt.setForeground(QColor("#800080"));
        strFmt.setForeground(QColor("#a31515"));
        numFmt.setForeground(QColor("#098658"));
        cmtFmt.setForeground(QColor("#008000"));
    }
    kwFmt.setFontWeight(QFont::Bold);

    if (isCpp) {
        const QStringList kws = {
            "int", "double", "float", "bool", "void", "char", "const", "static_cast",
            "if", "else", "for", "while", "return", "class", "struct", "namespace",
            "using", "public", "private", "protected", "auto", "true", "false", "nullptr"
        };
        for (const QString& k : kws) {
            m_rules.append({QRegularExpression(QString("\\b%1\\b").arg(k)), kwFmt});
        }
        m_rules.append({QRegularExpression("^\\s*#\\w+.*$"), preFmt});
        m_rules.append({QRegularExpression("//[^\\n]*"), cmtFmt});
    } else if (isPy) {
        const QStringList kws = {
            "def", "class", "import", "from", "return", "if", "elif", "else",
            "for", "while", "in", "not", "and", "or", "True", "False", "None", "with", "as"
        };
        for (const QString& k : kws) {
            m_rules.append({QRegularExpression(QString("\\b%1\\b").arg(k)), kwFmt});
        }
        m_rules.append({QRegularExpression("#[^\\n]*"), cmtFmt});
    }

    m_rules.append({QRegularExpression("\\b[0-9]+(\\.[0-9]+)?\\b"), numFmt});
    m_rules.append({QRegularExpression("\"[^\"]*\""), strFmt});
    rehighlight();
}

void CodeSyntaxHighlighter::highlightBlock(const QString& text) {
    for (const auto& r : m_rules) {
        auto it = r.pattern.globalMatch(text);
        while (it.hasNext()) {
            auto m = it.next();
            setFormat(m.capturedStart(), m.capturedLength(), r.format);
        }
    }
}

LineNumberArea::LineNumberArea(DiffEditorPane* editor)
    : QWidget(editor), m_editor(editor) {}

QSize LineNumberArea::sizeHint() const {
    return QSize(m_editor->lineNumberAreaWidth(), 0);
}

void LineNumberArea::paintEvent(QPaintEvent* event) {
    m_editor->lineNumberAreaPaintEvent(event);
}

DiffEditorPane::DiffEditorPane(QWidget* parent)
    : QPlainTextEdit(parent), m_lineArea(new LineNumberArea(this)),
      m_highlighter(new CodeSyntaxHighlighter(document())) {
    setLineWrapMode(QPlainTextEdit::NoWrap);
    setFont(QFont("Ubuntu Mono", 11));
    connect(this, &QPlainTextEdit::blockCountChanged, this, &DiffEditorPane::updateLineNumberAreaWidth);
    connect(this, &QPlainTextEdit::updateRequest, this, &DiffEditorPane::updateLineNumberArea);
    connect(this, &QPlainTextEdit::cursorPositionChanged, this, [this]() {
        highlightDiffLines();
        m_lineArea->update();
    });
    updateLineNumberAreaWidth(0);
}

void DiffEditorPane::setSyntaxLanguage(const QString& filePath, bool darkTheme) {
    if (m_highlighter) m_highlighter->configure(filePath, darkTheme);
}

int DiffEditorPane::lineNumberAreaWidth() const {
    int digits = 4;
    int maxLines = std::max(1, blockCount());
    while (maxLines >= 10000) {
        maxLines /= 10;
        ++digits;
    }
    return 14 + fontMetrics().horizontalAdvance(QLatin1Char('9')) * digits;
}

void DiffEditorPane::updateLineNumberAreaWidth(int) {
    setViewportMargins(lineNumberAreaWidth(), 0, 0, 0);
}

void DiffEditorPane::updateLineNumberArea(const QRect& rect, int dy) {
    if (dy) {
        m_lineArea->scroll(0, dy);
    } else {
        m_lineArea->update(0, rect.y(), m_lineArea->width(), rect.height());
    }
    if (rect.contains(viewport()->rect())) {
        updateLineNumberAreaWidth(0);
    }
}

void DiffEditorPane::resizeEvent(QResizeEvent* event) {
    QPlainTextEdit::resizeEvent(event);
    const QRect cr = contentsRect();
    m_lineArea->setGeometry(QRect(cr.left(), cr.top(), lineNumberAreaWidth(), cr.height()));
}

void DiffEditorPane::setRowMeta(const QVector<DiffRow>& rows, bool isLeft, const ColorScheme& scheme, int activeHunk) {
    m_rows = rows;
    m_isLeft = isLeft;
    m_scheme = scheme;
    m_activeHunk = activeHunk;
    highlightDiffLines();
    m_lineArea->update();
}

void DiffEditorPane::setInlineSpans(const QVector<QVector<InlineSpan>>& spans) {
    m_inlineSpans = spans;
    highlightDiffLines();
}

void DiffEditorPane::setBookmarks(const QSet<int>& rows) {
    m_bookmarks = rows;
    m_lineArea->update();
}

void DiffEditorPane::lineNumberAreaPaintEvent(QPaintEvent* event) {
    QPainter painter(m_lineArea);
    painter.fillRect(event->rect(), m_scheme.gutterBg);

    QTextBlock block = firstVisibleBlock();
    int blockNum = block.blockNumber();
    int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
    int bottom = top + qRound(blockBoundingRect(block).height());

    while (block.isValid() && top <= event->rect().bottom()) {
        if (block.isVisible() && bottom >= event->rect().top()) {
            QString numStr = QString::number(blockNum + 1);
            bool isActiveHunkRow = false;
            if (blockNum < m_rows.size()) {
                int realLine = m_isLeft ? m_rows[blockNum].leftLine : m_rows[blockNum].rightLine;
                numStr = (realLine >= 0) ? QString::number(realLine + 1) : QStringLiteral("·");
                isActiveHunkRow = (m_activeHunk >= 0 && m_rows[blockNum].hunkIndex == m_activeHunk);
            }
            if (isActiveHunkRow) {
                painter.fillRect(0, top, 4, bottom - top, m_scheme.isDark ? QColor("#fa6400") : QColor("#0078d4"));
            }
            const bool isCursorRow = (blockNum == textCursor().blockNumber());
            if (isCursorRow) {
                painter.fillRect(4, top, m_lineArea->width() - 4, bottom - top,
                                 m_scheme.isDark ? QColor(255, 255, 255, 18) : QColor(0, 120, 215, 22));
            }
            if (m_bookmarks.contains(blockNum)) {
                painter.save();
                painter.setRenderHint(QPainter::Antialiasing, true);
                painter.setBrush(QColor("#38bdf8"));
                painter.setPen(QColor("#0284c7"));
                const int r = 7;
                painter.drawRoundedRect(5, top + (fontMetrics().height() - r) / 2, r, r, 2, 2);
                painter.restore();
            }
            painter.setPen((isActiveHunkRow || isCursorRow) ? (m_scheme.isDark ? QColor("#ffffff") : QColor("#000000")) : m_scheme.gutterText);
            painter.drawText(0, top, m_lineArea->width() - 6, fontMetrics().height(),
                             Qt::AlignRight | Qt::AlignVCenter, numStr);
        }
        block = block.next();
        top = bottom;
        bottom = top + qRound(blockBoundingRect(block).height());
        ++blockNum;
    }
}

void DiffEditorPane::highlightDiffLines() {
    QList<QTextEdit::ExtraSelection> extras;
    QTextBlock block = document()->firstBlock();
    int idx = 0;

    while (block.isValid() && idx < m_rows.size()) {
        const auto& row = m_rows[idx];
        if (row.op != DiffOp::Equal) {
            const int realLine = m_isLeft ? row.leftLine : row.rightLine;
            QColor bg;
            if (realLine < 0) {
                bg = m_scheme.diffGhost;
            } else if (row.isMoved) {
                bg = m_scheme.isDark ? QColor(0x47, 0x35, 0x5c) : QColor(0xeb, 0xdf, 0xf7);
            } else if (row.op == DiffOp::Modified) {
                bg = m_scheme.diffModified;
            } else if (row.op == DiffOp::Deleted) {
                bg = m_scheme.diffDeleted;
            } else {
                bg = m_scheme.diffInserted;
            }
            if (m_activeHunk >= 0 && row.hunkIndex == m_activeHunk) {
                bg = m_scheme.isDark ? bg.lighter(124) : bg.darker(108);
            }

            QTextEdit::ExtraSelection sel;
            sel.format.setBackground(bg);
            sel.format.setProperty(QTextFormat::FullWidthSelection, true);
            sel.cursor = QTextCursor(block);
            sel.cursor.clearSelection();
            extras.append(sel);

            if (idx < m_inlineSpans.size() && !m_inlineSpans[idx].isEmpty() && realLine >= 0) {
                const QColor wordBg = (row.op == DiffOp::Deleted) ? m_scheme.wordDeleted : m_scheme.wordModified;
                for (const auto& sp : m_inlineSpans[idx]) {
                    QTextEdit::ExtraSelection wsel;
                    wsel.format.setBackground(wordBg);
                    wsel.cursor = QTextCursor(block);
                    wsel.cursor.setPosition(block.position() + sp.start);
                    wsel.cursor.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor, sp.length);
                    extras.append(wsel);
                }
            }
        }
        block = block.next();
        ++idx;
    }

    // Subtle current-line cursor highlight painted AFTER diff row backgrounds so it stays visible on diff lines too
    if (!textCursor().hasSelection()) {
        QTextEdit::ExtraSelection curLine;
        curLine.format.setBackground(m_scheme.isDark ? QColor(255, 255, 255, 16) : QColor(0, 120, 215, 20));
        curLine.format.setProperty(QTextFormat::FullWidthSelection, true);
        curLine.cursor = textCursor();
        curLine.cursor.clearSelection();
        extras.append(curLine);
    }

    setExtraSelections(extras);
}

VerticalCaptionBar::VerticalCaptionBar(const QString& text, QWidget* parent)
    : QWidget(parent), m_text(text) {
    setFixedWidth(20);
}

void VerticalCaptionBar::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);
    p.fillRect(rect(), QColor("#2864b4"));
    p.setPen(Qt::white);
    QFont f = font();
    f.setPointSize(8);
    f.setBold(true);
    p.setFont(f);
    p.translate(width() / 2.0, height() - 8);
    p.rotate(-90.0);
    p.drawText(0, -width() / 2, height() - 16, width(), Qt::AlignVCenter | Qt::AlignLeft, m_text);
}

// --- LocationBarWidget ---

LocationBarWidget::LocationBarWidget(QWidget* parent) : QWidget(parent) {
    setFixedWidth(74);
    setCursor(Qt::PointingHandCursor);
    setToolTip("Location Pane (click to jump)");
}

void LocationBarWidget::setDiffData(const DiffResult& res, int currentHunk, const ColorScheme& scheme) {
    m_res = res;
    m_currentHunk = currentHunk;
    m_scheme = scheme;
    update();
}

void LocationBarWidget::setViewportRange(int firstVisibleRow, int visibleRows) {
    m_firstVisible = firstVisibleRow;
    m_visibleRows = std::max(1, visibleRows);
    update();
}

void LocationBarWidget::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.fillRect(rect(), m_scheme.gutterBg);

    // Header caption "Location Pane"
    const int headerH = 18;
    p.fillRect(2, 2, width() - 4, headerH, m_scheme.isDark ? QColor("#383932") : QColor("#888888"));
    p.setPen(QColor("#ffffff"));
    p.setFont(QFont("Ubuntu", 7, QFont::Bold));
    p.drawText(2, 2, width() - 4, headerH, Qt::AlignCenter, "Location Pane");

    const int topY = headerH + 6;
    const int mapH = std::max(20, height() - topY - 8);
    const int colW = 18;
    const int leftX = 12;
    const int rightX = width() - colW - 12;

    // Two document columns (WinMerge style)
    const QColor borderCol = m_scheme.isDark ? QColor("#45463e") : QColor("#c8c8c8");
    p.fillRect(leftX, topY, colW, mapH, m_scheme.background);
    p.fillRect(rightX, topY, colW, mapH, m_scheme.background);
    p.setPen(borderCol);
    p.drawRect(leftX, topY, colW, mapH);
    p.drawRect(rightX, topY, colW, mapH);

    const int total = std::max(1, static_cast<int>(m_res.rows.size()));
    for (int i = 0; i < m_res.rows.size(); ++i) {
        const auto& r = m_res.rows[i];
        if (r.op == DiffOp::Equal) continue;
        int y = topY + (i * mapH) / total;
        int y2 = topY + ((i + 1) * mapH) / total;
        int bh = std::max(3, y2 - y);

        auto colorFor = [&](int realLine) {
            if (realLine < 0) return m_scheme.diffGhost;
            if (r.op == DiffOp::Deleted) return m_scheme.wordDeleted;
            if (r.op == DiffOp::Inserted) return m_scheme.isDark ? m_scheme.diffInserted.lighter(175) : QColor("#3fb950");
            return m_scheme.isDark ? m_scheme.diffModified.lighter(145) : QColor("#e6be00");
        };

        p.fillRect(leftX + 1, y, colW - 1, bh, colorFor(r.leftLine));
        p.fillRect(rightX + 1, y, colW - 1, bh, colorFor(r.rightLine));
    }

    // Active hunk highlight frame in Location Pane
    if (m_currentHunk >= 0) {
        int firstR = -1, lastR = -1;
        for (int i = 0; i < m_res.rows.size(); ++i) {
            if (m_res.rows[i].hunkIndex == m_currentHunk) {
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
            p.drawRoundedRect(leftX - 2, hy1 - 1, (rightX + colW) - leftX + 4, hh + 2, 2, 2);
        }
    }

    // Translucent rounded viewport indicator (like WinMerge Location Pane)
    int vy = topY + (std::clamp(m_firstVisible, 0, total) * mapH) / total;
    int vh = std::clamp((m_visibleRows * mapH) / total, 14, mapH);
    if (vy + vh > topY + mapH) vh = std::max(8, topY + mapH - vy);
    QColor vpFill = m_scheme.isDark ? QColor(140, 160, 220, 32) : QColor(100, 120, 200, 36);
    QColor vpEdge = m_scheme.isDark ? QColor(160, 180, 240, 110) : QColor(100, 120, 200, 120);
    p.setBrush(vpFill);
    p.setPen(QPen(vpEdge, 1));
    p.drawRoundedRect(4, vy, width() - 8, vh, 4, 4);
}

void LocationBarWidget::mousePressEvent(QMouseEvent* event) {
    if (event->button() != Qt::LeftButton || m_res.rows.isEmpty()) return;
    m_dragging = true;
    const int topY = 24;
    const int mapH = std::max(20, height() - topY - 8);
    int relY = std::clamp(static_cast<int>(event->position().y()) - topY, 0, mapH);
    int row = (relY * m_res.rows.size()) / mapH;
    row = std::clamp(row, 0, static_cast<int>(m_res.rows.size()) - 1);
    emit scrollRequested(std::max(0, row - m_visibleRows / 2));
}

void LocationBarWidget::mouseMoveEvent(QMouseEvent* event) {
    if (!m_dragging || m_res.rows.isEmpty()) return;
    const int topY = 24;
    const int mapH = std::max(20, height() - topY - 8);
    int relY = std::clamp(static_cast<int>(event->position().y()) - topY, 0, mapH);
    int row = (relY * m_res.rows.size()) / mapH;
    row = std::clamp(row, 0, static_cast<int>(m_res.rows.size()) - 1);
    emit scrollRequested(std::max(0, row - m_visibleRows / 2));
}

void LocationBarWidget::mouseReleaseEvent(QMouseEvent*) {
    m_dragging = false;
}

// --- FileDiffWidget ---

FileDiffWidget::FileDiffWidget(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    auto* vSplitter = new QSplitter(Qt::Vertical, this);

    auto* topArea = new QWidget(this);
    auto* body = new QHBoxLayout(topArea);
    body->setContentsMargins(0, 0, 0, 0);
    body->setSpacing(0);

    m_locationBar = new LocationBarWidget(this);
    body->addWidget(m_locationBar);

    auto* splitter = new QSplitter(Qt::Horizontal, this);
    m_leftPane = new DiffEditorPane(this);
    m_rightPane = new DiffEditorPane(this);
    m_hdrLeft = new PaneHeaderBar("Left", this);
    m_hdrRight = new PaneHeaderBar("Right", this);
    m_hdrLeft->setActive(true);

    auto makePaneWithStatus = [this](PaneHeaderBar* hdr, DiffEditorPane* pane, QWidget*& barOut, QLabel*& infoOut, QLabel*& metaOut) {
        auto* container = new QWidget(this);
        auto* v = new QVBoxLayout(container);
        v->setContentsMargins(0, 0, 0, 0);
        v->setSpacing(0);
        v->addWidget(hdr);
        v->addWidget(pane, 1);

        barOut = new QWidget(container);
        barOut->setFixedHeight(20);
        auto* h = new QHBoxLayout(barOut);
        h->setContentsMargins(6, 0, 6, 0);
        h->setSpacing(8);
        infoOut = new QLabel(QStringLiteral("Ln: 1  Col: 1/1  Ch: 1/1"), barOut);
        metaOut = new QLabel(QStringLiteral("UTF-8   Unix"), barOut);
        metaOut->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        h->addWidget(infoOut, 1);
        h->addWidget(metaOut, 0);
        v->addWidget(barOut);
        return container;
    };

    splitter->addWidget(makePaneWithStatus(m_hdrLeft, m_leftPane, m_statusLeftBar, m_statusLeftInfo, m_statusLeftMeta));
    splitter->addWidget(makePaneWithStatus(m_hdrRight, m_rightPane, m_statusRightBar, m_statusRightInfo, m_statusRightMeta));
    body->addWidget(splitter, 1);

    // Bottom Diff Pane (WinMerge Detail View: Left stacked above Right + side caption bar)
    auto* detailBox = new QWidget(this);
    auto* detailOuter = new QHBoxLayout(detailBox);
    detailOuter->setContentsMargins(0, 2, 0, 0);
    detailOuter->setSpacing(2);

    auto* lblPaneBar = new VerticalCaptionBar("Diff Pane", this);
    detailOuter->addWidget(lblPaneBar);

    auto* detailLayout = new QVBoxLayout();
    detailLayout->setContentsMargins(0, 0, 0, 0);
    detailLayout->setSpacing(2);
    m_detailLeft = new QPlainTextEdit(this);
    m_detailRight = new QPlainTextEdit(this);
    m_detailLeft->setReadOnly(true);
    m_detailRight->setReadOnly(true);
    m_detailLeft->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_detailRight->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_detailLeft->setFont(QFont("Ubuntu Mono", 10));
    m_detailRight->setFont(QFont("Ubuntu Mono", 10));
    m_detailLeft->setMinimumHeight(44);
    m_detailRight->setMinimumHeight(44);
    m_detailLeft->setMaximumHeight(90);
    m_detailRight->setMaximumHeight(90);
    m_detailHlLeft = new CodeSyntaxHighlighter(m_detailLeft->document());
    m_detailHlRight = new CodeSyntaxHighlighter(m_detailRight->document());
    detailLayout->addWidget(m_detailLeft);
    detailLayout->addWidget(m_detailRight);
    detailOuter->addLayout(detailLayout, 1);

    vSplitter->addWidget(topArea);
    vSplitter->addWidget(detailBox);
    vSplitter->setStretchFactor(0, 1);
    vSplitter->setStretchFactor(1, 0);
    root->addWidget(vSplitter, 1);

    connect(m_leftPane, &QPlainTextEdit::cursorPositionChanged, this, [this]() {
        if (!m_updatingCursor && m_leftPane->hasFocus()) {
            const int r = m_leftPane->textCursor().blockNumber();
            m_updatingCursor = true;
            if (!m_rightPane->textCursor().hasSelection() && m_rightPane->textCursor().blockNumber() != r) {
                QTextCursor c(m_rightPane->document()->findBlockByNumber(r));
                if (!c.isNull()) m_rightPane->setTextCursor(c);
            }
            m_updatingCursor = false;
            onCursorRowChanged(r);
        }
        updatePaneStatus(true);
    });
    connect(m_rightPane, &QPlainTextEdit::cursorPositionChanged, this, [this]() {
        if (!m_updatingCursor && m_rightPane->hasFocus()) {
            const int r = m_rightPane->textCursor().blockNumber();
            m_updatingCursor = true;
            if (!m_leftPane->textCursor().hasSelection() && m_leftPane->textCursor().blockNumber() != r) {
                QTextCursor c(m_leftPane->document()->findBlockByNumber(r));
                if (!c.isNull()) m_leftPane->setTextCursor(c);
            }
            m_updatingCursor = false;
            onCursorRowChanged(r);
        }
        updatePaneStatus(false);
    });
    connect(m_leftPane, &QPlainTextEdit::selectionChanged, this, [this]() {
        updatePaneStatus(true);
    });
    connect(m_rightPane, &QPlainTextEdit::selectionChanged, this, [this]() {
        updatePaneStatus(false);
    });
    connect(m_leftPane, &QPlainTextEdit::undoAvailable, this, [this](bool) { emit uiStateChanged(); });
    connect(m_rightPane, &QPlainTextEdit::undoAvailable, this, [this](bool) { emit uiStateChanged(); });
    connect(m_leftPane, &QPlainTextEdit::redoAvailable, this, [this](bool) { emit uiStateChanged(); });
    connect(m_rightPane, &QPlainTextEdit::redoAvailable, this, [this](bool) { emit uiStateChanged(); });
    connect(m_leftPane, &QPlainTextEdit::modificationChanged, this, [this](bool mod) {
        if (m_hdrLeft) m_hdrLeft->setDirty(mod);
        emit uiStateChanged();
    });
    connect(m_rightPane, &QPlainTextEdit::modificationChanged, this, [this](bool mod) {
        if (m_hdrRight) m_hdrRight->setDirty(mod);
        emit uiStateChanged();
    });
    connect(qApp, &QApplication::focusChanged, this, [this](QWidget*, QWidget* now) {
        if (!now) return;
        if (now == m_leftPane) {
            m_hdrLeft->setActive(true);
            m_hdrRight->setActive(false);
        } else if (now == m_rightPane) {
            m_hdrLeft->setActive(false);
            m_hdrRight->setActive(true);
        }
    });
    connect(m_hdrLeft, &PaneHeaderBar::activated, this, [this]() {
        m_hdrLeft->setActive(true);
        m_hdrRight->setActive(false);
    });
    connect(m_hdrRight, &PaneHeaderBar::activated, this, [this]() {
        m_hdrLeft->setActive(false);
        m_hdrRight->setActive(true);
    });
    connect(m_hdrLeft, &PaneHeaderBar::pathChangeRequested, this, [this](const QString& np) {
        loadFiles(np, m_rightPath, m_opts);
    });
    connect(m_hdrRight, &PaneHeaderBar::pathChangeRequested, this, [this](const QString& np) {
        loadFiles(m_leftPath, np, m_opts);
    });
    connect(m_hdrLeft, &PaneHeaderBar::clipboardLoadRequested, this, [this]() {
        m_leftLines = QApplication::clipboard()->text().split('\n');
        m_hdrLeft->setCaption(QStringLiteral("(Clipboard)"));
        recomputeDiff(m_opts);
    });
    connect(m_hdrRight, &PaneHeaderBar::clipboardLoadRequested, this, [this]() {
        m_rightLines = QApplication::clipboard()->text().split('\n');
        m_hdrRight->setCaption(QStringLiteral("(Clipboard)"));
        recomputeDiff(m_opts);
    });
    connect(m_hdrLeft, &PaneHeaderBar::saveRequested, this, &FileDiffWidget::saveLeft);
    connect(m_hdrRight, &PaneHeaderBar::saveRequested, this, &FileDiffWidget::saveRight);

    connect(m_locationBar, &LocationBarWidget::scrollRequested, this, [this](int firstRow) {
        m_leftPane->verticalScrollBar()->setValue(firstRow);
    });
    connect(m_leftPane->verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int val) {
        if (!m_syncingScroll) {
            m_syncingScroll = true;
            m_rightPane->verticalScrollBar()->setValue(val);
            m_syncingScroll = false;
        }
        int vis = std::max(1, m_leftPane->viewport()->height() / std::max(1, m_leftPane->fontMetrics().height()));
        m_locationBar->setViewportRange(val, vis);
    });
    connect(m_rightPane->verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int val) {
        if (m_syncingScroll) return;
        m_syncingScroll = true;
        m_leftPane->verticalScrollBar()->setValue(val);
        m_syncingScroll = false;
    });
    connect(m_leftPane->horizontalScrollBar(), &QScrollBar::valueChanged, this, [this](int val) {
        if (m_syncingScroll) return;
        m_syncingScroll = true;
        m_rightPane->horizontalScrollBar()->setValue(val);
        m_syncingScroll = false;
    });
    connect(m_rightPane->horizontalScrollBar(), &QScrollBar::valueChanged, this, [this](int val) {
        if (m_syncingScroll) return;
        m_syncingScroll = true;
        m_leftPane->horizontalScrollBar()->setValue(val);
        m_syncingScroll = false;
    });
    connect(m_locationBar, &LocationBarWidget::rowClicked, this, [this](int row) {
        QTextCursor c(m_leftPane->document()->findBlockByNumber(row));
        m_leftPane->setTextCursor(c);
        m_leftPane->centerCursor();
    });
}

QStringList FileDiffWidget::readFileLines(const QString& path, bool& ok, QString* outEol,
                                           QString* outEnc, QString* outEolRaw) {
    QFile rawFile(path);
    if (!rawFile.open(QIODevice::ReadOnly)) {
        ok = false;
        return {};
    }
    const QByteArray raw = rawFile.readAll();
    rawFile.close();
    ok = true;

    QString enc = QStringLiteral("UTF-8");
    QString text;
    if (raw.startsWith("\xEF\xBB\xBF")) {
        enc = QStringLiteral("UTF-8 BOM");
        text = QString::fromUtf8(raw.mid(3));
    } else if (raw.startsWith("\xFF\xFE")) {
        enc = QStringLiteral("UTF-16LE");
        QStringDecoder dec(QStringDecoder::Utf16LE);
        text = dec.decode(raw.mid(2));
    } else if (raw.startsWith("\xFE\xFF")) {
        enc = QStringLiteral("UTF-16BE");
        QStringDecoder dec(QStringDecoder::Utf16BE);
        text = dec.decode(raw.mid(2));
    } else {
        QStringDecoder utf8(QStringDecoder::Utf8);
        text = utf8.decode(raw);
        if (utf8.hasError()) {
            enc = QStringLiteral("Latin-1");
            text = QString::fromLatin1(raw);
        }
    }

    QString eol = QStringLiteral("Unix");
    QString eolRaw = QStringLiteral("\n");
    if (text.contains(QStringLiteral("\r\n"))) {
        eol = QStringLiteral("Windows");
        eolRaw = QStringLiteral("\r\n");
    } else if (text.contains(QLatin1Char('\r')) && !text.contains(QLatin1Char('\n'))) {
        eol = QStringLiteral("Mac");
        eolRaw = QStringLiteral("\r");
    }
    if (outEol) *outEol = QString("%1 · %2").arg(eol, enc);
    if (outEnc) *outEnc = enc;
    if (outEolRaw) *outEolRaw = eolRaw;

    text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    text.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    return text.split(QLatin1Char('\n'));
}

bool FileDiffWidget::writeFileLines(const QString& path, const QStringList& lines,
                                    const QString& encoding, const QString& eolRaw) {
    if (QFile::exists(path) && QSettings("LinMerge", "LinMerge").value("createBackups", true).toBool()) {
        const QString bak = path + QStringLiteral(".bak");
        QFile::remove(bak);
        QFile::copy(path, bak);
    }
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;

    const QString joined = lines.join(eolRaw);
    QByteArray outBytes;
    if (encoding == QStringLiteral("UTF-8 BOM")) {
        outBytes = QByteArray("\xEF\xBB\xBF") + joined.toUtf8();
    } else if (encoding == QStringLiteral("UTF-16LE")) {
        QStringEncoder enc(QStringEncoder::Utf16LE);
        outBytes = QByteArray("\xFF\xFE") + enc.encode(joined);
    } else if (encoding == QStringLiteral("UTF-16BE")) {
        QStringEncoder enc(QStringEncoder::Utf16BE);
        outBytes = QByteArray("\xFE\xFF") + enc.encode(joined);
    } else if (encoding == QStringLiteral("Latin-1")) {
        outBytes = joined.toLatin1();
    } else {
        outBytes = joined.toUtf8();
    }
    return f.write(outBytes) == outBytes.size();
}

bool FileDiffWidget::loadFiles(const QString& leftPath, const QString& rightPath, const DiffOptions& opts) {
    bool okL = leftPath.isEmpty(), okR = rightPath.isEmpty();
    m_leftPath = leftPath;
    m_rightPath = rightPath;
    m_leftEol = QStringLiteral("Unix · UTF-8");
    m_rightEol = QStringLiteral("Unix · UTF-8");
    m_leftEnc = QStringLiteral("UTF-8");
    m_rightEnc = QStringLiteral("UTF-8");
    m_leftEolRaw = QStringLiteral("\n");
    m_rightEolRaw = QStringLiteral("\n");
    m_undoStack.clear();
    m_redoStack.clear();
    m_dirtyLeft = false;
    m_dirtyRight = false;
    m_leftLines = leftPath.isEmpty() ? QStringList{} : readFileLines(leftPath, okL, &m_leftEol, &m_leftEnc, &m_leftEolRaw);
    m_rightLines = rightPath.isEmpty() ? QStringList{} : readFileLines(rightPath, okR, &m_rightEol, &m_rightEnc, &m_rightEolRaw);
    m_hdrLeft->setFilePath(leftPath);
    m_hdrRight->setFilePath(rightPath);
    const QString langPath = !leftPath.isEmpty() ? leftPath : rightPath;
    m_leftPane->setSyntaxLanguage(langPath, m_scheme.isDark);
    m_rightPane->setSyntaxLanguage(langPath, m_scheme.isDark);
    if (m_detailHlLeft) m_detailHlLeft->configure(langPath, m_scheme.isDark);
    if (m_detailHlRight) m_detailHlRight->configure(langPath, m_scheme.isDark);
    recomputeDiff(opts);
    return okL && okR;
}

void FileDiffWidget::recomputeDiff(const DiffOptions& opts) {
    m_opts = opts;
    m_diff = DiffEngine::computeDiff(m_leftLines, m_rightLines, m_opts);
    m_currentHunk = -1;
    for (int i = 0; i < m_diff.hunks.size(); ++i) {
        if (m_diff.hunks[i].op != DiffOp::Equal) {
            m_currentHunk = i;
            break;
        }
    }
    applyDiffToPanes();
}

void FileDiffWidget::applyDiffToPanes() {
    QStringList dispL, dispR;
    QVector<QVector<InlineSpan>> spansL(m_diff.rows.size()), spansR(m_diff.rows.size());
    dispL.reserve(m_diff.rows.size());
    dispR.reserve(m_diff.rows.size());

    for (int i = 0; i < m_diff.rows.size(); ++i) {
        const auto& r = m_diff.rows[i];
        const QString lStr = (r.leftLine >= 0 && r.leftLine < m_leftLines.size()) ? m_leftLines[r.leftLine] : QString();
        const QString rStr = (r.rightLine >= 0 && r.rightLine < m_rightLines.size()) ? m_rightLines[r.rightLine] : QString();
        dispL.append(lStr);
        dispR.append(rStr);
        if (r.op == DiffOp::Modified && r.leftLine >= 0 && r.rightLine >= 0) {
            auto [sL, sR] = DiffEngine::computeInlineDiff(lStr, rStr);
            spansL[i] = sL;
            spansR[i] = sR;
        }
    }

    m_spansL = spansL;
    m_spansR = spansR;
    m_curWordRow = -1;
    m_curWordSpan = -1;
    m_leftPane->setPlainText(dispL.join('\n'));
    m_rightPane->setPlainText(dispR.join('\n'));
    m_leftPane->document()->setModified(false);
    m_rightPane->document()->setModified(false);
    for (int i = 0; i < m_diff.rows.size(); ++i) {
        const auto& r = m_diff.rows[i];
        QTextBlock bL = m_leftPane->document()->findBlockByNumber(i);
        if (bL.isValid()) bL.setUserState(r.leftLine >= 0 ? 1 : 2);
        QTextBlock bR = m_rightPane->document()->findBlockByNumber(i);
        if (bR.isValid()) bR.setUserState(r.rightLine >= 0 ? 1 : 2);
    }
    m_leftPane->setRowMeta(m_diff.rows, true, m_scheme);
    m_rightPane->setRowMeta(m_diff.rows, false, m_scheme);
    m_leftPane->setInlineSpans(spansL);
    m_rightPane->setInlineSpans(spansR);
    m_locationBar->setDiffData(m_diff, m_currentHunk, m_scheme);
    syncLocationViewport();
    QTimer::singleShot(0, this, &FileDiffWidget::syncLocationViewport);
    if (m_diffContextOnly) setDiffContextMode(true);
    updateDetailPane(m_leftPane->textCursor().blockNumber());
    updatePaneStatus(true);
    updatePaneStatus(false);

    emit statusChanged(QString("Differences: %1 (Modified: %2, Inserted: %3, Deleted: %4)")
                           .arg(m_diff.diffCount)
                           .arg(m_diff.modifiedCount)
                           .arg(m_diff.insertedCount)
                           .arg(m_diff.deletedCount));
    emit uiStateChanged();
}

void FileDiffWidget::setColorScheme(const ColorScheme& scheme) {
    m_scheme = scheme;
    const QString borderCol = scheme.isDark ? "#353630" : "#cccccc";
    const QString selBg = scheme.isDark ? "#264f78" : "#0078d7";
    const QString selFg = QStringLiteral("#ffffff");
    const QString css = QString("QPlainTextEdit { background: %1; color: %2; border: 1px solid %3; "
                                "selection-background-color: %4; selection-color: %5; }")
                            .arg(scheme.background.name(), scheme.text.name(), borderCol, selBg, selFg);
    auto syncInactivePalette = [&selBg, &selFg](QPlainTextEdit* ed) {
        if (!ed) return;
        QPalette pal = ed->palette();
        pal.setColor(QPalette::Active, QPalette::Highlight, QColor(selBg));
        pal.setColor(QPalette::Active, QPalette::HighlightedText, QColor(selFg));
        pal.setColor(QPalette::Inactive, QPalette::Highlight, QColor(selBg));
        pal.setColor(QPalette::Inactive, QPalette::HighlightedText, QColor(selFg));
        ed->setPalette(pal);
    };
    m_leftPane->setStyleSheet(css);
    m_rightPane->setStyleSheet(css);
    syncInactivePalette(m_leftPane);
    syncInactivePalette(m_rightPane);
    if (m_detailLeft && m_detailRight) {
        m_detailLeft->setStyleSheet(css);
        m_detailRight->setStyleSheet(css);
    }
    const QString statusBg = scheme.isDark ? "#252622" : "#f0f0f0";
    const QString statusFg = scheme.isDark ? "#cccccc" : "#222222";
    const QString statusCss = QString("QWidget { background: %1; border-top: 1px solid %2; } "
                                      "QLabel { color: %3; font-size: 11px; border: none; background: transparent; }")
                                  .arg(statusBg, borderCol, statusFg);
    if (m_hdrLeft) m_hdrLeft->setColorScheme(scheme);
    if (m_hdrRight) m_hdrRight->setColorScheme(scheme);
    if (m_statusLeftBar) m_statusLeftBar->setStyleSheet(statusCss);
    if (m_statusRightBar) m_statusRightBar->setStyleSheet(statusCss);
    m_leftPane->setRowMeta(m_diff.rows, true, m_scheme, m_currentHunk);
    m_rightPane->setRowMeta(m_diff.rows, false, m_scheme, m_currentHunk);
    const QString langPath = !m_leftPath.isEmpty() ? m_leftPath : m_rightPath;
    m_leftPane->setSyntaxLanguage(langPath, m_scheme.isDark);
    m_rightPane->setSyntaxLanguage(langPath, m_scheme.isDark);
    if (m_detailHlLeft) m_detailHlLeft->configure(langPath, m_scheme.isDark);
    if (m_detailHlRight) m_detailHlRight->configure(langPath, m_scheme.isDark);
    m_locationBar->setDiffData(m_diff, m_currentHunk, m_scheme);
    if (m_currentHunk >= 0) {
        scrollToHunk(m_currentHunk);
    } else {
        updateDetailPane(m_leftPane->textCursor().blockNumber());
    }
}

void FileDiffWidget::syncLocationViewport() {
    if (!m_leftPane || !m_locationBar) return;
    const int vis = std::max(1, m_leftPane->viewport()->height() / std::max(1, m_leftPane->fontMetrics().height()));
    m_locationBar->setViewportRange(m_leftPane->verticalScrollBar()->value(), vis);
}

void FileDiffWidget::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    syncLocationViewport();
}

void FileDiffWidget::updateDetailPane(int rowIndex) {
    if (!m_detailLeft || !m_detailRight) return;
    if (rowIndex < 0 || rowIndex >= m_diff.rows.size()) {
        m_detailLeft->clear();
        m_detailRight->clear();
        return;
    }

    // WinMerge Diff Pane shows the entire active diff hunk (or empty when on Equal lines)
    int hunkIdx = m_diff.rows[rowIndex].hunkIndex;
    if (hunkIdx < 0) {
        m_detailLeft->clear();
        m_detailRight->clear();
        return;
    }

    QStringList hunkL, hunkR;
    QVector<int> rowsInHunk;
    for (int i = 0; i < m_diff.rows.size(); ++i) {
        if (m_diff.rows[i].hunkIndex == hunkIdx) {
            const auto& r = m_diff.rows[i];
            hunkL.append((r.leftLine >= 0 && r.leftLine < m_leftLines.size()) ? m_leftLines[r.leftLine] : QString());
            hunkR.append((r.rightLine >= 0 && r.rightLine < m_rightLines.size()) ? m_rightLines[r.rightLine] : QString());
            rowsInHunk.append(i);
        }
    }

    m_detailLeft->setPlainText(hunkL.join('\n'));
    m_detailRight->setPlainText(hunkR.join('\n'));

    auto paintHunk = [&](QPlainTextEdit* ed, bool isLeft) {
        QList<QTextEdit::ExtraSelection> extras;
        QTextBlock blk = ed->document()->firstBlock();
        for (int k = 0; k < rowsInHunk.size() && blk.isValid(); ++k, blk = blk.next()) {
            const auto& r = m_diff.rows[rowsInHunk[k]];
            const int realLine = isLeft ? r.leftLine : r.rightLine;
            QColor bg = (realLine < 0) ? m_scheme.diffGhost
                        : (r.op == DiffOp::Modified ? m_scheme.diffModified
                        : (r.op == DiffOp::Deleted ? m_scheme.diffDeleted : m_scheme.diffInserted));
            QTextEdit::ExtraSelection sel;
            sel.format.setBackground(bg);
            sel.format.setProperty(QTextFormat::FullWidthSelection, true);
            sel.cursor = QTextCursor(blk);
            extras.append(sel);

            if (r.op == DiffOp::Modified && r.leftLine >= 0 && r.rightLine >= 0) {
                auto [sL, sR] = DiffEngine::computeInlineDiff(hunkL[k], hunkR[k]);
                const auto& spans = isLeft ? sL : sR;
                for (const auto& sp : spans) {
                    QTextEdit::ExtraSelection ws;
                    ws.format.setBackground(m_scheme.wordModified);
                    ws.cursor = QTextCursor(blk);
                    ws.cursor.setPosition(blk.position() + sp.start);
                    ws.cursor.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor, sp.length);
                    extras.append(ws);
                }
            }
        }
        ed->setExtraSelections(extras);
    };

    paintHunk(m_detailLeft, true);
    paintHunk(m_detailRight, false);
}

void FileDiffWidget::findText(const QString& query) {
    if (query.isEmpty()) return;
    if (!m_leftPane->find(query)) {
        QTextCursor c = m_leftPane->textCursor();
        c.movePosition(QTextCursor::Start);
        m_leftPane->setTextCursor(c);
        m_leftPane->find(query);
    }
    if (!m_rightPane->find(query)) {
        QTextCursor c = m_rightPane->textCursor();
        c.movePosition(QTextCursor::Start);
        m_rightPane->setTextCursor(c);
        m_rightPane->find(query);
    }
}

int FileDiffWidget::replaceText(const QString& query, const QString& replacement, bool replaceAll) {
    if (query.isEmpty()) return 0;
    syncLinesFromPanes();
    const bool useRight = m_rightPane->hasFocus();
    QStringList& target = useRight ? m_rightLines : m_leftLines;
    int count = 0;
    for (int i = 0; i < target.size(); ++i) {
        if (target[i].contains(query)) {
            if (count == 0) pushUndoSnapshot();
            if (replaceAll) {
                count += target[i].count(query);
                target[i].replace(query, replacement);
            } else {
                int idx = target[i].indexOf(query);
                target[i].replace(idx, query.size(), replacement);
                count = 1;
                break;
            }
        }
    }
    if (count > 0) {
        if (useRight) m_dirtyRight = true;
        else m_dirtyLeft = true;
        recomputeDiff(m_opts);
    }
    return count;
}

void FileDiffWidget::goToLine(int oneBasedLine) {
    int targetIdx = std::max(0, oneBasedLine - 1);
    int bestRow = 0;
    for (int i = 0; i < m_diff.rows.size(); ++i) {
        if (m_diff.rows[i].leftLine >= targetIdx) {
            bestRow = i;
            break;
        }
        bestRow = i;
    }
    QTextCursor cL(m_leftPane->document()->findBlockByNumber(bestRow));
    m_leftPane->setTextCursor(cL);
    m_leftPane->centerCursor();
    QTextCursor cR(m_rightPane->document()->findBlockByNumber(bestRow));
    m_rightPane->setTextCursor(cR);
    m_rightPane->centerCursor();
    updateDetailPane(bestRow);
}

void FileDiffWidget::setViewWhitespace(bool show) {
    auto applyOpt = [show](QPlainTextEdit* ed) {
        QTextOption opt = ed->document()->defaultTextOption();
        auto flags = opt.flags();
        if (show) flags |= QTextOption::ShowTabsAndSpaces;
        else flags &= ~QTextOption::ShowTabsAndSpaces;
        opt.setFlags(flags);
        ed->document()->setDefaultTextOption(opt);
    };
    applyOpt(m_leftPane);
    applyOpt(m_rightPane);
}

void FileDiffWidget::setWordWrap(bool wrap) {
    const auto mode = wrap ? QPlainTextEdit::WidgetWidth : QPlainTextEdit::NoWrap;
    m_leftPane->setLineWrapMode(mode);
    m_rightPane->setLineWrapMode(mode);
}

void FileDiffWidget::setDiffContextMode(bool contextOnly, int contextLines) {
    if (contextOnly && !m_diffContextOnly) syncLinesFromPanes();
    m_diffContextOnly = contextOnly;
    if (m_leftPane) m_leftPane->setReadOnly(contextOnly);
    if (m_rightPane) m_rightPane->setReadOnly(contextOnly);
    const int n = m_diff.rows.size();
    QVector<bool> vis(n, !contextOnly);
    if (contextOnly) {
        for (int i = 0; i < n; ++i) {
            if (m_diff.rows[i].op != DiffOp::Equal) {
                const int lo = std::max(0, i - contextLines);
                const int hi = std::min(n - 1, i + contextLines);
                for (int k = lo; k <= hi; ++k) vis[k] = true;
            }
        }
    }
    auto applyVis = [&vis](QPlainTextEdit* ed) {
        QTextBlock b = ed->document()->firstBlock();
        int idx = 0;
        while (b.isValid() && idx < vis.size()) {
            b.setVisible(vis[idx]);
            b = b.next();
            ++idx;
        }
        ed->document()->markContentsDirty(0, ed->document()->characterCount());
        ed->viewport()->update();
    };
    applyVis(m_leftPane);
    applyVis(m_rightPane);
}

void FileDiffWidget::toggleBookmark() {
    DiffEditorPane* active = m_rightPane->hasFocus() ? m_rightPane : m_leftPane;
    const int row = active->textCursor().blockNumber();
    if (row < 0) return;
    if (m_bookmarks.contains(row)) m_bookmarks.remove(row);
    else m_bookmarks.insert(row);
    m_leftPane->setBookmarks(m_bookmarks);
    m_rightPane->setBookmarks(m_bookmarks);
}

void FileDiffWidget::nextBookmark() {
    if (m_bookmarks.isEmpty()) return;
    QList<int> sorted = m_bookmarks.values();
    std::sort(sorted.begin(), sorted.end());
    DiffEditorPane* active = m_rightPane->hasFocus() ? m_rightPane : m_leftPane;
    const int cur = active->textCursor().blockNumber();
    int target = sorted.first();
    for (int r : sorted) {
        if (r > cur) {
            target = r;
            break;
        }
    }
    auto jumpVisualRow = [this](int row) {
        for (DiffEditorPane* p : {m_leftPane, m_rightPane}) {
            QTextCursor c(p->document()->findBlockByNumber(row));
            p->setTextCursor(c);
            p->centerCursor();
        }
        updateDetailPane(row);
    };
    jumpVisualRow(target);
}

void FileDiffWidget::prevBookmark() {
    if (m_bookmarks.isEmpty()) return;
    QList<int> sorted = m_bookmarks.values();
    std::sort(sorted.begin(), sorted.end());
    DiffEditorPane* active = m_rightPane->hasFocus() ? m_rightPane : m_leftPane;
    const int cur = active->textCursor().blockNumber();
    int target = sorted.last();
    for (int i = sorted.size() - 1; i >= 0; --i) {
        if (sorted[i] < cur) {
            target = sorted[i];
            break;
        }
    }
    for (DiffEditorPane* p : {m_leftPane, m_rightPane}) {
        QTextCursor c(p->document()->findBlockByNumber(target));
        p->setTextCursor(c);
        p->centerCursor();
    }
    updateDetailPane(target);
}

void FileDiffWidget::clearBookmarks() {
    m_bookmarks.clear();
    m_leftPane->setBookmarks(m_bookmarks);
    m_rightPane->setBookmarks(m_bookmarks);
}

void FileDiffWidget::swapPanes() {
    syncLinesFromPanes();
    std::swap(m_leftPath, m_rightPath);
    std::swap(m_leftLines, m_rightLines);
    std::swap(m_leftEol, m_rightEol);
    std::swap(m_leftEnc, m_rightEnc);
    std::swap(m_leftEolRaw, m_rightEolRaw);
    std::swap(m_dirtyLeft, m_dirtyRight);
    m_hdrLeft->setFilePath(m_leftPath);
    m_hdrRight->setFilePath(m_rightPath);
    recomputeDiff(m_opts);
}

void FileDiffWidget::applyPrediffer(const QString& mode) {
    syncLinesFromPanes();
    pushUndoSnapshot();
    auto transform = [&mode](QStringList& lines) {
        if (mode == QStringLiteral("SortLines")) {
            lines.sort(Qt::CaseSensitive);
            return;
        }
        const QString joined = lines.join('\n');
        if (mode == QStringLiteral("PrettyJson")) {
            QJsonParseError err;
            const QJsonDocument doc = QJsonDocument::fromJson(joined.toUtf8(), &err);
            if (err.error == QJsonParseError::NoError && !doc.isNull()) {
                lines = QString::fromUtf8(doc.toJson(QJsonDocument::Indented)).split('\n');
            }
        } else if (mode == QStringLiteral("PrettyXml")) {
            QString formatted;
            QXmlStreamReader reader(joined);
            QXmlStreamWriter writer(&formatted);
            writer.setAutoFormatting(true);
            writer.setAutoFormattingIndent(2);
            while (!reader.atEnd()) {
                reader.readNext();
                if (!reader.hasError() && !reader.isWhitespace()) {
                    writer.writeCurrentToken(reader);
                }
            }
            if (!reader.hasError() && !formatted.isEmpty()) {
                lines = formatted.split('\n');
            }
        } else if (mode == QStringLiteral("StripControl")) {
            for (QString& l : lines) {
                QString clean;
                clean.reserve(l.size());
                for (QChar ch : l) {
                    if (ch.isPrint() || ch == QLatin1Char('\t')) clean.append(ch);
                }
                l = clean;
            }
        }
    };

    transform(m_leftLines);
    transform(m_rightLines);
    m_dirtyLeft = true;
    m_dirtyRight = true;
    m_diff = DiffEngine::computeDiff(m_leftLines, m_rightLines, m_opts);
    applyDiffToPanes();
    emit statusChanged(QString("Prediffer '%1' applied").arg(mode));
}

void FileDiffWidget::applyExternalPrediffer(const QString& commandLine) {
    if (commandLine.trimmed().isEmpty()) return;
    syncLinesFromPanes();
    pushUndoSnapshot();

    auto runCmd = [&commandLine](QStringList& lines) -> bool {
        QProcess proc;
        proc.start(QStringLiteral("bash"), {QStringLiteral("-c"), commandLine});
        if (!proc.waitForStarted(3000)) return false;
        proc.write(lines.join('\n').toUtf8());
        proc.closeWriteChannel();
        if (!proc.waitForFinished(15000) || proc.exitCode() != 0) return false;
        lines = QString::fromUtf8(proc.readAllStandardOutput()).split(QLatin1Char('\n'));
        return true;
    };

    const bool okL = runCmd(m_leftLines);
    const bool okR = runCmd(m_rightLines);
    if (okL && okR) {
        m_dirtyLeft = true;
        m_dirtyRight = true;
        m_diff = DiffEngine::computeDiff(m_leftLines, m_rightLines, m_opts);
        applyDiffToPanes();
        emit statusChanged(QString("External prediffer applied: %1").arg(commandLine));
    } else {
        emit statusChanged(QString("External prediffer failed: %1").arg(commandLine));
    }
}

QString FileDiffWidget::generateUnifiedPatch() const {
    QStringList out;
    out << QString("--- %1").arg(m_leftPath.isEmpty() ? "left" : m_leftPath);
    out << QString("+++ %1").arg(m_rightPath.isEmpty() ? "right" : m_rightPath);
    for (const auto& h : m_diff.hunks) {
        if (h.op == DiffOp::Equal) continue;
        out << QString("@@ -%1,%2 +%3,%4 @@")
                   .arg(h.leftStart + 1).arg(h.leftCount)
                   .arg(h.rightStart + 1).arg(h.rightCount);
        for (int i = 0; i < h.leftCount; ++i) {
            if (h.leftStart + i < m_leftLines.size())
                out << "-" + m_leftLines[h.leftStart + i];
        }
        for (int i = 0; i < h.rightCount; ++i) {
            if (h.rightStart + i < m_rightLines.size())
                out << "+" + m_rightLines[h.rightStart + i];
        }
    }
    return out.join('\n') + '\n';
}

void FileDiffWidget::updatePaneStatus(bool isLeft) {
    DiffEditorPane* pane = isLeft ? m_leftPane : m_rightPane;
    QLabel* infoLbl = isLeft ? m_statusLeftInfo : m_statusRightInfo;
    QLabel* metaLbl = isLeft ? m_statusLeftMeta : m_statusRightMeta;
    if (!pane || !infoLbl || !metaLbl) return;

    const QTextCursor cur = pane->textCursor();
    const int rowIdx = cur.blockNumber();
    QString lineStr = QString::number(rowIdx + 1);
    if (rowIdx >= 0 && rowIdx < m_diff.rows.size()) {
        const int realLine = isLeft ? m_diff.rows[rowIdx].leftLine : m_diff.rows[rowIdx].rightLine;
        lineStr = (realLine >= 0) ? QString::number(realLine + 1) : QStringLiteral("-");
    }

    const QString lineText = cur.block().text();
    const int posInBlock = cur.positionInBlock();
    const int lineLen = lineText.length();

    auto calcVisualCol = [&lineText](int upTo) {
        int col = 0;
        const int n = std::min(upTo, static_cast<int>(lineText.length()));
        for (int i = 0; i < n; ++i) {
            if (lineText[i] == '\t') col += 4 - (col % 4);
            else col += 1;
        }
        return col + 1;
    };

    const int col = calcVisualCol(posInBlock);
    const int cols = calcVisualCol(lineLen);
    const int ch = posInBlock + 1;
    const int chs = lineLen + 1;

    QString status = QStringLiteral("Ln: %1  Col: %2/%3  Ch: %4/%5")
                         .arg(lineStr)
                         .arg(col)
                         .arg(cols)
                         .arg(ch)
                         .arg(chs);

    if (cur.hasSelection()) {
        const QTextDocument* doc = pane->document();
        const int selStart = cur.selectionStart();
        const int selEnd = cur.selectionEnd();
        const int selChars = selEnd - selStart;
        const int startBlock = doc->findBlock(selStart).blockNumber();
        const QTextBlock endTextBlock = doc->findBlock(selEnd);
        int endBlock = endTextBlock.blockNumber();
        if (selEnd > selStart && endTextBlock.position() == selEnd && endBlock > startBlock) {
            --endBlock;
        }
        const int selLines = std::max(1, endBlock - startBlock + 1);
        status += QStringLiteral("  Sel: %1 | %2").arg(selLines).arg(selChars);
    }

    infoLbl->setText(status);
    metaLbl->setText(isLeft ? m_leftEol : m_rightEol);
}

void FileDiffWidget::onCursorRowChanged(int rowIndex) {
    if (m_updatingCursor) return;
    if (rowIndex >= 0 && rowIndex < m_diff.rows.size()) {
        int hIdx = m_diff.rows[rowIndex].hunkIndex;
        if (hIdx != m_currentHunk) {
            m_currentHunk = hIdx;
            m_updatingCursor = true;
            m_leftPane->setRowMeta(m_diff.rows, true, m_scheme, m_currentHunk);
            m_rightPane->setRowMeta(m_diff.rows, false, m_scheme, m_currentHunk);
            m_updatingCursor = false;
            m_locationBar->setDiffData(m_diff, m_currentHunk, m_scheme);
        }
    }
    updateDetailPane(rowIndex);
    emit uiStateChanged();
}

void FileDiffWidget::scrollToHunk(int hunkIdx) {
    if (hunkIdx < 0 || hunkIdx >= m_diff.hunks.size()) return;
    m_currentHunk = hunkIdx;
    m_updatingCursor = true;
    m_leftPane->setRowMeta(m_diff.rows, true, m_scheme, m_currentHunk);
    m_rightPane->setRowMeta(m_diff.rows, false, m_scheme, m_currentHunk);
    for (int i = 0; i < m_diff.rows.size(); ++i) {
        if (m_diff.rows[i].hunkIndex == hunkIdx) {
            QTextCursor cL(m_leftPane->document()->findBlockByNumber(i));
            m_leftPane->setTextCursor(cL);
            m_leftPane->centerCursor();
            QTextCursor cR(m_rightPane->document()->findBlockByNumber(i));
            m_rightPane->setTextCursor(cR);
            m_rightPane->centerCursor();
            updateDetailPane(i);
            break;
        }
    }
    m_updatingCursor = false;
    m_locationBar->setDiffData(m_diff, m_currentHunk, m_scheme);
}

void FileDiffWidget::nextDiff() {
    const int curRow = m_rightPane->hasFocus() ? m_rightPane->textCursor().blockNumber() : m_leftPane->textCursor().blockNumber();
    const int curHunk = (curRow >= 0 && curRow < m_diff.rows.size()) ? m_diff.rows[curRow].hunkIndex : -1;
    for (int i = std::max(0, curRow + 1); i < m_diff.rows.size(); ++i) {
        int h = m_diff.rows[i].hunkIndex;
        if (h >= 0 && h != curHunk) {
            scrollToHunk(h);
            return;
        }
    }
}

void FileDiffWidget::prevDiff() {
    const int curRow = m_rightPane->hasFocus() ? m_rightPane->textCursor().blockNumber() : m_leftPane->textCursor().blockNumber();
    const int curHunk = (curRow >= 0 && curRow < m_diff.rows.size()) ? m_diff.rows[curRow].hunkIndex : -1;
    for (int i = std::min(static_cast<int>(m_diff.rows.size()) - 1, curRow - 1); i >= 0; --i) {
        int h = m_diff.rows[i].hunkIndex;
        if (h >= 0 && h != curHunk) {
            scrollToHunk(h);
            return;
        }
    }
}

void FileDiffWidget::firstDiff() {
    for (int i = 0; i < m_diff.hunks.size(); ++i) {
        if (m_diff.hunks[i].op != DiffOp::Equal) {
            scrollToHunk(i);
            return;
        }
    }
}

void FileDiffWidget::lastDiff() {
    for (int i = m_diff.hunks.size() - 1; i >= 0; --i) {
        if (m_diff.hunks[i].op != DiffOp::Equal) {
            scrollToHunk(i);
            return;
        }
    }
}

void FileDiffWidget::currentDiff() {
    if (m_currentHunk >= 0) scrollToHunk(m_currentHunk);
}

void FileDiffWidget::selectLineDiff() {
    const int totalRows = m_diff.rows.size();
    if (totalRows == 0 || m_diff.diffCount == 0) {
        QMessageBox::information(this, QStringLiteral("Line difference"), QStringLiteral("No differences found to select"));
        return;
    }

    const bool rightActive = m_rightPane->hasFocus();
    DiffEditorPane* activePane = rightActive ? m_rightPane : m_leftPane;
    const QTextCursor cur = activePane->textCursor();
    const int curRow = std::clamp(cur.blockNumber(), 0, totalRows - 1);
    const int curCol = cur.hasSelection() ? (cur.selectionStart() - cur.block().position()) : cur.positionInBlock();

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
        const auto& rowMeta = m_diff.rows[r];
        if (rowMeta.op == DiffOp::Equal) continue;

        const int spanCount = std::max(m_spansL[r].size(), m_spansR[r].size());
        if (spanCount > 0) {
            int chosenIdx = -1;
            if (offset == 0 && r == m_curWordRow && m_curWordSpan >= 0) {
                if (m_curWordSpan + 1 < spanCount) chosenIdx = m_curWordSpan + 1;
            } else if (offset == 0) {
                const auto& activeSpans = rightActive ? m_spansR[r] : m_spansL[r];
                const auto& searchSpans = !activeSpans.isEmpty() ? activeSpans : (rightActive ? m_spansL[r] : m_spansR[r]);
                for (int k = 0; k < searchSpans.size(); ++k) {
                    const int s = searchSpans[k].start;
                    const int e = s + searchSpans[k].length;
                    if (curCol <= s || (s <= curCol && curCol < e)) {
                        chosenIdx = k;
                        break;
                    }
                }
            } else {
                chosenIdx = 0;
            }

            if (chosenIdx >= 0) {
                m_curWordRow = r;
                m_curWordSpan = chosenIdx;
                const auto& spanL = (chosenIdx < m_spansL[r].size()) ? m_spansL[r][chosenIdx] : InlineSpan{0, 0};
                const auto& spanR = (chosenIdx < m_spansR[r].size()) ? m_spansR[r][chosenIdx] : InlineSpan{0, 0};
                selectInPane(m_leftPane, r, spanL.start, spanL.length);
                selectInPane(m_rightPane, r, spanR.start, spanR.length);
                updateDetailPane(r);
                return;
            }
            continue;
        }

        // Pure inserted/deleted row: select full line where present, unless we just selected it
        if (offset > 0 || r != m_curWordRow) {
            m_curWordRow = r;
            m_curWordSpan = 0;
            const int lenL = (rowMeta.leftLine >= 0) ? m_leftPane->document()->findBlockByNumber(r).text().length() : 0;
            const int lenR = (rowMeta.rightLine >= 0) ? m_rightPane->document()->findBlockByNumber(r).text().length() : 0;
            selectInPane(m_leftPane, r, 0, lenL);
            selectInPane(m_rightPane, r, 0, lenR);
            updateDetailPane(r);
            return;
        }
    }

    QMessageBox::information(this, QStringLiteral("Line difference"), QStringLiteral("No differences found to select"));
}

void FileDiffWidget::copyRightAndNext() {
    copyRight();
    nextDiff();
}

void FileDiffWidget::copyLeftAndNext() {
    copyLeft();
    nextDiff();
}

void FileDiffWidget::syncLinesFromPanes() {
    if (m_diffContextOnly) return;
    auto extractReal = [](DiffEditorPane* pane, QStringList& target) {
        if (!pane) return;
        QStringList synced;
        QTextBlock blk = pane->document()->begin();
        while (blk.isValid()) {
            // userState() == 2 marks an explicit ghost filler row; new blocks default to -1
            if (!(blk.userState() == 2 && blk.text().isEmpty())) {
                synced.append(blk.text());
            }
            blk = blk.next();
        }
        target = synced;
    };
    if (m_leftPane && m_leftPane->document()->isModified()) {
        m_dirtyLeft = true;
        extractReal(m_leftPane, m_leftLines);
    }
    if (m_rightPane && m_rightPane->document()->isModified()) {
        m_dirtyRight = true;
        extractReal(m_rightPane, m_rightLines);
    }
}

void FileDiffWidget::pushUndoSnapshot() {
    m_undoStack.append({m_leftLines, m_rightLines});
    if (m_undoStack.size() > 50) m_undoStack.removeFirst();
    m_redoStack.clear();
}

void FileDiffWidget::undoActive() {
    if (m_rightPane && m_rightPane->hasFocus() && m_rightPane->document()->isUndoAvailable()) {
        m_rightPane->undo();
        return;
    }
    if (m_leftPane && m_leftPane->hasFocus() && m_leftPane->document()->isUndoAvailable()) {
        m_leftPane->undo();
        return;
    }
    if (!m_undoStack.isEmpty()) {
        syncLinesFromPanes();
        m_redoStack.append({m_leftLines, m_rightLines});
        const auto snap = m_undoStack.takeLast();
        m_leftLines = snap.first;
        m_rightLines = snap.second;
        recomputeDiff(m_opts);
    }
}

void FileDiffWidget::redoActive() {
    if (m_rightPane && m_rightPane->hasFocus() && m_rightPane->document()->isRedoAvailable()) {
        m_rightPane->redo();
        return;
    }
    if (m_leftPane && m_leftPane->hasFocus() && m_leftPane->document()->isRedoAvailable()) {
        m_leftPane->redo();
        return;
    }
    if (!m_redoStack.isEmpty()) {
        m_undoStack.append({m_leftLines, m_rightLines});
        const auto snap = m_redoStack.takeLast();
        m_leftLines = snap.first;
        m_rightLines = snap.second;
        recomputeDiff(m_opts);
    }
}

void FileDiffWidget::copyRight() {
    const int savedHunk = m_currentHunk;
    const bool wasEdited = (m_leftPane && m_leftPane->document()->isModified()) ||
                           (m_rightPane && m_rightPane->document()->isModified());
    syncLinesFromPanes();
    if (wasEdited) {
        pushUndoSnapshot();
        recomputeDiff(m_opts);
        if (savedHunk >= 0 && savedHunk < m_diff.hunks.size()) m_currentHunk = savedHunk;
    }
    if (m_currentHunk < 0 || m_currentHunk >= m_diff.hunks.size()) return;
    const auto& h = m_diff.hunks[m_currentHunk];
    if (h.op == DiffOp::Equal) return;
    if (!wasEdited) pushUndoSnapshot();
    QStringList slice = m_leftLines.mid(h.leftStart, h.leftCount);
    QStringList newRight = m_rightLines.mid(0, h.rightStart) + slice + m_rightLines.mid(h.rightStart + h.rightCount);
    m_rightLines = newRight;
    m_dirtyRight = true;
    recomputeDiff(m_opts);
}

void FileDiffWidget::copyLeft() {
    const int savedHunk = m_currentHunk;
    const bool wasEdited = (m_leftPane && m_leftPane->document()->isModified()) ||
                           (m_rightPane && m_rightPane->document()->isModified());
    syncLinesFromPanes();
    if (wasEdited) {
        pushUndoSnapshot();
        recomputeDiff(m_opts);
        if (savedHunk >= 0 && savedHunk < m_diff.hunks.size()) m_currentHunk = savedHunk;
    }
    if (m_currentHunk < 0 || m_currentHunk >= m_diff.hunks.size()) return;
    const auto& h = m_diff.hunks[m_currentHunk];
    if (h.op == DiffOp::Equal) return;
    if (!wasEdited) pushUndoSnapshot();
    QStringList slice = m_rightLines.mid(h.rightStart, h.rightCount);
    QStringList newLeft = m_leftLines.mid(0, h.leftStart) + slice + m_leftLines.mid(h.leftStart + h.leftCount);
    m_leftLines = newLeft;
    m_dirtyLeft = true;
    recomputeDiff(m_opts);
}

void FileDiffWidget::copyAllRight() {
    syncLinesFromPanes();
    pushUndoSnapshot();
    m_rightLines = m_leftLines;
    m_dirtyRight = true;
    recomputeDiff(m_opts);
}

void FileDiffWidget::copyAllLeft() {
    syncLinesFromPanes();
    pushUndoSnapshot();
    m_leftLines = m_rightLines;
    m_dirtyLeft = true;
    recomputeDiff(m_opts);
}

bool FileDiffWidget::canUndo() const {
    return !m_undoStack.isEmpty() ||
           (m_rightPane && m_rightPane->document()->isUndoAvailable()) ||
           (m_leftPane && m_leftPane->document()->isUndoAvailable());
}

bool FileDiffWidget::canRedo() const {
    return !m_redoStack.isEmpty() ||
           (m_rightPane && m_rightPane->document()->isRedoAvailable()) ||
           (m_leftPane && m_leftPane->document()->isRedoAvailable());
}

bool FileDiffWidget::isLeftModified() const {
    return m_dirtyLeft || (m_leftPane && m_leftPane->document()->isModified());
}

bool FileDiffWidget::isRightModified() const {
    return m_dirtyRight || (m_rightPane && m_rightPane->document()->isModified());
}

bool FileDiffWidget::isModified() const {
    return isLeftModified() || isRightModified();
}

bool FileDiffWidget::saveLeft() {
    syncLinesFromPanes();
    const bool ok = !m_leftPath.isEmpty() && writeFileLines(m_leftPath, m_leftLines, m_leftEnc, m_leftEolRaw);
    if (ok) {
        m_dirtyLeft = false;
        if (m_leftPane) m_leftPane->document()->setModified(false);
    }
    emit uiStateChanged();
    return ok;
}

bool FileDiffWidget::saveRight() {
    syncLinesFromPanes();
    const bool ok = !m_rightPath.isEmpty() && writeFileLines(m_rightPath, m_rightLines, m_rightEnc, m_rightEolRaw);
    if (ok) {
        m_dirtyRight = false;
        if (m_rightPane) m_rightPane->document()->setModified(false);
    }
    emit uiStateChanged();
    return ok;
}

void FileDiffWidget::refresh() {
    if (!m_leftPath.isEmpty() && !m_rightPath.isEmpty()) {
        loadFiles(m_leftPath, m_rightPath, m_opts);
    }
}

}  // namespace winmerge
