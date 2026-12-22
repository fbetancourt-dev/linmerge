#include "DirDiffWidget.hpp"

#include <QApplication>
#include <QClipboard>
#include <QColor>
#include <QDesktopServices>
#include <QDir>
#include <QUrl>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QVBoxLayout>

namespace winmerge {

DirDiffWidget::DirDiffWidget(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(6, 6, 6, 6);

    auto* filterBar = new QHBoxLayout();
    m_chkDifferent = new QCheckBox("Show Different");
    m_chkDifferent->setChecked(true);
    m_chkUnique = new QCheckBox("Show Left/Right Only");
    m_chkUnique->setChecked(true);
    m_chkIdentical = new QCheckBox("Show Identical");
    m_chkIdentical->setChecked(true);

    m_filterEdit = new QLineEdit(this);
    m_filterEdit->setPlaceholderText("Filter (e.g. .cpp or !build)...");
    m_filterEdit->setMaximumWidth(220);

    m_modeCombo = new QComboBox(this);
    m_modeCombo->addItem("Full Contents", static_cast<int>(DirCompareMode::FullContents));
    m_modeCombo->addItem("Quick Contents", static_cast<int>(DirCompareMode::QuickContents));
    m_modeCombo->addItem("Modified Date & Size", static_cast<int>(DirCompareMode::ModifiedDateSize));
    m_modeCombo->addItem("Existence Only", static_cast<int>(DirCompareMode::ExistenceOnly));

    filterBar->addWidget(new QLabel("Mode:"));
    filterBar->addWidget(m_modeCombo);
    filterBar->addWidget(new QLabel("Filters:"));
    filterBar->addWidget(m_filterEdit);
    filterBar->addWidget(m_chkDifferent);
    filterBar->addWidget(m_chkUnique);
    filterBar->addWidget(m_chkIdentical);
    filterBar->addStretch(1);
    root->addLayout(filterBar);

    m_tree = new QTreeWidget(this);
    m_tree->setHeaderLabels({"Relative Path", "Comparison Result", "Left Size", "Right Size", "Left Modified", "Right Modified"});
    m_tree->setAlternatingRowColors(true);
    m_tree->setSortingEnabled(true);
    m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
    m_tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    root->addWidget(m_tree, 1);

    connect(m_modeCombo, &QComboBox::currentIndexChanged, this, [this](int) { refresh(); });
    connect(m_filterEdit, &QLineEdit::textChanged, this, &DirDiffWidget::populateTree);
    connect(m_chkDifferent, &QCheckBox::toggled, this, &DirDiffWidget::populateTree);
    connect(m_chkUnique, &QCheckBox::toggled, this, &DirDiffWidget::populateTree);
    connect(m_chkIdentical, &QCheckBox::toggled, this, &DirDiffWidget::populateTree);
    connect(m_tree, &QTreeWidget::customContextMenuRequested, this, &DirDiffWidget::showContextMenu);
    connect(m_tree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* item, int) {
        if (!item) return;
        const QString lp = item->data(0, Qt::UserRole).toString();
        const QString rp = item->data(0, Qt::UserRole + 1).toString();
        if (!lp.isEmpty() || !rp.isEmpty()) {
            emit openFileCompareRequested(lp, rp);
        }
    });
}

void DirDiffWidget::compare(const QString& leftDir, const QString& rightDir, bool recursive) {
    m_leftDir = leftDir;
    m_rightDir = rightDir;
    m_recursive = recursive;
    const auto mode = m_modeCombo
                          ? static_cast<DirCompareMode>(m_modeCombo->currentData().toInt())
                          : DirCompareMode::FullContents;
    m_entries = DirCompareEngine::compareDirectories(leftDir, rightDir, m_recursive, mode);
    populateTree();
}

void DirDiffWidget::refresh() {
    if (!m_leftDir.isEmpty() && !m_rightDir.isEmpty()) {
        compare(m_leftDir, m_rightDir, m_recursive);
    }
}

void DirDiffWidget::setFileFilterPattern(const QString& pattern) {
    if (m_filterEdit) {
        m_filterEdit->setText(pattern);
    }
    populateTree();
}

