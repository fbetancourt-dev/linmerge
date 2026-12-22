#pragma once

#include "DiffEngine.hpp"
#include "ColorScheme.hpp"
#include "PaneHeaderBar.hpp"

#include <QLabel>
#include <QPlainTextEdit>
#include <QRegularExpression>
#include <QSet>
#include <QSyntaxHighlighter>
#include <QWidget>

namespace winmerge {

class CodeSyntaxHighlighter : public QSyntaxHighlighter {
    Q_OBJECT
public:
    explicit CodeSyntaxHighlighter(QTextDocument* parent);
    void configure(const QString& filePath, bool darkTheme);

protected:
    void highlightBlock(const QString& text) override;

private:
    struct Rule {
        QRegularExpression pattern;
        QTextCharFormat format;
    };
    QVector<Rule> m_rules;
};

class DiffEditorPane;

class LineNumberArea : public QWidget {
public:
    explicit LineNumberArea(DiffEditorPane* editor);
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    DiffEditorPane* m_editor;
};

class DiffEditorPane : public QPlainTextEdit {
    Q_OBJECT
public:
    explicit DiffEditorPane(QWidget* parent = nullptr);

    int lineNumberAreaWidth() const;
    void lineNumberAreaPaintEvent(QPaintEvent* event);
    void setRowMeta(const QVector<DiffRow>& rows, bool isLeft, const ColorScheme& scheme, int activeHunk = -1);
    void setInlineSpans(const QVector<QVector<InlineSpan>>& spans);
    void setBookmarks(const QSet<int>& rows);

protected:
    void resizeEvent(QResizeEvent* event) override;

private slots:
    void updateLineNumberAreaWidth(int newBlockCount);
    void updateLineNumberArea(const QRect& rect, int dy);
    void highlightDiffLines();

private:
    LineNumberArea* m_lineArea;
    CodeSyntaxHighlighter* m_highlighter = nullptr;
    QVector<DiffRow> m_rows;
    QVector<QVector<InlineSpan>> m_inlineSpans;
    bool m_isLeft = true;
    int m_activeHunk = -1;
    QSet<int> m_bookmarks;
    ColorScheme m_scheme;

public:
    void setSyntaxLanguage(const QString& filePath, bool darkTheme);
};

class VerticalCaptionBar : public QWidget {
public:
    explicit VerticalCaptionBar(const QString& text, QWidget* parent = nullptr);
protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QString m_text;
};

class LocationBarWidget : public QWidget {
    Q_OBJECT
public:
    explicit LocationBarWidget(QWidget* parent = nullptr);
    void setDiffData(const DiffResult& res, int currentHunk, const ColorScheme& scheme);
    void setViewportRange(int firstVisibleRow, int visibleRows);

signals:
    void rowClicked(int rowIndex);
    void scrollRequested(int firstVisibleRow);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    DiffResult m_res;
    int m_currentHunk = -1;
    int m_firstVisible = 0;
    int m_visibleRows = 30;
    bool m_dragging = false;
    ColorScheme m_scheme;
};

class FileDiffWidget : public QWidget {
    Q_OBJECT
public:
    explicit FileDiffWidget(QWidget* parent = nullptr);

    bool loadFiles(const QString& leftPath, const QString& rightPath, const DiffOptions& opts = {});
    void recomputeDiff(const DiffOptions& opts);
    void setColorScheme(const ColorScheme& scheme);
    void findText(const QString& query);
    int replaceText(const QString& query, const QString& replacement, bool replaceAll);
    void goToLine(int oneBasedLine);
    void setViewWhitespace(bool show);
    void setWordWrap(bool wrap);
    void setDiffContextMode(bool contextOnly, int contextLines = 3);
    void toggleBookmark();
    void nextBookmark();
    void prevBookmark();
    void clearBookmarks();
    void swapPanes();
    void syncLinesFromPanes();
    void applyPrediffer(const QString& mode);
    void applyExternalPrediffer(const QString& commandLine);
    QString generateUnifiedPatch() const;

