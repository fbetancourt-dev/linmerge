#include "MainWindow.hpp"

#include "DirDiffWidget.hpp"
#include "FileDiffWidget.hpp"
#include "HexDiffWidget.hpp"
#include "ImageDiffWidget.hpp"
#include "TableDiffWidget.hpp"
#include "ThreeWayDiffWidget.hpp"
#include "ThreeWayDirDiffWidget.hpp"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QHBoxLayout>
#include <QIcon>
#include <QImage>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QPdfWriter>
#include <QProcess>
#include <QPushButton>
#include <QShortcut>
#include <QTextDocument>
#include <QSettings>
#include <QStatusBar>
#include <QTemporaryFile>
#include <QToolBar>
#include <QToolButton>
#include <QUrl>
#include <QXmlStreamReader>
#include <QVBoxLayout>

namespace winmerge {

static QIcon sliceToolbarIcon(int index) {
    static const QImage sheet(":/resources/icons/ToolbarEnabled32.png");
    if (sheet.isNull() || index < 0) return QIcon();
    const int tileW = 32;
    const int tileH = sheet.height();
    return QIcon(QPixmap::fromImage(sheet.copy(index * tileW, 0, tileW, tileH)));
}

static QIcon loadCleanIcon(const QString& path) {
    QPixmap pm(32, 32);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);

    if (path.contains("MergeDir", Qt::CaseInsensitive)) {
        // Crisp transparent folder icon
        p.setPen(QPen(QColor("#b8860b"), 1.6));
        p.setBrush(QColor("#f5c542"));
        QPainterPath tab;
        tab.moveTo(3, 8);
        tab.lineTo(12, 8);
        tab.lineTo(14, 11);
        tab.lineTo(29, 11);
        tab.lineTo(29, 26);
        tab.lineTo(3, 26);
        tab.closeSubpath();
        p.drawPath(tab);
        p.setBrush(QColor("#ffe07d"));
        p.drawRoundedRect(QRectF(3, 12, 26, 14), 2, 2);
        return QIcon(pm);
    }

    // Crisp transparent document icon (no 4-bit .ico black edge)
    QPainterPath doc;
    doc.moveTo(6, 3);
    doc.lineTo(20, 3);
    doc.lineTo(26, 9);
    doc.lineTo(26, 29);
    doc.lineTo(6, 29);
    doc.closeSubpath();
    QLinearGradient g(6, 3, 26, 29);
    g.setColorAt(0.0, QColor("#ffffff"));
    g.setColorAt(1.0, QColor("#cfdfff"));
    p.setPen(QPen(QColor("#4a6fa5"), 1.6));
    p.setBrush(g);
    p.drawPath(doc);

