#include "TableDiffWidget.hpp"

#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QScrollBar>
#include <QSplitter>
#include <QTextStream>
#include <QVBoxLayout>
#include <algorithm>

namespace winmerge {

bool TableDiffWidget::isTableFile(const QString& path) {
    const QString ext = QFileInfo(path).suffix().toLower();
    return ext == QStringLiteral("csv") || ext == QStringLiteral("tsv");
}

TableDiffWidget::TableDiffWidget(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(4, 4, 4, 4);
    root->setSpacing(4);

    auto* hdr = new QHBoxLayout();
    m_lblLeft = new QLabel("Left Table", this);
    m_lblRight = new QLabel("Right Table", this);
    m_lblLeft->setStyleSheet("font-weight: bold;");
    m_lblRight->setStyleSheet("font-weight: bold;");
    hdr->addWidget(m_lblLeft, 1);
    hdr->addWidget(m_lblRight, 1);
    root->addLayout(hdr);

    auto* splitter = new QSplitter(Qt::Horizontal, this);
    m_tblLeft = new QTableWidget(this);
    m_tblRight = new QTableWidget(this);
    for (auto* t : {m_tblLeft, m_tblRight}) {
        t->setAlternatingRowColors(true);
        t->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
        splitter->addWidget(t);
    }
    root->addWidget(splitter, 1);

    auto syncScroll = [this](QTableWidget* a, QTableWidget* b) {
        connect(a->verticalScrollBar(), &QScrollBar::valueChanged, this, [this, b](int v) {
            if (m_syncing) return;
            m_syncing = true;
            b->verticalScrollBar()->setValue(v);
            m_syncing = false;
        });
        connect(a->horizontalScrollBar(), &QScrollBar::valueChanged, this, [this, b](int v) {
            if (m_syncing) return;
            m_syncing = true;
            b->horizontalScrollBar()->setValue(v);
            m_syncing = false;
        });
    };
    syncScroll(m_tblLeft, m_tblRight);
    syncScroll(m_tblRight, m_tblLeft);
}

QVector<QStringList> TableDiffWidget::parseCsv(const QString& path, QChar sep, bool& ok) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        ok = false;
        return {};
    }
    ok = true;
    QTextStream in(&f);
    QVector<QStringList> rows;
    while (!in.atEnd()) {
        const QString line = in.readLine();
        QStringList cols;
        QString cur;
        bool inQuotes = false;
        for (int i = 0; i < line.length(); ++i) {
            const QChar ch = line[i];
            if (ch == '"') {
                inQuotes = !inQuotes;
            } else if (ch == sep && !inQuotes) {
                cols.append(cur);
                cur.clear();
            } else {
                cur.append(ch);
            }
        }
        cols.append(cur);
        rows.append(cols);
    }
    return rows;
}

bool TableDiffWidget::loadFiles(const QString& leftPath, const QString& rightPath) {
    bool okL = true, okR = true;
    const QChar sepL = QFileInfo(leftPath).suffix().toLower() == "tsv" ? '\t' : ',';
    const QChar sepR = QFileInfo(rightPath).suffix().toLower() == "tsv" ? '\t' : ',';
    m_leftRows = leftPath.isEmpty() ? QVector<QStringList>{{""}} : parseCsv(leftPath, sepL, okL);
    m_rightRows = rightPath.isEmpty() ? QVector<QStringList>{{""}} : parseCsv(rightPath, sepR, okR);
    m_lblLeft->setText("Left: " + (leftPath.isEmpty() ? QStringLiteral("(new table)") : leftPath));
    m_lblRight->setText("Right: " + (rightPath.isEmpty() ? QStringLiteral("(new table)") : rightPath));
    applyTables();
    return okL && okR;
}

void TableDiffWidget::setColorScheme(const ColorScheme& scheme) {
    m_scheme = scheme;
    applyTables();
}

void TableDiffWidget::applyTables() {
    const int nRows = std::max(m_leftRows.size(), m_rightRows.size());
    int nCols = 1;
    for (const auto& r : m_leftRows) nCols = std::max<int>(nCols, r.size());
    for (const auto& r : m_rightRows) nCols = std::max<int>(nCols, r.size());

    m_tblLeft->setRowCount(nRows);
    m_tblLeft->setColumnCount(nCols);
    m_tblRight->setRowCount(nRows);
    m_tblRight->setColumnCount(nCols);

    const QColor diffBg = m_scheme.diffModified.isValid() ? m_scheme.diffModified : QColor("#fff3b0");
    const QColor missBg = m_scheme.diffDeleted.isValid() ? m_scheme.diffDeleted : QColor("#ffd6d6");
    int diffCells = 0;

    for (int r = 0; r < nRows; ++r) {
        for (int c = 0; c < nCols; ++c) {
            const bool hasL = r < m_leftRows.size() && c < m_leftRows[r].size();
            const bool hasR = r < m_rightRows.size() && c < m_rightRows[r].size();
            const QString vL = hasL ? m_leftRows[r][c] : QString();
            const QString vR = hasR ? m_rightRows[r][c] : QString();

            auto* itL = new QTableWidgetItem(vL);
            auto* itR = new QTableWidgetItem(vR);
            if (vL != vR) {
                ++diffCells;
                const QColor bg = (!hasL || !hasR) ? missBg : diffBg;
                itL->setBackground(bg);
                itR->setBackground(bg);
            }
            m_tblLeft->setItem(r, c, itL);
            m_tblRight->setItem(r, c, itR);
        }
    }

    emit statusChanged(QString("Table Compare: %1 rows x %2 cols, %3 differing cell(s)").arg(nRows).arg(nCols).arg(diffCells));
}

}  // namespace winmerge
