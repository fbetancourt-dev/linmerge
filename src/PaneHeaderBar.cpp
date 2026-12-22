#include "PaneHeaderBar.hpp"

#include <QApplication>
#include <QClipboard>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QSettings>

namespace winmerge {

PaneHeaderBar::PaneHeaderBar(const QString& defaultLabel, QWidget* parent)
    : QWidget(parent), m_caption(defaultLabel) {
    setObjectName(QStringLiteral("PaneHeaderBar"));
    setFixedHeight(24);
    auto* h = new QHBoxLayout(this);
    h->setContentsMargins(6, 1, 2, 1);
    h->setSpacing(4);

    m_edPath = new QLineEdit(defaultLabel, this);
    m_edPath->setReadOnly(true);
    m_edPath->setFrame(false);
    m_edPath->setMinimumWidth(0);
    m_edPath->setFont(QFont("Ubuntu", 9));
    connect(m_edPath, &QLineEdit::returnPressed, this, [this]() {
        if (!m_edPath->isReadOnly()) {
            m_edPath->setReadOnly(true);
            const QString np = m_edPath->text().trimmed();
            if (!np.isEmpty() && np != m_path) emit pathChangeRequested(np);
        }
    });
    h->addWidget(m_edPath, 1);

    m_btnMenu = new QToolButton(this);
    m_btnMenu->setFixedSize(20, 20);
    m_btnMenu->setIconSize(QSize(14, 14));
    m_btnMenu->setAutoRaise(true);
    m_btnMenu->setToolTip("Pane Menu (Copy Path, Edit Path, Open Clipboard, Save...)");
    connect(m_btnMenu, &QToolButton::clicked, this, &PaneHeaderBar::showContextMenu);
    h->addWidget(m_btnMenu, 0);

    setContextMenuPolicy(Qt::CustomContextMenu);
    connect(this, &QWidget::customContextMenuRequested, this, [this](const QPoint&) {
        showContextMenu();
    });

    m_edPath->installEventFilter(this);
    m_btnMenu->installEventFilter(this);

    updateStyle();
}

void PaneHeaderBar::mousePressEvent(QMouseEvent* event) {
    emit activated();
    QWidget::mousePressEvent(event);
}

bool PaneHeaderBar::eventFilter(QObject* watched, QEvent* event) {
    if (event->type() == QEvent::MouseButtonPress && (watched == m_edPath || watched == m_btnMenu)) {
        emit activated();
    }
    return QWidget::eventFilter(watched, event);
}

void PaneHeaderBar::setFilePath(const QString& path) {
    m_path = path;
    m_caption = path.isEmpty() ? QStringLiteral("(empty)") : path;
    m_edPath->setReadOnly(true);
    m_edPath->setText(m_caption);
    m_edPath->setCursorPosition(m_caption.length());
    m_edPath->setToolTip(m_path);
    if (!path.isEmpty()) recordRecentPath(path);
}

void PaneHeaderBar::setCaption(const QString& caption) {
    m_caption = caption;
    m_edPath->setText(caption);
}

void PaneHeaderBar::setActive(bool active) {
    if (m_active == active) return;
    m_active = active;
    updateStyle();
}

void PaneHeaderBar::setDirty(bool dirty) {
    if (m_dirty == dirty) return;
    m_dirty = dirty;
}

void PaneHeaderBar::setColorScheme(const ColorScheme& scheme) {
    m_scheme = scheme;
    updateStyle();
}

void PaneHeaderBar::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const QColor bg = m_active
        ? (m_scheme.isDark ? QColor("#264f78") : QColor("#7bb8f2"))
        : (m_scheme.isDark ? QColor("#2c2d30") : QColor("#d6d6da"));
    const QColor brd = m_active
        ? (m_scheme.isDark ? QColor("#3794ff") : QColor("#4a90d9"))
        : (m_scheme.isDark ? QColor("#3c3d42") : QColor("#bcbcc2"));
    p.setBrush(bg);
    p.setPen(QPen(brd, 1));
    p.drawRoundedRect(rect().adjusted(0, 0, -1, -1), 4, 4);
}