    QPainterPath fold;
    fold.moveTo(20, 3);
    fold.lineTo(20, 9);
    fold.lineTo(26, 9);
    p.setBrush(QColor("#dce9ff"));
    p.drawPath(fold);
    return QIcon(pm);
}

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    setWindowTitle("LinMerge — Native Linux Diff & Merge");
    setWindowIcon(QIcon(":/resources/icons/linmerge.png"));
    setAcceptDrops(true);
    resize(1280, 820);

    QSettings settings("LinMerge", "LinMerge");
    const QString initialScheme = settings.value("colorScheme", "Default").toString();
    m_opts.ignoreWhitespace = settings.value("ignoreWhitespace", false).toBool();
    m_opts.ignoreBlankLines = settings.value("ignoreBlankLines", false).toBool();
    m_opts.ignoreCase = settings.value("ignoreCase", false).toBool();
    m_scheme = ColorSchemeManager::loadScheme(initialScheme);

    m_tabs = new QTabWidget(this);
    m_tabs->setTabsClosable(true);
    m_tabs->setMovable(true);
    connect(m_tabs, &QTabWidget::tabCloseRequested, this, [this](int idx) {
        if (!maybeSaveTab(idx)) return;
        QWidget* w = m_tabs->widget(idx);
        m_tabs->removeTab(idx);
        delete w;
        updateActionStates();
    });
    connect(m_tabs, &QTabWidget::currentChanged, this, [this](int) {
        updateActionStates();
    });
    setCentralWidget(m_tabs);

    // Actions using exact WinMerge ToolbarEnabled32.png 32x31 RGBA tiles (g_toolbarImageOrder)
    auto* actNew = new QAction(sliceToolbarIcon(0), "New (Ctrl+N)", this);
    actNew->setShortcut(QKeySequence("Ctrl+N"));
    connect(actNew, &QAction::triggered, this, [this]() { openComparison("", ""); });

    auto* actOpen = new QAction(sliceToolbarIcon(1), "Open... (Ctrl+O)", this);
    actOpen->setShortcut(QKeySequence("Ctrl+O"));
    connect(actOpen, &QAction::triggered, this, &MainWindow::showOpenDialog);

    auto* actSave = m_actSave = new QAction(sliceToolbarIcon(2), "Save (Ctrl+S)", this);
    actSave->setShortcut(QKeySequence("Ctrl+S"));
    connect(actSave, &QAction::triggered, this, &MainWindow::saveActiveFiles);

    auto* actUndo = m_actUndo = new QAction(sliceToolbarIcon(3), "Undo (Ctrl+Z)", this);
    actUndo->setShortcut(QKeySequence::Undo);
    connect(actUndo, &QAction::triggered, this, [this]() {
        if (auto* f = currentFileDiff()) f->undoActive();
    });

    auto* actRedo = m_actRedo = new QAction(sliceToolbarIcon(4), "Redo (Ctrl+Y)", this);
    actRedo->setShortcut(QKeySequence::Redo);
    connect(actRedo, &QAction::triggered, this, [this]() {
        if (auto* f = currentFileDiff()) f->redoActive();
    });

    auto* actSelectLineDiff = m_actSelectLineDiff = new QAction(sliceToolbarIcon(5), "Select Line Difference (F4)", this);
    actSelectLineDiff->setShortcut(QKeySequence("F4"));
    connect(actSelectLineDiff, &QAction::triggered, this, [this]() {
        if (auto* f = currentFileDiff()) f->selectLineDiff();
        else if (auto* w3 = currentThreeWayDiff()) w3->selectLineDiff();
    });

    auto* actRefresh = m_actRefresh = new QAction(sliceToolbarIcon(25), "Refresh (F5)", this);
    actRefresh->setShortcut(QKeySequence("F5"));
    connect(actRefresh, &QAction::triggered, this, &MainWindow::refreshActive);

    auto* actFind = new QAction("Find...", this);
    actFind->setShortcut(QKeySequence("Ctrl+F"));
    connect(actFind, &QAction::triggered, this, &MainWindow::showFindDialog);

    auto* actReplace = new QAction("Replace...", this);
    actReplace->setShortcut(QKeySequence("Ctrl+H"));
    connect(actReplace, &QAction::triggered, this, &MainWindow::showReplaceDialog);

    auto* actGoTo = new QAction("Go to Line...", this);
    actGoTo->setShortcut(QKeySequence("Ctrl+G"));
    connect(actGoTo, &QAction::triggered, this, &MainWindow::showGoToLineDialog);

    auto* actViewWs = new QAction("View Whitespace", this);
    actViewWs->setCheckable(true);
    connect(actViewWs, &QAction::toggled, this, [this](bool on) {
        if (auto* f = currentFileDiff()) f->setViewWhitespace(on);
    });

    auto* actWordWrap = new QAction("Word Wrap", this);
    actWordWrap->setCheckable(true);
    connect(actWordWrap, &QAction::toggled, this, [this](bool on) {
        if (auto* f = currentFileDiff()) f->setWordWrap(on);
    });

    auto* actDiffCtx = new QAction("Diff Context (Ctrl+D)", this);
    actDiffCtx->setShortcut(QKeySequence("Ctrl+D"));
    actDiffCtx->setCheckable(true);
    connect(actDiffCtx, &QAction::toggled, this, [this](bool on) {
        if (auto* f = currentFileDiff()) f->setDiffContextMode(on);
    });

    auto* actToggleBm = new QAction("Toggle Bookmark (Ctrl+F2)", this);
    actToggleBm->setShortcut(QKeySequence("Ctrl+F2"));
    connect(actToggleBm, &QAction::triggered, this, [this]() {
        if (auto* f = currentFileDiff()) f->toggleBookmark();
    });

    auto* actNextBm = new QAction("Next Bookmark (F2)", this);
    actNextBm->setShortcut(QKeySequence("F2"));
    connect(actNextBm, &QAction::triggered, this, [this]() {
        if (auto* f = currentFileDiff()) f->nextBookmark();
    });

    auto* actPrevBm = new QAction("Previous Bookmark (Shift+F2)", this);
    actPrevBm->setShortcut(QKeySequence("Shift+F2"));
    connect(actPrevBm, &QAction::triggered, this, [this]() {
        if (auto* f = currentFileDiff()) f->prevBookmark();
    });

    auto* actClearBm = new QAction("Clear All Bookmarks", this);
    connect(actClearBm, &QAction::triggered, this, [this]() {
        if (auto* f = currentFileDiff()) f->clearBookmarks();
    });

    auto* actSwap = new QAction("Swap Panes", this);
    connect(actSwap, &QAction::triggered, this, [this]() {
        if (auto* f = currentFileDiff()) f->swapPanes();
    });

    auto* actNext = m_actNext = new QAction(sliceToolbarIcon(6), "Next Difference (Alt+Down)", this);
    actNext->setShortcut(QKeySequence("Alt+Down"));
    connect(actNext, &QAction::triggered, this, [this]() {
        if (auto* f = currentFileDiff()) f->nextDiff();
        else if (auto* w3 = currentThreeWayDiff()) w3->nextDiff();
        else if (auto* hx = qobject_cast<HexDiffWidget*>(m_tabs->currentWidget())) hx->nextDiff();
    });

    auto* actPrev = m_actPrev = new QAction(sliceToolbarIcon(7), "Previous Difference (Alt+Up)", this);
    actPrev->setShortcut(QKeySequence("Alt+Up"));
    connect(actPrev, &QAction::triggered, this, [this]() {
        if (auto* f = currentFileDiff()) f->prevDiff();
        else if (auto* w3 = currentThreeWayDiff()) w3->prevDiff();
        else if (auto* hx = qobject_cast<HexDiffWidget*>(m_tabs->currentWidget())) hx->prevDiff();
    });

    auto* actFirst = m_actFirst = new QAction(sliceToolbarIcon(10), "First Difference (Alt+Home)", this);
    actFirst->setShortcut(QKeySequence("Alt+Home"));
    connect(actFirst, &QAction::triggered, this, [this]() {
        if (auto* f = currentFileDiff()) f->firstDiff();
        else if (auto* w3 = currentThreeWayDiff()) w3->firstDiff();
    });

    auto* actCurr = m_actCurr = new QAction(sliceToolbarIcon(11), "Current Difference (Alt+Return)", this);
    actCurr->setShortcut(QKeySequence("Alt+Return"));
    connect(actCurr, &QAction::triggered, this, [this]() {
        if (auto* f = currentFileDiff()) f->currentDiff();
        else if (auto* w3 = currentThreeWayDiff()) w3->currentDiff();
    });

    auto* actLast = m_actLast = new QAction(sliceToolbarIcon(12), "Last Difference (Alt+End)", this);
    actLast->setShortcut(QKeySequence("Alt+End"));
    connect(actLast, &QAction::triggered, this, [this]() {
        if (auto* f = currentFileDiff()) f->lastDiff();
        else if (auto* w3 = currentThreeWayDiff()) w3->lastDiff();
    });

    auto* actCopyR = m_actCopyR = new QAction(sliceToolbarIcon(13), "Copy Right (Alt+Right)", this);
    actCopyR->setShortcut(QKeySequence("Alt+Right"));
    connect(actCopyR, &QAction::triggered, this, [this]() {
        if (auto* f = currentFileDiff()) f->copyRight();
        else if (auto* w3 = currentThreeWayDiff()) w3->useLeftForCurrent();
    });

    auto* actCopyL = m_actCopyL = new QAction(sliceToolbarIcon(14), "Copy Left (Alt+Left)", this);
    actCopyL->setShortcut(QKeySequence("Alt+Left"));
    connect(actCopyL, &QAction::triggered, this, [this]() {
        if (auto* f = currentFileDiff()) f->copyLeft();
        else if (auto* w3 = currentThreeWayDiff()) w3->useRightForCurrent();
    });

    auto* actCopyRNext = m_actCopyRNext = new QAction(sliceToolbarIcon(15), "Copy Right and Advance", this);
    connect(actCopyRNext, &QAction::triggered, this, [this]() {
        if (auto* f = currentFileDiff()) f->copyRightAndNext();
    });

    auto* actCopyLNext = m_actCopyLNext = new QAction(sliceToolbarIcon(16), "Copy Left and Advance", this);
    connect(actCopyLNext, &QAction::triggered, this, [this]() {
        if (auto* f = currentFileDiff()) f->copyLeftAndNext();
    });

    auto* actAllR = m_actAllR = new QAction(sliceToolbarIcon(17), "Copy All to Right", this);
    connect(actAllR, &QAction::triggered, this, [this]() {
        if (auto* f = currentFileDiff()) f->copyAllRight();
    });

    auto* actAllL = m_actAllL = new QAction(sliceToolbarIcon(18), "Copy All to Left", this);
    connect(actAllL, &QAction::triggered, this, [this]() {
        if (auto* f = currentFileDiff()) f->copyAllLeft();
    });

    m_actIgnoreWs = new QAction("Ignore Whitespace", this);
    m_actIgnoreWs->setCheckable(true);
    m_actIgnoreWs->setChecked(m_opts.ignoreWhitespace);
    connect(m_actIgnoreWs, &QAction::toggled, this, &MainWindow::recomputeOptions);

    m_actIgnoreBlank = new QAction("Ignore Blank Lines", this);
    m_actIgnoreBlank->setCheckable(true);
    m_actIgnoreBlank->setChecked(m_opts.ignoreBlankLines);
    connect(m_actIgnoreBlank, &QAction::toggled, this, &MainWindow::recomputeOptions);

    m_actIgnoreCase = new QAction("Ignore Case", this);
    m_actIgnoreCase->setCheckable(true);
    m_actIgnoreCase->setChecked(m_opts.ignoreCase);
    connect(m_actIgnoreCase, &QAction::toggled, this, &MainWindow::recomputeOptions);

    m_actIgnoreNumbers = new QAction("Ignore Numbers", this);
    m_actIgnoreNumbers->setCheckable(true);
    m_actIgnoreNumbers->setChecked(m_opts.ignoreNumbers);
    connect(m_actIgnoreNumbers, &QAction::toggled, this, &MainWindow::recomputeOptions);

    m_actIgnoreComments = new QAction("Ignore Comment Differences", this);
    m_actIgnoreComments->setCheckable(true);
    m_actIgnoreComments->setChecked(m_opts.ignoreComments);
    connect(m_actIgnoreComments, &QAction::toggled, this, &MainWindow::recomputeOptions);

    m_actDetectMoved = new QAction("Detect Moved Blocks", this);
    m_actDetectMoved->setCheckable(true);
    m_actDetectMoved->setChecked(true);
    connect(m_actDetectMoved, &QAction::toggled, this, &MainWindow::recomputeOptions);

    m_actIncludeSubfolders = new QAction("Include Subfolders", this);
    m_actIncludeSubfolders->setCheckable(true);
    m_actIncludeSubfolders->setChecked(m_includeSubfolders);
    connect(m_actIncludeSubfolders, &QAction::toggled, this, [this](bool on) {
        m_includeSubfolders = on;
        if (auto* d = currentDirDiff()) {
            d->compare(d->leftDir(), d->rightDir(), m_includeSubfolders);
        }
    });

    auto* actSettings = new QAction(sliceToolbarIcon(24), "Options / Settings...", this);
    connect(actSettings, &QAction::triggered, this, &MainWindow::showSettingsDialog);

    auto* mOptions = new QMenu("Options", this);
    mOptions->addAction(m_actIgnoreWs);
    mOptions->addAction(m_actIgnoreBlank);
    mOptions->addAction(m_actIgnoreCase);
    mOptions->addAction(m_actIgnoreNumbers);
    mOptions->addAction(m_actIgnoreComments);
    mOptions->addAction(m_actDetectMoved);
    mOptions->addSeparator();
    mOptions->addAction(m_actIncludeSubfolders);
    mOptions->addSeparator();
    mOptions->addAction("All Options / Settings...", this, &MainWindow::showSettingsDialog);
    actSettings->setMenu(mOptions);

    auto* actAbout = new QAction("About LinMerge...", this);
    connect(actAbout, &QAction::triggered, this, &MainWindow::showAboutDialog);

    // Classic WinMerge MenuBar
    auto* mFile = menuBar()->addMenu("&File");
    auto* mNew = new QMenu("New", this);
    mNew->addAction(sliceToolbarIcon(0), "Text", this, [this]() { openComparison("", ""); });
    mNew->addAction("From Clipboard...", this, &MainWindow::showCompareClipboardDialog);
    mNew->addAction("Table (CSV/TSV)...", this, &MainWindow::showNewTable);
    mNew->addAction("Binary (Hex)...", this, &MainWindow::showCompareAsHexDialog);
    mNew->addAction("Image...", this, &MainWindow::showNewImage);
    mNew->addAction("Webpage (URL/HTML)...", this, &MainWindow::showNewWebpage);
    mNew->addAction(loadCleanIcon(":/resources/icons/MergeDir.ico"), "Folder...", this, &MainWindow::showOpenDialog);
    actNew->setMenu(mNew);

    auto* mNewSub = mFile->addMenu("&New");
    for (auto* a : mNew->actions()) mNewSub->addAction(a);

    auto* mNew3 = mFile->addMenu("New (&3 panes)");
    mNew3->addAction("Text (3 panes)", this, [this]() { openThreeWayComparison("", "", ""); });
    mNew3->addAction("Binary / Folder (3 panes)...", this, &MainWindow::showOpenThreeWayDialog);

    mFile->addAction(actOpen);
    mFile->addAction("Open Conflict File...", this, &MainWindow::showOpenConflictDialog);
    mFile->addAction("Open 3-Way...", this, &MainWindow::showOpenThreeWayDialog);
    mFile->addAction("Compare as Hex...", this, &MainWindow::showCompareAsHexDialog);
    mFile->addSeparator();
    mFile->addAction("Open Project (.linmerge / .WinMerge)...", this, &MainWindow::openProjectDialog);
    mFile->addAction("Save Project...", this, &MainWindow::saveProjectDialog);
    m_recentMenu = mFile->addMenu("Recent Comparisons");
    rebuildRecentMenu();
    mFile->addSeparator();
    mFile->addAction(actSave);
    mFile->addAction("Export PDF...", QKeySequence("Ctrl+P"), this, &MainWindow::exportPdfDialog);
    mFile->addSeparator();
    mFile->addAction("E&xit", QKeySequence("Ctrl+Q"), this, &QWidget::close);

    auto* mEdit = menuBar()->addMenu("&Edit");
    mEdit->addAction(actUndo);
    mEdit->addAction(actRedo);
    mEdit->addSeparator();
    mEdit->addAction(actFind);
    mEdit->addAction(actReplace);
    mEdit->addAction(actGoTo);
    auto* mBookmarks = mEdit->addMenu("Bookmarks");
    mBookmarks->addAction(actToggleBm);
    mBookmarks->addAction(actNextBm);
    mBookmarks->addAction(actPrevBm);
    mBookmarks->addSeparator();
    mBookmarks->addAction(actClearBm);
    mEdit->addSeparator();
    mEdit->addAction(m_actIgnoreWs);
    mEdit->addAction(m_actIgnoreBlank);
    mEdit->addAction(m_actIgnoreCase);
    mEdit->addSeparator();
    mEdit->addAction(actSettings);

    auto* mView = menuBar()->addMenu("&View");
    mView->addAction(actRefresh);
    mView->addAction(actViewWs);
    mView->addAction(actWordWrap);
    mView->addAction(actDiffCtx);
    mView->addAction(actSwap);
    mView->addSeparator();
    mView->addAction("Compare Statistics...", this, &MainWindow::showDirStatsDialog);
    auto* mSchemes = mView->addMenu("Color Scheme");
    for (const QString& s : ColorSchemeManager::availableSchemes()) {
        mSchemes->addAction(s, this, [this, s]() {
            applyColorScheme(s);
        });
    }

    auto* mMerge = menuBar()->addMenu("&Merge");
    mMerge->addAction(actFirst);
    mMerge->addAction(actPrev);
    mMerge->addAction(actCurr);
    mMerge->addAction(actNext);
    mMerge->addAction(actLast);
    mMerge->addSeparator();
    mMerge->addAction(actCopyR);
    mMerge->addAction(actCopyL);
    mMerge->addAction(actCopyRNext);
    mMerge->addAction(actCopyLNext);
    mMerge->addSeparator();
    mMerge->addAction(actAllR);
    mMerge->addAction(actAllL);

    auto* mTools = menuBar()->addMenu("&Tools");
    mTools->addAction("Generate Patch...", this, &MainWindow::generatePatchDialog);
    mTools->addAction("Apply Patch...", this, &MainWindow::applyPatchDialog);
    mTools->addAction("Generate Report...", this, &MainWindow::generateReportDialog);
    mTools->addSeparator();
    mTools->addAction("Filters (File / Line / Substitution)...", this, &MainWindow::showFiltersDialog);
    auto* mPrediff = mTools->addMenu("Plugins / Prediffers");
    mPrediff->addAction("Pretty-Print JSON", this, [this]() {
        if (auto* f = currentFileDiff()) f->applyPrediffer(QStringLiteral("PrettyJson"));
    });
    mPrediff->addAction("Pretty-Print XML", this, [this]() {
        if (auto* f = currentFileDiff()) f->applyPrediffer(QStringLiteral("PrettyXml"));
    });
    mPrediff->addAction("Sort Lines (Order-Independent)", this, [this]() {
        if (auto* f = currentFileDiff()) f->applyPrediffer(QStringLiteral("SortLines"));
    });
    mPrediff->addAction("Strip Control Chars", this, [this]() {
        if (auto* f = currentFileDiff()) f->applyPrediffer(QStringLiteral("StripControl"));
    });
    mPrediff->addSeparator();
    mPrediff->addAction("Custom External Command (stdin->stdout)...", this, [this]() {
        auto* f = currentFileDiff();
        if (!f) return;
        bool ok = false;
        const QString cmd = QInputDialog::getText(
            this, "External Prediffer Plugin",
            "Shell filter command (reads stdin, writes stdout, e.g. 'jq -S .' or 'sed s/[0-9]//g'):",
            QLineEdit::Normal, "jq -S .", &ok);
        if (ok && !cmd.trimmed().isEmpty()) f->applyExternalPrediffer(cmd.trimmed());
    });

    auto* mHelp = menuBar()->addMenu("&Help");
    mHelp->addAction(actAbout);

    // Exact WinMerge g_toolbarFileCmp2[] order
    auto* tb = addToolBar("Main Toolbar");
    tb->setMovable(false);
    tb->setToolButtonStyle(Qt::ToolButtonIconOnly);
    tb->setIconSize(QSize(22, 22));

    tb->addAction(actNew);
    if (auto* btnNew = qobject_cast<QToolButton*>(tb->widgetForAction(actNew))) {
        btnNew->setPopupMode(QToolButton::MenuButtonPopup);
    }
    tb->addAction(actOpen);
    tb->addAction(actSave);
    tb->addSeparator();
    tb->addAction(actUndo);
    tb->addAction(actRedo);
    tb->addSeparator();
    tb->addAction(actSelectLineDiff);
    tb->addSeparator();
    tb->addAction(actNext);
    tb->addAction(actPrev);
    tb->addSeparator();
    tb->addAction(actFirst);
    tb->addAction(actCurr);
    tb->addAction(actLast);
    tb->addSeparator();
    tb->addAction(actCopyR);
    tb->addAction(actCopyL);
    tb->addSeparator();
    tb->addAction(actCopyRNext);
    tb->addAction(actCopyLNext);
    tb->addSeparator();
    tb->addAction(actAllR);
    tb->addAction(actAllL);
    tb->addSeparator();
    tb->addAction(actSettings);
    if (auto* btnOpts = qobject_cast<QToolButton*>(tb->widgetForAction(actSettings))) {
        btnOpts->setPopupMode(QToolButton::MenuButtonPopup);
    }
    tb->addSeparator();
    tb->addAction(actRefresh);

    statusBar()->showMessage(QString("Ready — %1 Color Scheme active. Drag & drop files/folders or press Ctrl+O.").arg(m_scheme.name));
    applyThemeStyles();
    updateActionStates();
}

