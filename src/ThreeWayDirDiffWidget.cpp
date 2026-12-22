#include "ThreeWayDirDiffWidget.hpp"

#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QVBoxLayout>

namespace winmerge {

ThreeWayDirDiffWidget::ThreeWayDirDiffWidget(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(6, 6, 6, 6);
    root->setSpacing(4);

    auto* filterBar = new QHBoxLayout();
    m_filterEdit = new QLineEdit(this);
    m_filterEdit->setPlaceholderText("Filter files...");
    m_chkIdentical = new QCheckBox("Identical", this);
    m_chkDiff = new QCheckBox("Diff / Conflict", this);
    m_chkUnique = new QCheckBox("Unique", this);
    m_chkIdentical->setChecked(true);
    m_chkDiff->setChecked(true);
    m_chkUnique->setChecked(true);
    filterBar->addWidget(new QLabel("Filter:", this));
    filterBar->addWidget(m_filterEdit, 1);
    filterBar->addWidget(m_chkIdentical);
    filterBar->addWidget(m_chkDiff);
    filterBar->addWidget(m_chkUnique);
    root->addLayout(filterBar);

    m_tree = new QTreeWidget(this);
    m_tree->setHeaderLabels({"Relative Path", "Comparison Result", "Left Size", "Middle Size", "Right Size"});
    m_tree->setRootIsDecorated(false);
    m_tree->setAlternatingRowColors(true);
    m_tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_tree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    root->addWidget(m_tree, 1);

    connect(m_filterEdit, &QLineEdit::textChanged, this, &ThreeWayDirDiffWidget::populateTree);
    connect(m_chkIdentical, &QCheckBox::toggled, this, &ThreeWayDirDiffWidget::populateTree);
    connect(m_chkDiff, &QCheckBox::toggled, this, &ThreeWayDirDiffWidget::populateTree);
    connect(m_chkUnique, &QCheckBox::toggled, this, &ThreeWayDirDiffWidget::populateTree);

    connect(m_tree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* item, int) {
        if (!item) return;
        const int idx = item->data(0, Qt::UserRole).toInt();
        if (idx >= 0 && idx < m_entries.size()) {
            const auto& e = m_entries[idx];
            emit openThreeWayFileRequested(e.leftPath, e.middlePath, e.rightPath);
        }
    });
}

void ThreeWayDirDiffWidget::compare(const QString& leftDir, const QString& middleDir, const QString& rightDir) {
    m_leftDir = leftDir;
    m_middleDir = middleDir;
    m_rightDir = rightDir;
    m_entries = DirCompareEngine::compareThreeDirectories(leftDir, middleDir, rightDir, true);
    populateTree();
}

void ThreeWayDirDiffWidget::refresh() {
    if (!m_leftDir.isEmpty() && !m_middleDir.isEmpty() && !m_rightDir.isEmpty()) {
        compare(m_leftDir, m_middleDir, m_rightDir);
    }
}

void ThreeWayDirDiffWidget::populateTree() {
    m_tree->clear();
    const QString filter = m_filterEdit->text().trimmed();
    int identical = 0, conflicts = 0, diffs = 0, unique = 0;

    for (int i = 0; i < m_entries.size(); ++i) {
        const auto& e = m_entries[i];
        if (e.isIdentical) ++identical;
        else if (e.isConflict) ++conflicts;
        else if (e.isUnique) ++unique;
        else ++diffs;

        if (!filter.isEmpty() && !e.relativePath.contains(filter, Qt::CaseInsensitive)) continue;
        if (e.isIdentical && !m_chkIdentical->isChecked()) continue;
        if (!e.isIdentical && !e.isUnique && !m_chkDiff->isChecked()) continue;
        if (e.isUnique && !m_chkUnique->isChecked()) continue;

        auto fmtSz = [](qint64 sz) { return sz >= 0 ? QString::number(sz) + " B" : QStringLiteral("—"); };
        auto* item = new QTreeWidgetItem({e.relativePath, e.resultLabel, fmtSz(e.leftSize), fmtSz(e.middleSize), fmtSz(e.rightSize)});
        item->setData(0, Qt::UserRole, i);

        if (e.isConflict) {
            item->setForeground(1, QColor("#f85149"));
        } else if (e.isIdentical) {
            item->setForeground(1, QColor("#7ee787"));
        } else if (e.isUnique) {
            item->setForeground(1, QColor("#79c0ff"));
        } else {
            item->setForeground(1, QColor("#e3b341"));
        }
        m_tree->addTopLevelItem(item);
    }

    emit statusChanged(QString("3-Way Folder Compare: %1 items (Identical: %2, Diffs: %3, Conflicts: %4, Unique: %5)")
                           .arg(m_entries.size())
                           .arg(identical)
                           .arg(diffs)
                           .arg(conflicts)
                           .arg(unique));
}

}  // namespace winmerge
