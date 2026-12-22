#pragma once

#include <QDateTime>
#include <QString>
#include <QVector>

namespace winmerge {

enum class DirCompareMode {
    FullContents,
    QuickContents,
    ModifiedDateSize,
    ExistenceOnly
};

enum class DirEntryStatus {
    Identical,
    Different,
    LeftOnly,
    RightOnly
};

struct DirCompareEntry {
    QString relativePath;
    QString leftPath;
    QString rightPath;
    DirEntryStatus status = DirEntryStatus::Identical;
    qint64 leftSize = -1;
    qint64 rightSize = -1;
    QDateTime leftMtime;
    QDateTime rightMtime;
};

struct DirCompareEntry3 {
    QString relativePath;
    QString leftPath;
    QString middlePath;
    QString rightPath;
    QString resultLabel;
    bool isIdentical = false;
    bool isConflict = false;
    bool isUnique = false;
    qint64 leftSize = -1;
    qint64 middleSize = -1;
    qint64 rightSize = -1;
};

class DirCompareEngine {
public:
    static QVector<DirCompareEntry> compareDirectories(const QString& leftDir,
                                                         const QString& rightDir,
                                                         bool recursive = true,
                                                         DirCompareMode mode = DirCompareMode::FullContents);
    static QVector<DirCompareEntry3> compareThreeDirectories(const QString& leftDir,
                                                               const QString& middleDir,
                                                               const QString& rightDir,
                                                               bool recursive = true);
    static bool filesByteEqual(const QString& p1, const QString& p2);
    static bool filesQuickEqual(const QString& p1, const QString& p2);
    static bool isArchiveFile(const QString& path);
    static QString extractArchiveToTemp(const QString& archivePath);
};

}  // namespace winmerge