    void nextDiff();
    void prevDiff();
    void firstDiff();
    void lastDiff();
    void currentDiff();
    void selectLineDiff();
    void copyRight();
    void copyLeft();
    void copyRightAndNext();
    void copyLeftAndNext();
    void copyAllRight();
    void copyAllLeft();
    void undoActive();
    void redoActive();
    bool saveLeft();
    bool saveRight();
    void refresh();

    QString leftPath() const { return m_leftPath; }
    QString rightPath() const { return m_rightPath; }
    void setLeftPath(const QString& p) { m_leftPath = p; if (m_hdrLeft) m_hdrLeft->setFilePath(p); }
    void setRightPath(const QString& p) { m_rightPath = p; if (m_hdrRight) m_hdrRight->setFilePath(p); }
    const DiffResult& diffResult() const { return m_diff; }
    int currentHunkIndex() const { return m_currentHunk; }
    bool hasDiffs() const { return m_diff.diffCount > 0; }
    bool canUndo() const;
    bool canRedo() const;
    bool isModified() const;
    bool isLeftModified() const;
    bool isRightModified() const;
    static QStringList readFileLines(const QString& path, bool& ok, QString* outEol = nullptr,
                                     QString* outEnc = nullptr, QString* outEolRaw = nullptr);
    static bool writeFileLines(const QString& path, const QStringList& lines,
                               const QString& encoding = QStringLiteral("UTF-8"),
                               const QString& eolRaw = QStringLiteral("\n"));

signals:
    void statusChanged(const QString& summary);
    void uiStateChanged();

protected:
    void resizeEvent(QResizeEvent* event) override;

private:
    void syncLocationViewport();
    void applyDiffToPanes();
    void updateDetailPane(int rowIndex);
    void updatePaneStatus(bool isLeft);
    void onCursorRowChanged(int rowIndex);
    void scrollToHunk(int hunkIdx);
    void collectSourceLines(QStringList& outLeft, QStringList& outRight) const;
    void pushUndoSnapshot();

    QString m_leftPath;
    QString m_rightPath;
    QString m_leftEol = QStringLiteral("Unix · UTF-8");
    QString m_rightEol = QStringLiteral("Unix · UTF-8");
    QString m_leftEnc = QStringLiteral("UTF-8");
    QString m_rightEnc = QStringLiteral("UTF-8");
    QString m_leftEolRaw = QStringLiteral("\n");
    QString m_rightEolRaw = QStringLiteral("\n");
    QStringList m_leftLines;
    QStringList m_rightLines;
    QVector<QPair<QStringList, QStringList>> m_undoStack;
    QVector<QPair<QStringList, QStringList>> m_redoStack;
    bool m_dirtyLeft = false;
    bool m_dirtyRight = false;
    QVector<QVector<InlineSpan>> m_spansL;
    QVector<QVector<InlineSpan>> m_spansR;
    DiffOptions m_opts;
    DiffResult m_diff;
    int m_currentHunk = -1;
    int m_curWordRow = -1;
    int m_curWordSpan = -1;
    ColorScheme m_scheme;
    bool m_syncingScroll = false;
    bool m_updatingCursor = false;
    bool m_diffContextOnly = false;
    QSet<int> m_bookmarks;

    PaneHeaderBar* m_hdrLeft = nullptr;
    PaneHeaderBar* m_hdrRight = nullptr;
    LocationBarWidget* m_locationBar = nullptr;
    DiffEditorPane* m_leftPane = nullptr;
    DiffEditorPane* m_rightPane = nullptr;
    QWidget* m_statusLeftBar = nullptr;
    QWidget* m_statusRightBar = nullptr;
    QLabel* m_statusLeftInfo = nullptr;
    QLabel* m_statusLeftMeta = nullptr;
    QLabel* m_statusRightInfo = nullptr;
    QLabel* m_statusRightMeta = nullptr;
    QPlainTextEdit* m_detailLeft = nullptr;
    QPlainTextEdit* m_detailRight = nullptr;
    CodeSyntaxHighlighter* m_detailHlLeft = nullptr;
    CodeSyntaxHighlighter* m_detailHlRight = nullptr;
};

}  // namespace winmerge