void MainWindow::openComparison(const QString& leftPath, const QString& rightPath) {
    QString effLeft = leftPath;
    QString effRight = rightPath;
    bool isArchiveCmp = false;
    if (DirCompareEngine::isArchiveFile(leftPath)) {
        const QString extL = DirCompareEngine::extractArchiveToTemp(leftPath);
        if (!extL.isEmpty()) { effLeft = extL; isArchiveCmp = true; m_tempArchiveDirs.append(extL); }
    }
    if (DirCompareEngine::isArchiveFile(rightPath)) {
        const QString extR = DirCompareEngine::extractArchiveToTemp(rightPath);
        if (!extR.isEmpty()) { effRight = extR; isArchiveCmp = true; m_tempArchiveDirs.append(extR); }
    }

    QFileInfo lInfo(leftPath), rInfo(rightPath);
    if (!leftPath.isEmpty() && !rightPath.isEmpty()) {
        addToRecentComparisons(leftPath + QStringLiteral("|") + rightPath);
    }
    QFileInfo elInfo(effLeft), erInfo(effRight);
    if (elInfo.isDir() && erInfo.isDir()) {
        auto* dirW = new DirDiffWidget(this);
        connect(dirW, &DirDiffWidget::openFileCompareRequested, this, &MainWindow::openComparison);
        connect(dirW, &DirDiffWidget::statusChanged, this, [this](const QString& s) { statusBar()->showMessage(s); });
        dirW->compare(effLeft, effRight, m_includeSubfolders);
        const QString tabPrefix = isArchiveCmp ? QStringLiteral("[Archive] ") : QString();
        int idx = m_tabs->addTab(dirW, loadCleanIcon(":/resources/icons/MergeDir.ico"),
                                 QString("%1%2 ↔ %3").arg(tabPrefix, lInfo.fileName(), rInfo.fileName()));
        m_tabs->setCurrentIndex(idx);
    } else if (!leftPath.isEmpty() && !rightPath.isEmpty() &&
               TableDiffWidget::isTableFile(leftPath) && TableDiffWidget::isTableFile(rightPath)) {
        auto* tblW = new TableDiffWidget(this);
        tblW->setColorScheme(m_scheme);
        connect(tblW, &TableDiffWidget::statusChanged, this, [this](const QString& s) { statusBar()->showMessage(s); });
        tblW->loadFiles(leftPath, rightPath);
        int idx = m_tabs->addTab(tblW, loadCleanIcon(":/resources/icons/MergeDoc.ico"),
                                 QString("[Table] %1 ↔ %2").arg(lInfo.fileName(), rInfo.fileName()));
        m_tabs->setCurrentIndex(idx);
    } else if (!leftPath.isEmpty() && !rightPath.isEmpty() &&
               ImageDiffWidget::isImageFile(leftPath) && ImageDiffWidget::isImageFile(rightPath)) {
        auto* imgW = new ImageDiffWidget(this);
        connect(imgW, &ImageDiffWidget::statusChanged, this, [this](const QString& s) { statusBar()->showMessage(s); });
        imgW->loadImages(leftPath, rightPath);
        int idx = m_tabs->addTab(imgW, loadCleanIcon(":/resources/icons/MergeDoc.ico"),
                                 QString("%1 ↔ %2").arg(lInfo.fileName(), rInfo.fileName()));
        m_tabs->setCurrentIndex(idx);
    } else if ((!leftPath.isEmpty() && HexDiffWidget::isBinaryFile(leftPath)) ||
               (!rightPath.isEmpty() && HexDiffWidget::isBinaryFile(rightPath))) {
        auto* hexW = new HexDiffWidget(this);
        hexW->setColorScheme(m_scheme);
        connect(hexW, &HexDiffWidget::statusChanged, this, [this](const QString& s) { statusBar()->showMessage(s); });
        hexW->loadFiles(leftPath, rightPath);
        int idx = m_tabs->addTab(hexW, loadCleanIcon(":/resources/icons/MergeDoc.ico"),
                                 QString("[Hex] %1 ↔ %2").arg(lInfo.fileName(), rInfo.fileName()));
        m_tabs->setCurrentIndex(idx);
    } else {
        auto* fileW = new FileDiffWidget(this);
        fileW->setColorScheme(m_scheme);
        connect(fileW, &FileDiffWidget::statusChanged, this, [this](const QString& s) { statusBar()->showMessage(s); });
        connect(fileW, &FileDiffWidget::uiStateChanged, this, &MainWindow::updateActionStates);
        fileW->loadFiles(leftPath, rightPath, m_opts);
        const QString lName = leftPath.isEmpty() ? QStringLiteral("(empty)") : lInfo.fileName();
        const QString rName = rightPath.isEmpty() ? QStringLiteral("(empty)") : rInfo.fileName();
        int idx = m_tabs->addTab(fileW, loadCleanIcon(":/resources/icons/MergeDoc.ico"),
                                 QString("%1 ↔ %2").arg(lName, rName));
        m_tabs->setCurrentIndex(idx);
    }
}

