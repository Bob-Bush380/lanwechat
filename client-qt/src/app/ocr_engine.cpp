#include "ocr_engine.hpp"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QStandardPaths>
#include <algorithm>
#include <array>
#include <cmath>

namespace lw::ocr {

namespace {

// Clean CJK spacing artifacts inserted by OCR engines while keeping Latin/digit spaces.
QString cleanOcrText(const QString& raw) {
    QString s = raw;
    s.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    s.replace(QLatin1Char('\r'), QLatin1Char('\n'));

    static const QRegularExpression reCjkSpace(
        QStringLiteral("([\\x{4E00}-\\x{9FFF}\\x{3400}-\\x{4DBF}\\x{3000}-\\x{303F}\\x{FF00}-\\x{FFEF}])"
                       "[ \\t]+"
                       "(?=[\\x{4E00}-\\x{9FFF}\\x{3400}-\\x{4DBF}\\x{3000}-\\x{303F}\\x{FF00}-\\x{FFEF}])"));
    static const QRegularExpression reTrailing(QStringLiteral("[ \\t]+$"));
    static const QRegularExpression reMultiSpaces(QStringLiteral("[ \\t]{2,}"));

    QStringList outLines;
    const QStringList lines = s.split(QLatin1Char('\n'));
    int blankRun = 0;
    for (QString line : lines) {
        line.replace(reTrailing, QString());
        line = line.trimmed();
        if (line.isEmpty()) {
            ++blankRun;
            if (blankRun <= 1 && !outLines.isEmpty()) outLines.append(QString());
            continue;
        }
        blankRun = 0;
        line.replace(reCjkSpace, QStringLiteral("\\1"));
        line.replace(reMultiSpaces, QStringLiteral(" "));
        outLines.append(line);
    }
    while (!outLines.isEmpty() && outLines.last().isEmpty()) outLines.removeLast();
    return outLines.join(QLatin1Char('\n')).trimmed();
}

// Compute quick image score for picking the better pass between preprocessed & raw / PSM modes.
double scoreOcrText(const QString& text, double avgConf = -1.0) {
    if (text.isEmpty()) return -1.0;
    int goodChars = 0;
    int weirdChars = 0;
    for (const QChar ch : text) {
        if (ch.isSpace()) continue;
        const ushort u = ch.unicode();
        const bool isCjk = (u >= 0x4E00 && u <= 0x9FFF) || (u >= 0x3400 && u <= 0x4DBF);
        if (ch.isLetterOrNumber() || isCjk || QStringLiteral(".,;:!?()[]{}<>-_=+/@#%&*\"'，。、；：！？（）【】“”‘’—…￥").contains(ch)) {
            ++goodChars;
        } else {
            ++weirdChars;
        }
    }
    double score = goodChars - weirdChars * 1.8;
    if (avgConf >= 0.0) score *= (0.45 + 0.55 * (std::clamp(avgConf, 0.0, 100.0) / 100.0));
    return score;
}

struct PrepTransform {
    int origW = 1;
    int origH = 1;
    double scaleX = 1.0;
    double scaleY = 1.0;
    int pad = 0;
};

struct RawWord {
    QString text;
    double x = 0.0;
    double y = 0.0;
    double w = 0.0;
    double h = 0.0;
    double conf = -1.0;
};

OcrBlock mapBoxToNormalized(const QString& text, double px, double py, double pw, double ph,
                            const PrepTransform& tr, int lineIndex) {
    const double ox = (px - tr.pad) / std::max(1e-6, tr.scaleX);
    const double oy = (py - tr.pad) / std::max(1e-6, tr.scaleY);
    const double ow = pw / std::max(1e-6, tr.scaleX);
    const double oh = ph / std::max(1e-6, tr.scaleY);
    const double nx1 = std::clamp(ox / std::max(1, tr.origW), 0.0, 1.0);
    const double ny1 = std::clamp(oy / std::max(1, tr.origH), 0.0, 1.0);
    const double nx2 = std::clamp((ox + ow) / std::max(1, tr.origW), 0.0, 1.0);
    const double ny2 = std::clamp((oy + oh) / std::max(1, tr.origH), 0.0, 1.0);
    OcrBlock blk;
    blk.text = text;
    blk.x = nx1;
    blk.y = ny1;
    blk.w = std::max(0.0, nx2 - nx1);
    blk.h = std::max(0.0, ny2 - ny1);
    blk.lineIndex = lineIndex;
    return blk;
}

// Merge words on the same visual line into tight selectable segments, splitting
// whenever a wide horizontal gap indicates a separate table column or distant field.
void appendMergedLineWords(const QVector<RawWord>& wordsInLine, const PrepTransform& tr,
                           int lineIndex, QVector<OcrBlock>& outBlocks, QStringList& outLines) {
    if (wordsInLine.isEmpty()) return;
    QVector<RawWord> words = wordsInLine;
    std::sort(words.begin(), words.end(), [](const RawWord& a, const RawWord& b) {
        return a.x < b.x;
    });

    QStringList lineParts;
    int segStart = 0;
    auto flushSeg = [&](int from, int to) {
        if (from >= to) return;
        double minX = words[from].x;
        double minY = words[from].y;
        double maxX = words[from].x + words[from].w;
        double maxY = words[from].y + words[from].h;
        QStringList segWords;
        for (int i = from; i < to; ++i) {
            minX = std::min(minX, words[i].x);
            minY = std::min(minY, words[i].y);
            maxX = std::max(maxX, words[i].x + words[i].w);
            maxY = std::max(maxY, words[i].y + words[i].h);
            segWords.append(words[i].text);
        }
        const QString segText = cleanOcrText(segWords.join(QLatin1Char(' ')));
        if (segText.isEmpty()) return;
        lineParts.append(segText);
        OcrBlock blk = mapBoxToNormalized(segText, minX, minY,
                                          std::max(1.0, maxX - minX),
                                          std::max(1.0, maxY - minY),
                                          tr, lineIndex);
        if (blk.w > 0.0005 && blk.h > 0.0005) outBlocks.append(blk);
    };

    for (int i = 1; i < words.size(); ++i) {
        const double prevEnd = words[i - 1].x + words[i - 1].w;
        const double gap = words[i].x - prevEnd;
        const double refH = std::max({10.0, words[i - 1].h, words[i].h});
        if (gap > refH * 1.8) {
            flushSeg(segStart, i);
            segStart = i;
        }
    }
    flushSeg(segStart, words.size());

    const QString fullLine = cleanOcrText(lineParts.join(QLatin1Char(' ')));
    if (!fullLine.isEmpty()) outLines.append(fullLine);
}

void sortBlocksReadingOrder(QVector<OcrBlock>& blocks) {
    if (blocks.size() <= 1) return;
    std::sort(blocks.begin(), blocks.end(), [](const OcrBlock& a, const OcrBlock& b) {
        const double cyA = a.y + a.h * 0.5;
        const double cyB = b.y + b.h * 0.5;
        const double tol = std::max(0.008, std::min(a.h, b.h) * 0.55);
        if (std::abs(cyA - cyB) > tol) return cyA < cyB;
        return a.x < b.x;
    });
    // Assign coherent lineIndex values by vertical overlap.
    int curLine = 0;
    double prevCy = blocks[0].y + blocks[0].h * 0.5;
    double prevH = blocks[0].h;
    blocks[0].lineIndex = 0;
    for (int i = 1; i < blocks.size(); ++i) {
        const double cy = blocks[i].y + blocks[i].h * 0.5;
        const double tol = std::max(0.008, std::min(prevH, blocks[i].h) * 0.55);
        if (std::abs(cy - prevCy) > tol) {
            ++curLine;
            prevCy = cy;
            prevH = blocks[i].h;
        } else {
            prevCy = (prevCy + cy) * 0.5;
            prevH = std::max(prevH, blocks[i].h);
        }
        blocks[i].lineIndex = curLine;
    }
}

// Preprocess screenshot/photo to boost OCR accuracy:
// 1. Grayscale conversion.
// 2. Dark-mode auto-inversion (light text on dark background -> dark text on white).
// 3. Adaptive upscaling for small screenshots/snippets.
// 4. Percentile linear contrast stretch (2%-98%).
// 5. Subtle unsharp mask for crisp strokes.
// 6. Quiet white border padding (24 px).
QImage preprocessImage(const QImage& src, PrepTransform& tr) {
    tr = PrepTransform{};
    if (src.isNull()) return {};
    tr.origW = std::max(1, src.width());
    tr.origH = std::max(1, src.height());

    // Convert with white background if image has transparency.
    QImage flat(src.size(), QImage::Format_RGB32);
    flat.fill(Qt::white);
    {
        QImage srcArgb = src.convertToFormat(QImage::Format_ARGB32);
        for (int y = 0; y < src.height(); ++y) {
            const QRgb* in = reinterpret_cast<const QRgb*>(srcArgb.constScanLine(y));
            QRgb* out = reinterpret_cast<QRgb*>(flat.scanLine(y));
            for (int x = 0; x < src.width(); ++x) {
                const int a = qAlpha(in[x]);
                if (a >= 255) {
                    out[x] = in[x];
                } else {
                    const int r = (qRed(in[x]) * a + 255 * (255 - a)) / 255;
                    const int g = (qGreen(in[x]) * a + 255 * (255 - a)) / 255;
                    const int b = (qBlue(in[x]) * a + 255 * (255 - a)) / 255;
                    out[x] = qRgb(r, g, b);
                }
            }
        }
    }

    QImage gray = flat.convertToFormat(QImage::Format_Grayscale8);

    // Upscale small images so character heights hit ~32-48px sweet spot for LSTM OCR.
    const int w0 = gray.width();
    const int h0 = gray.height();
    const int maxDim = std::max(w0, h0);
    double scale = 1.0;
    if (maxDim < 600) scale = 3.0;
    else if (maxDim < 1200) scale = 2.0;
    else if (h0 < 400) scale = 2.0;
    if (scale > 1.0) {
        const double cap = 3600.0 / std::max(1, maxDim);
        scale = std::min(scale, cap);
        if (scale > 1.15) {
            gray = gray.scaled(qRound(w0 * scale), qRound(h0 * scale),
                               Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        }
    }

    const int w = gray.width();
    const int h = gray.height();
    std::array<uint64_t, 256> hist{};
    uint64_t sumLuma = 0;
    const uint64_t total = uint64_t(w) * uint64_t(h);
    for (int y = 0; y < h; ++y) {
        const uchar* row = gray.constScanLine(y);
        for (int x = 0; x < w; ++x) {
            const uchar v = row[x];
            ++hist[v];
            sumLuma += v;
        }
    }

    const double meanLuma = total > 0 ? double(sumLuma) / double(total) : 255.0;
    const bool invertDark = meanLuma < 118.0;

    // Sample border pixels as an extra dark-mode signal (e.g. dark bubble with bright text).
    uint64_t borderSum = 0;
    uint64_t borderCount = 0;
    for (int x = 0; x < w; ++x) {
        borderSum += gray.constScanLine(0)[x];
        borderSum += gray.constScanLine(h - 1)[x];
        borderCount += 2;
    }
    const double borderMean = borderCount > 0 ? double(borderSum) / double(borderCount) : meanLuma;
    const bool shouldInvert = invertDark || (borderMean < 95.0 && meanLuma < 150.0);

    // Find 2% and 98% percentiles for clean contrast stretching.
    int lowP = 0, highP = 255;
    uint64_t acc = 0;
    for (int i = 0; i < 256; ++i) {
        acc += hist[i];
        if (acc >= total * 2 / 100) { lowP = i; break; }
    }
    acc = 0;
    for (int i = 255; i >= 0; --i) {
        acc += hist[i];
        if (acc >= total * 2 / 100) { highP = i; break; }
    }
    const int span = std::max(16, highP - lowP);

    QImage stretched(w, h, QImage::Format_Grayscale8);
    for (int y = 0; y < h; ++y) {
        const uchar* srcRow = gray.constScanLine(y);
        uchar* dstRow = stretched.scanLine(y);
        for (int x = 0; x < w; ++x) {
            int v = (int(srcRow[x]) - lowP) * 255 / span;
            v = std::clamp(v, 0, 255);
            if (shouldInvert) v = 255 - v;
            dstRow[x] = uchar(v);
        }
    }

    // Gentle 3x3 unsharp mask to crisp up anti-aliased strokes.
    QImage sharp = stretched;
    if (w >= 4 && h >= 4 && w * h <= 14000000) {
        const int amountNum = 6; // 0.6
        for (int y = 1; y < h - 1; ++y) {
            const uchar* p0 = stretched.constScanLine(y - 1);
            const uchar* p1 = stretched.constScanLine(y);
            const uchar* p2 = stretched.constScanLine(y + 1);
            uchar* out = sharp.scanLine(y);
            for (int x = 1; x < w - 1; ++x) {
                const int blur = (p0[x - 1] + 2 * p0[x] + p0[x + 1] +
                                  2 * p1[x - 1] + 4 * p1[x] + 2 * p1[x + 1] +
                                  p2[x - 1] + 2 * p2[x] + p2[x + 1]) >> 4;
                const int v = p1[x] + ((p1[x] - blur) * amountNum) / 10;
                out[x] = uchar(std::clamp(v, 0, 255));
            }
        }
    }

    // Add 24px white quiet zone around the image.
    constexpr int pad = 24;
    tr.scaleX = double(w) / double(tr.origW);
    tr.scaleY = double(h) / double(tr.origH);
    tr.pad = pad;
    QImage padded(w + pad * 2, h + pad * 2, QImage::Format_Grayscale8);
    padded.fill(255);
    for (int y = 0; y < h; ++y) {
        std::copy_n(sharp.constScanLine(y), w, padded.scanLine(y + pad) + pad);
    }
    return padded;
}

QString findExecutable(const QStringList& names, const QStringList& extraDirs = {}) {
    for (const QString& dir : extraDirs) {
        for (const QString& n : names) {
            const QString candidate = QDir(dir).filePath(n);
            if (QFileInfo::exists(candidate) && QFileInfo(candidate).isExecutable()) {
                return candidate;
            }
        }
    }
    for (const QString& n : names) {
        const QString found = QStandardPaths::findExecutable(n);
        if (!found.isEmpty()) return found;
    }
    return {};
}

// Engine 1: RapidOCR-json (PaddleOCR ONNX CLI) — best accuracy for Chinese + English.
OcrResult tryRapidOcr(const QString& imagePath, const PrepTransform& tr) {
    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList searchDirs = {
        appDir,
        QDir(appDir).filePath(QStringLiteral("ocr")),
        QDir(appDir).filePath(QStringLiteral("tools/ocr")),
        QDir::home().filePath(QStringLiteral(".local/bin")),
    };
#ifdef Q_OS_WIN
    const QStringList names = {QStringLiteral("RapidOCR-json.exe"),
                               QStringLiteral("rapidocr-json.exe"),
                               QStringLiteral("RapidOCR.exe")};
#else
    const QStringList names = {QStringLiteral("RapidOCR-json"),
                               QStringLiteral("rapidocr-json"),
                               QStringLiteral("rapidocr")};
#endif
    const QString exe = findExecutable(names, searchDirs);
    if (exe.isEmpty()) return {};

    QProcess proc;
    proc.setWorkingDirectory(QFileInfo(exe).absolutePath());
    proc.start(exe, {QStringLiteral("--image_path=") + imagePath,
                     QStringLiteral("--ensure_ascii=0")});
    if (!proc.waitForStarted(3000)) return {};
    if (!proc.waitForFinished(25000)) {
        proc.kill();
        proc.waitForFinished(1000);
        return {};
    }

    const QString out = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
    QStringList lines;
    QVector<OcrBlock> blocks;
    // RapidOCR-json prints JSON objects line-by-line (last line contains code/data).
    const QStringList rawLines = out.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (int i = rawLines.size() - 1; i >= 0; --i) {
        QJsonParseError err{};
        const QJsonDocument doc = QJsonDocument::fromJson(rawLines[i].toUtf8(), &err);
        if (err.error != QJsonParseError::NoError || !doc.isObject()) continue;
        const QJsonObject obj = doc.object();
        const int code = obj.value(QStringLiteral("code")).toInt(-1);
        if (code == 100 && obj.value(QStringLiteral("data")).isArray()) {
            const QJsonArray arr = obj.value(QStringLiteral("data")).toArray();
            int idx = 0;
            for (const auto& item : arr) {
                const QJsonObject o = item.toObject();
                const QString t = cleanOcrText(o.value(QStringLiteral("text")).toString());
                if (t.isEmpty()) continue;
                lines.append(t);
                const QJsonArray box = o.value(QStringLiteral("box")).toArray();
                if (box.size() >= 4) {
                    double minX = 1e18, minY = 1e18, maxX = -1e18, maxY = -1e18;
                    for (const auto& ptVal : box) {
                        const QJsonArray pt = ptVal.toArray();
                        if (pt.size() < 2) continue;
                        const double px = pt[0].toDouble();
                        const double py = pt[1].toDouble();
                        minX = std::min(minX, px);
                        minY = std::min(minY, py);
                        maxX = std::max(maxX, px);
                        maxY = std::max(maxY, py);
                    }
                    if (maxX > minX && maxY > minY) {
                        OcrBlock blk = mapBoxToNormalized(t, minX, minY, maxX - minX, maxY - minY, tr, idx++);
                        if (blk.w > 0.0005 && blk.h > 0.0005) blocks.append(blk);
                    }
                }
            }
            sortBlocksReadingOrder(blocks);
            OcrResult res;
            res.ok = true;
            res.engine = QStringLiteral("RapidOCR");
            res.blocks = blocks;
            if (!blocks.isEmpty()) {
                QStringList ordered;
                int curLine = -1;
                for (const auto& b : blocks) {
                    if (ordered.isEmpty() || b.lineIndex != curLine) {
                        ordered.append(b.text);
                        curLine = b.lineIndex;
                    } else {
                        ordered.last() += QStringLiteral(" ") + b.text;
                    }
                }
                res.text = cleanOcrText(ordered.join(QLatin1Char('\n')));
            } else {
                res.text = cleanOcrText(lines.join(QLatin1Char('\n')));
            }
            return res;
        }
        if (code == 101) {
            OcrResult res;
            res.ok = true;
            res.engine = QStringLiteral("RapidOCR");
            res.text.clear();
            return res;
        }
    }
    return {};
}

struct TessPass {
    QString text;
    QVector<OcrBlock> blocks;
    double avgConf = -1.0;
};

// Helper for running Tesseract and extracting word bounding boxes + confidence from TSV.
TessPass runTesseractTsv(const QString& exe, const QString& imagePath,
                         const QString& lang, int psm, const PrepTransform& tr) {
    TessPass pass;
    QProcess proc;
    QStringList args = {imagePath, QStringLiteral("stdout"),
                        QStringLiteral("--oem"), QStringLiteral("1"),
                        QStringLiteral("--psm"), QString::number(psm),
                        QStringLiteral("-c"), QStringLiteral("preserve_interword_spaces=1"),
                        QStringLiteral("tsv")};
    if (!lang.isEmpty()) {
        args.prepend(lang);
        args.prepend(QStringLiteral("-l"));
    }
    proc.start(exe, args);
    if (!proc.waitForStarted(3000)) return pass;
    if (!proc.waitForFinished(25000)) {
        proc.kill();
        proc.waitForFinished(1000);
        return pass;
    }
    if (proc.exitCode() != 0) return pass;

    const QString tsv = QString::fromUtf8(proc.readAllStandardOutput());
    const QStringList rows = tsv.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    if (rows.size() <= 1) return pass;

    // Group words by (block, par, line) in order of appearance.
    QVector<QVector<RawWord>> lineGroups;
    QMap<QString, int> lineIdxMap;
    double confSum = 0.0;
    int confCount = 0;

    for (int i = 1; i < rows.size(); ++i) {
        const QStringList cols = rows[i].split(QLatin1Char('\t'));
        if (cols.size() < 12) continue;
        const int level = cols[0].toInt();
        if (level != 5) continue; // word level
        const double conf = cols[10].toDouble();
        const QString word = cols[11].trimmed();
        if (word.isEmpty() || conf < 0.0) continue;
        const double left = cols[6].toDouble();
        const double top = cols[7].toDouble();
        const double width = cols[8].toDouble();
        const double height = cols[9].toDouble();
        const QString key = cols[2] + QLatin1Char('_') + cols[3] + QLatin1Char('_') + cols[4];
        auto it = lineIdxMap.find(key);
        int gi = -1;
        if (it == lineIdxMap.end()) {
            gi = lineGroups.size();
            lineIdxMap.insert(key, gi);
            lineGroups.append(QVector<RawWord>());
        } else {
            gi = it.value();
        }
        lineGroups[gi].append(RawWord{word, left, top, width, height, conf});
        confSum += conf;
        ++confCount;
    }

    QStringList lines;
    for (int gi = 0; gi < lineGroups.size(); ++gi) {
        appendMergedLineWords(lineGroups[gi], tr, gi, pass.blocks, lines);
    }
    sortBlocksReadingOrder(pass.blocks);
    pass.avgConf = confCount > 0 ? confSum / confCount : -1.0;
    pass.text = cleanOcrText(lines.join(QLatin1Char('\n')));
    return pass;
}

QString pickTesseractLang(const QString& exe) {
    QProcess proc;
    proc.start(exe, {QStringLiteral("--list-langs")});
    if (!proc.waitForStarted(2000) || !proc.waitForFinished(5000)) return QStringLiteral("eng");
    const QString out = QString::fromUtf8(proc.readAllStandardOutput()) + QLatin1Char('\n') +
                        QString::fromUtf8(proc.readAllStandardError());
    const bool hasChiSim = out.contains(QStringLiteral("chi_sim"));
    const bool hasChiTra = out.contains(QStringLiteral("chi_tra"));
    const bool hasEng = out.contains(QStringLiteral("eng"));
    if (hasChiSim && hasEng) return QStringLiteral("chi_sim+eng");
    if (hasChiSim) return QStringLiteral("chi_sim");
    if (hasChiTra && hasEng) return QStringLiteral("chi_tra+eng");
    if (hasChiTra) return QStringLiteral("chi_tra");
    return QStringLiteral("eng");
}

// Engine 2: Tesseract 5 LSTM CLI — cross-platform (Linux Kylin V10/V11 + Windows).
OcrResult tryTesseract(const QString& prepPath, const PrepTransform& prepTr,
                       const QString& rawPath, const PrepTransform& rawTr,
                       bool allowEngOnlyFallback) {
    const QString appDir = QCoreApplication::applicationDirPath();
    QStringList extraDirs = {
        QDir(appDir).filePath(QStringLiteral("tesseract")),
        QDir(appDir).filePath(QStringLiteral("ocr")),
    };
#ifdef Q_OS_WIN
    extraDirs << QStringLiteral("C:/Program Files/Tesseract-OCR")
              << QStringLiteral("C:/Program Files (x86)/Tesseract-OCR");
    const QString exe = findExecutable({QStringLiteral("tesseract.exe")}, extraDirs);
#else
    extraDirs << QStringLiteral("/usr/bin") << QStringLiteral("/usr/local/bin");
    const QString exe = findExecutable({QStringLiteral("tesseract")}, extraDirs);
#endif
    if (exe.isEmpty()) return {};

    const QString lang = pickTesseractLang(exe);
    // On Windows, if Tesseract is missing Chinese language packs, let WinRT OCR handle it first.
    if (!allowEngOnlyFallback && !lang.contains(QStringLiteral("chi"))) return {};

    // Try PSM 6 (uniform text block) and PSM 3 (auto page layout), keep higher-scoring result.
    TessPass best = runTesseractTsv(exe, prepPath, lang, 6, prepTr);
    double bestScore = scoreOcrText(best.text, best.avgConf);

    TessPass psm3 = runTesseractTsv(exe, prepPath, lang, 3, prepTr);
    const double s3 = scoreOcrText(psm3.text, psm3.avgConf);
    if (s3 > bestScore + 1.5) {
        best = psm3;
        bestScore = s3;
    }

    // If preprocessed pass is sparse/low-confidence, retry with original image.
    if (best.text.isEmpty() || (best.avgConf >= 0.0 && best.avgConf < 68.0)) {
        TessPass rawPass = runTesseractTsv(exe, rawPath, lang, 6, rawTr);
        const double sr = scoreOcrText(rawPass.text, rawPass.avgConf);
        if (sr > bestScore + 1.0) {
            best = rawPass;
            bestScore = sr;
        }
    }

    OcrResult res;
    res.ok = true;
    res.engine = QStringLiteral("Tesseract (%1)").arg(lang);
    res.text = best.text;
    res.blocks = best.blocks;
    return res;
}

#ifdef Q_OS_WIN
// Engine 3: Windows 10/11 built-in offline WinRT OcrEngine via PowerShell (zero extra dependencies).
OcrResult tryWindowsWinRtOcr(const QString& imagePath, const PrepTransform& tr) {
    static const char* kScript = R"PS(
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Runtime.WindowsRuntime
$null = [Windows.Storage.StorageFile,Windows.Storage,ContentType=WindowsRuntime]
$null = [Windows.Graphics.Imaging.BitmapDecoder,Windows.Graphics.Imaging,ContentType=WindowsRuntime]
$null = [Windows.Graphics.Imaging.SoftwareBitmap,Windows.Graphics.Imaging,ContentType=WindowsRuntime]
$null = [Windows.Media.Ocr.OcrEngine,Windows.Foundation,ContentType=WindowsRuntime]
$null = [Windows.Globalization.Language,Windows.Globalization,ContentType=WindowsRuntime]
$asTaskGeneric = ([System.WindowsRuntimeSystemExtensions].GetMethods() | Where-Object {
    $_.Name -eq 'AsTask' -and $_.GetParameters().Count -eq 1 -and
    $_.GetParameters()[0].ParameterType.Name -eq 'IAsyncOperation`1'
})[0]
Function Await($WinRtTask, $ResultType) {
    $asTask = $asTaskGeneric.MakeGenericMethod($ResultType)
    $netTask = $asTask.Invoke($null, @($WinRtTask))
    $netTask.Wait(-1) | Out-Null
    $netTask.Result
}
$path = $env:LANWECHAT_OCR_PATH
$file = Await ([Windows.Storage.StorageFile]::GetFileFromPathAsync($path)) ([Windows.Storage.StorageFile])
$stream = Await ($file.OpenAsync([Windows.Storage.FileAccessMode]::Read)) ([Windows.Storage.Streams.IRandomAccessStream])
$decoder = Await ([Windows.Graphics.Imaging.BitmapDecoder]::CreateAsync($stream)) ([Windows.Graphics.Imaging.BitmapDecoder])
$bitmap = Await ($decoder.GetSoftwareBitmapAsync()) ([Windows.Graphics.Imaging.SoftwareBitmap])
$engine = $null
foreach ($tag in @('zh-Hans-CN', 'zh-Hans', 'zh-CN', 'zh-Hant-TW', 'en-US')) {
    $lang = New-Object Windows.Globalization.Language($tag)
    if ([Windows.Media.Ocr.OcrEngine]::IsLanguageSupported($lang)) {
        $engine = [Windows.Media.Ocr.OcrEngine]::TryCreateFromLanguage($lang)
        if ($engine) { break }
    }
}
if (-not $engine) {
    $engine = [Windows.Media.Ocr.OcrEngine]::TryCreateFromUserProfileLanguages()
}
if (-not $engine) { throw 'NO_ENGINE' }
$result = Await ($engine.RecognizeAsync($bitmap)) ([Windows.Media.Ocr.OcrResult])
$outLines = @()
foreach ($line in $result.Lines) {
    $words = @()
    foreach ($w in $line.Words) {
        $r = $w.BoundingRect
        $words += @{ t = $w.Text; x = [double]$r.X; y = [double]$r.Y; w = [double]$r.Width; h = [double]$r.Height }
    }
    $outLines += @{ text = $line.Text; words = $words }
}
ConvertTo-Json -InputObject $outLines -Compress -Depth 4
)PS";

    QProcess proc;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("LANWECHAT_OCR_PATH"), QDir::toNativeSeparators(imagePath));
    proc.setProcessEnvironment(env);
    proc.start(QStringLiteral("powershell.exe"),
               {QStringLiteral("-NoProfile"), QStringLiteral("-NonInteractive"),
                QStringLiteral("-ExecutionPolicy"), QStringLiteral("Bypass"),
                QStringLiteral("-Command"), QString::fromUtf8(kScript)});
    if (!proc.waitForStarted(4000)) return {};
    if (!proc.waitForFinished(25000)) {
        proc.kill();
        proc.waitForFinished(1000);
        return {};
    }
    if (proc.exitCode() != 0) return {};