void PaneHeaderBar::updateStyle() {
    const QString fg = m_active
        ? (m_scheme.isDark ? QStringLiteral("#ffffff") : QStringLiteral("#111111"))
        : (m_scheme.isDark ? QStringLiteral("#8b9098") : QStringLiteral("#6e7075"));
    const QString selBg = m_active ? QStringLiteral("#1b5e9e") : QStringLiteral("#4a90d9");
    setStyleSheet(QString("QLineEdit { color: %1; font-family: 'Ubuntu'; font-size: 9pt; font-weight: normal; background: transparent; border: none; "
                          "selection-background-color: %2; selection-color: #ffffff; } "
                          "QToolButton { color: %1; font-weight: normal; background: transparent; border: none; } "
                          "QToolButton:hover { background: rgba(255,255,255,40); border-radius: 2px; }")
                      .arg(fg, selBg));

    // Pixel-crisp 3-bar hamburger icon matching WinMerge's CFilepathEdit button (equal 2px gaps)
    QPixmap pm(14, 14);
    pm.fill(Qt::transparent);
    QPainter ip(&pm);
    const QColor barCol(fg);
    ip.fillRect(2, 2, 10, 2, barCol);
    ip.fillRect(2, 6, 10, 2, barCol);
    ip.fillRect(2, 10, 10, 2, barCol);
    m_btnMenu->setIcon(QIcon(pm));

    update();
}

void PaneHeaderBar::recordRecentPath(const QString& path) {
    if (path.isEmpty()) return;
    QSettings s("LinMerge", "LinMerge");
    QStringList recent = s.value("recentPaths").toStringList();
    recent.removeAll(path);
    recent.prepend(path);
    while (recent.size() > 10) recent.removeLast();
    s.setValue("recentPaths", recent);
}

void PaneHeaderBar::showContextMenu() {
    QMenu menu(this);

    auto* actCopySel = menu.addAction("Copy");
    actCopySel->setEnabled(m_edPath->hasSelectedText());
    connect(actCopySel, &QAction::triggered, this, [this]() {
        m_edPath->copy();
    });

    auto* actCopyFull = menu.addAction("Copy Full Path");
    actCopyFull->setEnabled(!m_path.isEmpty());
    connect(actCopyFull, &QAction::triggered, this, [this]() {
        QApplication::clipboard()->setText(m_path);
    });

    auto* actCopyFile = menu.addAction("Copy Filename");
    actCopyFile->setEnabled(!m_path.isEmpty());
    connect(actCopyFile, &QAction::triggered, this, [this]() {
        QApplication::clipboard()->setText(QFileInfo(m_path).fileName());
    });

    auto* actEditCap = menu.addAction("Edit Caption\tF2");
    connect(actEditCap, &QAction::triggered, this, [this]() {
        bool ok = false;
        QString cap = QInputDialog::getText(this, "Edit Pane Caption", "Caption:", QLineEdit::Normal, m_caption, &ok);
        if (ok && !cap.isEmpty()) setCaption(cap);
    });

    menu.addSeparator();

    auto* actEditPath = menu.addAction("Edit Path\tCtrl+L");
    connect(actEditPath, &QAction::triggered, this, [this]() {
        m_edPath->setReadOnly(false);
        m_edPath->setFocus();
        m_edPath->selectAll();
    });

    auto* actClip = menu.addAction("Open Clipboard");
    connect(actClip, &QAction::triggered, this, &PaneHeaderBar::clipboardLoadRequested);

    auto* actOpen = menu.addAction("Open...");
    connect(actOpen, &QAction::triggered, this, [this]() {
        QString np = QFileDialog::getOpenFileName(this, "Select File for Pane", QFileInfo(m_path).absolutePath());
        if (!np.isEmpty()) emit pathChangeRequested(np);
    });

    auto* actSave = menu.addAction("Save");
    actSave->setEnabled(m_dirty);
    connect(actSave, &QAction::triggered, this, &PaneHeaderBar::saveRequested);

    menu.addSeparator();

    auto* mRecent = menu.addMenu("Recent Files or Folders");
    QSettings s("LinMerge", "LinMerge");
    const QStringList recent = s.value("recentPaths").toStringList();
    if (recent.isEmpty()) {
        mRecent->addAction("< Empty >")->setEnabled(false);
    } else {
        int n = 1;
        for (const QString& rp : recent) {
            mRecent->addAction(QString("%1 %2").arg(n++).arg(QFileInfo(rp).fileName()), this, [this, rp]() {
                emit pathChangeRequested(rp);
            })->setToolTip(rp);
        }
    }

    menu.exec(m_btnMenu->mapToGlobal(QPoint(0, m_btnMenu->height())));
}

}  // namespace winmerge
