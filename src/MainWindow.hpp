#pragma once

#include "ColorScheme.hpp"
#include "DiffEngine.hpp"

#include <QAction>
#include <QCloseEvent>
#include <QComboBox>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMainWindow>
#include <QTabWidget>

namespace winmerge {

class FileDiffWidget;
class DirDiffWidget;
class ThreeWayDiffWidget;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

    void openComparison(const QString& leftPath, const QString& rightPath);
    void openHexComparison(const QString& leftPath, const QString& rightPath);
    void openThreeWayComparison(const QString& leftPath, const QString& middlePath, const QString& rightPath);
    void enableEscToClose();
    void setRecursive(bool recursive);

protected:
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    void closeEvent(QCloseEvent* event) override;

private slots:
    void showOpenDialog();
    void showOpenThreeWayDialog();
    void showCompareAsHexDialog();
    void showOpenConflictDialog();
    void showCompareClipboardDialog();
    void openProjectDialog();
    void saveProjectDialog();
    void showNewTable();
    void showNewImage();
    void showNewWebpage();
    void showFindDialog();
    void showReplaceDialog();
    void showGoToLineDialog();
    void generatePatchDialog();
    void applyPatchDialog();
    void generateReportDialog();
    void showDirStatsDialog();
    void exportPdfDialog();
    void showFiltersDialog();
    void showSettingsDialog();
    void showAboutDialog();
    void saveActiveFiles();
    void refreshActive();
    void applyColorScheme(const QString& name);
    void recomputeOptions();

private:
    FileDiffWidget* currentFileDiff() const;
    DirDiffWidget* currentDirDiff() const;
    ThreeWayDiffWidget* currentThreeWayDiff() const;
    void applyThemeStyles();
    void updateActionStates();
    void addToRecentComparisons(const QString& pathsJoined);
    void rebuildRecentMenu();
    bool maybeSaveTab(int idx);

    QTabWidget* m_tabs = nullptr;
    QMenu* m_recentMenu = nullptr;
    QStringList m_tempArchiveDirs;
    DiffOptions m_opts;
    ColorScheme m_scheme;
    QString m_pendingDropPath;

    QAction* m_actSave = nullptr;
    QAction* m_actUndo = nullptr;
    QAction* m_actRedo = nullptr;
    QAction* m_actSelectLineDiff = nullptr;
    QAction* m_actNext = nullptr;
    QAction* m_actPrev = nullptr;
    QAction* m_actFirst = nullptr;
    QAction* m_actCurr = nullptr;
    QAction* m_actLast = nullptr;
    QAction* m_actCopyR = nullptr;
    QAction* m_actCopyL = nullptr;
    QAction* m_actCopyRNext = nullptr;
    QAction* m_actCopyLNext = nullptr;
    QAction* m_actAllR = nullptr;
    QAction* m_actAllL = nullptr;
    QAction* m_actRefresh = nullptr;
    QAction* m_actIgnoreWs = nullptr;
    QAction* m_actIgnoreBlank = nullptr;
    QAction* m_actIgnoreCase = nullptr;
    QAction* m_actIgnoreNumbers = nullptr;
    QAction* m_actIgnoreComments = nullptr;
    QAction* m_actDetectMoved = nullptr;
    QAction* m_actIncludeSubfolders = nullptr;
    bool m_includeSubfolders = true;
};

}  // namespace winmerge