    const QString rawJson = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
    OcrResult res;
    res.ok = true;
    res.engine = QStringLiteral("Windows OCR");
    if (rawJson.isEmpty()) return res;

    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(rawJson.toUtf8(), &err);
    QJsonArray linesArr;
    if (err.error == QJsonParseError::NoError) {
        if (doc.isArray()) linesArr = doc.array();
        else if (doc.isObject()) linesArr.append(doc.object());
    }
    if (!linesArr.isEmpty()) {
        QStringList textLines;
        for (int li = 0; li < linesArr.size(); ++li) {
            const QJsonObject lo = linesArr[li].toObject();
            const QJsonArray wArr = lo.value(QStringLiteral("words")).toArray();
            QVector<RawWord> words;
            for (const auto& wv : wArr) {
                const QJsonObject wo = wv.toObject();
                const QString wt = wo.value(QStringLiteral("t")).toString().trimmed();
                if (wt.isEmpty()) continue;
                words.append(RawWord{wt,
                                     wo.value(QStringLiteral("x")).toDouble(),
                                     wo.value(QStringLiteral("y")).toDouble(),
                                     wo.value(QStringLiteral("w")).toDouble(),
                                     wo.value(QStringLiteral("h")).toDouble(),
                                     -1.0});
            }
            if (!words.isEmpty()) {
                appendMergedLineWords(words, tr, li, res.blocks, textLines);
            } else {
                const QString lt = cleanOcrText(lo.value(QStringLiteral("text")).toString());
                if (!lt.isEmpty()) textLines.append(lt);
            }
        }
        sortBlocksReadingOrder(res.blocks);
        res.text = cleanOcrText(textLines.join(QLatin1Char('\n')));
    } else {
        res.text = cleanOcrText(rawJson);
    }
    return res;
}
#endif

} // namespace