void DirDiffWidget::populateTree() {
    m_tree->clear();
    int diffN = 0, identN = 0, uniqN = 0;

    const QString flt = m_filterEdit ? m_filterEdit->text().trimmed() : QString();
    const QStringList tokens = flt.split(';', Qt::SkipEmptyParts);
    for (const auto& e : m_entries) {
        if (!tokens.isEmpty()) {
            bool hasInclude = false, matchedInclude = false, excluded = false;
            const QString fname = QFileInfo(e.relativePath).fileName();
            for (const QString& rawTok : tokens) {
                const QString tok = rawTok.trimmed();
                if (tok.isEmpty()) continue;
                const bool isNeg = tok.startsWith('!') && tok.size() > 1;
                const QString pat = isNeg ? tok.mid(1) : tok;
                const QRegularExpression rx(QRegularExpression::wildcardToRegularExpression(pat),
                                            QRegularExpression::CaseInsensitiveOption);
                const bool hit = rx.match(fname).hasMatch() || rx.match(e.relativePath).hasMatch() ||
                                 e.relativePath.contains(pat, Qt::CaseInsensitive);
                if (isNeg) {
                    if (hit) { excluded = true; break; }
                } else {
                    hasInclude = true;
                    if (hit) matchedInclude = true;
                }
            }
            if (excluded || (hasInclude && !matchedInclude)) continue;
        }
        bool show = false;
        QString statusText;
        QColor fg("#dcdcdc");
        QIcon rowIcon;

        switch (e.status) {
            case DirEntryStatus::Identical:
                ++identN;
                show = m_chkIdentical->isChecked();
                statusText = "Identical";
                fg = QColor("#888888");
                rowIcon = QIcon(":/resources/icons/equalfile.ico");
                break;
            case DirEntryStatus::Different:
                ++diffN;
                show = m_chkDifferent->isChecked();
                statusText = "Files are different";
                fg = QColor("#ffd556");
                rowIcon = QIcon(":/resources/icons/notequalfile.ico");
                break;
            case DirEntryStatus::LeftOnly:
                ++uniqN;
                show = m_chkUnique->isChecked();
                statusText = "Left only";
                fg = QColor("#79c0ff");
                rowIcon = QIcon(":/resources/icons/rmissing.ico");
                break;
            case DirEntryStatus::RightOnly:
                ++uniqN;
                show = m_chkUnique->isChecked();
                statusText = "Right only";
                fg = QColor("#7ee787");
                rowIcon = QIcon(":/resources/icons/lmissing.ico");
                break;
        }
        if (!show) continue;

        auto* item = new QTreeWidgetItem({
            e.relativePath,
            statusText,
            e.leftSize >= 0 ? QString::number(e.leftSize) : "-",
            e.rightSize >= 0 ? QString::number(e.rightSize) : "-",
            e.leftMtime.isValid() ? e.leftMtime.toString("yyyy-MM-dd HH:mm") : "-",
            e.rightMtime.isValid() ? e.rightMtime.toString("yyyy-MM-dd HH:mm") : "-"
        });
        item->setIcon(0, rowIcon);
        item->setData(0, Qt::UserRole, e.leftPath);
        item->setData(0, Qt::UserRole + 1, e.rightPath);
        item->setForeground(1, fg);
        m_tree->addTopLevelItem(item);
    }

    emit statusChanged(QString("Items: %1 | Different: %2 | Unique: %3 | Identical: %4")
                           .arg(m_entries.size()).arg(diffN).arg(uniqN).arg(identN));
}

void DirDiffWidget::showContextMenu(const QPoint& pos) {
    QTreeWidgetItem* item = m_tree->itemAt(pos);
    if (!item) return;
    const QString rel = item->text(0);
    const QString lp = item->data(0, Qt::UserRole).toString();
    const QString rp = item->data(0, Qt::UserRole + 1).toString();

    QMenu menu(this);
    menu.addAction("Open Comparison", this, [this, lp, rp]() {
        if (!lp.isEmpty() || !rp.isEmpty()) emit openFileCompareRequested(lp, rp);
    });
    menu.addSeparator();
    if (!lp.isEmpty()) {
        menu.addAction("Copy Left -> Right", this, [this, rel, lp]() {
            const QString dst = QDir(m_rightDir).filePath(rel);
            QDir().mkpath(QFileInfo(dst).absolutePath());
            QFile::remove(dst);
            QFile::copy(lp, dst);
            refresh();
        });
    }
    if (!rp.isEmpty()) {
        menu.addAction("Copy Right -> Left", this, [this, rel, rp]() {
            const QString dst = QDir(m_leftDir).filePath(rel);
            QDir().mkpath(QFileInfo(dst).absolutePath());
            QFile::remove(dst);
            QFile::copy(rp, dst);
            refresh();
        });
    }
    menu.addSeparator();
    if (!lp.isEmpty()) {
        menu.addAction("Open Left Externally", this, [lp]() {
            QDesktopServices::openUrl(QUrl::fromLocalFile(lp));
        });
        menu.addAction("Open Left Folder", this, [lp]() {
            QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(lp).absolutePath()));
        });
    }
    if (!rp.isEmpty()) {
        menu.addAction("Open Right Externally", this, [rp]() {
            QDesktopServices::openUrl(QUrl::fromLocalFile(rp));
        });
        menu.addAction("Open Right Folder", this, [rp]() {
            QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(rp).absolutePath()));
        });
    }
    menu.addSeparator();
    if (!lp.isEmpty()) {
        menu.addAction("Delete Left File", this, [this, lp, rel]() {
            if (QMessageBox::question(this, "Confirm Delete", QString("Delete left file?\n%1").arg(rel)) == QMessageBox::Yes) {
                QFile::remove(lp);
                refresh();
            }
        });
    }
    if (!rp.isEmpty()) {
        menu.addAction("Delete Right File", this, [this, rp, rel]() {
            if (QMessageBox::question(this, "Confirm Delete", QString("Delete right file?\n%1").arg(rel)) == QMessageBox::Yes) {
                QFile::remove(rp);
                refresh();
            }
        });
    }
    if (!lp.isEmpty() && !rp.isEmpty()) {
        menu.addAction("Delete Both Files", this, [this, lp, rp, rel]() {
            if (QMessageBox::question(this, "Confirm Delete Both", QString("Delete BOTH left and right files?\n%1").arg(rel)) == QMessageBox::Yes) {
                QFile::remove(lp);
                QFile::remove(rp);
                refresh();
            }
        });
    }
    menu.addSeparator();
    menu.addAction("Copy Relative Path", this, [rel]() {
        QApplication::clipboard()->setText(rel);
    });
    menu.exec(m_tree->viewport()->mapToGlobal(pos));
}