void MainWindow::openThreeWayComparison(const QString& leftPath, const QString& middlePath, const QString& rightPath) {
    QFileInfo lInfo(leftPath), mInfo(middlePath), rInfo(rightPath);
    if (lInfo.isDir() && mInfo.isDir() && rInfo.isDir()) {
        auto* dir3 = new ThreeWayDirDiffWidget(this);
        connect(dir3, &ThreeWayDirDiffWidget::openThreeWayFileRequested, this, &MainWindow::openThreeWayComparison);
        connect(dir3, &ThreeWayDirDiffWidget::statusChanged, this, [this](const QString& s) { statusBar()->showMessage(s); });
        dir3->compare(leftPath, middlePath, rightPath);
        int idx = m_tabs->addTab(dir3, loadCleanIcon(":/resources/icons/MergeDir.ico"),
                                 QString("[3-Way] %1 | %2 | %3").arg(lInfo.fileName(), mInfo.fileName(), rInfo.fileName()));
        m_tabs->setCurrentIndex(idx);
        return;
    }
    if ((!leftPath.isEmpty() && HexDiffWidget::isBinaryFile(leftPath)) ||
        (!middlePath.isEmpty() && HexDiffWidget::isBinaryFile(middlePath)) ||
        (!rightPath.isEmpty() && HexDiffWidget::isBinaryFile(rightPath))) {
        auto* hexW = new HexDiffWidget(this);
        hexW->setColorScheme(m_scheme);
        connect(hexW, &HexDiffWidget::statusChanged, this, [this](const QString& s) { statusBar()->showMessage(s); });
        hexW->loadThreeFiles(leftPath, middlePath, rightPath);
        int idx = m_tabs->addTab(hexW, loadCleanIcon(":/resources/icons/MergeDoc.ico"),
                                 QString("[3-Way Hex] %1 | %2 | %3").arg(lInfo.fileName(), mInfo.fileName(), rInfo.fileName()));
        m_tabs->setCurrentIndex(idx);
        return;
    }
    auto* w3 = new ThreeWayDiffWidget(this);
    w3->setColorScheme(m_scheme);
    connect(w3, &ThreeWayDiffWidget::statusChanged, this, [this](const QString& s) { statusBar()->showMessage(s); });
    connect(w3, &ThreeWayDiffWidget::uiStateChanged, this, &MainWindow::updateActionStates);
    w3->loadFiles(leftPath, middlePath, rightPath, m_opts);
    int idx = m_tabs->addTab(w3, loadCleanIcon(":/resources/icons/MergeDoc.ico"),
                             QString("[3-Way] %1 | %2 | %3").arg(lInfo.fileName(), mInfo.fileName(), rInfo.fileName()));
    m_tabs->setCurrentIndex(idx);
}

void MainWindow::showOpenThreeWayDialog() {
    QDialog dlg(this);
    dlg.setWindowTitle("Open 3-Way File/Folder Comparison — LinMerge");
    dlg.resize(580, 210);
    auto* layout = new QVBoxLayout(&dlg);
    auto makeRow = [&](const QString& label, QLineEdit*& edit) {
        auto* row = new QHBoxLayout();
        row->addWidget(new QLabel(label));
        edit = new QLineEdit();
        auto* btnFile = new QPushButton("File...");
        auto* btnDir = new QPushButton("Folder...");
        connect(btnFile, &QPushButton::clicked, &dlg, [&, edit]() {
            QString p = QFileDialog::getOpenFileName(&dlg, "Select File");
            if (!p.isEmpty()) edit->setText(p);
        });
        connect(btnDir, &QPushButton::clicked, &dlg, [&, edit]() {
            QString p = QFileDialog::getExistingDirectory(&dlg, "Select Folder");
            if (!p.isEmpty()) edit->setText(p);
        });
        row->addWidget(edit, 1);
        row->addWidget(btnFile);
        row->addWidget(btnDir);
        layout->addLayout(row);
    };
    QLineEdit *eL = nullptr, *eM = nullptr, *eR = nullptr;
    makeRow("Left:  ", eL);
    makeRow("Middle:", eM);
    makeRow("Right: ", eR);
    auto* btnGo = new QPushButton("Compare 3-Way");
    connect(btnGo, &QPushButton::clicked, &dlg, &QDialog::accept);
    layout->addWidget(btnGo);
    if (dlg.exec() == QDialog::Accepted && !eL->text().isEmpty() && !eM->text().isEmpty() && !eR->text().isEmpty()) {
        openThreeWayComparison(eL->text(), eM->text(), eR->text());
    }
}

void MainWindow::openHexComparison(const QString& leftPath, const QString& rightPath) {
    auto* hexW = new HexDiffWidget(this);
    hexW->setColorScheme(m_scheme);
    connect(hexW, &HexDiffWidget::statusChanged, this, [this](const QString& s) { statusBar()->showMessage(s); });
    hexW->loadFiles(leftPath, rightPath);
    int idx = m_tabs->addTab(hexW, loadCleanIcon(":/resources/icons/MergeDoc.ico"),
                             QString("[Hex] %1 ↔ %2").arg(QFileInfo(leftPath).fileName(), QFileInfo(rightPath).fileName()));
    m_tabs->setCurrentIndex(idx);
}

void MainWindow::enableEscToClose() {
    auto* sc = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    connect(sc, &QShortcut::activated, this, &QWidget::close);
}

void MainWindow::setRecursive(bool recursive) {
    m_includeSubfolders = recursive;
    if (m_actIncludeSubfolders) m_actIncludeSubfolders->setChecked(recursive);
}

void MainWindow::showCompareAsHexDialog() {
    QString l = QFileDialog::getOpenFileName(this, "Select Left File for Hex Compare");
    if (l.isEmpty()) return;
    QString r = QFileDialog::getOpenFileName(this, "Select Right File for Hex Compare");
    if (r.isEmpty()) return;
    openHexComparison(l, r);
}

