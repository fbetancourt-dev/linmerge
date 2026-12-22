#pragma once

#include <QPair>
#include <QString>
#include <QStringList>
#include <QVector>

namespace winmerge {

enum class DiffOp {
    Equal,
    Modified,
    Inserted,
    Deleted
};

struct DiffOptions {
    bool ignoreWhitespace = false;
    bool ignoreBlankLines = false;
    bool ignoreCase = false;
    bool ignoreNumbers = false;
    bool ignoreComments = false;
    bool detectMovedBlocks = false;
    QString fileFilterPattern;
    QStringList lineFilterRegexes;
    QVector<QPair<QString, QString>> substitutionFilters;
};

struct DiffHunk {
    DiffOp op = DiffOp::Equal;
    int leftStart = 0;
    int leftCount = 0;
    int rightStart = 0;
    int rightCount = 0;
};

struct DiffRow {
    DiffOp op = DiffOp::Equal;
    int leftLine = -1;   // 0-based line index in left file, -1 if ghost line
    int rightLine = -1;  // 0-based line index in right file, -1 if ghost line
    int hunkIndex = -1;
    bool isMoved = false;
};

struct InlineSpan {
    int start = 0;
    int length = 0;
};

struct DiffResult {
    QVector<DiffHunk> hunks;
    QVector<DiffRow> rows;
    int diffCount = 0;
    int modifiedCount = 0;
    int insertedCount = 0;
    int deletedCount = 0;
};

class DiffEngine {
public:
    static DiffResult computeDiff(const QStringList& leftLines,
                                  const QStringList& rightLines,
                                  const DiffOptions& opts = {});

    static QPair<QVector<InlineSpan>, QVector<InlineSpan>> computeInlineDiff(
        const QString& left, const QString& right);

    static QString normalizeLine(const QString& line, const DiffOptions& opts);
};

}  // namespace winmerge
