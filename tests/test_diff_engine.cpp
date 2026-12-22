#include <QtTest/QtTest>
#include <QTemporaryDir>
#include <QFile>

#include "DiffEngine.hpp"
#include "DirCompareEngine.hpp"
#include "ColorScheme.hpp"

using namespace winmerge;

class TestDiffEngine : public QObject {
    Q_OBJECT
private slots:
    void testMyersBasicOps() {
        QStringList left = {"line 1", "line 2", "line 3", "line 4"};
        QStringList right = {"line 1", "line two", "line 3", "line 3.5", "line 4"};

        DiffResult res = DiffEngine::computeDiff(left, right);
        QCOMPARE(res.diffCount, 2);
        QCOMPARE(res.modifiedCount, 1);
        QCOMPARE(res.insertedCount, 1);
        QCOMPARE(res.deletedCount, 0);
    }

    void testIgnoreOptions() {
        QStringList left = {"Hello   World", ""};
        QStringList right = {"hello world"};

        DiffOptions opts;
        opts.ignoreWhitespace = true;
        opts.ignoreCase = true;
        opts.ignoreBlankLines = true;

        DiffResult res = DiffEngine::computeDiff(left, right, opts);
        QCOMPARE(res.diffCount, 0);
    }

    void testInlineDiff() {
        auto [sL, sR] = DiffEngine::computeInlineDiff("int foo = 10;", "int foo = 42;");
        QCOMPARE(sL.size(), 1);
        QCOMPARE(sR.size(), 1);
        QCOMPARE(sL[0].start, 10);
        QCOMPARE(sL[0].length, 2);
    }

    void testDirCompare() {
        QTemporaryDir d1, d2;
        QVERIFY(d1.isValid() && d2.isValid());

        auto writeF = [](const QString& p, const QByteArray& content) {
            QFile f(p);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(content);
        };

        writeF(d1.filePath("same.txt"), "abc");
        writeF(d2.filePath("same.txt"), "abc");
        writeF(d1.filePath("diff.txt"), "111");
        writeF(d2.filePath("diff.txt"), "222");
        writeF(d1.filePath("only_left.txt"), "L");
        writeF(d2.filePath("only_right.txt"), "R");

        auto entries = DirCompareEngine::compareDirectories(d1.path(), d2.path());
        QCOMPARE(entries.size(), 4);
    }

    void testColorSchemes() {
        QStringList schemes = ColorSchemeManager::availableSchemes();
        QVERIFY(schemes.contains("Monokai"));
        QVERIFY(schemes.contains("VS Dark"));
        QVERIFY(schemes.contains("Solarized Light"));
        ColorScheme mon = ColorSchemeManager::loadScheme("Monokai");
        QVERIFY(mon.isDark);
        QCOMPARE(mon.background, QColor(0x27, 0x28, 0x22));
    }

    void testLineAndSubstitutionFilters() {
        QStringList left = {"2026-12-20 10:00:00 INFO user=alice", "value=100"};
        QStringList right = {"2026-12-20 14:30:00 INFO user=bob", "value=100"};
        DiffOptions opts;
        opts.lineFilterRegexes << "^\\d{4}-\\d{2}-\\d{2}.*";
        DiffResult res = DiffEngine::computeDiff(left, right, opts);
        QCOMPARE(res.diffCount, 0);

        QStringList sL = {"version_1_old"};
        QStringList sR = {"version_2_new"};
        DiffOptions sOpts;
        sOpts.substitutionFilters.append(qMakePair(QString("_\\d+_(old|new)"), QString("_VER")));
        DiffResult sRes = DiffEngine::computeDiff(sL, sR, sOpts);
        QCOMPARE(sRes.diffCount, 0);
    }

    void testArchiveDetection() {
        QTemporaryDir d;
        QVERIFY(d.isValid());
        QFile z(d.filePath("test.zip"));
        QVERIFY(z.open(QIODevice::WriteOnly));
        z.write("PK");
        z.close();
        QVERIFY(DirCompareEngine::isArchiveFile(z.fileName()));
        QVERIFY(!DirCompareEngine::isArchiveFile(d.filePath("missing.zip")));
    }

    void testUrlCommentsPreservedAndLargeDiffBounded() {
        DiffOptions opts;
        opts.ignoreComments = true;
        QCOMPARE(DiffEngine::normalizeLine("url = \"https://example.com/a\" // comment", opts).trimmed(),
                 QString("url = \"https://example.com/a\""));

        QStringList bigL, bigR;
        for (int i = 0; i < 2500; ++i) {
            bigL << QString("left_%1").arg(i);
            bigR << QString("right_%1").arg(i);
        }
        DiffResult res = DiffEngine::computeDiff(bigL, bigR);
        QVERIFY(res.diffCount >= 1);
    }

    void testMovedBlockAndDirModes() {
        QStringList left = {"alpha_func();", "keep_line_1;", "keep_line_2;"};
        QStringList right = {"keep_line_1;", "keep_line_2;", "alpha_func();"};
        DiffOptions opts;
        opts.detectMovedBlocks = true;
        DiffResult res = DiffEngine::computeDiff(left, right, opts);
        bool sawMoved = false;
        for (const auto& r : res.rows) {
            if (r.isMoved) { sawMoved = true; break; }
        }
        QVERIFY(sawMoved);

        QTemporaryDir d1, d2;
        QVERIFY(d1.isValid() && d2.isValid());
        QFile f1(d1.filePath("x.bin")), f2(d2.filePath("x.bin"));
        QVERIFY(f1.open(QIODevice::WriteOnly) && f2.open(QIODevice::WriteOnly));
        f1.write("AAAA");
        f2.write("BBBB");
        f1.close();
        f2.close();

        auto exRes = DirCompareEngine::compareDirectories(d1.path(), d2.path(), true, DirCompareMode::ExistenceOnly);
        QCOMPARE(exRes.size(), 1);
        QCOMPARE(exRes[0].status, DirEntryStatus::Identical);

        auto fullRes = DirCompareEngine::compareDirectories(d1.path(), d2.path(), true, DirCompareMode::FullContents);
        QCOMPARE(fullRes[0].status, DirEntryStatus::Different);
    }
};

QTEST_MAIN(TestDiffEngine)
#include "test_diff_engine.moc"
