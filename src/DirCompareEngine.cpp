#include "DirCompareEngine.hpp"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QMap>

namespace winmerge {

bool DirCompareEngine::filesByteEqual(const QString& p1, const QString& p2) {
    QFile f1(p1), f2(p2);
    if (!f1.open(QIODevice::ReadOnly) || !f2.open(QIODevice::ReadOnly)) return false;
    if (f1.size() != f2.size()) return false;

    constexpr qint64 kChunk = 65536;
    while (!f1.atEnd()) {
        if (f1.read(kChunk) != f2.read(kChunk)) return false;
    }
    return true;
}

bool DirCompareEngine::filesQuickEqual(const QString& p1, const QString& p2) {
    QFile f1(p1), f2(p2);
    if (!f1.open(QIODevice::ReadOnly) || !f2.open(QIODevice::ReadOnly)) {
        return false;
    }
    const qint64 s1 = f1.size();
    if (s1 != f2.size()) return false;
    if (s1 <= 16384) return f1.readAll() == f2.readAll();
    if (f1.read(8192) != f2.read(8192)) return false;
    f1.seek(s1 - 8192);
    f2.seek(s1 - 8192);
    return f1.read(8192) == f2.read(8192);
}

QVector<DirCompareEntry> DirCompareEngine::compareDirectories(const QString& leftDir,
                                                                const QString& rightDir,
                                                                bool recursive,
                                                                DirCompareMode mode) {
    QMap<QString, QFileInfo> leftMap;
    QMap<QString, QFileInfo> rightMap;

    const auto flags = recursive ? QDirIterator::Subdirectories : QDirIterator::NoIteratorFlags;
    const QDir lRoot(leftDir);
    if (lRoot.exists()) {
        QDirIterator it(leftDir, QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot | QDir::NoSymLinks, flags);
        while (it.hasNext()) {
            it.next();
            leftMap.insert(lRoot.relativeFilePath(it.filePath()), it.fileInfo());
        }
    }

    const QDir rRoot(rightDir);
    if (rRoot.exists()) {
        QDirIterator it(rightDir, QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot | QDir::NoSymLinks, flags);
        while (it.hasNext()) {
            it.next();
            rightMap.insert(rRoot.relativeFilePath(it.filePath()), it.fileInfo());
        }
    }

    QMap<QString, bool> allKeys;
    for (auto it = leftMap.cbegin(); it != leftMap.cend(); ++it) allKeys.insert(it.key(), true);
    for (auto it = rightMap.cbegin(); it != rightMap.cend(); ++it) allKeys.insert(it.key(), true);

    QVector<DirCompareEntry> out;
    out.reserve(allKeys.size());
    for (auto it = allKeys.cbegin(); it != allKeys.cend(); ++it) {
        const QString& rel = it.key();
        DirCompareEntry entry;
        entry.relativePath = rel;

        const bool inL = leftMap.contains(rel);
        const bool inR = rightMap.contains(rel);
        if (inL && !inR) {
            const auto& fi = leftMap[rel];
            entry.leftPath = fi.absoluteFilePath();
            entry.leftSize = fi.size();
            entry.leftMtime = fi.lastModified();
            entry.status = DirEntryStatus::LeftOnly;
        } else if (!inL && inR) {
            const auto& fi = rightMap[rel];
            entry.rightPath = fi.absoluteFilePath();
            entry.rightSize = fi.size();
            entry.rightMtime = fi.lastModified();
            entry.status = DirEntryStatus::RightOnly;
        } else {
            const auto& lfi = leftMap[rel];
            const auto& rfi = rightMap[rel];
            entry.leftPath = lfi.absoluteFilePath();
            entry.rightPath = rfi.absoluteFilePath();
            entry.leftSize = lfi.size();
            entry.rightSize = rfi.size();
            entry.leftMtime = lfi.lastModified();
            entry.rightMtime = rfi.lastModified();
            bool same = false;
            if (mode == DirCompareMode::ExistenceOnly) {
                same = true;
            } else if (mode == DirCompareMode::ModifiedDateSize) {
                same = (entry.leftSize == entry.rightSize) &&
                       (qAbs(entry.leftMtime.secsTo(entry.rightMtime)) <= 2);
            } else if (mode == DirCompareMode::QuickContents) {
                same = (entry.leftSize == entry.rightSize) && filesQuickEqual(entry.leftPath, entry.rightPath);
            } else {
                same = (entry.leftSize == entry.rightSize) && filesByteEqual(entry.leftPath, entry.rightPath);
            }
            entry.status = same ? DirEntryStatus::Identical : DirEntryStatus::Different;
        }
        out.append(entry);
    }
    return out;
}

QVector<DirCompareEntry3> DirCompareEngine::compareThreeDirectories(const QString& leftDir,
                                                                    const QString& middleDir,
                                                                    const QString& rightDir,
                                                                    bool recursive) {
    const auto flags = recursive ? QDirIterator::Subdirectories : QDirIterator::NoIteratorFlags;
    auto collect = [flags](const QString& dirPath) {
        QMap<QString, QFileInfo> map;
        const QDir root(dirPath);
        if (root.exists()) {
            QDirIterator it(dirPath, QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot | QDir::NoSymLinks, flags);
            while (it.hasNext()) {
                it.next();
                map.insert(root.relativeFilePath(it.filePath()), it.fileInfo());
            }
        }
        return map;
    };

    const auto leftMap = collect(leftDir);
    const auto midMap = collect(middleDir);
    const auto rightMap = collect(rightDir);

    QMap<QString, bool> allKeys;
    for (auto it = leftMap.cbegin(); it != leftMap.cend(); ++it) allKeys.insert(it.key(), true);
    for (auto it = midMap.cbegin(); it != midMap.cend(); ++it) allKeys.insert(it.key(), true);
    for (auto it = rightMap.cbegin(); it != rightMap.cend(); ++it) allKeys.insert(it.key(), true);

    QVector<DirCompareEntry3> out;
    out.reserve(allKeys.size());
    for (auto it = allKeys.cbegin(); it != allKeys.cend(); ++it) {
        const QString& rel = it.key();
        DirCompareEntry3 e;
        e.relativePath = rel;
        const bool inL = leftMap.contains(rel);
        const bool inM = midMap.contains(rel);
        const bool inR = rightMap.contains(rel);
        if (inL) {
            e.leftPath = leftMap[rel].absoluteFilePath();
            e.leftSize = leftMap[rel].size();
        }
        if (inM) {
            e.middlePath = midMap[rel].absoluteFilePath();
            e.middleSize = midMap[rel].size();
        }
        if (inR) {
            e.rightPath = rightMap[rel].absoluteFilePath();
            e.rightSize = rightMap[rel].size();
        }

        if (inL && inM && inR) {
            const bool eqLM = (e.leftSize == e.middleSize) && filesByteEqual(e.leftPath, e.middlePath);
            const bool eqMR = (e.middleSize == e.rightSize) && filesByteEqual(e.middlePath, e.rightPath);
            const bool eqLR = (e.leftSize == e.rightSize) && filesByteEqual(e.leftPath, e.rightPath);
            if (eqLM && eqMR) {
                e.isIdentical = true;
                e.resultLabel = QStringLiteral("Identical");
            } else if (!eqLM && !eqMR && !eqLR) {
                e.isConflict = true;
                e.resultLabel = QStringLiteral("Conflict (All 3 Differ)");
            } else if (!eqLM && eqMR) {
                e.resultLabel = QStringLiteral("Left Differs");
            } else if (eqLM && !eqMR) {
                e.resultLabel = QStringLiteral("Right Differs");
            } else {
                e.resultLabel = QStringLiteral("Middle Differs");
            }
        } else {
            e.isUnique = true;
            QStringList present;
            if (inL) present << QStringLiteral("L");
            if (inM) present << QStringLiteral("M");
            if (inR) present << QStringLiteral("R");
            e.resultLabel = QStringLiteral("Only in ") + present.join('+');
        }
        out.append(e);
    }
    return out;
}

bool DirCompareEngine::isArchiveFile(const QString& path) {
    const QString low = path.toLower();
    static const QStringList exts = {
        QStringLiteral(".zip"), QStringLiteral(".7z"), QStringLiteral(".tar"),
        QStringLiteral(".gz"),  QStringLiteral(".tgz"), QStringLiteral(".bz2"),
        QStringLiteral(".xz"),  QStringLiteral(".rar"), QStringLiteral(".jar"),
        QStringLiteral(".whl")
    };
    for (const QString& ext : exts) {
        if (low.endsWith(ext)) return QFileInfo(path).isFile();
    }
    return false;
}

QString DirCompareEngine::extractArchiveToTemp(const QString& archivePath) {
    QTemporaryDir tmp(QDir::tempPath() + QStringLiteral("/linmerge_arc_XXXXXX"));
    if (!tmp.isValid()) return {};

    const QString outDir = tmp.path();
    const QString low = archivePath.toLower();
    QProcess proc;

    const QString sevenZip = QStandardPaths::findExecutable(QStringLiteral("7z"));
    if (!sevenZip.isEmpty() && !low.endsWith(QStringLiteral(".tar.gz")) && !low.endsWith(QStringLiteral(".tgz"))) {
        proc.start(sevenZip, {QStringLiteral("x"), QStringLiteral("-y"), QStringLiteral("-o") + outDir, archivePath});
        proc.waitForFinished(30000);
        if (proc.exitCode() == 0) { tmp.setAutoRemove(false); return outDir; }
    }

    if (low.endsWith(QStringLiteral(".zip")) || low.endsWith(QStringLiteral(".jar")) || low.endsWith(QStringLiteral(".whl"))) {
        const QString unzipBin = QStandardPaths::findExecutable(QStringLiteral("unzip"));
        if (!unzipBin.isEmpty()) {
            proc.start(unzipBin, {QStringLiteral("-q"), QStringLiteral("-o"), archivePath, QStringLiteral("-d"), outDir});
            proc.waitForFinished(30000);
            if (proc.exitCode() == 0) { tmp.setAutoRemove(false); return outDir; }
        }
    }

    const QString tarBin = QStandardPaths::findExecutable(QStringLiteral("tar"));
    if (!tarBin.isEmpty()) {
        proc.start(tarBin, {QStringLiteral("-xf"), archivePath, QStringLiteral("-C"), outDir});
        proc.waitForFinished(30000);
        if (proc.exitCode() == 0) { tmp.setAutoRemove(false); return outDir; }
    }

    return {};
}

}  // namespace winmerge