OcrResult recognizeFile(const QString& localImagePath) {
    OcrResult out;
    const QFileInfo fi(localImagePath);
    if (!fi.exists() || !fi.isFile()) {
        out.error = QStringLiteral("找不到要识别的图片文件");
        return out;
    }

    const QImage src(localImagePath);
    if (src.isNull()) {
        out.error = QStringLiteral("无法读取图片内容，请确认文件格式有效");
        return out;
    }

    // Write preprocessed lossless PNG into temp dir for maximum recognition accuracy.
    QString prepPath = QDir::tempPath() + QStringLiteral("/lanwechat_ocr_%1.png")
                                              .arg(QDateTime::currentMSecsSinceEpoch());
    PrepTransform rawTr;
    rawTr.origW = std::max(1, src.width());
    rawTr.origH = std::max(1, src.height());
    rawTr.scaleX = 1.0;
    rawTr.scaleY = 1.0;
    rawTr.pad = 0;

    PrepTransform prepTr;
    const QImage prep = preprocessImage(src, prepTr);
    const bool hasPrep = !prep.isNull() && prep.save(prepPath, "PNG");
    const QString targetPath = hasPrep ? prepPath : localImagePath;
    const PrepTransform& targetTr = hasPrep ? prepTr : rawTr;

    struct Cleanup {
        bool active = false;
        QString path;
        ~Cleanup() {
            if (active && !path.isEmpty()) QFile::remove(path);
        }
    } cleanup{hasPrep, prepPath};

    // 1) Local RapidOCR / PaddleOCR CLI (highest Chinese + English accuracy if bundled)
    OcrResult rapid = tryRapidOcr(targetPath, targetTr);
    if (rapid.ok) {
        if (rapid.text.isEmpty() && hasPrep) {
            const OcrResult rapidRaw = tryRapidOcr(localImagePath, rawTr);
            if (rapidRaw.ok && !rapidRaw.text.isEmpty()) return rapidRaw;
        }
        return rapid;
    }

    // 2) Tesseract 5 LSTM with Chinese + English language pack
    OcrResult tess = tryTesseract(targetPath, targetTr, localImagePath, rawTr, /*allowEngOnlyFallback=*/false);
    if (tess.ok) return tess;

#ifdef Q_OS_WIN
    // 3) Windows 10/11 built-in offline WinRT OCR (supports zh-Hans-CN out of the box)
    OcrResult win = tryWindowsWinRtOcr(targetPath, targetTr);
    if (win.ok) {
        if (win.text.isEmpty() && hasPrep) {
            const OcrResult winRaw = tryWindowsWinRtOcr(localImagePath, rawTr);
            if (winRaw.ok && !winRaw.text.isEmpty()) return winRaw;
        }
        return win;
    }
#endif

    // 4) Fallback to Tesseract even if only English pack is installed
    OcrResult tessFallback = tryTesseract(targetPath, targetTr, localImagePath, rawTr, /*allowEngOnlyFallback=*/true);
    if (tessFallback.ok) return tessFallback;

    out.error = QStringLiteral(
        "未检测到本地 OCR 引擎。\n"
        "• 银河麒麟 / Linux 请安装：sudo apt install tesseract-ocr tesseract-ocr-chi-sim\n"
        "• Windows 10/11 也可安装中文 OCR 语言包，或在程序旁 ocr/ 目录放置 RapidOCR-json");
    return out;
}

} // namespace lw::ocr
