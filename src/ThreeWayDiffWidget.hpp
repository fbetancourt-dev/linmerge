#pragma once

#include "ColorScheme.hpp"
#include "DiffEngine.hpp"
#include "FileDiffWidget.hpp"
#include "PaneHeaderBar.hpp"

#include <QLabel>
#include <QPlainTextEdit>
#include <QVector>
#include <QWidget>

namespace winmerge {

struct Row3 {
    QString left;
    QString middle;
    QString right;
    int leftLine = -1;
    int middleLine = -1;
    int rightLine = -1;
    int hunkIndex = -1;
    bool leftChanged = false;
    bool rightChanged = false;
    bool conflict = false;
};

class LocationBar3Widget : public QWidget {
    Q_OBJECT
public:
    explicit LocationBar3Widget(QWidget* parent = nullptr);
    void setData(const QVector<Row3>& rows, int activeHunk, const ColorScheme& scheme);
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
    QVector<Row3> m_rows;
    int m_activeHunk = -1;
    int m_firstVisible = 0;
    int m_visibleRows = 30;
    bool m_dragging = false;
    ColorScheme m_scheme;
};

class ThreeWayDiffWidget : public QWidget {
    Q_OBJECT
public:
    explicit ThreeWayDiffWidget(QWidget* parent = nullptr);

    bool loadFiles(const QString& leftPath, const QString& middlePath, const QString& rightPath, const DiffOptions& opts = {});
    void setOptions(const DiffOptions& opts) { m_opts = opts; syncMiddleFromEditor(); recompute(); }
    void setColorScheme(const ColorScheme& scheme);

    void nextDiff();
    void prevDiff();
    void firstDiff();
    void lastDiff();
    void currentDiff();
    void selectLineDiff();
    void nextConflict();
    void prevConflict();
    void useLeftForCurrent();
    void useRightForCurrent();
    bool saveMiddle();
    bool hasDiffs() const { return !m_diffHunkStarts.isEmpty(); }
    int currentHunkIndex() const { return m_currentHunk; }
    bool isModified() const { return m_dirtyMiddle || (m_editors[1] && m_editors[1]->document()->isModified()); }
    QString leftPath() const { return m_paths[0]; }
    QString middlePath() const { return m_paths[1]; }
    QString rightPath() const { return m_paths[2]; }

signals:
    void statusChanged(const QString& summary);
    void uiStateChanged();

protected:
    void resizeEvent(QResizeEvent* event) override;

private:
    void syncLocationViewport();
    void recompute();
    void applyToPanes();
    void updateDetailPane(int rowIndex);
    void updatePaneStatus(int paneIdx);
    void onCursorRowChanged(int rowIndex);
    void scrollToHunk(int hunkIdx);
    void syncMiddleFromEditor();

    QString m_paths[3];
    QString m_eols[3] = {QStringLiteral("Unix"), QStringLiteral("Unix"), QStringLiteral("Unix")};
    QString m_midEnc = QStringLiteral("UTF-8");
    QString m_midEolRaw = QStringLiteral("\n");
    bool m_dirtyMiddle = false;
    QStringList m_lines[3];
    DiffOptions m_opts;
    ColorScheme m_scheme;

    QVector<Row3> m_rows;
    QVector<int> m_diffHunkStarts;
    QVector<int> m_conflictRows;
    int m_currentHunk = -1;
    int m_curConflict = -1;
    int m_curWordRow = -1;
    int m_curWordSpan = -1;
    bool m_syncing = false;
    bool m_updatingCursor = false;

    LocationBar3Widget* m_locationBar = nullptr;
    PaneHeaderBar* m_hdrBars[3] = {};
    DiffEditorPane* m_editors[3] = {};
    QWidget* m_statusBars[3] = {};
    QLabel* m_statusInfo[3] = {};
    QLabel* m_statusMeta[3] = {};
    QPlainTextEdit* m_detailEditors[3] = {};
    CodeSyntaxHighlighter* m_detailHl[3] = {};
};

}  // namespace winmerge