void MainWindow::showCompareClipboardDialog() {
    QDialog dlg(this);
    dlg.setWindowTitle("Compare Clipboard / Quick Paste");
    dlg.resize(680, 440);
    auto* layout = new QVBoxLayout(&dlg);
    auto* split = new QHBoxLayout();

    auto* leftCol = new QVBoxLayout();
    leftCol->addWidget(new QLabel("<b>Left Text</b> (pre-filled from clipboard):"));
    auto* edL = new QPlainTextEdit(QApplication::clipboard()->text(), &dlg);
    leftCol->addWidget(edL);

    auto* rightCol = new QVBoxLayout();
    rightCol->addWidget(new QLabel("<b>Right Text</b> (paste second snippet):"));
    auto* edR = new QPlainTextEdit(&dlg);
    rightCol->addWidget(edR);

    split->addLayout(leftCol);
    split->addLayout(rightCol);
    layout->addLayout(split, 1);

    auto* btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    connect(btns, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    layout->addWidget(btns);

    if (dlg.exec() == QDialog::Accepted) {
        const QString lp = QDir::tempPath() + QStringLiteral("/linmerge_clip_left.txt");
        const QString rp = QDir::tempPath() + QStringLiteral("/linmerge_clip_right.txt");
        QFile fL(lp), fR(rp);
        if (fL.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) fL.write(edL->toPlainText().toUtf8());
        if (fR.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) fR.write(edR->toPlainText().toUtf8());
        fL.close();
        fR.close();
        openComparison(lp, rp);
    }
}

void MainWindow::showNewTable() {
    QString l = QFileDialog::getOpenFileName(this, "Select Left CSV/TSV Table", {}, "Tables (*.csv *.tsv);;All (*)");
    QString r = l.isEmpty() ? QString() : QFileDialog::getOpenFileName(this, "Select Right CSV/TSV Table", {}, "Tables (*.csv *.tsv);;All (*)");
    auto* tblW = new TableDiffWidget(this);
    tblW->setColorScheme(m_scheme);
    connect(tblW, &TableDiffWidget::statusChanged, this, [this](const QString& s) { statusBar()->showMessage(s); });
    tblW->loadFiles(l, r);
    int idx = m_tabs->addTab(tblW, loadCleanIcon(":/resources/icons/MergeDoc.ico"),
                             l.isEmpty() ? QStringLiteral("[Table] New") : QString("[Table] %1 ↔ %2").arg(QFileInfo(l).fileName(), QFileInfo(r).fileName()));
    m_tabs->setCurrentIndex(idx);
}

void MainWindow::showNewImage() {
    QString l = QFileDialog::getOpenFileName(this, "Select Left Image", {}, "Images (*.png *.jpg *.jpeg *.bmp *.webp *.gif);;All (*)");
    if (l.isEmpty()) return;
    QString r = QFileDialog::getOpenFileName(this, "Select Right Image", {}, "Images (*.png *.jpg *.jpeg *.bmp *.webp *.gif);;All (*)");
    if (r.isEmpty()) return;
    openComparison(l, r);
}

void MainWindow::showNewWebpage() {
    bool ok1 = false, ok2 = false;
    QString u1 = QInputDialog::getText(this, "Webpage Compare", "Left URL or local HTML path:", QLineEdit::Normal, "https://", &ok1);
    if (!ok1 || u1.isEmpty()) return;
    QString u2 = QInputDialog::getText(this, "Webpage Compare", "Right URL or local HTML path:", QLineEdit::Normal, "https://", &ok2);
    if (!ok2 || u2.isEmpty()) return;

    auto fetchIfUrl = [this](const QString& src, const QString& tag) -> QString {
        if (!src.startsWith(QStringLiteral("http://"), Qt::CaseInsensitive) &&
            !src.startsWith(QStringLiteral("https://"), Qt::CaseInsensitive)) {
            return src;
        }
        const QString out = QDir::tempPath() + QStringLiteral("/linmerge_web_%1.html").arg(tag);
        QProcess proc;
        proc.start(QStringLiteral("curl"), {QStringLiteral("-fsSL"), QStringLiteral("-m"), QStringLiteral("15"), QStringLiteral("-o"), out, src});
        proc.waitForFinished(18000);
        if (proc.exitCode() == 0 && QFile::exists(out)) return out;
        statusBar()->showMessage(QString("Failed to fetch URL: %1").arg(src), 4000);
        return {};
    };

    const QString l = fetchIfUrl(u1, QStringLiteral("left"));
    const QString r = fetchIfUrl(u2, QStringLiteral("right"));
    if (!l.isEmpty() && !r.isEmpty()) openComparison(l, r);
}

void MainWindow::showOpenConflictDialog() {
    QString p = QFileDialog::getOpenFileName(this, "Open Git Conflict File");
    if (p.isEmpty()) return;
    QFile f(p);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return;

    QStringList leftLines, rightLines;
    int state = 0;  // 0: common, 1: left (<<<<<<<), 2: right (=======)
    QTextStream in(&f);
    while (!in.atEnd()) {
        const QString line = in.readLine();
        if (line.startsWith("<<<<<<<")) { state = 1; continue; }
        if (line.startsWith("|||||||")) { state = 3; continue; }
        if (line.startsWith("=======")) { state = 2; continue; }
        if (line.startsWith(">>>>>>>")) { state = 0; continue; }
        if (state == 0) {
            leftLines.append(line);
            rightLines.append(line);
        } else if (state == 1) {
            leftLines.append(line);
        } else if (state == 2) {
            rightLines.append(line);
        }
    }

    auto writeTmp = [](const QString& tag, const QStringList& lines) {
        auto* tf = new QTemporaryFile(QDir::tempPath() + "/linmerge_" + tag + "_XXXXXX.txt");
        tf->setAutoRemove(false);
        if (tf->open()) {
            QTextStream out(tf);
            out << lines.join('\n');
            tf->close();
        }
        QString name = tf->fileName();
        delete tf;
        return name;
    };
    openComparison(writeTmp("ours", leftLines), writeTmp("theirs", rightLines));
}

void MainWindow::showOpenDialog() {
    QDialog dlg(this);
    dlg.setWindowTitle("Select Files or Folders to Compare — LinMerge");
    dlg.resize(600, 210);
    auto* layout = new QVBoxLayout(&dlg);

    auto makeRow = [&](const QString& label, const QString& placeholder, QLineEdit*& edit) {
        auto* row = new QHBoxLayout();
        auto* lbl = new QLabel(label);
        lbl->setMinimumWidth(110);
        row->addWidget(lbl);
        edit = new QLineEdit();
        edit->setPlaceholderText(placeholder);
        auto* btnFile = new QPushButton("File...");
        auto* btnDir = new QPushButton("Folder...");
        connect(btnFile, &QPushButton::clicked, &dlg, [&, edit]() {
            QString p = QFileDialog::getOpenFileName(&dlg, "Select File");
            if (!p.isEmpty()) edit->setText(p);
        });
        connect(btnDir, &QPushButton::clicked, &dlg, [&, edit]() {
            QString p = QFileDialog::getExistingDirectory(&dlg, "Select Folder");
            if (!p.isEmpty()) edit->setText(p);
        });
        row->addWidget(edit, 1);
        row->addWidget(btnFile);
        row->addWidget(btnDir);
        layout->addLayout(row);
    };

    QLineEdit* editFirst = nullptr;
    QLineEdit* editSecond = nullptr;
    QLineEdit* editThird = nullptr;
    makeRow("1st (Left):", "File or folder...", editFirst);
    makeRow("2nd (Right/Mid):", "File or folder...", editSecond);
    makeRow("3rd (Optional):", "Leave empty for 2-Way, or select 3rd for 3-Way...", editThird);
    if (!m_pendingDropPath.isEmpty()) {
        editFirst->setText(m_pendingDropPath);
    }

    auto* btnGo = new QPushButton("Compare");
    connect(btnGo, &QPushButton::clicked, &dlg, &QDialog::accept);
    layout->addWidget(btnGo);

    if (dlg.exec() == QDialog::Accepted) {
        const QString p1 = editFirst->text().trimmed();
        const QString p2 = editSecond->text().trimmed();
        const QString p3 = editThird->text().trimmed();
        if (!p1.isEmpty() && !p2.isEmpty() && !p3.isEmpty()) {
            m_pendingDropPath.clear();
            openThreeWayComparison(p1, p2, p3);
        } else if (!p1.isEmpty() && !p2.isEmpty()) {
            m_pendingDropPath.clear();
            openComparison(p1, p2);
        }
    }
}

void MainWindow::dragEnterEvent(QDragEnterEvent* event) {
    if (event->mimeData() && event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
    }
}

void MainWindow::dropEvent(QDropEvent* event) {
    if (!event->mimeData() || !event->mimeData()->hasUrls()) return;
    QStringList paths;
    for (const QUrl& url : event->mimeData()->urls()) {
        if (url.isLocalFile()) {
            paths.append(url.toLocalFile());
        }
    }
    if (paths.isEmpty()) return;

    if (paths.size() >= 3) {
        m_pendingDropPath.clear();
        openThreeWayComparison(paths[0], paths[1], paths[2]);
    } else if (paths.size() == 2) {
        m_pendingDropPath.clear();
        openComparison(paths[0], paths[1]);
    } else {
        if (m_pendingDropPath.isEmpty()) {
            m_pendingDropPath = paths[0];
            statusBar()->showMessage(
                QString("Left queued: %1 — Drop a second file or folder to compare (or Ctrl+O).").arg(m_pendingDropPath)
            );
        } else {
            const QString left = m_pendingDropPath;
            m_pendingDropPath.clear();
            openComparison(left, paths[0]);
        }
    }
    event->acceptProposedAction();
}

void MainWindow::showFindDialog() {
    auto* f = currentFileDiff();
    if (!f) return;
    bool ok = false;
    QString q = QInputDialog::getText(this, "Find in Diff", "Search text:", QLineEdit::Normal, "", &ok);
    if (ok && !q.isEmpty()) {
        f->findText(q);
    }
}

void MainWindow::showReplaceDialog() {
    auto* f = currentFileDiff();
    if (!f) return;
    QDialog dlg(this);
    dlg.setWindowTitle("Replace — LinMerge");
    auto* layout = new QVBoxLayout(&dlg);
    auto* edFind = new QLineEdit(&dlg);
    edFind->setPlaceholderText("Find...");
    auto* edRepl = new QLineEdit(&dlg);
    edRepl->setPlaceholderText("Replace with...");
    auto* chkAll = new QCheckBox("Replace All", &dlg);
    chkAll->setChecked(true);
    auto* btn = new QPushButton("Replace", &dlg);
    connect(btn, &QPushButton::clicked, &dlg, &QDialog::accept);
    layout->addWidget(edFind);
    layout->addWidget(edRepl);
    layout->addWidget(chkAll);
    layout->addWidget(btn);
    if (dlg.exec() == QDialog::Accepted && !edFind->text().isEmpty()) {
        int n = f->replaceText(edFind->text(), edRepl->text(), chkAll->isChecked());
        statusBar()->showMessage(QString("Replaced %1 occurrence(s).").arg(n), 3000);
    }
}

void MainWindow::showGoToLineDialog() {
    auto* f = currentFileDiff();
    if (!f) return;
    bool ok = false;
    int line = QInputDialog::getInt(this, "Go to Line", "Line number:", 1, 1, 10000000, 1, &ok);
    if (ok) f->goToLine(line);
}

void MainWindow::generatePatchDialog() {
    auto* f = currentFileDiff();
    if (!f) return;
    const QString fp = QFileDialog::getSaveFileName(this, "Generate Unified Patch", "changes.patch", "Patch (*.patch *.diff)");
    if (fp.isEmpty()) return;
    QFile out(fp);
    if (out.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
        out.write(f->generateUnifiedPatch().toUtf8());
        statusBar()->showMessage(QString("Patch saved to %1").arg(fp), 3000);
    }
}

void MainWindow::applyPatchDialog() {
    const QString targetFile = QFileDialog::getOpenFileName(this, "Select Target File to Patch", QDir::homePath());
    if (targetFile.isEmpty()) return;
    const QString patchFile = QFileDialog::getOpenFileName(this, "Select Patch / Diff File", QFileInfo(targetFile).absolutePath(), "Patch (*.patch *.diff);;All (*)");
    if (patchFile.isEmpty()) return;

    const QString patchedOut = QDir::tempPath() + QStringLiteral("/linmerge_patched_") + QFileInfo(targetFile).fileName();
    QFile::remove(patchedOut);
    QProcess proc;
    proc.start(QStringLiteral("patch"), {QStringLiteral("-o"), patchedOut, targetFile, patchFile});
    proc.waitForFinished(15000);
    if (proc.exitCode() == 0 && QFile::exists(patchedOut)) {
        openComparison(targetFile, patchedOut);
        statusBar()->showMessage(QString("Patch preview opened: %1").arg(patchedOut), 4000);
    } else {
        QMessageBox::warning(this, "Apply Patch Failed",
                             QString::fromUtf8(proc.readAllStandardError() + proc.readAllStandardOutput()));
    }
}

void MainWindow::generateReportDialog() {
    if (auto* d = currentDirDiff()) {
        const QString fp = QFileDialog::getSaveFileName(
            this, "Generate Comparison Report", "compare_report.html",
            "HTML Report (*.html);;XML Report (*.xml);;CSV Report (*.csv)");
        if (fp.isEmpty()) return;
        QFile out(fp);
        if (out.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
            const QString low = fp.toLower();
            QString body;
            if (low.endsWith(QStringLiteral(".xml"))) body = d->generateXmlReport();
            else if (low.endsWith(QStringLiteral(".csv"))) body = d->generateCsvReport();
            else body = d->generateHtmlReport();
            out.write(body.toUtf8());
            statusBar()->showMessage(QString("Report saved to %1").arg(fp), 3000);
        }
        return;
    }
    if (auto* f = currentFileDiff()) {
        const QString fp = QFileDialog::getSaveFileName(
            this, "Generate File Diff Report", "file_diff_report.html", "HTML Report (*.html)");
        if (fp.isEmpty()) return;
        QFile out(fp);
        if (out.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
            const QString html = QStringLiteral("<!DOCTYPE html><html><head><meta charset='utf-8'><title>LinMerge File Diff</title>"
                                                "<style>body{background:#16181d;color:#e6edf3;font-family:monospace;padding:20px;}"
                                                "pre{background:#1e2128;padding:14px;border-radius:6px;overflow-x:auto;}</style></head><body>"
                                                "<h2>LinMerge File Comparison Report</h2><pre>") +
                                 f->generateUnifiedPatch().toHtmlEscaped() +
                                 QStringLiteral("</pre></body></html>\n");
            out.write(html.toUtf8());
            statusBar()->showMessage(QString("File report saved to %1").arg(fp), 3000);
        }
    }
}

void MainWindow::showDirStatsDialog() {
    if (auto* d = currentDirDiff()) {
        QMessageBox::information(this, "Compare Statistics", d->statisticsSummary());
        return;
    }
    if (auto* f = currentFileDiff()) {
        const auto& res = f->diffResult();
        const QString msg = QString("File Comparison Statistics:\n\n"
                                    "Left File: %1\nRight File: %2\n\n"
                                    "Difference Hunks: %3\n"
                                    "Modified Rows: %4\n"
                                    "Inserted Lines: %5\n"
                                    "Deleted Lines: %6\n"
                                    "Total Aligned Rows: %7")
                                .arg(f->leftPath().isEmpty() ? "<Untitled>" : f->leftPath(),
                                     f->rightPath().isEmpty() ? "<Untitled>" : f->rightPath())
                                .arg(res.diffCount)
                                .arg(res.modifiedCount)
                                .arg(res.insertedCount)
                                .arg(res.deletedCount)
                                .arg(res.rows.size());
        QMessageBox::information(this, "Compare Statistics", msg);
    }
}

void MainWindow::exportPdfDialog() {
    QString html;
    if (auto* d = currentDirDiff()) {
        html = d->generateHtmlReport();
    } else if (auto* f = currentFileDiff()) {
        html = QStringLiteral("<html><body style='font-family:monospace;font-size:9pt;'>"
                              "<h3>LinMerge Diff Export</h3><pre>") +
               f->generateUnifiedPatch().toHtmlEscaped() +
               QStringLiteral("</pre></body></html>");
    } else {
        return;
    }
    const QString fp = QFileDialog::getSaveFileName(this, "Export Comparison to PDF", "linmerge_diff.pdf", "PDF (*.pdf)");
    if (fp.isEmpty()) return;

    QPdfWriter writer(fp);
    writer.setPageSize(QPageSize(QPageSize::Letter));
    QTextDocument doc;
    doc.setHtml(html);
    doc.print(&writer);
    statusBar()->showMessage(QString("PDF exported to %1").arg(fp), 3000);
}

void MainWindow::showFiltersDialog() {
    QDialog dlg(this);
    dlg.setWindowTitle("Filters — File, Line & Substitution (WinMerge Parity)");
    dlg.resize(540, 420);
    auto* layout = new QVBoxLayout(&dlg);

    layout->addWidget(new QLabel("<b>File Filter Mask</b> (semicolon-separated globs, prefix ! to exclude, e.g. *.cpp;*.h;!*.o):"));
    auto* edFile = new QLineEdit(m_opts.fileFilterPattern, &dlg);
    layout->addWidget(edFile);

    layout->addWidget(new QLabel("<b>Line Filters (Regex)</b> — one regex per line; matching lines are ignored during diff:"));
    auto* edLine = new QPlainTextEdit(m_opts.lineFilterRegexes.join('\n'), &dlg);
    edLine->setMaximumHeight(110);
    layout->addWidget(edLine);

    layout->addWidget(new QLabel("<b>Substitution Filters</b> — one per line as <code>pattern=>replacement</code>:"));
    QStringList subLines;
    for (const auto& p : m_opts.substitutionFilters) subLines << (p.first + QStringLiteral("=>") + p.second);
    auto* edSub = new QPlainTextEdit(subLines.join('\n'), &dlg);
    edSub->setMaximumHeight(110);
    layout->addWidget(edSub);

    auto* btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    connect(btns, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    layout->addWidget(btns);

    if (dlg.exec() == QDialog::Accepted) {
        m_opts.fileFilterPattern = edFile->text().trimmed();
        m_opts.lineFilterRegexes.clear();
        for (const QString& l : edLine->toPlainText().split('\n')) {
            if (!l.trimmed().isEmpty()) m_opts.lineFilterRegexes << l.trimmed();
        }
        m_opts.substitutionFilters.clear();
        for (const QString& s : edSub->toPlainText().split('\n')) {
            const int sep = s.indexOf(QStringLiteral("=>"));
            if (sep > 0) m_opts.substitutionFilters.append({s.left(sep), s.mid(sep + 2)});
        }
        recomputeOptions();
        statusBar()->showMessage("Filters updated and re-applied", 3000);
    }
}

void MainWindow::showSettingsDialog() {
    QDialog dlg(this);
    dlg.setWindowTitle("Settings — LinMerge");
    dlg.resize(380, 220);
    auto* layout = new QVBoxLayout(&dlg);

    auto* rowScheme = new QHBoxLayout();
    rowScheme->addWidget(new QLabel("Startup Color Scheme:"));
    auto* combo = new QComboBox(&dlg);
    combo->addItems(ColorSchemeManager::availableSchemes());
    combo->setCurrentText(m_scheme.name);
    rowScheme->addWidget(combo, 1);
    layout->addLayout(rowScheme);

    auto* chkWs = new QCheckBox("Ignore Whitespace by default", &dlg);
    chkWs->setChecked(m_opts.ignoreWhitespace);
    auto* chkBlank = new QCheckBox("Ignore Blank Lines by default", &dlg);
    chkBlank->setChecked(m_opts.ignoreBlankLines);
    auto* chkCase = new QCheckBox("Ignore Case by default", &dlg);
    chkCase->setChecked(m_opts.ignoreCase);
    auto* chkBak = new QCheckBox("Create backup (.bak) before saving", &dlg);
    chkBak->setChecked(QSettings("LinMerge", "LinMerge").value("createBackups", true).toBool());
    layout->addWidget(chkWs);
    layout->addWidget(chkBlank);
    layout->addWidget(chkCase);
    layout->addWidget(chkBak);

    auto* btnSave = new QPushButton("Save Settings", &dlg);
    connect(btnSave, &QPushButton::clicked, &dlg, &QDialog::accept);
    layout->addWidget(btnSave);

    if (dlg.exec() == QDialog::Accepted) {
        QSettings settings("LinMerge", "LinMerge");
        settings.setValue("colorScheme", combo->currentText());
        settings.setValue("ignoreWhitespace", chkWs->isChecked());
        settings.setValue("ignoreBlankLines", chkBlank->isChecked());
        settings.setValue("ignoreCase", chkCase->isChecked());
        settings.setValue("createBackups", chkBak->isChecked());

        m_actIgnoreWs->setChecked(chkWs->isChecked());
        m_actIgnoreBlank->setChecked(chkBlank->isChecked());
        m_actIgnoreCase->setChecked(chkCase->isChecked());
        applyColorScheme(combo->currentText());
    }
}

void MainWindow::openProjectDialog() {
    const QString fp = QFileDialog::getOpenFileName(
        this, "Open Project", QDir::homePath(), "LinMerge / WinMerge Project (*.linmerge *.WinMerge *.json)");
    if (fp.isEmpty()) return;
    QFile f(fp);
    if (!f.open(QIODevice::ReadOnly)) return;
    const QByteArray raw = f.readAll();

    QString left, mid, right, fileFilter;
    if (fp.endsWith(QStringLiteral(".WinMerge"), Qt::CaseInsensitive) || raw.trimmed().startsWith('<')) {
        QXmlStreamReader xr(raw);
        while (!xr.atEnd()) {
            xr.readNext();
            if (xr.isStartElement()) {
                const QString tag = xr.name().toString();
                if (tag == QStringLiteral("left")) left = xr.readElementText();
                else if (tag == QStringLiteral("middle")) mid = xr.readElementText();
                else if (tag == QStringLiteral("right")) right = xr.readElementText();
                else if (tag == QStringLiteral("filter")) fileFilter = xr.readElementText();
            }
        }
    } else {
        const QJsonObject obj = QJsonDocument::fromJson(raw).object();
        left = obj.value(QStringLiteral("left")).toString();
        mid = obj.value(QStringLiteral("middle")).toString();
        right = obj.value(QStringLiteral("right")).toString();
        fileFilter = obj.value(QStringLiteral("fileFilter")).toString();
        if (obj.contains(QStringLiteral("ignoreWhitespace"))) m_actIgnoreWs->setChecked(obj.value(QStringLiteral("ignoreWhitespace")).toBool());
        if (obj.contains(QStringLiteral("ignoreBlankLines"))) m_actIgnoreBlank->setChecked(obj.value(QStringLiteral("ignoreBlankLines")).toBool());
        if (obj.contains(QStringLiteral("ignoreCase"))) m_actIgnoreCase->setChecked(obj.value(QStringLiteral("ignoreCase")).toBool());
    }
    m_opts.fileFilterPattern = fileFilter;
    if (!left.isEmpty() && !mid.isEmpty() && !right.isEmpty()) {
        openThreeWayComparison(left, mid, right);
    } else if (!left.isEmpty() && !right.isEmpty()) {
        openComparison(left, right);
    }
    recomputeOptions();
    statusBar()->showMessage(QString("Project loaded: %1").arg(fp), 3000);
}

void MainWindow::saveProjectDialog() {
    QString left, mid, right;
    if (auto* f = currentFileDiff()) { left = f->leftPath(); right = f->rightPath(); }
    else if (auto* d = currentDirDiff()) { left = d->leftDir(); right = d->rightDir(); }
    else if (auto* w3 = currentThreeWayDiff()) { left = w3->leftPath(); mid = w3->middlePath(); right = w3->rightPath(); }
    else return;

    const QString fp = QFileDialog::getSaveFileName(this, "Save Project", "comparison.linmerge", "LinMerge Project (*.linmerge)");
    if (fp.isEmpty()) return;

    QJsonObject obj;
    obj[QStringLiteral("left")] = left;
    obj[QStringLiteral("middle")] = mid;
    obj[QStringLiteral("right")] = right;
    obj[QStringLiteral("fileFilter")] = m_opts.fileFilterPattern;
    obj[QStringLiteral("ignoreWhitespace")] = m_opts.ignoreWhitespace;
    obj[QStringLiteral("ignoreBlankLines")] = m_opts.ignoreBlankLines;
    obj[QStringLiteral("ignoreCase")] = m_opts.ignoreCase;

    QFile out(fp);
    if (out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        out.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
        statusBar()->showMessage(QString("Project saved: %1").arg(fp), 3000);
    }
}

void MainWindow::addToRecentComparisons(const QString& pathsJoined) {
    QSettings settings("LinMerge", "LinMerge");
    QStringList list = settings.value("recentComparisons").toStringList();
    list.removeAll(pathsJoined);
    list.prepend(pathsJoined);
    while (list.size() > 10) list.removeLast();
    settings.setValue("recentComparisons", list);
    rebuildRecentMenu();
}

void MainWindow::rebuildRecentMenu() {
    if (!m_recentMenu) return;
    m_recentMenu->clear();
    const QStringList list = QSettings("LinMerge", "LinMerge").value("recentComparisons").toStringList();
    if (list.isEmpty()) {
        auto* emptyAct = m_recentMenu->addAction("(No recent comparisons)");
        emptyAct->setEnabled(false);
        return;
    }
    for (const QString& entry : list) {
        const QStringList parts = entry.split('|');
        if (parts.size() < 2) continue;
        const QString label = QString("%1 ↔ %2").arg(QFileInfo(parts[0]).fileName(), QFileInfo(parts[1]).fileName());
        m_recentMenu->addAction(label, this, [this, parts]() {
            if (parts.size() == 3) openThreeWayComparison(parts[0], parts[1], parts[2]);
            else openComparison(parts[0], parts[1]);
        });
    }
    m_recentMenu->addSeparator();
    m_recentMenu->addAction("Clear Recent", this, [this]() {
        QSettings("LinMerge", "LinMerge").remove("recentComparisons");
        rebuildRecentMenu();
    });
}

void MainWindow::showAboutDialog() {
    QDialog dlg(this);
    dlg.setWindowTitle("About LinMerge");
    dlg.setFixedSize(540, 410);
    auto* layout = new QVBoxLayout(&dlg);
    layout->setContentsMargins(10, 10, 10, 10);
    layout->setSpacing(8);

    // Classic WinMerge-inspired About banner: white top header + warm amber body + GNU ASCII + doc icon + author
    QPixmap banner(1040, 560);
    banner.fill(Qt::white);
    {
        QPainter p(&banner);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setRenderHint(QPainter::TextAntialiasing, true);

        QLinearGradient gold(0, 120, 1040, 480);
        gold.setColorAt(0.0, QColor("#fce8b2"));
        gold.setColorAt(0.55, QColor("#f7c252"));
        gold.setColorAt(1.0, QColor("#f5a623"));

        QPainterPath band;
        band.moveTo(0, 126);
        band.lineTo(620, 126);
        band.lineTo(664, 96);
        band.lineTo(1040, 96);
        band.lineTo(1040, 456);
        band.lineTo(656, 456);
        band.lineTo(612, 488);
        band.lineTo(0, 488);
        band.closeSubpath();
        p.fillPath(band, gold);

        p.setPen(QPen(QColor(210, 145, 30, 55), 14));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QPointF(320, 305), 145, 145);
        p.drawEllipse(QPointF(320, 305), 60, 60);

        p.setFont(QFont("Ubuntu", 52, QFont::Bold));
        p.setPen(QColor("#111111"));
        p.drawText(34, 88, "Lin");
        p.setPen(QColor("#b83b00"));
        p.drawText(152, 88, "Merge");

        // Crisp left-aligned GNU ASCII art inside the amber banner (preserves exact spacing)
        const QStringList gnuLines = {
            "  ,           ,",
            " /             \\",
            "((__-^^-,-^^-__))",
            " `-_---' `---_-'",
            "  `--|o` 'o|--'",
            "     \\  `  /",
            "      ): :(",
            "      :o_o:",
            "       \"-\""
        };
        p.setFont(QFont("Ubuntu Mono", 18, QFont::Bold));
        p.setPen(QColor("#4a3b20"));
        int gy = 195;
        for (const QString& gl : gnuLines) {
            p.drawText(76, gy, gl);
            gy += 26;
        }

        const int dx = 740, dy = 132;
        QPainterPath doc;
        doc.moveTo(dx, dy);
        doc.lineTo(dx + 150, dy);
        doc.lineTo(dx + 210, dy + 60);
        doc.lineTo(dx + 210, dy + 280);
        doc.lineTo(dx, dy + 280);
        doc.closeSubpath();
        p.setPen(QPen(QColor("#526d82"), 3));
        p.setBrush(QColor("#f8fbff"));
        p.drawPath(doc);

        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#ffe082"));
        p.drawRect(dx + 8, dy + 110, 194, 72);
        p.setPen(QPen(QColor("#9db2bf"), 3));
        for (int ly = 40; ly < 260; ly += 22) {
            if (ly == 40 || ly == 62) p.drawLine(dx + 20, dy + ly, dx + 135, dy + ly);
            else p.drawLine(dx + 20, dy + ly, dx + 185, dy + ly);
        }

        QPainterPath fold;
        fold.moveTo(dx + 150, dy);
        fold.lineTo(dx + 150, dy + 60);
        fold.lineTo(dx + 210, dy + 60);
        p.setPen(QPen(QColor("#526d82"), 2));
        p.setBrush(QColor("#cfe2ff"));
        p.drawPath(fold);

        QPainterPath arrow;
        arrow.moveTo(dx - 90, dy + 124);
        arrow.lineTo(dx - 16, dy + 124);
        arrow.lineTo(dx - 16, dy + 94);
        arrow.lineTo(dx + 46, dy + 146);
        arrow.lineTo(dx - 16, dy + 198);
        arrow.lineTo(dx - 16, dy + 168);
        arrow.lineTo(dx - 90, dy + 168);
        arrow.closeSubpath();
        QLinearGradient ag(dx - 90, dy + 94, dx + 46, dy + 198);
        ag.setColorAt(0.0, QColor("#e85d04"));
        ag.setColorAt(1.0, QColor("#faa307"));
        p.setPen(QPen(QColor("#8f2d00"), 3));
        p.setBrush(ag);
        p.drawPath(arrow);

        p.setPen(QColor("#1f2328"));
        p.setFont(QFont("Ubuntu", 16, QFont::Bold));
        p.drawText(640, 504, "Version 1.0.0 (Linux C++20 / Qt 6)");
        p.setFont(QFont("Ubuntu", 15));
        p.drawText(640, 534, "Author: Francisco Betancourt");
    }
    banner.setDevicePixelRatio(2.0);

    auto* lblImg = new QLabel(&dlg);
    lblImg->setAlignment(Qt::AlignCenter);
    lblImg->setPixmap(banner);
    layout->addWidget(lblImg);

    auto* lblDesc = new QLabel(
        "LinMerge comes with ABSOLUTELY NO WARRANTY. It is free software and can be redistributed\n"
        "under the conditions of the GNU General Public License (GPL-2.0-or-later).\n"
        "(c) 2026 Francisco Betancourt — Clean-room Linux port inspired by WinMerge.",
        &dlg);
    lblDesc->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    lblDesc->setWordWrap(true);
    layout->addWidget(lblDesc);

    auto* btnRow = new QHBoxLayout();
    auto* btnContrib = new QPushButton("Contributors", &dlg);
    connect(btnContrib, &QPushButton::clicked, &dlg, [this, &dlg]() {
        QMessageBox::information(&dlg, "LinMerge Contributors",
                                 "<b>Francisco Betancourt</b> — Author &amp; Linux C++20/Qt6 Port<br>"
                                 "Inspired by the WinMerge open-source contributors (GPL-2.0-or-later).");
    });
    auto* lblLink = new QLabel("<span style='color:#0969da;'>LinMerge (Ubuntu/Linux Native)</span>", &dlg);
    lblLink->setAlignment(Qt::AlignCenter);
    auto* btnOk = new QPushButton("OK", &dlg);
    btnOk->setMinimumWidth(96);
    btnOk->setDefault(true);
    connect(btnOk, &QPushButton::clicked, &dlg, &QDialog::accept);
    btnRow->addWidget(btnContrib);
    btnRow->addWidget(lblLink, 1);
    btnRow->addWidget(btnOk);
    layout->addLayout(btnRow);

    dlg.exec();
}

void MainWindow::saveActiveFiles() {
    if (auto* f = currentFileDiff()) {
        if (!f->isModified()) {
            statusBar()->showMessage("No unsaved modifications.", 2500);
            return;
        }
        bool okL = true, okR = true;
        if (f->isLeftModified()) {
            if (f->leftPath().isEmpty()) {
                const QString p = QFileDialog::getSaveFileName(this, "Save Left File As...");
                if (p.isEmpty()) okL = false;
                else f->setLeftPath(p);
            }
            if (okL) okL = f->saveLeft();
        }
        if (f->isRightModified()) {
            if (f->rightPath().isEmpty()) {
                const QString p = QFileDialog::getSaveFileName(this, "Save Right File As...");
                if (p.isEmpty()) okR = false;
                else f->setRightPath(p);
            }
            if (okR) okR = f->saveRight();
        }
        statusBar()->showMessage(okL && okR ? "Saved modified files." : "Save cancelled or failed.", 3000);
    } else if (auto* w3 = currentThreeWayDiff()) {
        const bool okM = w3->saveMiddle();
        statusBar()->showMessage(okM ? "Saved middle file." : "Save failed on middle file.", 3000);
    }
}

void MainWindow::refreshActive() {
    if (!maybeSaveTab(m_tabs->currentIndex())) return;
    if (auto* f = currentFileDiff()) f->refresh();
    else if (auto* d = currentDirDiff()) d->refresh();
    else if (auto* d3 = qobject_cast<ThreeWayDirDiffWidget*>(m_tabs->currentWidget())) d3->refresh();
    else if (auto* w3 = currentThreeWayDiff()) {
        if (!w3->leftPath().isEmpty() && !w3->middlePath().isEmpty() && !w3->rightPath().isEmpty()) {
            w3->loadFiles(w3->leftPath(), w3->middlePath(), w3->rightPath(), m_opts);
        } else {
            w3->currentDiff();
        }
    }
}

void MainWindow::recomputeOptions() {
    m_opts.ignoreWhitespace = m_actIgnoreWs->isChecked();
    m_opts.ignoreBlankLines = m_actIgnoreBlank->isChecked();
    m_opts.ignoreCase = m_actIgnoreCase->isChecked();
    m_opts.ignoreNumbers = m_actIgnoreNumbers ? m_actIgnoreNumbers->isChecked() : false;
    m_opts.ignoreComments = m_actIgnoreComments ? m_actIgnoreComments->isChecked() : false;
    m_opts.detectMovedBlocks = m_actDetectMoved ? m_actDetectMoved->isChecked() : true;
    for (int i = 0; i < m_tabs->count(); ++i) {
        if (auto* f = qobject_cast<FileDiffWidget*>(m_tabs->widget(i))) {
            f->syncLinesFromPanes();
            f->recomputeDiff(m_opts);
        }
        else if (auto* w3 = qobject_cast<ThreeWayDiffWidget*>(m_tabs->widget(i))) w3->setOptions(m_opts);
        else if (auto* d = qobject_cast<DirDiffWidget*>(m_tabs->widget(i))) d->setFileFilterPattern(m_opts.fileFilterPattern);
    }
}

void MainWindow::applyColorScheme(const QString& name) {
    QSettings settings("LinMerge", "LinMerge");
    settings.setValue("colorScheme", name);
    m_scheme = ColorSchemeManager::loadScheme(name);
    applyThemeStyles();
    for (int i = 0; i < m_tabs->count(); ++i) {
        QWidget* w = m_tabs->widget(i);
        if (auto* f = qobject_cast<FileDiffWidget*>(w)) f->setColorScheme(m_scheme);
        else if (auto* w3 = qobject_cast<ThreeWayDiffWidget*>(w)) w3->setColorScheme(m_scheme);
        else if (auto* hx = qobject_cast<HexDiffWidget*>(w)) hx->setColorScheme(m_scheme);
        else if (auto* tb = qobject_cast<TableDiffWidget*>(w)) tb->setColorScheme(m_scheme);
    }
    statusBar()->showMessage(QString("Active Color Scheme: %1").arg(name), 2500);
}

MainWindow::~MainWindow() {
    for (const QString& dir : m_tempArchiveDirs) {
        QDir(dir).removeRecursively();
    }
}

bool MainWindow::maybeSaveTab(int idx) {
    if (auto* f = qobject_cast<FileDiffWidget*>(m_tabs->widget(idx))) {
        if (!f->isModified()) return true;
        const auto ans = QMessageBox::question(
            this, "Unsaved Changes",
            QString("Tab '%1' has unsaved modifications.\nSave changes before closing?").arg(m_tabs->tabText(idx)),
            QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
        if (ans == QMessageBox::Cancel) return false;
        if (ans == QMessageBox::Save) {
            bool okL = true, okR = true;
            if (f->isLeftModified()) {
                if (f->leftPath().isEmpty()) {
                    const QString p = QFileDialog::getSaveFileName(this, "Save Left File As...");
                    if (p.isEmpty()) okL = false;
                    else f->setLeftPath(p);
                }
                if (okL) okL = f->saveLeft();
            }
            if (f->isRightModified()) {
                if (f->rightPath().isEmpty()) {
                    const QString p = QFileDialog::getSaveFileName(this, "Save Right File As...");
                    if (p.isEmpty()) okR = false;
                    else f->setRightPath(p);
                }
                if (okR) okR = f->saveRight();
            }
            if (!okL || !okR) return false;
        }
        return true;
    }
    if (auto* w3 = qobject_cast<ThreeWayDiffWidget*>(m_tabs->widget(idx))) {
        if (!w3->isModified()) return true;
        const auto ans = QMessageBox::question(
            this, "Unsaved Changes",
            QString("3-Way Tab '%1' has unsaved middle modifications.\nSave middle file before closing?").arg(m_tabs->tabText(idx)),
            QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
        if (ans == QMessageBox::Cancel) return false;
        if (ans == QMessageBox::Save) {
            if (!w3->saveMiddle()) return false;
        }
    }
    return true;
}

void MainWindow::closeEvent(QCloseEvent* event) {
    for (int i = 0; i < m_tabs->count(); ++i) {
        if (!maybeSaveTab(i)) {
            event->ignore();
            return;
        }
    }
    event->accept();
}

void MainWindow::applyThemeStyles() {
    if (m_scheme.isDark) {
        const QString bg = m_scheme.background.name();
        const QString barBg = m_scheme.gutterBg.name();
        setStyleSheet(QString(
            "QMainWindow, QWidget { background-color: %1; color: #e6e6e0; }"
            "QMenuBar { background: %2; color: #e6e6e0; border-bottom: 1px solid #353630; }"
            "QMenuBar::item { padding: 4px 8px; }"
            "QMenuBar::item:selected { background: #fa6400; color: #ffffff; border-radius: 3px; }"
            "QMenu { background: %2; color: #e6e6e0; border: 1px solid #444; padding: 4px; }"
            "QMenu::item { padding: 5px 22px 5px 10px; }"
            "QMenu::item:selected { background: #fa6400; color: #ffffff; border-radius: 3px; }"
            "QToolBar { background: %2; border-bottom: 1px solid #353630; spacing: 5px; padding: 4px; }"
            "QToolButton { color: #e6e6e0; padding: 4px 8px; border-radius: 4px; }"
            "QToolButton[popupMode=\"1\"] { padding: 4px 21px 4px 8px; }"
            "QToolButton::menu-button { subcontrol-origin: border; subcontrol-position: top right; width: 15px; border-left: 1px solid rgba(255,255,255,0.12); border-top-right-radius: 4px; border-bottom-right-radius: 4px; }"
            "QToolButton::menu-button:hover { background: rgba(255,255,255,0.10); }"
            "QToolButton:hover, QToolButton:checked { background: #3b3c35; border: 1px solid #fa6400; }"
            "QComboBox { background: #2c2d27; color: #f8f8f2; border: 1px solid #49483e; border-radius: 4px; padding: 3px 8px; }"
            "QTabBar::tab { background: %2; color: #a6a69c; padding: 7px 14px; border: 1px solid #353630; }"
            "QTabBar::tab:selected { background: %1; color: #fa6400; font-weight: bold; }"
            "QTreeWidget { background: %1; alternate-background-color: %2; color: #f8f8f2; border: 1px solid #353630; }"
            "QHeaderView::section { background: %2; color: #e6e6e0; padding: 4px; border: 1px solid #353630; }"
        ).arg(bg, barBg));
    } else {
        setStyleSheet(
            "QMainWindow, QWidget { background-color: #f4f4f4; color: #1e1e1e; }"
            "QMenuBar { background: #eaeaea; color: #1e1e1e; border-bottom: 1px solid #cccccc; }"
            "QMenuBar::item { padding: 4px 8px; }"
            "QMenuBar::item:selected { background: #0078d4; color: #ffffff; border-radius: 3px; }"
            "QMenu { background: #ffffff; color: #1e1e1e; border: 1px solid #bbbbbb; padding: 4px; }"
            "QMenu::item { padding: 5px 22px 5px 10px; }"
            "QMenu::item:selected { background: #0078d4; color: #ffffff; border-radius: 3px; }"
            "QToolBar { background: #eaeaea; border-bottom: 1px solid #ccc; spacing: 5px; padding: 4px; }"
            "QToolButton { color: #1e1e1e; padding: 4px 8px; border-radius: 4px; }"
            "QToolButton[popupMode=\"1\"] { padding: 4px 21px 4px 8px; }"
            "QToolButton::menu-button { subcontrol-origin: border; subcontrol-position: top right; width: 15px; border-left: 1px solid rgba(0,0,0,0.12); border-top-right-radius: 4px; border-bottom-right-radius: 4px; }"
            "QToolButton::menu-button:hover { background: rgba(0,0,0,0.08); }"
            "QToolButton:hover, QToolButton:checked { background: #dcdcdc; border: 1px solid #0078d4; }"
        );
    }
}

FileDiffWidget* MainWindow::currentFileDiff() const {
    return qobject_cast<FileDiffWidget*>(m_tabs->currentWidget());
}

DirDiffWidget* MainWindow::currentDirDiff() const {
    return qobject_cast<DirDiffWidget*>(m_tabs->currentWidget());
}

ThreeWayDiffWidget* MainWindow::currentThreeWayDiff() const {
    return qobject_cast<ThreeWayDiffWidget*>(m_tabs->currentWidget());
}

void MainWindow::updateActionStates() {
    auto* cur = m_tabs->currentWidget();
    auto* f = currentFileDiff();
    auto* w3 = currentThreeWayDiff();
    auto* hx = qobject_cast<HexDiffWidget*>(cur);

    const bool hasAnyTab = (cur != nullptr);
    const bool isFile2 = (f != nullptr);
    const bool isFile3 = (w3 != nullptr);
    const bool hasDiffs = isFile2 ? f->hasDiffs() : (isFile3 ? w3->hasDiffs() : false);
    const bool hasCurDiff = isFile2 ? (f->currentHunkIndex() >= 0) : (isFile3 ? (w3->currentHunkIndex() >= 0) : false);

    m_actRefresh->setEnabled(hasAnyTab);
    m_actSave->setEnabled((isFile2 && f->isModified()) || (isFile3 && w3->isModified()));
    m_actUndo->setEnabled(isFile2 && f->canUndo());
    m_actRedo->setEnabled(isFile2 && f->canRedo());

    m_actSelectLineDiff->setEnabled(hasDiffs);
    m_actFirst->setEnabled(hasDiffs);
    m_actLast->setEnabled(hasDiffs);
    m_actNext->setEnabled(hasDiffs || hx != nullptr);
    m_actPrev->setEnabled(hasDiffs || hx != nullptr);
    m_actCurr->setEnabled(hasCurDiff);

    m_actCopyR->setEnabled(hasCurDiff);
    m_actCopyL->setEnabled(hasCurDiff);
    m_actCopyRNext->setEnabled(isFile2 && hasCurDiff);
    m_actCopyLNext->setEnabled(isFile2 && hasCurDiff);
    m_actAllR->setEnabled(isFile2 && hasDiffs);
    m_actAllL->setEnabled(isFile2 && hasDiffs);
}

}  // namespace winmerge
