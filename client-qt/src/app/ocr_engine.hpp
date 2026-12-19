#pragma once

#include <QString>
#include <QVector>

namespace lw::ocr {

struct OcrBlock {
    QString text;
    // Normalized coordinates in [0, 1] relative to the original image dimensions.
    double x = 0.0;
    double y = 0.0;
    double w = 0.0;
    double h = 0.0;
    int lineIndex = 0;
};

struct OcrResult {
    bool ok = false;
    QString text;
    QString engine;
    QString error;
    QVector<OcrBlock> blocks;
};

// Runs offline OCR on the given local image file.
// Uses image preprocessing (dark-mode inversion, adaptive upscaling, unsharp mask,
// percentile contrast stretch, white quiet border) and picks the highest-accuracy
// available local engine: RapidOCR-json / PaddleOCR CLI -> Tesseract 5 (chi_sim+eng)
// -> Windows built-in WinRT OCR (Windows 10/11).
// Safe to call from a worker thread.
OcrResult recognizeFile(const QString& localImagePath);

} // namespace lw::ocr
