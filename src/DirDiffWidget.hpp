#pragma once

#include "DirCompareEngine.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QLineEdit>
#include <QTreeWidget>
#include <QWidget>

namespace winmerge {

class DirDiffWidget : public QWidget {
    Q_OBJECT
public:
    explicit DirDiffWidget(QWidget* parent = nullptr);

    void compare(const QString& leftDir, const QString& rightDir, bool recursive = true);
    void refresh();
    void setFileFilterPattern(const QString& pattern);
    QString statisticsSummary() const;
    QString generateCsvReport() const;
    QString generateHtmlReport() const;
    QString generateXmlReport() const;

    QString leftDir() const { return m_leftDir; }
    QString rightDir() const { return m_rightDir; }

signals:
    void openFileCompareRequested(const QString& leftPath, const QString& rightPath);
    void statusChanged(const QString& summary);

private:
    void populateTree();
    void showContextMenu(const QPoint& pos);

    QString m_leftDir;
    QString m_rightDir;
    bool m_recursive = true;
    QVector<DirCompareEntry> m_entries;

    QLineEdit* m_filterEdit = nullptr;
    QComboBox* m_modeCombo = nullptr;
    QCheckBox* m_chkIdentical = nullptr;
    QCheckBox* m_chkDifferent = nullptr;
    QCheckBox* m_chkUnique = nullptr;
    QTreeWidget* m_tree = nullptr;
};

}  // namespace winmerge