QString DirDiffWidget::statisticsSummary() const {
    int identN = 0, diffN = 0, leftN = 0, rightN = 0;
    for (const auto& e : m_entries) {
        if (e.status == DirEntryStatus::Identical) ++identN;
        else if (e.status == DirEntryStatus::Different) ++diffN;
        else if (e.status == DirEntryStatus::LeftOnly) ++leftN;
        else if (e.status == DirEntryStatus::RightOnly) ++rightN;
    }
    return QString("Total Files: %1\nIdentical: %2\nDifferent: %3\nLeft Only: %4\nRight Only: %5")
        .arg(m_entries.size()).arg(identN).arg(diffN).arg(leftN).arg(rightN);
}

QString DirDiffWidget::generateCsvReport() const {
    QStringList lines;
    lines << "RelativePath,Status,LeftSize,RightSize";
    for (const auto& e : m_entries) {
        QString st = "Identical";
        if (e.status == DirEntryStatus::Different) st = "Different";
        else if (e.status == DirEntryStatus::LeftOnly) st = "LeftOnly";
        else if (e.status == DirEntryStatus::RightOnly) st = "RightOnly";
        lines << QString("\"%1\",%2,%3,%4").arg(e.relativePath, st).arg(e.leftSize).arg(e.rightSize);
    }
    return lines.join('\n') + '\n';
}

QString DirDiffWidget::generateHtmlReport() const {
    QString out;
    out += QStringLiteral("<!DOCTYPE html><html><head><meta charset='utf-8'><title>LinMerge Folder Report</title>"
                          "<style>body{font-family:sans-serif;background:#16181d;color:#e6edf3;padding:20px;}"
                          "table{border-collapse:collapse;width:100%;}th,td{border:1px solid #30363d;padding:6px 10px;text-align:left;}"
                          "th{background:#21262d;}.diff{color:#ffa657;font-weight:bold;}.uniq{color:#79c0ff;}.eq{color:#56d364;}</style></head><body>");
    out += QString("<h2>LinMerge Folder Comparison Report</h2><p><b>Left:</b> %1<br><b>Right:</b> %2</p>")
               .arg(m_leftDir.toHtmlEscaped(), m_rightDir.toHtmlEscaped());
    out += QStringLiteral("<table><tr><th>Relative Path</th><th>Status</th><th>Left Size</th><th>Right Size</th></tr>");
    for (const auto& e : m_entries) {
        QString st = QStringLiteral("Identical"), cls = QStringLiteral("eq");
        if (e.status == DirEntryStatus::Different) { st = QStringLiteral("Different"); cls = QStringLiteral("diff"); }
        else if (e.status == DirEntryStatus::LeftOnly) { st = QStringLiteral("LeftOnly"); cls = QStringLiteral("uniq"); }
        else if (e.status == DirEntryStatus::RightOnly) { st = QStringLiteral("RightOnly"); cls = QStringLiteral("uniq"); }
        out += QString("<tr><td>%1</td><td class='%2'>%3</td><td>%4</td><td>%5</td></tr>")
                   .arg(e.relativePath.toHtmlEscaped(), cls, st)
                   .arg(e.leftSize)
                   .arg(e.rightSize);
    }
    out += QStringLiteral("</table></body></html>\n");
    return out;
}

QString DirDiffWidget::generateXmlReport() const {
    QString out;
    out += QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<LinMergeReport>\n");
    out += QString("  <left>%1</left>\n  <right>%2</right>\n  <entries>\n")
               .arg(m_leftDir.toHtmlEscaped(), m_rightDir.toHtmlEscaped());
    for (const auto& e : m_entries) {
        QString st = QStringLiteral("Identical");
        if (e.status == DirEntryStatus::Different) st = QStringLiteral("Different");
        else if (e.status == DirEntryStatus::LeftOnly) st = QStringLiteral("LeftOnly");
        else if (e.status == DirEntryStatus::RightOnly) st = QStringLiteral("RightOnly");
        out += QString("    <entry path=\"%1\" status=\"%2\" leftSize=\"%3\" rightSize=\"%4\" />\n")
                   .arg(e.relativePath.toHtmlEscaped(), st)
                   .arg(e.leftSize)
                   .arg(e.rightSize);
    }
    out += QStringLiteral("  </entries>\n</LinMergeReport>\n");
    return out;
}

}  // namespace winmerge
