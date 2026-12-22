#include "DiffEngine.hpp"

#include <QRegularExpression>
#include <QSet>
#include <algorithm>
#include <vector>

namespace winmerge {

QString DiffEngine::normalizeLine(const QString& line, const DiffOptions& opts) {
    QString s = line;
    for (const QString& rxStr : opts.lineFilterRegexes) {
        if (rxStr.isEmpty()) continue;
        const QRegularExpression re(rxStr);
        if (re.isValid() && re.match(s).hasMatch()) {
            return QStringLiteral("__LINMERGE_FILTERED_LINE__");
        }
    }
    for (const auto& sub : opts.substitutionFilters) {
        if (sub.first.isEmpty()) continue;
        const QRegularExpression re(sub.first);
        if (re.isValid()) {
            s.replace(re, sub.second);
        }
    }
    if (opts.ignoreComments) {
        int pos = 0;
        while ((pos = s.indexOf(QStringLiteral("//"), pos)) >= 0) {
            if (pos > 0 && s[pos - 1] == QLatin1Char(':')) {
                pos += 2;
                continue;  // Keep URLs like http://, https://, file://
            }
            s = s.left(pos);
            break;
        }
        const int hashCmt = s.indexOf(QLatin1Char('#'));
        if (hashCmt >= 0) s = s.left(hashCmt);
    }
    if (opts.ignoreNumbers) {
        static const QRegularExpression numRe(QStringLiteral("\\b\\d+(\\.\\d+)?\\b"));
        s.replace(numRe, QStringLiteral("#NUM#"));
    }
    if (opts.ignoreWhitespace) {
        s = s.simplified();
    }
    if (opts.ignoreCase) {
        s = s.toLower();
    }
    return s;
}

namespace {

enum class EditOp { Keep, Delete, Insert };

// Classic Myers O(ND) linear-space-friendly diff on pre-normalized string keys.
std::vector<EditOp> myersDiff(const QStringList& a, const QStringList& b) {
    const int n = static_cast<int>(a.size());
    const int m = static_cast<int>(b.size());
    const int maxD = n + m;
    if (maxD == 0) {
        return {};
    }

    const int offset = maxD;
    std::vector<int> v(2 * maxD + 1, 0);
    std::vector<std::vector<int>> trace;
    const int dLimit = std::min(maxD, 1200);
    trace.reserve(dLimit + 1);

    bool found = false;
    for (int d = 0; d <= dLimit; ++d) {
        trace.push_back(v);
        for (int k = -d; k <= d; k += 2) {
            int x = 0;
            if (k == -d || (k != d && v[offset + k - 1] < v[offset + k + 1])) {
                x = v[offset + k + 1];
            } else {
                x = v[offset + k - 1] + 1;
            }
            int y = x - k;
            while (x < n && y < m && a[x] == b[y]) {
                ++x;
                ++y;
            }
            v[offset + k] = x;
            if (x >= n && y >= m) {
                found = true;
                break;
            }
        }
        if (found) break;
    }

    if (!found) {
        std::vector<EditOp> fallback;
        fallback.reserve(n + m);
        int i = 0, j = 0;
        while (i < n && j < m && a[i] == b[j]) { fallback.push_back(EditOp::Keep); ++i; ++j; }
        int tail = 0;
        while (n - tail > i && m - tail > j && a[n - 1 - tail] == b[m - 1 - tail]) ++tail;
        for (int x = i; x < n - tail; ++x) fallback.push_back(EditOp::Delete);
        for (int y = j; y < m - tail; ++y) fallback.push_back(EditOp::Insert);
        for (int t = 0; t < tail; ++t) fallback.push_back(EditOp::Keep);
        return fallback;
    }

    std::vector<EditOp> ops;
    int x = n;
    int y = m;
    for (int d = static_cast<int>(trace.size()) - 1; d > 0; --d) {
        const auto& prev = trace[d];
        const int k = x - y;
        int prevK = 0;
        if (k == -d || (k != d && prev[offset + k - 1] < prev[offset + k + 1])) {
            prevK = k + 1;
        } else {
            prevK = k - 1;
        }
        const int prevX = prev[offset + prevK];
        const int prevY = prevX - prevK;

        while (x > prevX && y > prevY) {
            ops.push_back(EditOp::Keep);
            --x;
            --y;
        }
        if (x > prevX) {
            ops.push_back(EditOp::Delete);
            --x;
        } else if (y > prevY) {
            ops.push_back(EditOp::Insert);
            --y;
        }
    }
    while (x > 0 && y > 0) {
        ops.push_back(EditOp::Keep);
        --x;
        --y;
    }
    while (x > 0) {
        ops.push_back(EditOp::Delete);
        --x;
    }
    while (y > 0) {
        ops.push_back(EditOp::Insert);
        --y;
    }

    std::reverse(ops.begin(), ops.end());
    return ops;
}

}  // namespace

DiffResult DiffEngine::computeDiff(const QStringList& leftLines,
                                   const QStringList& rightLines,
                                   const DiffOptions& opts) {
    QStringList normA, normB;
    normA.reserve(leftLines.size());
    normB.reserve(rightLines.size());
    for (const auto& l : leftLines) normA.append(normalizeLine(l, opts));
    for (const auto& r : rightLines) normB.append(normalizeLine(r, opts));

    const auto ops = myersDiff(normA, normB);

    DiffResult result;
    int li = 0;
    int ri = 0;
    int idx = 0;
    const int totalOps = static_cast<int>(ops.size());

    while (idx < totalOps) {
        if (ops[idx] == EditOp::Keep) {
            int startL = li, startR = ri, cnt = 0;
            while (idx < totalOps && ops[idx] == EditOp::Keep) {
                DiffRow row{DiffOp::Equal, li, ri, -1};
                result.rows.append(row);
                ++li;
                ++ri;
                ++cnt;
                ++idx;
            }
            result.hunks.append(DiffHunk{DiffOp::Equal, startL, cnt, startR, cnt});
        } else {
            int startL = li, startR = ri;
            int delCnt = 0, insCnt = 0;
            while (idx < totalOps && ops[idx] != EditOp::Keep) {
                if (ops[idx] == EditOp::Delete) {
                    ++delCnt;
                    ++li;
                } else {
                    ++insCnt;
                    ++ri;
                }
                ++idx;
            }

            // Optionally ignore pure blank-line differences
            if (opts.ignoreBlankLines) {
                bool allBlank = true;
                for (int i = 0; i < delCnt && allBlank; ++i)
                    if (!leftLines[startL + i].trimmed().isEmpty()) allBlank = false;
                for (int i = 0; i < insCnt && allBlank; ++i)
                    if (!rightLines[startR + i].trimmed().isEmpty()) allBlank = false;
                if (allBlank) {
                    int maxC = std::max(delCnt, insCnt);
                    for (int i = 0; i < maxC; ++i) {
                        result.rows.append(DiffRow{
                            DiffOp::Equal,
                            i < delCnt ? startL + i : -1,
                            i < insCnt ? startR + i : -1,
                            -1
                        });
                    }
                    result.hunks.append(DiffHunk{DiffOp::Equal, startL, delCnt, startR, insCnt});
                    continue;
                }
            }

            DiffOp hunkOp = DiffOp::Modified;
            if (delCnt > 0 && insCnt == 0) {
                hunkOp = DiffOp::Deleted;
                ++result.deletedCount;
            } else if (insCnt > 0 && delCnt == 0) {
                hunkOp = DiffOp::Inserted;
                ++result.insertedCount;
            } else {
                hunkOp = DiffOp::Modified;
                ++result.modifiedCount;
            }

            const int hunkIdx = static_cast<int>(result.hunks.size());
            result.hunks.append(DiffHunk{hunkOp, startL, delCnt, startR, insCnt});
            ++result.diffCount;

            const int pairRows = std::max(delCnt, insCnt);
            for (int i = 0; i < pairRows; ++i) {
                result.rows.append(DiffRow{
                    hunkOp,
                    i < delCnt ? startL + i : -1,
                    i < insCnt ? startR + i : -1,
                    hunkIdx
                });
            }
        }
    }

    if (opts.detectMovedBlocks) {
        QSet<QString> delKeys;
        QSet<QString> insKeys;
        for (const auto& r : result.rows) {
            if (r.op == DiffOp::Equal) continue;
            if (r.leftLine >= 0 && r.leftLine < normA.size() && normA[r.leftLine].trimmed().size() >= 3) {
                delKeys.insert(normA[r.leftLine].trimmed());
            }
            if (r.rightLine >= 0 && r.rightLine < normB.size() && normB[r.rightLine].trimmed().size() >= 3) {
                insKeys.insert(normB[r.rightLine].trimmed());
            }
        }
        const QSet<QString> moved = delKeys.intersect(insKeys);
        if (!moved.isEmpty()) {
            for (auto& r : result.rows) {
                if (r.op == DiffOp::Equal) continue;
                const bool mL = (r.leftLine >= 0 && r.leftLine < normA.size() && moved.contains(normA[r.leftLine].trimmed()));
                const bool mR = (r.rightLine >= 0 && r.rightLine < normB.size() && moved.contains(normB[r.rightLine].trimmed()));
                if (mL || mR) r.isMoved = true;
            }
        }
    }

    return result;
}

QPair<QVector<InlineSpan>, QVector<InlineSpan>> DiffEngine::computeInlineDiff(
    const QString& left, const QString& right) {
    QVector<InlineSpan> leftSpans, rightSpans;
    if (left.isEmpty() && right.isEmpty()) return {leftSpans, rightSpans};

    struct Tok { int start; int len; QString text; };
    auto tokenize = [](const QString& s) {
        QVector<Tok> toks;
        int i = 0, n = static_cast<int>(s.size());
        while (i < n) {
            int st = i;
            if (s[i].isLetterOrNumber() || s[i] == QLatin1Char('_')) {
                while (i < n && (s[i].isLetterOrNumber() || s[i] == QLatin1Char('_'))) ++i;
            } else {
                ++i;
            }
            toks.append(Tok{st, i - st, s.mid(st, i - st)});
        }
        return toks;
    };

    const auto tL = tokenize(left);
    const auto tR = tokenize(right);
    QStringList sL, sR;
    sL.reserve(tL.size());
    sR.reserve(tR.size());
    for (const auto& t : tL) sL.append(t.text);
    for (const auto& t : tR) sR.append(t.text);

    const auto ops = myersDiff(sL, sR);
    int li = 0, ri = 0;
    auto pushSpan = [](QVector<InlineSpan>& vec, int start, int len) {
        if (!vec.isEmpty() && vec.back().start + vec.back().length == start) {
            vec.back().length += len;
        } else {
            vec.append(InlineSpan{start, len});
        }
    };

    for (const auto op : ops) {
        if (op == EditOp::Keep) {
            ++li;
            ++ri;
        } else if (op == EditOp::Delete) {
            if (li < tL.size()) pushSpan(leftSpans, tL[li].start, tL[li].len);
            ++li;
        } else {
            if (ri < tR.size()) pushSpan(rightSpans, tR[ri].start, tR[ri].len);
            ++ri;
        }
    }
    return {leftSpans, rightSpans};
}

}  // namespace winmerge
