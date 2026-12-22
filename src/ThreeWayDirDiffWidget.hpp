#pragma once

#include "DirCompareEngine.hpp"

#include <QCheckBox>
#include <QLineEdit>
#include <QTreeWidget>
#include <QWidget>

namespace winmerge {

class ThreeWayDirDiffWidget : public QWidget {
    Q_OBJECT
public:
    explicit ThreeWayDirDiffWidget(QWidget* parent = nullptr);

    void compare(const QString& leftDir, const QString& middleDir, const QString& rightDir);
    void refresh();

signals:
    void openThreeWayFileRequested(const QString& leftPath, const QString& middlePath, const QString& rightPath);
    void statusChanged(const QString& summary);

private:
    void populateTree();

    QString m_leftDir;
    QString m_middleDir;
    QString m_rightDir;
    QVector<DirCompareEntry3> m_entries;

    QLineEdit* m_filterEdit = nullptr;
    QCheckBox* m_chkIdentical = nullptr;
    QCheckBox* m_chkDiff = nullptr;
    QCheckBox* m_chkUnique = nullptr;
    QTreeWidget* m_tree = nullptr;
};

}  // namespace winmerge
