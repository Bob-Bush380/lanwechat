#include "overlays.hpp"
#include "ui_common.hpp"
#include "models.hpp"
#include "third_party/qrcodegen/qrcodegen.hpp"

#include <QApplication>
#include <QAbstractButton>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QImageReader>
#include <QInputDialog>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QListWidget>
#include <QMenu>
#include <QMouseEvent>
#include <QPageLayout>
#include <QPageSize>
#include <QPainter>
#include <QPainterPath>
#include <QPdfWriter>
#include <QPlainTextEdit>
#include <QPointer>
#include <QProcess>
#include <QProcessEnvironment>
#include <QPushButton>
#include <QResizeEvent>
#include <QScreen>
#include <QSpinBox>
#include <QStandardPaths>
#include <QStyleOptionComboBox>
#include <QStyleOptionSpinBox>
#include <QStylePainter>
#include <QTimer>
#include <QToolButton>
#include <QTransform>
#include <QVBoxLayout>
#include <QUrl>
#include <QWheelEvent>
#include <QWindow>
#include <cmath>

#ifdef LANWECHAT_HAS_PRINTSUPPORT
#include <QPrinter>
#include <QPrinterInfo>
#endif

#ifdef Q_OS_WIN
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#endif

namespace lanwechat::ui {

// ---------- ImageViewer ----------

class ImageCanvas : public QWidget {
public:
    enum class EditTool { None, Pen, Rect, Arrow, Mosaic, Text };

    struct EditMark {
        EditTool tool = EditTool::Pen;
        QColor color = QColor("#FA5151");
        double stroke = 4.0;
        QVector<QPointF> pts;
        QString text;
    };

    struct OcrToken {
        int lineIndex = 0;
        QRectF rect; // renderedImage() coordinates
        QString text;
    };

    explicit ImageCanvas(QWidget* parent = nullptr) : QWidget(parent) {
        setMouseTracking(true);
        setCursor(Qt::OpenHandCursor);
        setFocusPolicy(Qt::StrongFocus);
        setContextMenuPolicy(Qt::DefaultContextMenu);
        setMinimumSize(320, 240);
    }

    void setImage(const QPixmap& pm) {
        original_ = pm;
        image_ = pm;
        mosaicImage_ = QImage();
        marks_.clear();
        clearOcrTokens();
        drawing_ = false;
        bakedDirty_ = false;
        rotation_ = 0;
        fit_ = true;
        offset_ = QPointF();
        recalcFit();
        update();
    }
    bool isNull() const { return image_.isNull(); }
    const QPixmap& image() const { return image_; }
    int rotation() const { return rotation_; }
    bool isEditMode() const { return editMode_; }
    EditTool editTool() const { return editTool_; }
    const QColor& editColor() const { return editColor_; }
    bool hasEdits() const { return bakedDirty_ || !marks_.isEmpty(); }
    bool canUndo() const { return !marks_.isEmpty(); }
    void setDarkTheme(bool dark) {
        if (darkTheme_ == dark) return;
        darkTheme_ = dark;
        update();
    }

    void setEditMode(bool enabled) {
        editMode_ = enabled;
        drawing_ = false;
        if (editMode_ && editTool_ == EditTool::None) editTool_ = EditTool::Pen;
        if (editMode_) ocrSelecting_ = false;
        setCursor(editMode_ ? Qt::CrossCursor : Qt::OpenHandCursor);
        update();
    }
    void setEditTool(EditTool t) {
        editTool_ = t;
        if (t != EditTool::None && !editMode_) setEditMode(true);
        update();
    }
    void setEditColor(const QColor& c) { editColor_ = c; }

    void undo() {
        if (!marks_.isEmpty()) {
            marks_.removeLast();
            update();
        }
    }

    void restoreOriginal() {
        if (original_.isNull()) return;
        image_ = original_;
        mosaicImage_ = QImage();
        marks_.clear();
        drawing_ = false;
        bakedDirty_ = false;
        update();
    }

    void commitEdits() {
        if (image_.isNull() || marks_.isEmpty()) return;
        QImage base = image_.toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
        {
            QPainter p(&base);
            p.setRenderHint(QPainter::Antialiasing, true);
            p.setRenderHint(QPainter::SmoothPixmapTransform, true);
            paintMarks(p);
        }
        image_ = QPixmap::fromImage(base);
        mosaicImage_ = QImage();
        marks_.clear();
        bakedDirty_ = true;
        update();
    }

    QImage renderedImage() const {
        if (image_.isNull()) return {};
        QImage out = image_.toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
        if (!marks_.isEmpty()) {
            QPainter p(&out);
            p.setRenderHint(QPainter::Antialiasing, true);
            p.setRenderHint(QPainter::SmoothPixmapTransform, true);
            paintMarks(p);
        }
        if (rotation_ != 0) {
            QTransform tr;
            tr.rotate(rotation_);
            out = out.transformed(tr, Qt::SmoothTransformation);
        }
        return out;
    }

    void rotate() {
        rotation_ = (rotation_ + 90) % 360;
        clearOcrTokens();
        if (fit_) recalcFit();
        offset_ = QPointF();
        update();
    }
    void toggleActualSize() {
        if (fit_) {
            fit_ = false;
            zoom_ = 1.0;
            offset_ = QPointF();
        } else {
            fit_ = true;
            recalcFit();
        }
        update();
        notifyZoom();
    }
    void fitToWindow() {
        fit_ = true;
        recalcFit();
        update();
        notifyZoom();
    }
    int zoomPercent() const { return qRound(zoom_ * 100.0); }
    QRectF imageDisplayRect() const {
        if (image_.isNull()) return {};
        const QSizeF sz = rotatedSize() * zoom_;
        const QPointF center(width() / 2.0, height() / 2.0);
        return QRectF(center - QPointF(sz.width() / 2.0, sz.height() / 2.0) + offset_, sz);
    }

    static bool isCjkOrFullwidth(QChar ch) {
        const ushort u = ch.unicode();
        return (u >= 0x4E00 && u <= 0x9FFF) ||
               (u >= 0x3400 && u <= 0x4DBF) ||
               (u >= 0x3000 && u <= 0x303F) ||
               (u >= 0xFF00 && u <= 0xFFEF);
    }

    static QString joinTokens(const QVector<OcrToken>& tokens, int fromIdx, int toIdx) {
        if (tokens.isEmpty() || fromIdx < 0 || toIdx < 0) return {};
        const int lo = qBound(0, qMin(fromIdx, toIdx), tokens.size() - 1);
        const int hi = qBound(0, qMax(fromIdx, toIdx), tokens.size() - 1);
        QString out;
        int prevLine = -1;
        QChar prevTail;
        for (int i = lo; i <= hi; ++i) {
            const auto& t = tokens.at(i);
            const QString txt = t.text.trimmed();
            if (txt.isEmpty()) continue;
            if (prevLine < 0) {
                out += txt;
            } else if (t.lineIndex != prevLine) {
                out += QLatin1Char('\n');
                out += txt;
            } else {
                const QChar head = txt.at(0);
                const bool tight = isCjkOrFullwidth(prevTail) || isCjkOrFullwidth(head) ||
                                   QStringLiteral(",.;:!?)]}%'\"").contains(head) ||
                                   QStringLiteral("([{'\"/\\").contains(prevTail);
                if (!tight) out += QLatin1Char(' ');
                out += txt;
            }
            prevLine = t.lineIndex;
            prevTail = txt.at(txt.size() - 1);
        }
        return out;
    }

    void setOcrTokens(const QVector<OcrToken>& tokens) {
        ocrTokens_ = tokens;
        ocrSelectMode_ = !ocrTokens_.isEmpty();
        ocrSelecting_ = false;
        selStartIdx_ = -1;
        selEndIdx_ = -1;
        update();
        if (onOcrSelectionChanged) onOcrSelectionChanged();
    }
    void clearOcrSelection() {
        selStartIdx_ = -1;
        selEndIdx_ = -1;
        update();
        if (onOcrSelectionChanged) onOcrSelectionChanged();
    }
    void clearOcrTokens() {
        ocrTokens_.clear();
        ocrSelectMode_ = false;
        ocrSelecting_ = false;
        selStartIdx_ = -1;
        selEndIdx_ = -1;
        if (!editMode_) setCursor(Qt::OpenHandCursor);
        update();
        if (onOcrSelectionChanged) onOcrSelectionChanged();
    }
    bool isOcrSelectMode() const { return ocrSelectMode_; }
    bool hasOcrTokens() const { return !ocrTokens_.isEmpty(); }
    bool hasOcrSelection() const {
        return !ocrTokens_.isEmpty() && selStartIdx_ >= 0 && selEndIdx_ >= 0;
    }
    QString selectedOcrText() const {
        if (!hasOcrSelection()) return {};
        return joinTokens(ocrTokens_, selStartIdx_, selEndIdx_);
    }
    QString allOcrText() const {
        if (ocrTokens_.isEmpty()) return {};
        return joinTokens(ocrTokens_, 0, ocrTokens_.size() - 1);
    }
    void selectAllOcrTokens() {
        if (ocrTokens_.isEmpty()) return;
        selStartIdx_ = 0;
        selEndIdx_ = ocrTokens_.size() - 1;
        update();
        if (onOcrSelectionChanged) onOcrSelectionChanged();
    }

    std::function<void(int)> onZoomChanged;
    std::function<void(const QPoint&)> onContextMenu;
    std::function<void()> onMarksChanged;
    std::function<void(const QPoint&)> onWindowDrag;
    std::function<void()> onResized;
    std::function<void()> onOcrSelectionChanged;

protected:
    QSizeF rotatedSize() const {
        QSizeF s = image_.size();
        if (rotation_ == 90 || rotation_ == 270) s.transpose();
        return s;
    }
    void recalcFit() {
        if (image_.isNull() || width() <= 0 || height() <= 0) return;
        const QSizeF s = rotatedSize();
        const double sx = (width() - 48.0) / s.width();
        const double sy = (height() - 48.0) / s.height();
        zoom_ = qBound(0.05, qMin(sx, sy), 1.0);
        offset_ = QPointF();
    }
    void notifyZoom() {
        if (onZoomChanged) onZoomChanged(zoomPercent());
    }
    double baseStroke() const {
        if (image_.isNull()) return 4.0;
        const double dim = qMax(image_.width(), image_.height());
        return qBound(2.5, dim / 260.0, 14.0);
    }
    QPointF widgetToImage(const QPointF& pos) const {
        const QPointF center(width() / 2.0, height() / 2.0);
        const QPointF d = (pos - (center + offset_)) / zoom_;
        QPointF unrot = d;
        if (rotation_ == 90) unrot = QPointF(d.y(), -d.x());
        else if (rotation_ == 180) unrot = QPointF(-d.x(), -d.y());
        else if (rotation_ == 270) unrot = QPointF(-d.y(), d.x());
        return QPointF(unrot.x() + image_.width() / 2.0, unrot.y() + image_.height() / 2.0);
    }
    void ensureMosaic() const {
        if (!mosaicImage_.isNull() || image_.isNull()) return;
        const int block = qMax(10, qMax(image_.width(), image_.height()) / 60);
        const int mw = qMax(1, image_.width() / block);
        const int mh = qMax(1, image_.height() / block);
        const QImage tiny = image_.toImage().scaled(mw, mh, Qt::IgnoreAspectRatio, Qt::FastTransformation);
        mosaicImage_ = tiny.scaled(image_.size(), Qt::IgnoreAspectRatio, Qt::FastTransformation);
    }
    void paintMarks(QPainter& p) const {
        for (const auto& m : marks_) {
            if (m.pts.isEmpty()) continue;
            p.save();
            switch (m.tool) {
                case EditTool::Pen: {
                    p.setPen(QPen(m.color, m.stroke, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                    p.setBrush(Qt::NoBrush);
                    if (m.pts.size() == 1) {
                        p.drawPoint(m.pts.first());
                    } else {
                        for (int i = 1; i < m.pts.size(); ++i)
                            p.drawLine(m.pts[i - 1], m.pts[i]);
                    }
                    break;
                }
                case EditTool::Rect: {
                    if (m.pts.size() < 2) break;
                    p.setPen(QPen(m.color, m.stroke, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
                    p.setBrush(Qt::NoBrush);
                    p.drawRect(QRectF(m.pts.first(), m.pts.last()).normalized());
                    break;
                }
                case EditTool::Arrow: {
                    if (m.pts.size() < 2) break;
                    const QPointF a = m.pts.first();
                    const QPointF b = m.pts.last();
                    const double dx = b.x() - a.x();
                    const double dy = b.y() - a.y();
                    const double len = std::hypot(dx, dy);
                    if (len < 2.0) break;
                    const double head = qBound(m.stroke * 3.0, len * 0.25, m.stroke * 5.2);
                    const double angle = std::atan2(dy, dx);
                    const QPointF p1 = b - QPointF(std::cos(angle - 0.45) * head,
                                                   std::sin(angle - 0.45) * head);
                    const QPointF p2 = b - QPointF(std::cos(angle + 0.45) * head,
                                                   std::sin(angle + 0.45) * head);
                    p.setPen(QPen(m.color, m.stroke, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                    p.drawLine(a, b);
                    p.setBrush(m.color);
                    p.setPen(Qt::NoPen);
                    QPolygonF tri;
                    tri << b << p1 << p2;
                    p.drawPolygon(tri);
                    break;
                }
                case EditTool::Mosaic: {
                    ensureMosaic();
                    if (mosaicImage_.isNull()) break;
                    QBrush brush(mosaicImage_);
                    p.setPen(QPen(brush, m.stroke * 5.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                    p.setBrush(Qt::NoBrush);
                    if (m.pts.size() == 1) {
                        p.drawPoint(m.pts.first());
                    } else {
                        for (int i = 1; i < m.pts.size(); ++i)
                            p.drawLine(m.pts[i - 1], m.pts[i]);
                    }
                    break;
                }
                case EditTool::Text: {
                    if (m.text.isEmpty()) break;
                    QFont f = p.font();
                    f.setPixelSize(qRound(qBound(18.0, m.stroke * 6.0, 72.0)));
                    f.setBold(true);
                    p.setFont(f);
                    p.setPen(QColor(0, 0, 0, 140));
                    p.drawText(m.pts.first() + QPointF(1.5, 1.5), m.text);
                    p.setPen(m.color);
                    p.drawText(m.pts.first(), m.text);
                    break;
                }
                case EditTool::None:
                    break;
            }
            p.restore();
        }
    }

    int hitOcrToken(const QPointF& widgetPos, qreal maxWidgetDist = 10.0) const {
        if (!ocrSelectMode_ || ocrTokens_.isEmpty() || zoom_ <= 0.0) return -1;
        const QRectF disp = imageDisplayRect();
        const QPointF imgPt((widgetPos.x() - disp.left()) / zoom_,
                            (widgetPos.y() - disp.top()) / zoom_);
        const qreal pad = 3.0 / zoom_;
        for (int i = 0; i < ocrTokens_.size(); ++i) {
            if (ocrTokens_.at(i).rect.adjusted(-pad, -pad, pad, pad).contains(imgPt)) {
                return i;
            }
        }
        const qreal maxImgDist = maxWidgetDist / zoom_;
        const qreal maxDist2 = maxImgDist * maxImgDist;
        int bestIdx = -1;
        qreal bestScore = maxDist2;
        for (int i = 0; i < ocrTokens_.size(); ++i) {
            const QRectF& r = ocrTokens_.at(i).rect;
            const qreal cx = qBound(r.left(), imgPt.x(), r.right());
            const qreal cy = qBound(r.top(), imgPt.y(), r.bottom());
            const qreal dx = imgPt.x() - cx;
            const qreal dy = (imgPt.y() - cy) * 1.8; // favor tokens on the same line
            const qreal d2 = dx * dx + dy * dy;
            if (d2 <= bestScore) {
                bestScore = d2;
                bestIdx = i;
            }
        }
        return bestIdx;
    }

    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.fillRect(rect(), darkTheme_ ? QColor("#0E0E10") : QColor("#F0F1F4"));
        if (image_.isNull()) {
            p.setPen(darkTheme_ ? QColor("#8E8E93") : QColor("#7F7F87"));
            QFont f = p.font();
            f.setPixelSize(13);
            p.setFont(f);
            p.drawText(rect(), Qt::AlignCenter, QStringLiteral("图片无法显示"));
            return;
        }
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);
        p.setRenderHint(QPainter::Antialiasing, true);
        const QSizeF sz = rotatedSize() * zoom_;
        const QPointF center(width() / 2.0, height() / 2.0);
        const QRectF target(center - QPointF(sz.width() / 2.0, sz.height() / 2.0) + offset_, sz);
        p.save();
        p.translate(target.center());
        p.rotate(rotation_);
        const QSizeF img = image_.size() * zoom_;
        p.drawPixmap(QRectF(-img.width() / 2.0, -img.height() / 2.0, img.width(), img.height()),
                     image_, QRectF(image_.rect()));
        if (!marks_.isEmpty()) {
            p.scale(zoom_, zoom_);
            p.translate(-image_.width() / 2.0, -image_.height() / 2.0);
            paintMarks(p);
        }
        p.restore();

        if (ocrSelectMode_ && !ocrTokens_.isEmpty()) {
            const int lo = hasOcrSelection() ? qMin(selStartIdx_, selEndIdx_) : -1;
            const int hi = hasOcrSelection() ? qMax(selStartIdx_, selEndIdx_) : -1;
            for (int i = 0; i < ocrTokens_.size(); ++i) {
                const QRectF& r = ocrTokens_.at(i).rect;
                const QRectF wr(target.left() + r.x() * zoom_,
                                target.top() + r.y() * zoom_,
                                r.width() * zoom_,
                                r.height() * zoom_);
                const bool selected = (i >= lo && i <= hi);
                if (selected) {
                    p.setPen(QPen(QColor(7, 193, 96, 190), 1.0));
                    p.setBrush(QColor(7, 193, 96, 86));
                    p.drawRoundedRect(wr.adjusted(-1, -1, 1, 1), 3, 3);
                } else {
                    p.setPen(QPen(QColor(7, 193, 96, 55), 1.0));
                    p.setBrush(QColor(7, 193, 96, 16));
                    p.drawRoundedRect(wr, 2, 2);
                }
            }
        }
    }
    void resizeEvent(QResizeEvent*) override {
        if (fit_) {
            recalcFit();
            notifyZoom();
        }
        if (onResized) onResized();
    }
    void wheelEvent(QWheelEvent* e) override {
        if (image_.isNull()) return;
        const double factor = e->angleDelta().y() > 0 ? 1.12 : 1.0 / 1.12;
        const double next = qBound(0.1, zoom_ * factor, 8.0);
        if (qFuzzyCompare(next, zoom_)) return;
        const QPointF pos = e->position();
        const QPointF center(width() / 2.0, height() / 2.0);
        const QPointF imgPoint = (pos - center - offset_) / zoom_;
        offset_ = pos - center - imgPoint * next;
        zoom_ = next;
        fit_ = false;
        update();
        notifyZoom();
    }
    void mousePressEvent(QMouseEvent* e) override {
        if (e->button() == Qt::LeftButton && !editMode_ &&
            !(e->modifiers() & Qt::ShiftModifier) &&
            (image_.isNull() || !imageDisplayRect().contains(e->position()))) {
            if (onWindowDrag) {
                onWindowDrag(e->globalPosition().toPoint());
                return;
            }
        }
        if (image_.isNull()) return;
        if (e->button() == Qt::LeftButton && !editMode_ && ocrSelectMode_ &&
            !(e->modifiers() & Qt::ShiftModifier)) {
            const int hit = hitOcrToken(e->position(), 12.0);
            if (hit >= 0) {
                ocrSelecting_ = true;
                selStartIdx_ = hit;
                selEndIdx_ = hit;
                setCursor(Qt::IBeamCursor);
                update();
                if (onOcrSelectionChanged) onOcrSelectionChanged();
                return;
            }
            if (hasOcrSelection()) {
                selStartIdx_ = -1;
                selEndIdx_ = -1;
                update();
                if (onOcrSelectionChanged) onOcrSelectionChanged();
            }
        }
        if (e->button() == Qt::MiddleButton ||
            (e->button() == Qt::LeftButton && (!editMode_ || (e->modifiers() & Qt::ShiftModifier)))) {
            dragging_ = true;
            last_ = e->pos();
            setCursor(Qt::ClosedHandCursor);
            return;
        }
        if (e->button() == Qt::LeftButton && editMode_) {
            const QPointF pt = widgetToImage(e->position());
            if (editTool_ == EditTool::Text) {
                bool ok = false;
                const QString txt = QInputDialog::getText(
                    this, QStringLiteral("添加文字"), QStringLiteral("输入标注文字："),
                    QLineEdit::Normal, QString(), &ok);
                if (ok && !txt.trimmed().isEmpty()) {
                    EditMark m;
                    m.tool = EditTool::Text;
                    m.color = editColor_;
                    m.stroke = baseStroke();
                    m.pts << pt;
                    m.text = txt.trimmed();
                    marks_.append(m);
                    if (onMarksChanged) onMarksChanged();
                    update();
                }
                return;
            }
            drawing_ = true;
            EditMark m;
            m.tool = editTool_;
            m.color = editColor_;
            m.stroke = baseStroke();
            m.pts << pt << pt;
            marks_.append(m);
            if (onMarksChanged) onMarksChanged();
            update();
        }
    }
    void mouseMoveEvent(QMouseEvent* e) override {
        if (ocrSelecting_) {
            const int hit = hitOcrToken(e->position(), 96.0);
            if (hit >= 0 && hit != selEndIdx_) {
                selEndIdx_ = hit;
                update();
                if (onOcrSelectionChanged) onOcrSelectionChanged();
            }
            return;
        }
        if (dragging_) {
            offset_ += e->pos() - last_;
            last_ = e->pos();
            update();
            return;
        }
        if (drawing_ && !marks_.isEmpty()) {
            const QPointF pt = widgetToImage(e->position());
            auto& m = marks_.last();
            if (m.tool == EditTool::Pen || m.tool == EditTool::Mosaic) {
                m.pts.append(pt);
            } else {
                if (m.pts.size() < 2) m.pts.append(pt);
                else m.pts[1] = pt;
            }
            update();
            return;
        }
        if (!editMode_ && ocrSelectMode_) {
            setCursor(hitOcrToken(e->position(), 8.0) >= 0 ? Qt::IBeamCursor : Qt::OpenHandCursor);
        }
    }
    void mouseReleaseEvent(QMouseEvent* e) override {
        Q_UNUSED(e);
        if (ocrSelecting_) {
            ocrSelecting_ = false;
            if (onOcrSelectionChanged) onOcrSelectionChanged();
        }
        if (dragging_) {
            dragging_ = false;
            setCursor(editMode_ ? Qt::CrossCursor
                                : (ocrSelectMode_ && hitOcrToken(e->position(), 8.0) >= 0 ? Qt::IBeamCursor
                                                                                          : Qt::OpenHandCursor));
        }
        if (drawing_) {
            drawing_ = false;
            if (onMarksChanged) onMarksChanged();
            update();
        }
    }
    void mouseDoubleClickEvent(QMouseEvent* e) override {
        if (editMode_) return;
        if (ocrSelectMode_ && e->button() == Qt::LeftButton) {
            const int hit = hitOcrToken(e->position(), 8.0);
            if (hit >= 0) {
                const int targetLine = ocrTokens_.at(hit).lineIndex;
                int first = hit;
                int last = hit;
                while (first > 0 && ocrTokens_.at(first - 1).lineIndex == targetLine) --first;
                while (last + 1 < ocrTokens_.size() && ocrTokens_.at(last + 1).lineIndex == targetLine) ++last;
                selStartIdx_ = first;
                selEndIdx_ = last;
                update();
                if (onOcrSelectionChanged) onOcrSelectionChanged();
                return;
            }
        }
        toggleActualSize();
    }
    void contextMenuEvent(QContextMenuEvent* e) override {
        if (onContextMenu) onContextMenu(e->globalPos());
    }

private:
    QPixmap original_;
    QPixmap image_;
    mutable QImage mosaicImage_;
    double zoom_ = 1.0;
    int rotation_ = 0;
    bool fit_ = true;
    QPointF offset_;
    bool dragging_ = false;
    bool editMode_ = false;
    bool drawing_ = false;
    bool bakedDirty_ = false;
    EditTool editTool_ = EditTool::Pen;
    QColor editColor_ = QColor("#FA5151");
    QVector<EditMark> marks_;
    QVector<OcrToken> ocrTokens_;
    bool ocrSelectMode_ = false;
    bool ocrSelecting_ = false;
    int selStartIdx_ = -1;
    int selEndIdx_ = -1;
    bool darkTheme_ = false;
    QPoint last_;
};

ImageViewer::ImageViewer(const QStringList& paths, int index, const QString& title, QWidget* parent)
    : QDialog(parent), index_(qBound(0, index, qMax(0, paths.size() - 1))), baseTitle_(title) {
    for (const auto& p : paths) {
        ImageViewerItem it;
        it.path = p;
        it.title = QFileInfo(p).fileName();
        items_.append(it);
    }
    initUi(title, parent);
}

ImageViewer::ImageViewer(const QVector<ImageViewerItem>& items, int index, const QString& title,
                         QWidget* parent)
    : QDialog(parent),
      items_(items),
      index_(qBound(0, index, qMax(0, items.size() - 1))),
      baseTitle_(title) {
    initUi(title, parent);
}

void ImageViewer::initUi(const QString& title, QWidget* parent) {
    setWindowFlags(Qt::Dialog | Qt::FramelessWindowHint);
    setAttribute(Qt::WA_DeleteOnClose, true);
    setAttribute(Qt::WA_TranslucentBackground, true);
    setModal(false);
    setMinimumSize(640, 440);
    setWindowTitle(title);

    QScreen* screen = parent ? parent->screen() : QGuiApplication::primaryScreen();
    const QRect avail = screen ? screen->availableGeometry() : QRect(0, 0, 1280, 800);
    const QSize sz(qMin(1080, int(avail.width() * 0.88)), qMin(760, int(avail.height() * 0.88)));
    resize(sz);

    outerLayout_ = new QVBoxLayout(this);
    outerLayout_->setContentsMargins(10, 10, 10, 10);
    auto* frame = new QFrame(this);
    frame_ = frame;
    frame->setObjectName(QStringLiteral("ViewerFrame"));
    outerLayout_->addWidget(frame);

    auto* root = new QVBoxLayout(frame);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    titleBar_ = new QWidget(frame);
    titleBar_->setObjectName(QStringLiteral("ViewerTitleBar"));
    titleBar_->setFixedHeight(50);
    auto* bl = new QHBoxLayout(titleBar_);
    bl->setContentsMargins(16, 0, 10, 0);
    bl->setSpacing(4);
    titleLabel_ = new QLabel(title, titleBar_);
    titleLabel_->setMinimumWidth(60);
    titleLabel_->setMaximumWidth(280);
    bl->addWidget(titleLabel_, 0, Qt::AlignVCenter);
    counterLabel_ = new QLabel(titleBar_);
    counterLabel_->setObjectName(QStringLiteral("ViewerCounter"));
    bl->addWidget(counterLabel_, 0, Qt::AlignVCenter);
    bl->addStretch(1);

    auto addBtn = [&](const QString& text, const QString& tip, bool textMode = false,
                      bool checkable = false) {
        auto* b = new QToolButton(titleBar_);
        b->setText(text);
        b->setToolTip(tip);
        b->setAccessibleName(tip);
        b->setCheckable(checkable);
        b->setFixedHeight(30);
        if (textMode)
            b->setMinimumWidth(44);
        else
            b->setFixedWidth(30);
        b->setCursor(Qt::PointingHandCursor);
        b->setProperty("textMode", textMode);
        topBarBtns_.append(b);
        bl->addWidget(b);
        return b;
    };

    ocrBtn_ = addBtn(QStringLiteral("提取文字"), QStringLiteral("识别图片中的文字 (OCR)"), true, true);
    editBtn_ = addBtn(QStringLiteral("编辑"), QStringLiteral("修改图片 / 标注"), true, true);
    auto* rotateBtn = addBtn(QStringLiteral("↻"), QStringLiteral("顺时针旋转 90° (R)"));
    auto* actualBtn = addBtn(QStringLiteral("1:1"), QStringLiteral("原始尺寸 / 适应窗口"), true);
    auto* copyBtn = addBtn(QStringLiteral("复制"), QStringLiteral("复制图片 (Ctrl+C)"), true);
    auto* forwardBtn = addBtn(QStringLiteral("转发"), QStringLiteral("转发给好友或群聊"), true);
    auto* printBtn = addBtn(QStringLiteral("打印"), QStringLiteral("打印预览与打印 (Ctrl+P)"), true);
    locateBtn_ = addBtn(QStringLiteral("定位"), QStringLiteral("定位到聊天位置"), true);
    auto* sysBtn = addBtn(QStringLiteral("打开"), QStringLiteral("使用系统默认方式打开"), true);
    auto* saveBtn = addBtn(QStringLiteral("↓"), QStringLiteral("另存为… (Ctrl+S)"));

    maxBtn_ = new QToolButton(titleBar_);
    maxBtn_->setFixedSize(30, 30);
    maxBtn_->setToolTip(QStringLiteral("最大化 / 还原"));
    maxBtn_->setCursor(Qt::PointingHandCursor);
    bl->addWidget(maxBtn_);

    closeBtn_ = new QToolButton(titleBar_);
    closeBtn_->setFixedSize(30, 30);
    closeBtn_->setToolTip(QStringLiteral("关闭 (Esc)"));
    closeBtn_->setCursor(Qt::PointingHandCursor);
    bl->addWidget(closeBtn_);
    root->addWidget(titleBar_);

    // Inline editor sub-toolbar (hidden until editBtn_ is toggled)
    editBar_ = new QWidget(frame);
    editBar_->setObjectName(QStringLiteral("ViewerEditBar"));
    editBar_->setFixedHeight(44);
    auto* el = new QHBoxLayout(editBar_);
    el->setContentsMargins(16, 0, 16, 0);
    el->setSpacing(6);

    auto addTool = [&](const QString& label, const QString& tip, ImageCanvas::EditTool tool) {
        auto* b = new QToolButton(editBar_);
        b->setText(label);
        b->setToolTip(tip);
        b->setCheckable(true);
        b->setFixedHeight(28);
        b->setCursor(Qt::PointingHandCursor);
        b->setProperty("editTool", int(tool));
        connect(b, &QToolButton::clicked, this, [this, tool]() {
            canvas_->setEditTool(tool);
            syncEditToolbar();
        });
        toolBtns_.append(b);
        el->addWidget(b);
        return b;
    };
    addTool(QStringLiteral("画笔"), QStringLiteral("自由画笔"), ImageCanvas::EditTool::Pen);
    addTool(QStringLiteral("矩形"), QStringLiteral("矩形框选"), ImageCanvas::EditTool::Rect);
    addTool(QStringLiteral("箭头"), QStringLiteral("箭头标注"), ImageCanvas::EditTool::Arrow);
    addTool(QStringLiteral("马赛克"), QStringLiteral("马赛克遮挡"), ImageCanvas::EditTool::Mosaic);
    addTool(QStringLiteral("文字"), QStringLiteral("点击图片添加文字"), ImageCanvas::EditTool::Text);

    el->addSpacing(8);
    const QList<QColor> palette = {QColor("#FA5151"), QColor("#07C160"), QColor("#10AEFF"),
                                   QColor("#FFBE00"), QColor("#FFFFFF")};
    for (const auto& c : palette) {
        auto* cb = new QToolButton(editBar_);
        cb->setFixedSize(20, 20);
        cb->setCheckable(true);
        cb->setCursor(Qt::PointingHandCursor);
        cb->setProperty("swatchColor", c.name());
        connect(cb, &QToolButton::clicked, this, [this, c]() {
            canvas_->setEditColor(c);
            syncEditToolbar();
        });
        colorBtns_.append(cb);
        el->addWidget(cb);
    }

    el->addStretch(1);

    auto addEditAction = [&](const QString& label, auto slot, bool primary = false) {
        auto* b = new QToolButton(editBar_);
        b->setText(label);
        b->setFixedHeight(28);
        b->setCursor(Qt::PointingHandCursor);
        connect(b, &QToolButton::clicked, this, slot);
        if (primary)
            editDoneBtn_ = b;
        else
            editActionBtns_.append(b);
        el->addWidget(b);
        return b;
    };
    addEditAction(QStringLiteral("撤销"), [this]() { canvas_->undo(); });
    addEditAction(QStringLiteral("还原"), [this]() { canvas_->restoreOriginal(); });
    addEditAction(
        QStringLiteral("完成修改"),
        [this]() {
            canvas_->commitEdits();
            toggleEditMode(false);
            Toast::showMessage(this, QStringLiteral("修改已应用，可复制、转发或另存为"));
        },
        true);
    editBar_->hide();
    root->addWidget(editBar_);

    auto* bodyRow = new QHBoxLayout();
    bodyRow->setContentsMargins(0, 0, 0, 0);
    bodyRow->setSpacing(0);

    auto* canvas = new ImageCanvas(frame);
    canvas_ = canvas;
    bodyRow->addWidget(canvas, 1);

    // Side OCR extraction drawer (hidden until "提取文字" is triggered)
    ocrPanel_ = new QWidget(frame);
    ocrPanel_->setObjectName(QStringLiteral("ViewerOcrPanel"));
    ocrPanel_->setFixedWidth(332);
    auto* ocrLay = new QVBoxLayout(ocrPanel_);
    ocrLay->setContentsMargins(14, 12, 14, 14);
    ocrLay->setSpacing(10);

    auto* ocrHead = new QHBoxLayout();
    ocrTitleLabel_ = new QLabel(QStringLiteral("识别文字"), ocrPanel_);
    ocrHead->addWidget(ocrTitleLabel_);
    ocrHead->addStretch(1);
    ocrStatusLabel_ = new QLabel(QString(), ocrPanel_);
    ocrHead->addWidget(ocrStatusLabel_);
    ocrCloseBtn_ = new QToolButton(ocrPanel_);
    ocrCloseBtn_->setFixedSize(24, 24);
    ocrCloseBtn_->setToolTip(QStringLiteral("收起文字识别"));
    ocrCloseBtn_->setCursor(Qt::PointingHandCursor);
    connect(ocrCloseBtn_, &QToolButton::clicked, this, [this]() {
        ocrPanel_->hide();
        if (canvas_) canvas_->clearOcrTokens();
        if (ocrBtn_) {
            QSignalBlocker blk(ocrBtn_);
            ocrBtn_->setChecked(false);
        }
        updateHintLabel();
    });
    ocrHead->addWidget(ocrCloseBtn_);
    ocrLay->addLayout(ocrHead);

    ocrEdit_ = new QPlainTextEdit(ocrPanel_);
    ocrEdit_->setPlaceholderText(QStringLiteral("识别结果将显示在这里，也可以直接在左侧图片上划选文字"));
    ocrLay->addWidget(ocrEdit_, 1);

    auto* ocrFoot = new QHBoxLayout();
    ocrFoot->setSpacing(8);
    ocrRetryBtn_ = new QPushButton(QStringLiteral("重新识别"), ocrPanel_);
    ocrRetryBtn_->setCursor(Qt::PointingHandCursor);
    ocrRetryBtn_->setFixedHeight(32);
    connect(ocrRetryBtn_, &QPushButton::clicked, this, &ImageViewer::startOcrRecognition);
    ocrFoot->addWidget(ocrRetryBtn_);
    ocrFoot->addStretch(1);

    ocrCopySelBtn_ = new QPushButton(QStringLiteral("复制选中"), ocrPanel_);
    ocrCopySelBtn_->setCursor(Qt::PointingHandCursor);
    ocrCopySelBtn_->setFixedHeight(32);
    ocrCopySelBtn_->setEnabled(false);
    connect(ocrCopySelBtn_, &QPushButton::clicked, this, &ImageViewer::copyOcrSelection);
    ocrFoot->addWidget(ocrCopySelBtn_);

    ocrCopyBtn_ = new QPushButton(QStringLiteral("复制全部"), ocrPanel_);
    ocrCopyBtn_->setCursor(Qt::PointingHandCursor);
    ocrCopyBtn_->setFixedHeight(32);
    connect(ocrCopyBtn_, &QPushButton::clicked, this, [this]() {
        if (!ocrEdit_) return;
        const QString text = ocrEdit_->toPlainText().trimmed();
        if (text.isEmpty()) {
            Toast::showMessage(this, QStringLiteral("暂无可复制的识别文字"), 1);
            return;
        }
        QApplication::clipboard()->setText(text);
        Toast::showMessage(this, QStringLiteral("已复制识别文字到剪贴板"));
    });
    ocrFoot->addWidget(ocrCopyBtn_);
    ocrLay->addLayout(ocrFoot);

    ocrPanel_->hide();
    bodyRow->addWidget(ocrPanel_);
    root->addLayout(bodyRow, 1);

    hintLabel_ = new QLabel(
        QStringLiteral("按住顶部栏或空白背景拖动窗口 · 滚轮缩放 · 拖动图片平移 · 右键更多操作 · 双击 1:1"),
        frame);
    hintLabel_->setObjectName(QStringLiteral("ViewerHintBar"));
    hintLabel_->setAlignment(Qt::AlignCenter);
    hintLabel_->setFixedHeight(30);
    root->addWidget(hintLabel_);

    auto addNav = [&](const QString& text, const QString& tip) {
        auto* b = new QToolButton(canvas);
        b->setText(text);
        b->setToolTip(tip);
        b->setAccessibleName(tip);
        b->setFixedSize(40, 40);
        b->setCursor(Qt::PointingHandCursor);
        b->raise();
        return b;
    };
    prevBtn_ = addNav(QStringLiteral("‹"), QStringLiteral("上一张 (←)"));
    nextBtn_ = addNav(QStringLiteral("›"), QStringLiteral("下一张 (→)"));
    prevBtn_->hide();
    nextBtn_->hide();

    titleBar_->installEventFilter(this);
    titleLabel_->installEventFilter(this);
    counterLabel_->installEventFilter(this);
    hintLabel_->installEventFilter(this);

    connect(ocrBtn_, &QToolButton::clicked, this, [this](bool checked) {
        if (checked) {
            extractTextCurrent();
        } else {
            if (ocrPanel_) ocrPanel_->hide();
            if (canvas_) canvas_->clearOcrTokens();
            updateHintLabel();
        }
    });
    connect(editBtn_, &QToolButton::toggled, this, &ImageViewer::toggleEditMode);
    connect(rotateBtn, &QToolButton::clicked, canvas, &ImageCanvas::rotate);
    connect(actualBtn, &QToolButton::clicked, canvas, &ImageCanvas::toggleActualSize);
    connect(copyBtn, &QToolButton::clicked, this, &ImageViewer::copyCurrent);
    connect(forwardBtn, &QToolButton::clicked, this, &ImageViewer::forwardCurrent);
    connect(printBtn, &QToolButton::clicked, this, &ImageViewer::printCurrent);
    connect(locateBtn_, &QToolButton::clicked, this, &ImageViewer::locateCurrent);
    connect(sysBtn, &QToolButton::clicked, this, &ImageViewer::openWithSystemDefault);
    connect(saveBtn, &QToolButton::clicked, this, &ImageViewer::saveCurrent);
    connect(maxBtn_, &QToolButton::clicked, this, &ImageViewer::toggleMaximizeRestore);
    connect(closeBtn_, &QToolButton::clicked, this, &QDialog::accept);
    connect(prevBtn_, &QToolButton::clicked, this, [this]() { showImage(index_ - 1); });
    connect(nextBtn_, &QToolButton::clicked, this, [this]() { showImage(index_ + 1); });
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, &ImageViewer::applyTheme);

    canvas->onZoomChanged = [actualBtn](int pct) {
        actualBtn->setToolTip(QStringLiteral("缩放 %1% · 点击切换 1:1").arg(pct));
    };
    canvas->onContextMenu = [this](const QPoint& gp) { showContextMenu(gp); };
    canvas->onWindowDrag = [this](const QPoint& gp) { beginWindowDrag(gp); };
    canvas->onOcrSelectionChanged = [this]() {
        const bool hasSel = canvas_ && canvas_->hasOcrSelection();
        if (ocrCopySelBtn_) ocrCopySelBtn_->setEnabled(hasSel);
        if (ocrStatusLabel_ && canvas_ && canvas_->hasOcrTokens()) {
            if (hasSel) {
                const int len = canvas_->selectedOcrText().trimmed().size();
                ocrStatusLabel_->setText(QStringLiteral("已选 %1 字 · Ctrl+C 复制").arg(len));
            } else {
                ocrStatusLabel_->setText(QStringLiteral("可在图上直接划选文字"));
            }
        }
    };
    canvas->onResized = [this]() {
        if (!canvas_ || !prevBtn_ || !nextBtn_) return;
        const int y = qMax(8, (canvas_->height() - 40) / 2);
        prevBtn_->move(14, y);
        nextBtn_->move(canvas_->width() - 54, y);
    };

    QTimer::singleShot(0, this, [this, parent, avail, sz]() {
        if (parent) {
            const QPoint center = parent->mapToGlobal(parent->rect().center());
            move(center.x() - sz.width() / 2, center.y() - sz.height() / 2);
        } else {
            move(avail.center().x() - sz.width() / 2, avail.center().y() - sz.height() / 2);
        }
        canvas_->setFocus();
    });

    applyTheme();
    showImage(index_);
}

void ImageViewer::beginWindowDrag(const QPoint& globalPos) {
    if (isMaximized()) return;
    if (windowHandle() && windowHandle()->startSystemMove()) return;
    draggingWin_ = true;
    dragWinOffset_ = globalPos - frameGeometry().topLeft();
}

void ImageViewer::toggleMaximizeRestore() {
    isMaximized() ? showNormal() : showMaximized();
    updateWindowChromeState();
}

void ImageViewer::updateWindowChromeState() {
    const bool max = isMaximized();
    const bool dark = ThemeManager::instance().theme().dark;
    if (outerLayout_) {
        outerLayout_->setContentsMargins(max ? 0 : 10, max ? 0 : 10, max ? 0 : 10, max ? 0 : 10);
    }
    if (frame_) {
        const QString bg = dark ? QStringLiteral("#111113") : QStringLiteral("#FFFFFF");
        const QString border = dark ? QStringLiteral("#2C2C30") : QStringLiteral("#DCDCE0");
        frame_->setStyleSheet(max
            ? QStringLiteral("#ViewerFrame { background:%1; border:none; border-radius:0px; }").arg(bg)
            : QStringLiteral("#ViewerFrame { background:%1; border:1px solid %2; border-radius:14px; }")
                  .arg(bg, border));
    }
    const QColor iconCol = dark ? QColor("#D1D1D6") : QColor("#3A3A42");
    if (maxBtn_) {
        maxBtn_->setIcon(makeIcon(max ? Icon::Restore : Icon::Maximize, iconCol, 13));
    }
}

void ImageViewer::applyTheme() {
    const bool dark = ThemeManager::instance().theme().dark;
    updateWindowChromeState();
    if (canvas_) canvas_->setDarkTheme(dark);

    const QString titleBarBg = dark ? QStringLiteral("#151518") : QStringLiteral("#F8F8FA");
    const QString divCol = dark ? QStringLiteral("#26262A") : QStringLiteral("#EAEAEF");
    if (titleBar_) {
        titleBar_->setStyleSheet(QStringLiteral(
            "#ViewerTitleBar { background:%1; border-bottom:1px solid %2; "
            "border-top-left-radius:13px; border-top-right-radius:13px; }")
                                     .arg(titleBarBg, divCol));
    }
    if (titleLabel_) {
        titleLabel_->setStyleSheet(
            QStringLiteral("color:%1; font-size:13px; font-weight:600; background:transparent;")
                .arg(dark ? QStringLiteral("#F2F2F7") : QStringLiteral("#1A1A1E")));
    }
    if (counterLabel_) {
        counterLabel_->setStyleSheet(
            QStringLiteral("color:%1; font-size:11px; padding-left:4px; background:transparent;")
                .arg(dark ? QStringLiteral("#8E8E93") : QStringLiteral("#7F7F87")));
    }

    const QString btnFg = dark ? QStringLiteral("#D1D1D6") : QStringLiteral("#2C2C32");
    const QString btnHover = dark ? QStringLiteral("#2A2A2E") : QStringLiteral("#EAEAEF");
    const QString btnHoverFg = dark ? QStringLiteral("#FFFFFF") : QStringLiteral("#111114");
    const QString btnPress = dark ? QStringLiteral("#3A3A3E") : QStringLiteral("#DFDFE6");
    for (auto* b : topBarBtns_) {
        if (!b) continue;
        const bool textMode = b->property("textMode").toBool();
        b->setStyleSheet(QStringLiteral(
            "QToolButton { color:%1; background:transparent; border:0; border-radius:7px; padding:0 8px; font-size:%2px; font-weight:%3; }"
            "QToolButton:hover { background:%4; color:%5; }"
            "QToolButton:checked { background:#07C160; color:#FFFFFF; }"
            "QToolButton:pressed { background:%6; }")
                             .arg(btnFg)
                             .arg(textMode ? 12 : 14)
                             .arg(textMode ? 500 : 400)
                             .arg(btnHover, btnHoverFg, btnPress));
    }

    const QColor winIconCol = dark ? QColor("#D1D1D6") : QColor("#3A3A42");
    if (maxBtn_) {
        maxBtn_->setStyleSheet(
            QStringLiteral("QToolButton { border:0; border-radius:7px; background:transparent; }"
                           "QToolButton:hover { background:%1; }")
                .arg(btnHover));
        maxBtn_->setIcon(makeIcon(isMaximized() ? Icon::Restore : Icon::Maximize, winIconCol, 13));
    }
    if (closeBtn_) {
        closeBtn_->setIcon(makeIcon(Icon::Close, winIconCol, 13));
        closeBtn_->setStyleSheet(QStringLiteral(
            "QToolButton { border:0; border-radius:7px; background:transparent; }"
            "QToolButton:hover { background:#FA5151; }"));
    }

    if (editBar_) {
        editBar_->setStyleSheet(QStringLiteral(
            "#ViewerEditBar { background:%1; border-bottom:1px solid %2; }")
                                    .arg(dark ? QStringLiteral("#18181B") : QStringLiteral("#F4F4F7"),
                                         dark ? QStringLiteral("#2C2C30") : QStringLiteral("#E5E5EA")));
    }
    for (auto* b : toolBtns_) {
        if (!b) continue;
        b->setStyleSheet(QStringLiteral(
            "QToolButton { color:%1; border:1px solid transparent; border-radius:6px; padding:0 10px; font-size:12px; background:transparent; }"
            "QToolButton:hover { background:%2; color:%3; }"
            "QToolButton:checked { background:#07C160; color:#FFFFFF; }")
                             .arg(btnFg, btnHover, btnHoverFg));
    }
    const QString swatchRing = dark ? QStringLiteral("#3A3A3E") : QStringLiteral("#CFCFD6");
    const QString swatchActive = dark ? QStringLiteral("#FFFFFF") : QStringLiteral("#111114");
    for (auto* cb : colorBtns_) {
        if (!cb) continue;
        const QString col = cb->property("swatchColor").toString();
        cb->setStyleSheet(QStringLiteral(
            "QToolButton { background:%1; border:2px solid %2; border-radius:10px; }"
            "QToolButton:checked { border:2px solid %3; }")
                              .arg(col, swatchRing, swatchActive));
    }
    const QString actCss = dark
        ? QStringLiteral("QToolButton { color:#D1D1D6; background:#26262A; border:0; border-radius:6px; padding:0 12px; font-size:12px; }"
                         "QToolButton:hover { background:#323238; color:#FFFFFF; }")
        : QStringLiteral("QToolButton { color:#2C2C32; background:#FFFFFF; border:1px solid #DCDCE2; border-radius:6px; padding:0 12px; font-size:12px; }"
                         "QToolButton:hover { background:#EFEFF4; color:#111114; }");
    for (auto* b : editActionBtns_) {
        if (b) b->setStyleSheet(actCss);
    }
    if (editDoneBtn_) {
        editDoneBtn_->setStyleSheet(QStringLiteral(
            "QToolButton { color:#FFFFFF; background:#07C160; border:0; border-radius:6px; padding:0 14px; font-size:12px; font-weight:600; }"
            "QToolButton:hover { background:#06AD56; }"));
    }

    if (ocrPanel_) {
        ocrPanel_->setStyleSheet(QStringLiteral(
            "#ViewerOcrPanel { background:%1; border-left:1px solid %2; }")
                                     .arg(dark ? QStringLiteral("#18181B") : QStringLiteral("#FFFFFF"),
                                          dark ? QStringLiteral("#2C2C30") : QStringLiteral("#E5E5EA")));
    }
    if (ocrTitleLabel_) {
        ocrTitleLabel_->setStyleSheet(
            QStringLiteral("color:%1; font-size:14px; font-weight:600; background:transparent;")
                .arg(dark ? QStringLiteral("#F2F2F7") : QStringLiteral("#1A1A1E")));
    }
    if (ocrStatusLabel_) {
        ocrStatusLabel_->setStyleSheet(
            QStringLiteral("color:%1; font-size:11px; background:transparent;")
                .arg(dark ? QStringLiteral("#8E8E93") : QStringLiteral("#7F7F87")));
    }
    if (ocrCloseBtn_) {
        ocrCloseBtn_->setIcon(makeIcon(Icon::Close, dark ? QColor("#A0A0A6") : QColor("#6E6E76"), 11));
        ocrCloseBtn_->setStyleSheet(QStringLiteral(
            "QToolButton { border:0; border-radius:6px; background:transparent; }"
            "QToolButton:hover { background:%1; }")
                                        .arg(btnHover));
    }
    if (ocrEdit_) {
        ocrEdit_->setStyleSheet(dark
            ? QStringLiteral("QPlainTextEdit { background:#111113; color:#F2F2F7; border:1px solid #2C2C30; "
                             "border-radius:8px; padding:10px; font-size:13px; selection-background-color:#07C160; }")
            : QStringLiteral("QPlainTextEdit { background:#F7F7FA; color:#1A1A1E; border:1px solid #E2E2E8; "
                             "border-radius:8px; padding:10px; font-size:13px; selection-background-color:#07C160; selection-color:#FFFFFF; }"));
    }
    const QString secBtnCss = dark
        ? QStringLiteral("QPushButton { background:#26262A; color:#E5E5EA; border:1px solid #35353A; "
                         "border-radius:6px; padding:0 12px; font-size:12px; }"
                         "QPushButton:hover { background:#323238; }"
                         "QPushButton:disabled { color:#6E6E73; border-color:#2A2A2E; }")
        : QStringLiteral("QPushButton { background:#FFFFFF; color:#222226; border:1px solid #DCDCE2; "
                         "border-radius:6px; padding:0 12px; font-size:12px; }"
                         "QPushButton:hover { background:#F2F2F6; }"
                         "QPushButton:disabled { color:#AEAEB4; border-color:#EBEBF0; }");
    if (ocrRetryBtn_) ocrRetryBtn_->setStyleSheet(secBtnCss);
    if (ocrCopySelBtn_) ocrCopySelBtn_->setStyleSheet(secBtnCss);
    if (ocrCopyBtn_) {
        ocrCopyBtn_->setStyleSheet(dark
            ? QStringLiteral("QPushButton { background:#07C160; color:#FFFFFF; border:0; border-radius:6px; "
                             "padding:0 14px; font-size:12px; font-weight:600; }"
                             "QPushButton:hover { background:#06AD56; }"
                             "QPushButton:disabled { background:#27533B; color:#8E8E93; }")
            : QStringLiteral("QPushButton { background:#07C160; color:#FFFFFF; border:0; border-radius:6px; "
                             "padding:0 14px; font-size:12px; font-weight:600; }"
                             "QPushButton:hover { background:#06AD56; }"
                             "QPushButton:disabled { background:#A5DFBF; color:#FFFFFF; }"));
    }

    if (hintLabel_) {
        hintLabel_->setStyleSheet(dark
            ? QStringLiteral("#ViewerHintBar { color:#7C7C80; font-size:11px; background:transparent; }")
            : QStringLiteral("#ViewerHintBar { color:#7A7A82; font-size:11px; background:#F8F8FA; "
                             "border-top:1px solid #EAEAEF; border-bottom-left-radius:13px; border-bottom-right-radius:13px; }"));
    }

    const QString navCss = dark
        ? QStringLiteral("QToolButton { color:#FFFFFF; background:rgba(28,28,30,0.72); border:1px solid "
                         "rgba(255,255,255,0.12); border-radius:20px; font-size:22px; }"
                         "QToolButton:hover { background:rgba(58,58,60,0.92); }")
        : QStringLiteral("QToolButton { color:#222226; background:rgba(255,255,255,0.90); border:1px solid "
                         "rgba(0,0,0,0.10); border-radius:20px; font-size:22px; }"
                         "QToolButton:hover { background:#FFFFFF; }");
    if (prevBtn_) prevBtn_->setStyleSheet(navCss);
    if (nextBtn_) nextBtn_->setStyleSheet(navCss);
}

bool ImageViewer::eventFilter(QObject* watched, QEvent* event) {
    const bool isDragArea = (watched == titleBar_ || watched == titleLabel_ ||
                             watched == counterLabel_ || watched == hintLabel_);
    if (isDragArea) {
        if (event->type() == QEvent::MouseButtonPress) {
            auto* me = static_cast<QMouseEvent*>(event);
            if (me->button() == Qt::LeftButton) {
                if (watched == titleBar_) {
                    QWidget* child = titleBar_->childAt(me->pos());
                    if (qobject_cast<QAbstractButton*>(child))
                        return QDialog::eventFilter(watched, event);
                }
                beginWindowDrag(me->globalPosition().toPoint());
                return true;
            }
        } else if (event->type() == QEvent::MouseMove) {
            auto* me = static_cast<QMouseEvent*>(event);
            if (draggingWin_ && (me->buttons() & Qt::LeftButton) && !isMaximized()) {
                move(me->globalPosition().toPoint() - dragWinOffset_);
                return true;
            }
        } else if (event->type() == QEvent::MouseButtonRelease) {
            draggingWin_ = false;
        } else if (event->type() == QEvent::MouseButtonDblClick && watched != hintLabel_) {
            auto* me = static_cast<QMouseEvent*>(event);
            if (me->button() == Qt::LeftButton) {
                if (watched == titleBar_) {
                    QWidget* child = titleBar_->childAt(me->pos());
                    if (qobject_cast<QAbstractButton*>(child))
                        return QDialog::eventFilter(watched, event);
                }
                toggleMaximizeRestore();
                return true;
            }
        }
    }
    return QDialog::eventFilter(watched, event);
}

bool ImageViewer::nativeEvent(const QByteArray& eventType, void* message, qintptr* result) {
#ifdef Q_OS_WIN
    if (eventType == "windows_generic_MSG" && frame_) {
        auto* msg = static_cast<MSG*>(message);
        if (msg->message == WM_NCHITTEST && !isMaximized()) {
            const int border = 7;
            const QPoint local = mapFromGlobal(QPoint(GET_X_LPARAM(msg->lParam),
                                                      GET_Y_LPARAM(msg->lParam)));
            const QRect r = frame_->geometry();
            if (r.adjusted(-border, -border, border, border).contains(local)) {
                const bool left = local.x() <= r.left() + border;
                const bool right = local.x() >= r.right() - border;
                const bool top = local.y() <= r.top() + border;
                const bool bottom = local.y() >= r.bottom() - border;
                if (top && left) *result = HTTOPLEFT;
                else if (top && right) *result = HTTOPRIGHT;
                else if (bottom && left) *result = HTBOTTOMLEFT;
                else if (bottom && right) *result = HTBOTTOMRIGHT;
                else if (left) *result = HTLEFT;
                else if (right) *result = HTRIGHT;
                else if (top) *result = HTTOP;
                else if (bottom) *result = HTBOTTOM;
                else return QDialog::nativeEvent(eventType, message, result);
                return true;
            }
        }
    }
#endif
    return QDialog::nativeEvent(eventType, message, result);
}

void ImageViewer::changeEvent(QEvent* e) {
    QDialog::changeEvent(e);
    if (e->type() == QEvent::WindowStateChange) {
        updateWindowChromeState();
    }
}

void ImageViewer::setForwardCallback(std::function<void(const ImageViewerItem&, const QImage&)> cb) {
    onForward_ = std::move(cb);
}

void ImageViewer::setLocateCallback(std::function<void(const ImageViewerItem&)> cb) {
    onLocate_ = std::move(cb);
    const auto it = currentItem();
    if (locateBtn_)
        locateBtn_->setVisible(bool(onLocate_) && !it.convId.isEmpty() && !it.msgUuid.isEmpty());
}

ImageViewerItem ImageViewer::currentItem() const {
    if (items_.isEmpty() || index_ < 0 || index_ >= items_.size()) return {};
    return items_.at(index_);
}

void ImageViewer::resizeEvent(QResizeEvent* e) {
    QDialog::resizeEvent(e);
    if (!canvas_ || !prevBtn_ || !nextBtn_) return;
    const int y = qMax(8, (canvas_->height() - 40) / 2);
    prevBtn_->move(14, y);
    nextBtn_->move(canvas_->width() - 54, y);
}

void ImageViewer::showImage(int index) {
    if (items_.isEmpty()) return;
    index_ = qBound(0, index, items_.size() - 1);
    const auto& it = items_.at(index_);
    QImageReader reader(it.path);
    reader.setAutoTransform(true);
    const QImage img = reader.read();
    QPixmap pm = img.isNull() ? QPixmap(it.path) : QPixmap::fromImage(img);
    canvas_->setImage(pm);
    toggleEditMode(false);
    ++ocrSeq_;
    if (ocrPanel_ && ocrPanel_->isVisible()) {
        ocrPanel_->hide();
    }
    if (ocrBtn_) {
        QSignalBlocker blk(ocrBtn_);
        ocrBtn_->setChecked(false);
    }
    if (ocrEdit_) ocrEdit_->clear();
    const QString shownTitle = !it.title.isEmpty() ? it.title
                                                   : (!it.path.isEmpty() ? QFileInfo(it.path).fileName() : baseTitle_);
    if (titleLabel_ && !shownTitle.isEmpty()) titleLabel_->setText(shownTitle);
    if (counterLabel_)
        counterLabel_->setText(QStringLiteral("%1 / %2").arg(index_ + 1).arg(items_.size()));
    if (locateBtn_)
        locateBtn_->setVisible(bool(onLocate_) && !it.convId.isEmpty() && !it.msgUuid.isEmpty());
    prevBtn_->setVisible(items_.size() > 1 && index_ > 0);
    nextBtn_->setVisible(items_.size() > 1 && index_ < items_.size() - 1);
}

void ImageViewer::updateHintLabel() {
    if (!hintLabel_ || !canvas_) return;
    if (canvas_->isEditMode()) {
        hintLabel_->setText(
            QStringLiteral("左键绘制标注 · 按住 Shift 或中键拖动平移 · 右键更多操作"));
    } else if (canvas_->isOcrSelectMode()) {
        hintLabel_->setText(
            QStringLiteral("可直接划选或双击图片中的文字 · Ctrl+C 复制选中 · Shift+拖动平移图片"));
    } else {
        hintLabel_->setText(
            QStringLiteral("按住顶部栏或空白背景拖动窗口 · 滚轮缩放 · 拖动图片平移 · 右键更多操作 · 双击 1:1"));
    }
}

void ImageViewer::toggleEditMode(bool enabled) {
    if (editBtn_) {
        QSignalBlocker blocker(editBtn_);
        editBtn_->setChecked(enabled);
    }
    if (editBar_) editBar_->setVisible(enabled);
    if (canvas_) canvas_->setEditMode(enabled);
    updateHintLabel();
    syncEditToolbar();
}

void ImageViewer::syncEditToolbar() {
    if (!canvas_) return;
    for (auto* b : toolBtns_) {
        QSignalBlocker blk(b);
        b->setChecked(b->property("editTool").toInt() == int(canvas_->editTool()));
    }
    for (auto* cb : colorBtns_) {
        QSignalBlocker blk(cb);
        cb->setChecked(cb->property("swatchColor").toString().compare(
                           canvas_->editColor().name(), Qt::CaseInsensitive) == 0);
    }
}

void ImageViewer::copyOcrSelection() {
    if (!canvas_) return;
    const QString txt = canvas_->selectedOcrText().trimmed();
    if (txt.isEmpty()) {
        Toast::showMessage(this, QStringLiteral("请先在图片上划选文字"), 1);
        return;
    }
    QApplication::clipboard()->setText(txt);
    Toast::showMessage(this, QStringLiteral("已复制选中文字"));
}

void ImageViewer::extractTextCurrent() {
    if (!canvas_ || canvas_->isNull()) return;
    if (canvas_->isEditMode()) toggleEditMode(false);
    if (ocrPanel_) ocrPanel_->show();
    if (ocrBtn_) {
        QSignalBlocker blk(ocrBtn_);
        ocrBtn_->setChecked(true);
    }
    startOcrRecognition();
}

static QVector<ImageCanvas::OcrToken> parseWinRtTokens(const QString& raw, double sx, double sy, int pad,
                                                       const QSize& origSize) {
    QVector<ImageCanvas::OcrToken> tokens;
    const QString normalized = QString(raw).replace(QLatin1Char('\r'), QString());
    const QStringList rows = normalized.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (const QString& row : rows) {
        const QStringList cols = row.split(QLatin1Char('\t'));
        if (cols.size() < 7 || cols.at(0) != QStringLiteral("W")) continue;
        bool okL = false, okX = false, okY = false, okW = false, okH = false;
        const int lineIdx = cols.at(1).toInt(&okL);
        const double x = cols.at(2).toDouble(&okX);
        const double y = cols.at(3).toDouble(&okY);
        const double w = cols.at(4).toDouble(&okW);
        const double h = cols.at(5).toDouble(&okH);
        const QString text = cols.mid(6).join(QStringLiteral("\t")).trimmed();
        if (!okL || !okX || !okY || !okW || !okH || text.isEmpty()) continue;
        QRectF r((x - pad) / sx, (y - pad) / sy, w / sx, h / sy);
        r = r.intersected(QRectF(0, 0, origSize.width(), origSize.height()));
        if (r.width() <= 0 || r.height() <= 0) continue;
        ImageCanvas::OcrToken tok;
        tok.lineIndex = lineIdx;
        tok.rect = r;
        tok.text = text;
        tokens.append(tok);
    }
    return tokens;
}

static QVector<ImageCanvas::OcrToken> parseTesseractTsv(const QString& raw, double sx, double sy, int pad,
                                                        const QSize& origSize) {
    QVector<ImageCanvas::OcrToken> tokens;
    const QString normalized = QString(raw).replace(QLatin1Char('\r'), QString());
    const QStringList rows = normalized.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    int lineCounter = 0;
    QString prevLineKey;
    for (int rIdx = 1; rIdx < rows.size(); ++rIdx) {
        const QStringList cols = rows.at(rIdx).split(QLatin1Char('\t'));
        if (cols.size() < 12 || cols.at(0) != QStringLiteral("5")) continue;
        const QString text = cols.mid(11).join(QStringLiteral(" ")).trimmed();
        if (text.isEmpty()) continue;
        bool okX = false, okY = false, okW = false, okH = false;
        const double x = cols.at(6).toDouble(&okX);
        const double y = cols.at(7).toDouble(&okY);
        const double w = cols.at(8).toDouble(&okW);
        const double h = cols.at(9).toDouble(&okH);
        if (!okX || !okY || !okW || !okH) continue;
        const QString lineKey = cols.at(1) + QLatin1Char(':') + cols.at(2) + QLatin1Char(':') +
                                cols.at(3) + QLatin1Char(':') + cols.at(4);
        if (!prevLineKey.isEmpty() && lineKey != prevLineKey) ++lineCounter;
        prevLineKey = lineKey;
        QRectF r((x - pad) / sx, (y - pad) / sy, w / sx, h / sy);
        r = r.intersected(QRectF(0, 0, origSize.width(), origSize.height()));
        if (r.width() <= 0 || r.height() <= 0) continue;
        ImageCanvas::OcrToken tok;
        tok.lineIndex = lineCounter;
        tok.rect = r;
        tok.text = text;
        tokens.append(tok);
    }
    return tokens;
}

static QImage preprocessImageForOcr(const QImage& orig, double& outSx, double& outSy, int pad) {
    const int maxDim = qMax(orig.width(), orig.height());
    double targetScale = 1.0;
    if (maxDim < 1100) {
        targetScale = qMin(2.5, 2100.0 / qMax(1, maxDim));
    } else if (maxDim < 1800) {
        targetScale = 2200.0 / maxDim;
    } else if (maxDim > 2400) {
        targetScale = 2400.0 / maxDim;
    }

    const int sw = qMax(1, qRound(orig.width() * targetScale));
    const int sh = qMax(1, qRound(orig.height() * targetScale));
    QImage scaled =
        orig.scaled(sw, sh, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
            .convertToFormat(QImage::Format_RGB32);
    outSx = double(scaled.width()) / qMax(1, orig.width());
    outSy = double(scaled.height()) / qMax(1, orig.height());

    // Sample average luminance so dark-mode screenshots invert to crisp dark-on-light for OCR.
    qint64 lumSum = 0;
    int samples = 0;
    const int stepY = qMax(1, scaled.height() / 32);
    const int stepX = qMax(1, scaled.width() / 32);
    for (int y = 0; y < scaled.height(); y += stepY) {
        const QRgb* row = reinterpret_cast<const QRgb*>(scaled.constScanLine(y));
        for (int x = 0; x < scaled.width(); x += stepX) {
            lumSum += qGray(row[x]);
            ++samples;
        }
    }
    const bool darkBg = samples > 0 && (lumSum / samples) < 104;
    if (darkBg) scaled.invertPixels(QImage::InvertRgb);

    // Subtle contrast boost so anti-aliased small UI text reads cleanly.
    for (int y = 0; y < scaled.height(); ++y) {
        QRgb* row = reinterpret_cast<QRgb*>(scaled.scanLine(y));
        for (int x = 0; x < scaled.width(); ++x) {
            const QRgb c = row[x];
            auto boost = [](int v) {
                return qBound(0, 128 + ((v - 128) * 118) / 100, 255);
            };
            row[x] = qRgb(boost(qRed(c)), boost(qGreen(c)), boost(qBlue(c)));
        }
    }

    QImage out(qMax(64, scaled.width() + pad * 2), qMax(64, scaled.height() + pad * 2),
               QImage::Format_RGB32);
    out.fill(Qt::white);
    QPainter p(&out);
    p.drawImage(pad, pad, scaled);
    return out;
}

void ImageViewer::startOcrRecognition() {
    if (!canvas_ || canvas_->isNull() || !ocrEdit_) return;
    const QImage orig = canvas_->renderedImage();
    if (orig.isNull()) return;

    ++ocrSeq_;
    const quint64 seq = ocrSeq_;
    canvas_->clearOcrTokens();

    double sx = 1.0;
    double sy = 1.0;
    const int pad = 20;
    const QImage prepared = preprocessImageForOcr(orig, sx, sy, pad);

    const QString tmpPath =
        QDir::tempPath() + QStringLiteral("/lanwechat_ocr_%1_%2.png")
                               .arg(QDateTime::currentMSecsSinceEpoch())
                               .arg(seq);
    if (!prepared.save(tmpPath, "PNG")) {
        if (ocrStatusLabel_) ocrStatusLabel_->setText(QStringLiteral("识别失败"));
        ocrEdit_->setPlainText(QStringLiteral("无法创建临时图片文件用于文字识别。"));
        return;
    }

    if (ocrStatusLabel_) ocrStatusLabel_->setText(QStringLiteral("正在识别…"));
    ocrEdit_->clear();
    ocrEdit_->setPlaceholderText(QStringLiteral("正在识别图片中的文字，请稍候…"));
    if (ocrRetryBtn_) ocrRetryBtn_->setEnabled(false);
    if (ocrCopyBtn_) ocrCopyBtn_->setEnabled(false);
    if (ocrCopySelBtn_) ocrCopySelBtn_->setEnabled(false);

    auto* proc = new QProcess(this);
    QPointer<ImageViewer> self(this);
    const QSize origSize = orig.size();

#ifdef Q_OS_WIN
    const QString psScript = QStringLiteral(
        "$ErrorActionPreference = 'Stop'\n"
        "[Console]::OutputEncoding = [System.Text.Encoding]::UTF8\n"
        "Add-Type -AssemblyName System.Runtime.WindowsRuntime\n"
        "$asTaskGeneric = ([System.WindowsRuntimeSystemExtensions].GetMethods() | Where-Object {\n"
        "    $_.Name -eq 'AsTask' -and $_.GetParameters().Count -eq 1 -and $_.GetParameters()[0].ParameterType.Name -eq 'IAsyncOperation`1'\n"
        "})[0]\n"
        "function Await($WinRtTask, $ResultType) {\n"
        "    $asTask = $asTaskGeneric.MakeGenericMethod($ResultType)\n"
        "    $netTask = $asTask.Invoke($null, @($WinRtTask))\n"
        "    $netTask.Wait(-1) | Out-Null\n"
        "    return $netTask.Result\n"
        "}\n"
        "[Windows.Storage.StorageFile,Windows.Storage,ContentType=WindowsRuntime] | Out-Null\n"
        "[Windows.Storage.Streams.IRandomAccessStream,Windows.Storage.Streams,ContentType=WindowsRuntime] | Out-Null\n"
        "[Windows.Graphics.Imaging.BitmapDecoder,Windows.Graphics.Imaging,ContentType=WindowsRuntime] | Out-Null\n"
        "[Windows.Graphics.Imaging.SoftwareBitmap,Windows.Graphics.Imaging,ContentType=WindowsRuntime] | Out-Null\n"
        "[Windows.Media.Ocr.OcrEngine,Windows.Media.Ocr,ContentType=WindowsRuntime] | Out-Null\n"
        "[Windows.Media.Ocr.OcrResult,Windows.Media.Ocr,ContentType=WindowsRuntime] | Out-Null\n"
        "[Windows.Globalization.Language,Windows.Globalization,ContentType=WindowsRuntime] | Out-Null\n"
        "$path = $env:LANWECHAT_OCR_IMG\n"
        "$file = Await ([Windows.Storage.StorageFile]::GetFileFromPathAsync($path)) ([Windows.Storage.StorageFile])\n"
        "$stream = Await ($file.OpenAsync([Windows.Storage.FileAccessMode]::Read)) ([Windows.Storage.Streams.IRandomAccessStream])\n"
        "$decoder = Await ([Windows.Graphics.Imaging.BitmapDecoder]::CreateAsync($stream)) ([Windows.Graphics.Imaging.BitmapDecoder])\n"
        "$bitmap = Await ($decoder.GetSoftwareBitmapAsync()) ([Windows.Graphics.Imaging.SoftwareBitmap])\n"
        "$engine = $null\n"
        "foreach ($tag in @('zh-Hans-CN', 'zh-Hans', 'zh-CN', 'zh-Hant-TW')) {\n"
        "    try {\n"
        "        $lang = [Windows.Globalization.Language]::new($tag)\n"
        "        if ([Windows.Media.Ocr.OcrEngine]::IsLanguageSupported($lang)) {\n"
        "            $engine = [Windows.Media.Ocr.OcrEngine]::TryCreateFromLanguage($lang)\n"
        "            if ($engine) { break }\n"
        "        }\n"
        "    } catch {}\n"
        "}\n"
        "if (-not $engine) { $engine = [Windows.Media.Ocr.OcrEngine]::TryCreateFromUserProfileLanguages() }\n"
        "if (-not $engine) {\n"
        "    $avail = [Windows.Media.Ocr.OcrEngine]::AvailableRecognizerLanguages\n"
        "    if ($avail.Count -gt 0) { $engine = [Windows.Media.Ocr.OcrEngine]::TryCreateFromLanguage($avail[0]) }\n"
        "}\n"
        "if (-not $engine) {\n"
        "    [Console]::Error.WriteLine('NO_OCR_ENGINE')\n"
        "    exit 2\n"
        "}\n"
        "$ocr = Await ($engine.RecognizeAsync($bitmap)) ([Windows.Media.Ocr.OcrResult])\n"
        "$li = 0\n"
        "foreach ($line in $ocr.Lines) {\n"
        "    foreach ($w in $line.Words) {\n"
        "        $r = $w.BoundingRect\n"
        "        $txt = ($w.Text -replace \"[\\r\\n\\t]\", \" \")\n"
        "        [Console]::Out.WriteLine(\"W`t$li`t$([int][Math]::Round($r.X))`t$([int][Math]::Round($r.Y))`t$([int][Math]::Round($r.Width))`t$([int][Math]::Round($r.Height))`t$txt\")\n"
        "    }\n"
        "    $li++\n"
        "}\n"
        "if ($stream) { $stream.Dispose() }\n");

    const QByteArray utf16(reinterpret_cast<const char*>(psScript.utf16()), psScript.size() * 2);
    const QString encodedCmd = QString::fromLatin1(utf16.toBase64());

    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("LANWECHAT_OCR_IMG"), QDir::toNativeSeparators(tmpPath));
    proc->setProcessEnvironment(env);

    connect(proc, &QProcess::finished, this,
            [self, proc, seq, tmpPath, sx, sy, pad, origSize](int exitCode, QProcess::ExitStatus exitStatus) {
                QFile::remove(tmpPath);
                const QString out = QString::fromUtf8(proc->readAllStandardOutput());
                const QString err = QString::fromUtf8(proc->readAllStandardError()).trimmed();
                proc->deleteLater();
                if (!self || self->ocrSeq_ != seq) return;
                if (self->ocrRetryBtn_) self->ocrRetryBtn_->setEnabled(true);
                if (self->ocrCopyBtn_) self->ocrCopyBtn_->setEnabled(true);
                if (exitStatus != QProcess::NormalExit || exitCode != 0) {
                    if (self->ocrStatusLabel_) self->ocrStatusLabel_->setText(QStringLiteral("识别失败"));
                    if (err.contains(QStringLiteral("NO_OCR_ENGINE"))) {
                        self->ocrEdit_->setPlainText(
                            QStringLiteral("系统未安装 Windows OCR 语言包（请在系统「语言与区域」中安装中文或英文语言识别功能）。"));
                    } else {
                        self->ocrEdit_->setPlainText(
                            err.isEmpty() ? QStringLiteral("文字识别失败，请重试。") : err);
                    }
                    return;
                }
                const QVector<ImageCanvas::OcrToken> tokens = parseWinRtTokens(out, sx, sy, pad, origSize);
                if (tokens.isEmpty()) {
                    if (self->ocrStatusLabel_) self->ocrStatusLabel_->setText(QStringLiteral("未检测到文字"));
                    self->ocrEdit_->clear();
                    self->ocrEdit_->setPlaceholderText(QStringLiteral("未在图片中识别到文字"));
                } else {
                    self->canvas_->setOcrTokens(tokens);
                    self->ocrEdit_->setPlainText(self->canvas_->allOcrText());
                    if (self->ocrStatusLabel_)
                        self->ocrStatusLabel_->setText(QStringLiteral("可在图上直接划选文字"));
                    self->updateHintLabel();
                }
            });
    connect(proc, &QProcess::errorOccurred, this, [self, proc, seq, tmpPath](QProcess::ProcessError) {
        QFile::remove(tmpPath);
        proc->deleteLater();
        if (!self || self->ocrSeq_ != seq) return;
        if (self->ocrRetryBtn_) self->ocrRetryBtn_->setEnabled(true);
        if (self->ocrCopyBtn_) self->ocrCopyBtn_->setEnabled(true);
        if (self->ocrStatusLabel_) self->ocrStatusLabel_->setText(QStringLiteral("识别不可用"));
        self->ocrEdit_->setPlainText(QStringLiteral("无法启动系统 OCR 服务。"));
    });
    proc->start(QStringLiteral("powershell.exe"),
                {QStringLiteral("-NoProfile"), QStringLiteral("-NonInteractive"),
                 QStringLiteral("-WindowStyle"), QStringLiteral("Hidden"),
                 QStringLiteral("-ExecutionPolicy"), QStringLiteral("Bypass"),
                 QStringLiteral("-EncodedCommand"), encodedCmd});
#else
    const QString tess = QStandardPaths::findExecutable(QStringLiteral("tesseract"));
    if (tess.isEmpty()) {
        QFile::remove(tmpPath);
        proc->deleteLater();
        if (ocrRetryBtn_) ocrRetryBtn_->setEnabled(true);
        if (ocrCopyBtn_) ocrCopyBtn_->setEnabled(true);
        if (ocrStatusLabel_) ocrStatusLabel_->setText(QStringLiteral("未检测到 OCR 引擎"));
        ocrEdit_->setPlainText(
            QStringLiteral("当前系统未安装 tesseract-ocr，请安装 tesseract-ocr 与中文语言包后使用。"));
        return;
    }
    connect(proc, &QProcess::finished, this,
            [self, proc, seq, tmpPath, sx, sy, pad, origSize](int exitCode, QProcess::ExitStatus exitStatus) {
                QFile::remove(tmpPath);
                const QString out = QString::fromUtf8(proc->readAllStandardOutput());
                const QString err = QString::fromUtf8(proc->readAllStandardError()).trimmed();
                proc->deleteLater();
                if (!self || self->ocrSeq_ != seq) return;
                if (self->ocrRetryBtn_) self->ocrRetryBtn_->setEnabled(true);
                if (self->ocrCopyBtn_) self->ocrCopyBtn_->setEnabled(true);
                if (exitStatus != QProcess::NormalExit || exitCode != 0) {
                    if (self->ocrStatusLabel_) self->ocrStatusLabel_->setText(QStringLiteral("识别失败"));
                    self->ocrEdit_->setPlainText(err.isEmpty() ? QStringLiteral("文字识别失败") : err);
                    return;
                }
                const QVector<ImageCanvas::OcrToken> tokens = parseTesseractTsv(out, sx, sy, pad, origSize);
                if (tokens.isEmpty()) {
                    if (self->ocrStatusLabel_) self->ocrStatusLabel_->setText(QStringLiteral("未检测到文字"));
                    self->ocrEdit_->setPlaceholderText(QStringLiteral("未在图片中识别到文字"));
                } else {
                    self->canvas_->setOcrTokens(tokens);
                    self->ocrEdit_->setPlainText(self->canvas_->allOcrText());
                    if (self->ocrStatusLabel_)
                        self->ocrStatusLabel_->setText(QStringLiteral("可在图上直接划选文字"));
                    self->updateHintLabel();
                }
            });
    proc->start(tess, {tmpPath, QStringLiteral("stdout"), QStringLiteral("-l"),
                       QStringLiteral("chi_sim+eng"), QStringLiteral("--psm"),
                       QStringLiteral("3"), QStringLiteral("tsv")});
#endif
}

void ImageViewer::copyCurrent() {
    if (!canvas_ || canvas_->isNull()) return;
    const QImage out = canvas_->renderedImage();
    if (out.isNull()) return;
    QApplication::clipboard()->setImage(out);
    Toast::showMessage(this, QStringLiteral("已复制到剪贴板"));
}

QString ImageViewer::materializeCurrentTempFile() const {
    if (!canvas_ || canvas_->isNull()) return {};
    const auto it = currentItem();
    if (!canvas_->hasEdits() && canvas_->rotation() == 0 && !it.path.isEmpty() &&
        QFileInfo::exists(it.path)) {
        return it.path;
    }
    const QImage out = canvas_->renderedImage();
    if (out.isNull()) return {};
    const QString tmp = QDir::tempPath() +
                        QStringLiteral("/lanwechat_img_%1.png")
                            .arg(QDateTime::currentMSecsSinceEpoch());
    if (!out.save(tmp, "PNG")) return {};
    return tmp;
}

void ImageViewer::printCurrent() {
    if (!canvas_ || canvas_->isNull()) return;
    const QImage img = canvas_->renderedImage();
    if (img.isNull()) return;
    const auto it = currentItem();
    const QString docTitle =
        !it.title.isEmpty() ? it.title
                            : (!it.path.isEmpty() ? QFileInfo(it.path).fileName() : baseTitle_);
    PrintPreviewDialog dlg(img, docTitle, this);
    dlg.exec();
}

void ImageViewer::forwardCurrent() {
    if (!canvas_ || canvas_->isNull()) return;
    if (!onForward_) {
        Toast::showMessage(this, QStringLiteral("当前窗口暂不支持转发"), 1);
        return;
    }
    const auto it = currentItem();
    const bool needRender =
        canvas_->hasEdits() || canvas_->rotation() != 0 || it.path.isEmpty() || !QFileInfo::exists(it.path);
    onForward_(it, needRender ? canvas_->renderedImage() : QImage());
}

void ImageViewer::locateCurrent() {
    const auto it = currentItem();
    if (!onLocate_ || it.convId.isEmpty() || it.msgUuid.isEmpty()) {
        Toast::showMessage(this, QStringLiteral("无法定位到聊天位置"), 1);
        return;
    }
    auto cb = onLocate_;
    close();
    if (cb) cb(it);
}

void ImageViewer::openWithSystemDefault() {
    const QString target = materializeCurrentTempFile();
    if (target.isEmpty()) {
        Toast::showMessage(this, QStringLiteral("找不到图片文件"), 1);
        return;
    }
    if (!QDesktopServices::openUrl(QUrl::fromLocalFile(target))) {
        Toast::showMessage(this, QStringLiteral("无法使用系统默认方式打开"), 1);
    }
}

void ImageViewer::saveCurrent() {
    if (!canvas_ || canvas_->isNull()) return;
    const auto it = currentItem();
    const QString suggested =
        !it.title.isEmpty() ? it.title
                            : (!it.path.isEmpty() ? QFileInfo(it.path).fileName() : QStringLiteral("image.png"));
    const QString target = QFileDialog::getSaveFileName(this, QStringLiteral("保存图片"),
                                                       QDir::homePath() + "/" + suggested);
    if (!target.isEmpty() && !canvas_->renderedImage().save(target))
        Toast::showMessage(this, QStringLiteral("保存失败"), 1);
}

void ImageViewer::showContextMenu(const QPoint& globalPos) {
    QMenu menu(this);
    preparePopupMenu(&menu);
    const bool dark = ThemeManager::instance().theme().dark;
    menu.setStyleSheet(dark
        ? QStringLiteral(
              "QMenu { background:#252528; color:#F2F2F7; border:1px solid #3A3A3E; border-radius:8px; padding:6px; min-width:176px; }"
              "QMenu::item { color:#F2F2F7; padding:8px 18px; border-radius:6px; font-size:13px; background:transparent; }"
              "QMenu::item:selected { background:#07C160; color:#FFFFFF; }"
              "QMenu::item:disabled { color:#6E6E73; background:transparent; }"
              "QMenu::separator { height:1px; background:#38383D; margin:5px 8px; }")
        : QStringLiteral(
              "QMenu { background:#FFFFFF; color:#191919; border:1px solid #DCDCE0; border-radius:8px; padding:6px; min-width:176px; }"
              "QMenu::item { color:#191919; padding:8px 18px; border-radius:6px; font-size:13px; background:transparent; }"
              "QMenu::item:selected { background:#07C160; color:#FFFFFF; }"
              "QMenu::item:disabled { color:#A0A0A8; background:transparent; }"
              "QMenu::separator { height:1px; background:#ECECF0; margin:5px 8px; }"));

    QAction* actCopySel = nullptr;
    if (canvas_ && canvas_->hasOcrSelection()) {
        actCopySel = menu.addAction(QStringLiteral("复制选中文字"));
        menu.addSeparator();
    }
    auto* actCopy = menu.addAction(QStringLiteral("复制"));
    auto* actPrint = menu.addAction(QStringLiteral("打印"));
    menu.addSeparator();
    auto* actForward = menu.addAction(QStringLiteral("转发..."));
    auto* actLocate = menu.addAction(QStringLiteral("定位到聊天位置"));
    const auto it = currentItem();
    actLocate->setEnabled(bool(onLocate_) && !it.convId.isEmpty() && !it.msgUuid.isEmpty());
    actForward->setEnabled(bool(onForward_));
    menu.addSeparator();
    auto* actOcr = menu.addAction(QStringLiteral("提取文字"));
    auto* actEdit = menu.addAction(canvas_->isEditMode() ? QStringLiteral("退出修改图片")
                                                         : QStringLiteral("修改图片"));
    auto* actOpenSys = menu.addAction(QStringLiteral("使用系统默认方式打开"));
    auto* actSave = menu.addAction(QStringLiteral("另存为..."));

    QAction* chosen = menu.exec(globalPos);
    if (!chosen) return;
    if (actCopySel && chosen == actCopySel) copyOcrSelection();
    else if (chosen == actCopy) copyCurrent();
    else if (chosen == actPrint) printCurrent();
    else if (chosen == actForward) forwardCurrent();
    else if (chosen == actLocate) locateCurrent();
    else if (chosen == actOcr) extractTextCurrent();
    else if (chosen == actEdit) toggleEditMode(!canvas_->isEditMode());
    else if (chosen == actOpenSys) openWithSystemDefault();
    else if (chosen == actSave) saveCurrent();
}

void ImageViewer::keyPressEvent(QKeyEvent* e) {
    switch (e->key()) {
        case Qt::Key_Escape:
            if (canvas_ && canvas_->isEditMode()) {
                toggleEditMode(false);
                return;
            }
            if (canvas_ && canvas_->hasOcrSelection()) {
                canvas_->clearOcrSelection();
                return;
            }
            if (canvas_ && canvas_->isOcrSelectMode()) {
                canvas_->clearOcrTokens();
                if (ocrPanel_) ocrPanel_->hide();
                if (ocrBtn_) {
                    QSignalBlocker blk(ocrBtn_);
                    ocrBtn_->setChecked(false);
                }
                updateHintLabel();
                return;
            }
            accept();
            return;
        case Qt::Key_Left:
            if (index_ > 0) showImage(index_ - 1);
            return;
        case Qt::Key_Right:
            if (index_ + 1 < items_.size()) showImage(index_ + 1);
            return;
        case Qt::Key_R:
            if (!canvas_->isEditMode()) canvas_->rotate();
            return;
        case Qt::Key_0:
            canvas_->fitToWindow();
            return;
        case Qt::Key_A:
            if ((e->modifiers() & Qt::ControlModifier) && canvas_ && canvas_->hasOcrTokens() &&
                !(ocrEdit_ && ocrEdit_->hasFocus())) {
                canvas_->selectAllOcrTokens();
                return;
            }
            break;
        case Qt::Key_Z:
            if ((e->modifiers() & Qt::ControlModifier) && canvas_->isEditMode()) {
                canvas_->undo();
                return;
            }
            break;
        case Qt::Key_C:
            if (e->modifiers() & Qt::ControlModifier) {
                if (canvas_ && canvas_->hasOcrSelection() && !(ocrEdit_ && ocrEdit_->hasFocus())) {
                    copyOcrSelection();
                    return;
                }
                copyCurrent();
                return;
            }
            break;
        case Qt::Key_P:
            if (e->modifiers() & Qt::ControlModifier) {
                printCurrent();
                return;
            }
            break;
        case Qt::Key_S:
            if (e->modifiers() & Qt::ControlModifier) {
                saveCurrent();
                return;
            }
            break;
        default:
            break;
    }
    QDialog::keyPressEvent(e);
}

void ImageViewer::open(const QStringList& paths, int index, const QString& title, QWidget* parent) {
    if (paths.isEmpty()) return;
    QVector<ImageViewerItem> items;
    items.reserve(paths.size());
    for (const auto& p : paths) {
        ImageViewerItem it;
        it.path = p;
        it.title = QFileInfo(p).fileName();
        items.append(it);
    }
    openItems(items, index, title, parent);
}

void ImageViewer::openItems(const QVector<ImageViewerItem>& items, int index, const QString& title,
                            QWidget* parent,
                            std::function<void(const ImageViewerItem&, const QImage&)> onForward,
                            std::function<void(const ImageViewerItem&)> onLocate) {
    if (items.isEmpty()) return;
    if (parent) {
        const auto existing = parent->findChildren<ImageViewer*>();
        for (auto* old : existing) {
            old->close();
            old->deleteLater();
        }
    }
    auto* v = new ImageViewer(items, index, title, parent);
    v->setForwardCallback(std::move(onForward));
    v->setLocateCallback(std::move(onLocate));
    v->show();
    v->raise();
    v->activateWindow();
}

void ImageViewer::openImage(const QImage& image, const QString& title, QWidget* parent) {
    if (image.isNull()) return;
    if (parent) {
        const auto existing = parent->findChildren<ImageViewer*>();
        for (auto* old : existing) {
            old->close();
            old->deleteLater();
        }
    }
    auto* v = new ImageViewer(QVector<ImageViewerItem>{}, 0, title, parent);
    v->canvas_->setImage(QPixmap::fromImage(image));
    if (v->counterLabel_) v->counterLabel_->setText(QStringLiteral("1 / 1"));
    v->prevBtn_->hide();
    v->nextBtn_->hide();
    v->show();
    v->raise();
    v->activateWindow();
}

// ---------- PrintPreviewDialog ----------

static void drawPrintPageImage(QPainter& p, const QRectF& pageRect, const QImage& srcImg,
                               bool autoFill, bool autoRotate) {
    if (srcImg.isNull() || pageRect.width() <= 0 || pageRect.height() <= 0) return;

    QImage img = srcImg;
    const bool pageWide = pageRect.width() > pageRect.height();
    const bool imgWide = img.width() > img.height();
    if (autoRotate && (pageWide != imgWide)) {
        QTransform tr;
        tr.rotate(90);
        img = img.transformed(tr, Qt::SmoothTransformation);
    }

    const qreal margin = autoFill ? 0.0 : qMin(pageRect.width(), pageRect.height()) * 0.045;
    const QRectF targetArea = pageRect.adjusted(margin, margin, -margin, -margin);
    if (targetArea.width() <= 0 || targetArea.height() <= 0) return;

    p.save();
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setClipRect(targetArea);

    QSizeF drawSize(img.size());
    drawSize.scale(targetArea.size(), autoFill ? Qt::KeepAspectRatioByExpanding : Qt::KeepAspectRatio);
    const QRectF dest(targetArea.center().x() - drawSize.width() / 2.0,
                      targetArea.center().y() - drawSize.height() / 2.0,
                      drawSize.width(), drawSize.height());
    p.drawImage(dest, img);
    p.restore();
}

class PrintSwitch : public QAbstractButton {
public:
    explicit PrintSwitch(QWidget* parent = nullptr) : QAbstractButton(parent) {
        setCheckable(true);
        setFixedSize(44, 24);
        setCursor(Qt::PointingHandCursor);
    }
    void setDarkTheme(bool dark) {
        darkTheme_ = dark;
        update();
    }
    QSize sizeHint() const override { return QSize(44, 24); }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(Qt::NoPen);
        const QColor offCol = darkTheme_ ? QColor("#4A4A4F") : QColor("#D1D1D6");
        p.setBrush(isChecked() ? QColor("#07C160") : offCol);
        p.drawRoundedRect(QRectF(0, 0, width(), height()), height() / 2.0, height() / 2.0);
        const qreal d = height() - 6.0;
        const qreal x = isChecked() ? (width() - d - 3.0) : 3.0;
        p.setBrush(QColor("#FFFFFF"));
        p.drawEllipse(QRectF(x, 3.0, d, d));
    }

private:
    bool darkTheme_ = false;
};

class PrintComboBox : public QComboBox {
public:
    explicit PrintComboBox(QWidget* parent = nullptr) : QComboBox(parent) {
        setCursor(Qt::PointingHandCursor);
        setFixedHeight(32);
        setMinimumWidth(190);
        setMaxVisibleItems(6);
        auto* lv = new QListView(this);
        lv->setUniformItemSizes(true);
        lv->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
        lv->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setView(lv);
        setDarkTheme(ThemeManager::instance().theme().dark);
    }

    void setDarkTheme(bool dark) {
        darkTheme_ = dark;
        setStyleSheet(dark
            ? QStringLiteral(
                  "QComboBox { combobox-popup: 0; background:#2D2D32; color:#F2F2F7; border:1px solid #3C3C42; "
                  "border-radius:6px; padding:4px 32px 4px 10px; font-size:13px; }"
                  "QComboBox:hover { border-color:#505058; }"
                  "QComboBox:focus { border-color:#07C160; }"
                  "QComboBox::drop-down { border:none; width:26px; background:transparent; }"
                  "QComboBox::down-arrow { image:none; width:0px; height:0px; }"
                  "QComboBox QAbstractItemView { background:#262629; color:#F2F2F7; border:1px solid #3E3E44; "
                  "border-radius:8px; padding:4px; selection-background-color:#38383E; selection-color:#FFFFFF; outline:none; }"
                  "QComboBox QAbstractItemView::item { color:#F2F2F7; padding:7px 10px; border-radius:5px; min-height:22px; }"
                  "QComboBox QAbstractItemView::item:hover { background:#35353B; }"
                  "QComboBox QAbstractItemView::item:selected { background:#07C160; color:#FFFFFF; }"
                  "QComboBox QAbstractItemView QScrollBar:vertical { background:transparent; width:6px; margin:4px 1px; }"
                  "QComboBox QAbstractItemView QScrollBar::handle:vertical { background:#4E4E56; border-radius:3px; min-height:24px; }"
                  "QComboBox QAbstractItemView QScrollBar::add-line:vertical, "
                  "QComboBox QAbstractItemView QScrollBar::sub-line:vertical { height:0; }")
            : QStringLiteral(
                  "QComboBox { combobox-popup: 0; background:#F7F7FA; color:#1A1A1E; border:1px solid #DCDCE2; "
                  "border-radius:6px; padding:4px 32px 4px 10px; font-size:13px; }"
                  "QComboBox:hover { border-color:#C2C2CC; }"
                  "QComboBox:focus { border-color:#07C160; }"
                  "QComboBox::drop-down { border:none; width:26px; background:transparent; }"
                  "QComboBox::down-arrow { image:none; width:0px; height:0px; }"
                  "QComboBox QAbstractItemView { background:#FFFFFF; color:#1A1A1E; border:1px solid #DCDCE2; "
                  "border-radius:8px; padding:4px; selection-background-color:#E6F7EE; selection-color:#07C160; outline:none; }"
                  "QComboBox QAbstractItemView::item { color:#1A1A1E; padding:7px 10px; border-radius:5px; min-height:22px; }"
                  "QComboBox QAbstractItemView::item:hover { background:#F2F2F6; }"
                  "QComboBox QAbstractItemView::item:selected { background:#07C160; color:#FFFFFF; }"
                  "QComboBox QAbstractItemView QScrollBar:vertical { background:transparent; width:6px; margin:4px 1px; }"
                  "QComboBox QAbstractItemView QScrollBar::handle:vertical { background:#CCCCCC; border-radius:3px; min-height:24px; }"
                  "QComboBox QAbstractItemView QScrollBar::add-line:vertical, "
                  "QComboBox QAbstractItemView QScrollBar::sub-line:vertical { height:0; }"));
        update();
    }

    void showPopup() override {
        QComboBox::showPopup();
        if (auto* v = view()) {
            if (auto* popup = v->window()) {
                popup->setWindowFlags(popup->windowFlags() | Qt::NoDropShadowWindowHint);
            }
        }
    }

protected:
    void paintEvent(QPaintEvent* e) override {
        QComboBox::paintEvent(e);
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        const QRect badge(width() - 24, (height() - 18) / 2, 18, 18);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#07C160"));
        p.drawRoundedRect(badge, 4, 4);

        QPen pen(QColor("#FFFFFF"), 1.35, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        p.setPen(pen);
        const qreal cx = badge.center().x() + 0.5;
        const qreal cy = badge.center().y() + 0.5;
        p.drawLine(QPointF(cx - 3.2, cy - 1.6), QPointF(cx, cy - 4.4));
        p.drawLine(QPointF(cx, cy - 4.4), QPointF(cx + 3.2, cy - 1.6));
        p.drawLine(QPointF(cx - 3.2, cy + 1.6), QPointF(cx, cy + 4.4));
        p.drawLine(QPointF(cx, cy + 4.4), QPointF(cx + 3.2, cy + 1.6));
    }

private:
    bool darkTheme_ = false;
};

class PrintSpinBox : public QSpinBox {
public:
    explicit PrintSpinBox(QWidget* parent = nullptr) : QSpinBox(parent) {
        setMouseTracking(true);
        setFixedSize(96, 32);
        setDarkTheme(ThemeManager::instance().theme().dark);
    }

    void setDarkTheme(bool dark) {
        darkTheme_ = dark;
        setStyleSheet(dark
            ? QStringLiteral(
                  "QSpinBox { background:#2D2D32; color:#F2F2F7; border:1px solid #3C3C42; border-radius:6px; "
                  "padding:4px 28px 4px 10px; font-size:13px; }"
                  "QSpinBox:hover { border-color:#505058; }"
                  "QSpinBox:focus { border-color:#07C160; }"
                  "QSpinBox::up-button, QSpinBox::down-button { width:24px; border:none; background:transparent; }"
                  "QSpinBox::up-arrow, QSpinBox::down-arrow { image:none; width:0px; height:0px; }")
            : QStringLiteral(
                  "QSpinBox { background:#F7F7FA; color:#1A1A1E; border:1px solid #DCDCE2; border-radius:6px; "
                  "padding:4px 28px 4px 10px; font-size:13px; }"
                  "QSpinBox:hover { border-color:#C2C2CC; }"
                  "QSpinBox:focus { border-color:#07C160; }"
                  "QSpinBox::up-button, QSpinBox::down-button { width:24px; border:none; background:transparent; }"
                  "QSpinBox::up-arrow, QSpinBox::down-arrow { image:none; width:0px; height:0px; }"));
        update();
    }

protected:
    void mouseMoveEvent(QMouseEvent* e) override {
        QStyleOptionSpinBox opt;
        initStyleOption(&opt);
        const QStyle::SubControl sc = style()->hitTestComplexControl(QStyle::CC_SpinBox, &opt, e->pos(), this);
        if (sc != hoverSub_) {
            hoverSub_ = sc;
            update();
        }
        QSpinBox::mouseMoveEvent(e);
    }

    void leaveEvent(QEvent* e) override {
        if (hoverSub_ != QStyle::SC_None) {
            hoverSub_ = QStyle::SC_None;
            update();
        }
        QSpinBox::leaveEvent(e);
    }

    void paintEvent(QPaintEvent* e) override {
        QSpinBox::paintEvent(e);
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        const QRectF cap(width() - 25.5, 4.5, 20.0, height() - 9.0);
        const QColor capBg = darkTheme_ ? QColor("#35353B") : QColor("#ECECF2");
        const QColor capBorder = darkTheme_ ? QColor("#4A4A52") : QColor("#D5D5DF");
        const QColor hoverFill = darkTheme_ ? QColor("#45454E") : QColor("#DFDFE8");
        const QColor arrowCol = darkTheme_ ? QColor("#D1D1D6") : QColor("#4A4A52");

        p.setPen(QPen(capBorder, 1.0));
        p.setBrush(capBg);
        p.drawRoundedRect(cap, 4.5, 4.5);

        const qreal midY = cap.center().y();
        if (hoverSub_ == QStyle::SC_SpinBoxUp) {
            QPainterPath clipUp;
            clipUp.addRoundedRect(cap, 4.5, 4.5);
            p.save();
            p.setClipPath(clipUp);
            p.setPen(Qt::NoPen);
            p.setBrush(hoverFill);
            p.drawRect(QRectF(cap.left(), cap.top(), cap.width(), cap.height() / 2.0));
            p.restore();
        } else if (hoverSub_ == QStyle::SC_SpinBoxDown) {
            QPainterPath clipDn;
            clipDn.addRoundedRect(cap, 4.5, 4.5);
            p.save();
            p.setClipPath(clipDn);
            p.setPen(Qt::NoPen);
            p.setBrush(hoverFill);
            p.drawRect(QRectF(cap.left(), midY, cap.width(), cap.height() / 2.0));
            p.restore();
        }

        p.setPen(QPen(capBorder, 0.8));
        p.drawLine(QPointF(cap.left() + 3.0, midY), QPointF(cap.right() - 3.0, midY));

        QPen ap(arrowCol, 1.35, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        p.setPen(ap);
        const qreal cx = cap.center().x();
        const qreal upY = cap.top() + cap.height() * 0.27;
        const qreal dnY = cap.top() + cap.height() * 0.73;
        p.drawLine(QPointF(cx - 3.0, upY + 1.6), QPointF(cx, upY - 1.4));
        p.drawLine(QPointF(cx, upY - 1.4), QPointF(cx + 3.0, upY + 1.6));
        p.drawLine(QPointF(cx - 3.0, dnY - 1.6), QPointF(cx, dnY + 1.4));
        p.drawLine(QPointF(cx, dnY + 1.4), QPointF(cx + 3.0, dnY - 1.6));
    }

private:
    bool darkTheme_ = false;
    QStyle::SubControl hoverSub_ = QStyle::SC_None;
};

class PrintSheetPreview : public QWidget {
public:
    explicit PrintSheetPreview(const QImage& image, QWidget* parent = nullptr)
        : QWidget(parent), image_(image) {
        setMinimumSize(260, 360);
    }

    void setDarkTheme(bool dark) {
        if (darkTheme_ == dark) return;
        darkTheme_ = dark;
        update();
    }

    void setOptions(const QSizeF& paperMm, bool landscape, bool autoFill, bool autoRotate) {
        paperMm_ = paperMm;
        landscape_ = landscape;
        autoFill_ = autoFill;
        autoRotate_ = autoRotate;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(QPen(darkTheme_ ? QColor("#2A2A2E") : QColor("#DCDCE2"), 1));
        p.setBrush(darkTheme_ ? QColor("#171719") : QColor("#E9EAEE"));
        p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 10, 10);

        QSizeF sheetMm = paperMm_;
        if (landscape_ && sheetMm.height() > sheetMm.width()) {
            sheetMm.transpose();
        } else if (!landscape_ && sheetMm.width() > sheetMm.height()) {
            sheetMm.transpose();
        }

        const QRectF avail = QRectF(rect()).adjusted(22, 22, -22, -22);
        if (avail.width() <= 20 || avail.height() <= 20) return;

        QSizeF fitted = sheetMm;
        fitted.scale(avail.size(), Qt::KeepAspectRatio);
        const QRectF sheetRect(avail.center().x() - fitted.width() / 2.0,
                               avail.center().y() - fitted.height() / 2.0,
                               fitted.width(), fitted.height());

        // Subtle sheet shadow
        p.setPen(Qt::NoPen);
        p.setBrush(darkTheme_ ? QColor(0, 0, 0, 95) : QColor(0, 0, 0, 34));
        p.drawRect(sheetRect.translated(2, 4));

        // White paper sheet
        p.setBrush(QColor("#FFFFFF"));
        p.drawRect(sheetRect);

        drawPrintPageImage(p, sheetRect, image_, autoFill_, autoRotate_);
    }

private:
    QImage image_;
    QSizeF paperMm_ = QSizeF(210.0, 297.0);
    bool landscape_ = false;
    bool autoFill_ = false;
    bool autoRotate_ = true;
    bool darkTheme_ = false;
};

static QPageSize pageSizeFromKey(const QString& key) {
    if (key == QStringLiteral("A3")) return QPageSize(QPageSize::A3);
    if (key == QStringLiteral("A5")) return QPageSize(QPageSize::A5);
    if (key == QStringLiteral("B5")) return QPageSize(QPageSize::JisB5);
    if (key == QStringLiteral("Letter")) return QPageSize(QPageSize::Letter);
    return QPageSize(QPageSize::A4);
}

static QSizeF paperMmFromKey(const QString& key) {
    if (key == QStringLiteral("A3")) return QSizeF(297.0, 420.0);
    if (key == QStringLiteral("A5")) return QSizeF(148.0, 210.0);
    if (key == QStringLiteral("B5")) return QSizeF(176.0, 250.0);
    if (key == QStringLiteral("Letter")) return QSizeF(216.0, 279.0);
    return QSizeF(210.0, 297.0);
}

PrintPreviewDialog::PrintPreviewDialog(const QImage& image, const QString& title, QWidget* parent)
    : QDialog(parent), image_(image), title_(title) {
    setWindowFlags(Qt::Dialog | Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground, true);
    setModal(true);
    setWindowTitle(QStringLiteral("打印预览"));
    setMinimumSize(780, 560);
    resize(880, 640);

    outerLayout_ = new QVBoxLayout(this);
    outerLayout_->setContentsMargins(10, 10, 10, 10);
    auto* frame = new QFrame(this);
    frame_ = frame;
    frame->setObjectName(QStringLiteral("PrintDialogFrame"));
    outerLayout_->addWidget(frame);

    auto* root = new QVBoxLayout(frame);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // Top draggable bar with -, □, ×
    titleBar_ = new QWidget(frame);
    titleBar_->setFixedHeight(42);
    titleBar_->setStyleSheet(QStringLiteral("background:transparent;"));
    auto* tbLay = new QHBoxLayout(titleBar_);
    tbLay->setContentsMargins(16, 0, 10, 0);
    tbLay->setSpacing(4);
    hdrTitle_ = new QLabel(QStringLiteral("打印"), titleBar_);
    tbLay->addWidget(hdrTitle_);
    tbLay->addStretch(1);

    auto makeWinBtn = [&](const QString& tip) {
        auto* b = new QToolButton(titleBar_);
        b->setFixedSize(30, 28);
        b->setToolTip(tip);
        b->setCursor(Qt::PointingHandCursor);
        tbLay->addWidget(b);
        return b;
    };
    minBtn_ = makeWinBtn(QStringLiteral("最小化"));
    maxBtn_ = makeWinBtn(QStringLiteral("最大化 / 还原"));
    closeBtn_ = makeWinBtn(QStringLiteral("关闭"));
    connect(minBtn_, &QToolButton::clicked, this, &QWidget::showMinimized);
    connect(maxBtn_, &QToolButton::clicked, this, &PrintPreviewDialog::toggleMaximizeRestore);
    connect(closeBtn_, &QToolButton::clicked, this, &QDialog::reject);
    root->addWidget(titleBar_);

    auto* body = new QHBoxLayout();
    body->setContentsMargins(16, 4, 18, 18);
    body->setSpacing(18);

    // Left paper preview pane
    auto* preview = new PrintSheetPreview(image_, frame);
    previewWidget_ = preview;
    body->addWidget(preview, 5);

    // Right settings cards + bottom buttons
    auto* rightCol = new QVBoxLayout();
    rightCol->setContentsMargins(0, 0, 0, 0);
    rightCol->setSpacing(12);

    auto makeCard = [&]() {
        auto* card = new QFrame(frame);
        card->setObjectName(QStringLiteral("PrintCard"));
        cards_.append(card);
        return card;
    };
    auto makeLabel = [&](const QString& text, QWidget* p) {
        auto* lbl = new QLabel(text, p);
        fieldLabels_.append(lbl);
        return lbl;
    };
    auto makeDivider = [&](QWidget* p) {
        auto* line = new QFrame(p);
        line->setFixedHeight(1);
        dividers_.append(line);
        return line;
    };

    // Card 1: Printer
    auto* cPrinter = makeCard();
    auto* lPrinter = new QHBoxLayout(cPrinter);
    lPrinter->setContentsMargins(16, 12, 16, 12);
    lPrinter->addWidget(makeLabel(QStringLiteral("打印机"), cPrinter));
    lPrinter->addStretch(1);
    printerCombo_ = new PrintComboBox(cPrinter);
#ifdef LANWECHAT_HAS_PRINTSUPPORT
    const QList<QPrinterInfo> printers = QPrinterInfo::availablePrinters();
    const QString defaultName = QPrinterInfo::defaultPrinterName();
    int defaultIdx = -1;
    for (const auto& pi : printers) {
        printerCombo_->addItem(pi.printerName(), pi.printerName());
        if (!defaultName.isEmpty() && pi.printerName() == defaultName) {
            defaultIdx = printerCombo_->count() - 1;
        }
    }
    if (defaultIdx >= 0) printerCombo_->setCurrentIndex(defaultIdx);
#endif
    if (printerCombo_->count() == 0) {
#ifdef Q_OS_WIN
        printerCombo_->addItem(QStringLiteral("系统默认打印"), QStringLiteral("__SYSTEM_PRINT__"));
#endif
    }
    printerCombo_->addItem(QStringLiteral("导出为 PDF..."), QStringLiteral("__EXPORT_PDF__"));
    lPrinter->addWidget(printerCombo_);
    rightCol->addWidget(cPrinter);

    // Card 2: Copies
    auto* cCopies = makeCard();
    auto* lCopies = new QHBoxLayout(cCopies);
    lCopies->setContentsMargins(16, 12, 16, 12);
    lCopies->addWidget(makeLabel(QStringLiteral("份数"), cCopies));
    lCopies->addStretch(1);
    copiesSpin_ = new PrintSpinBox(cCopies);
    copiesSpin_->setRange(1, 99);
    copiesSpin_->setValue(1);
    lCopies->addWidget(copiesSpin_);
    rightCol->addWidget(cCopies);

    // Card 3: Paper size & orientation
    auto* cPaper = makeCard();
    auto* lPaper = new QVBoxLayout(cPaper);
    lPaper->setContentsMargins(16, 12, 16, 12);
    lPaper->setSpacing(10);

    auto* rSize = new QHBoxLayout();
    rSize->addWidget(makeLabel(QStringLiteral("纸张大小"), cPaper));
    rSize->addStretch(1);
    paperCombo_ = new PrintComboBox(cPaper);
    paperCombo_->addItem(QStringLiteral("A4 (210 x 297mm)"), QStringLiteral("A4"));
    paperCombo_->addItem(QStringLiteral("A3 (297 x 420mm)"), QStringLiteral("A3"));
    paperCombo_->addItem(QStringLiteral("A5 (148 x 210mm)"), QStringLiteral("A5"));
    paperCombo_->addItem(QStringLiteral("B5 (176 x 250mm)"), QStringLiteral("B5"));
    paperCombo_->addItem(QStringLiteral("Letter (216 x 279mm)"), QStringLiteral("Letter"));
    rSize->addWidget(paperCombo_);
    lPaper->addLayout(rSize);
    lPaper->addWidget(makeDivider(cPaper));

    auto* rOrient = new QHBoxLayout();
    rOrient->addWidget(makeLabel(QStringLiteral("纸张方向"), cPaper));
    rOrient->addStretch(1);
    orientCombo_ = new PrintComboBox(cPaper);
    orientCombo_->addItem(QStringLiteral("竖排"), false);
    orientCombo_->addItem(QStringLiteral("横排"), true);
    rOrient->addWidget(orientCombo_);
    lPaper->addLayout(rOrient);
    rightCol->addWidget(cPaper);

    // Card 4: Auto fill & Auto rotate switches
    auto* cFlags = makeCard();
    auto* lFlags = new QVBoxLayout(cFlags);
    lFlags->setContentsMargins(16, 12, 16, 12);
    lFlags->setSpacing(10);

    auto* rFill = new QHBoxLayout();
    rFill->addWidget(makeLabel(QStringLiteral("自动填充"), cFlags));
    rFill->addStretch(1);
    autoFillSwitch_ = new PrintSwitch(cFlags);
    autoFillSwitch_->setChecked(false);
    rFill->addWidget(autoFillSwitch_);
    lFlags->addLayout(rFill);
    lFlags->addWidget(makeDivider(cFlags));

    auto* rRot = new QHBoxLayout();
    rRot->addWidget(makeLabel(QStringLiteral("自动旋转"), cFlags));
    rRot->addStretch(1);
    autoRotateSwitch_ = new PrintSwitch(cFlags);
    autoRotateSwitch_->setChecked(true);
    rRot->addWidget(autoRotateSwitch_);
    lFlags->addLayout(rRot);
    rightCol->addWidget(cFlags);

    rightCol->addStretch(1);

    // Bottom buttons: 取消 + 打印
    auto* btnRow = new QHBoxLayout();
    btnRow->addStretch(1);
    btnRow->setSpacing(10);
    cancelBtn_ = new QPushButton(QStringLiteral("取消"), frame);
    cancelBtn_->setFixedSize(94, 34);
    cancelBtn_->setCursor(Qt::PointingHandCursor);
    connect(cancelBtn_, &QPushButton::clicked, this, &QDialog::reject);
    btnRow->addWidget(cancelBtn_);

    okBtn_ = new QPushButton(QStringLiteral("打印"), frame);
    okBtn_->setFixedSize(94, 34);
    okBtn_->setCursor(Qt::PointingHandCursor);
    okBtn_->setStyleSheet(QStringLiteral(
        "QPushButton { background:#07C160; color:#FFFFFF; border:none; border-radius:6px; "
        "font-size:13px; font-weight:600; }"
        "QPushButton:hover { background:#06AD56; }"
        "QPushButton:pressed { background:#059B4C; }"));
    connect(okBtn_, &QPushButton::clicked, this, &PrintPreviewDialog::executePrint);
    btnRow->addWidget(okBtn_);
    rightCol->addLayout(btnRow);

    body->addLayout(rightCol, 7);
    root->addLayout(body, 1);

    titleBar_->installEventFilter(this);
    hdrTitle_->installEventFilter(this);

    connect(paperCombo_, &QComboBox::currentIndexChanged, this, [this]() { updatePreview(); });
    connect(orientCombo_, &QComboBox::currentIndexChanged, this, [this]() { updatePreview(); });
    connect(autoFillSwitch_, &QAbstractButton::toggled, this, [this](bool) { updatePreview(); });
    connect(autoRotateSwitch_, &QAbstractButton::toggled, this, [this](bool) { updatePreview(); });
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this,
            &PrintPreviewDialog::applyTheme);

    applyTheme();
    updatePreview();

    if (parent) {
        const QPoint center = parent->mapToGlobal(parent->rect().center());
        move(center.x() - width() / 2, center.y() - height() / 2);
    }
}

void PrintPreviewDialog::updatePreview() {
    auto* sheet = static_cast<PrintSheetPreview*>(previewWidget_);
    if (!sheet) return;
    const QString paperKey = paperCombo_ ? paperCombo_->currentData().toString() : QStringLiteral("A4");
    const bool landscape = orientCombo_ && orientCombo_->currentData().toBool();
    const bool autoFill = autoFillSwitch_ && autoFillSwitch_->isChecked();
    const bool autoRotate = autoRotateSwitch_ && autoRotateSwitch_->isChecked();
    sheet->setOptions(paperMmFromKey(paperKey), landscape, autoFill, autoRotate);
}

void PrintPreviewDialog::executePrint() {
    if (image_.isNull()) return;
    const QString targetKey = printerCombo_ ? printerCombo_->currentData().toString() : QString();
    const QString paperKey = paperCombo_ ? paperCombo_->currentData().toString() : QStringLiteral("A4");
    const bool landscape = orientCombo_ && orientCombo_->currentData().toBool();
    const bool autoFill = autoFillSwitch_ && autoFillSwitch_->isChecked();
    const bool autoRotate = autoRotateSwitch_ && autoRotateSwitch_->isChecked();
    const int copies = copiesSpin_ ? copiesSpin_->value() : 1;

    const QPageSize pageSize = pageSizeFromKey(paperKey);
    const QPageLayout::Orientation orient =
        landscape ? QPageLayout::Landscape : QPageLayout::Portrait;

    if (targetKey == QStringLiteral("__EXPORT_PDF__")) {
        const QString baseName =
            title_.isEmpty() ? QStringLiteral("print.pdf") : (QFileInfo(title_).completeBaseName() + QStringLiteral(".pdf"));
        const QString pdfPath = QFileDialog::getSaveFileName(
            this, QStringLiteral("导出为 PDF"), QDir::homePath() + "/" + baseName,
            QStringLiteral("PDF 文件 (*.pdf)"));
        if (pdfPath.isEmpty()) return;
        QPdfWriter writer(pdfPath);
        writer.setTitle(title_.isEmpty() ? QStringLiteral("邻犀打印") : title_);
        writer.setPageSize(pageSize);
        writer.setPageOrientation(orient);
        if (autoFill) writer.setPageMargins(QMarginsF(0, 0, 0, 0));
        QPainter painter(&writer);
        drawPrintPageImage(painter, QRectF(painter.viewport()), image_, autoFill, autoRotate);
        painter.end();
        Toast::showMessage(parentWidget() ? parentWidget() : this, QStringLiteral("已导出 PDF 文件"));
        accept();
        return;
    }

#ifdef LANWECHAT_HAS_PRINTSUPPORT
    const QPrinterInfo pi = QPrinterInfo::printerInfo(targetKey);
    QPrinter printer(pi.isNull() ? QPrinterInfo::defaultPrinter() : pi, QPrinter::HighResolution);
    printer.setDocName(title_.isEmpty() ? QStringLiteral("邻犀图片") : title_);
    printer.setCopyCount(copies);
    printer.setPageSize(pageSize);
    printer.setPageOrientation(orient);
    printer.setFullPage(autoFill);

    QPainter painter(&printer);
    if (!painter.isActive()) {
        Toast::showMessage(this, QStringLiteral("无法连接所选打印机"), 1);
        return;
    }
    drawPrintPageImage(painter, QRectF(painter.viewport()), image_, autoFill, autoRotate);
    painter.end();
    Toast::showMessage(parentWidget() ? parentWidget() : this, QStringLiteral("已发送打印任务"));
    accept();
#elif defined(Q_OS_WIN)
    Q_UNUSED(copies);
    const QString tmp = QDir::tempPath() +
                        QStringLiteral("/lanwechat_print_%1.png")
                            .arg(QDateTime::currentMSecsSinceEpoch());
    if (!image_.save(tmp, "PNG")) {
        Toast::showMessage(this, QStringLiteral("生成打印文件失败"), 1);
        return;
    }
    const std::wstring wpath = QDir::toNativeSeparators(tmp).toStdWString();
    const HINSTANCE res = ShellExecuteW(nullptr, L"print", wpath.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    if (reinterpret_cast<intptr_t>(res) <= 32) {
        Toast::showMessage(this, QStringLiteral("调用系统打印失败，可尝试导出为 PDF"), 1);
        return;
    }
    accept();
#else
    Toast::showMessage(this, QStringLiteral("当前环境不支持直接打印，请选择「导出为 PDF...」"), 1);
#endif
}

void PrintPreviewDialog::toggleMaximizeRestore() {
    isMaximized() ? showNormal() : showMaximized();
    updateWindowChromeState();
}

void PrintPreviewDialog::updateWindowChromeState() {
    const bool max = isMaximized();
    const bool dark = ThemeManager::instance().theme().dark;
    if (outerLayout_) {
        outerLayout_->setContentsMargins(max ? 0 : 10, max ? 0 : 10, max ? 0 : 10, max ? 0 : 10);
    }
    if (frame_) {
        const QString bg = dark ? QStringLiteral("#1C1C1E") : QStringLiteral("#F5F5F7");
        const QString border = dark ? QStringLiteral("#303034") : QStringLiteral("#DCDCE0");
        frame_->setStyleSheet(max
            ? QStringLiteral("#PrintDialogFrame { background:%1; border:none; border-radius:0px; }").arg(bg)
            : QStringLiteral("#PrintDialogFrame { background:%1; border:1px solid %2; border-radius:12px; }")
                  .arg(bg, border));
    }
    const QColor iconCol = dark ? QColor("#D1D1D6") : QColor("#3A3A42");
    if (maxBtn_) {
        maxBtn_->setIcon(makeIcon(max ? Icon::Restore : Icon::Maximize, iconCol, 12));
    }
}

void PrintPreviewDialog::applyTheme() {
    const bool dark = ThemeManager::instance().theme().dark;
    updateWindowChromeState();

    if (hdrTitle_) {
        hdrTitle_->setStyleSheet(
            QStringLiteral("color:%1; font-size:12px; font-weight:500; background:transparent;")
                .arg(dark ? QStringLiteral("#B8B8BE") : QStringLiteral("#3A3A40")));
    }
    const QColor winIconCol = dark ? QColor("#D1D1D6") : QColor("#3A3A42");
    const QString winHover = dark ? QStringLiteral("#2D2D32") : QStringLiteral("#E6E6EC");
    if (minBtn_) {
        minBtn_->setIcon(makeIcon(Icon::Minus, winIconCol, 12));
        minBtn_->setStyleSheet(QStringLiteral("QToolButton { border:0; border-radius:6px; background:transparent; } QToolButton:hover { background:%1; }").arg(winHover));
    }
    if (maxBtn_) {
        maxBtn_->setIcon(makeIcon(isMaximized() ? Icon::Restore : Icon::Maximize, winIconCol, 12));
        maxBtn_->setStyleSheet(QStringLiteral("QToolButton { border:0; border-radius:6px; background:transparent; } QToolButton:hover { background:%1; }").arg(winHover));
    }
    if (closeBtn_) {
        closeBtn_->setIcon(makeIcon(Icon::Close, winIconCol, 12));
        closeBtn_->setStyleSheet(QStringLiteral("QToolButton { border:0; border-radius:6px; background:transparent; } QToolButton:hover { background:#FA5151; }"));
    }

    if (auto* preview = static_cast<PrintSheetPreview*>(previewWidget_)) preview->setDarkTheme(dark);

    const QString cardCss = dark
        ? QStringLiteral("#PrintCard { background:#252528; border:1px solid #303035; border-radius:10px; }")
        : QStringLiteral("#PrintCard { background:#FFFFFF; border:1px solid #E5E5EA; border-radius:10px; }");
    for (auto* c : cards_) {
        if (c) c->setStyleSheet(cardCss);
    }

    const QString lblCss =
        QStringLiteral("color:%1; font-size:14px; font-weight:500; background:transparent;")
            .arg(dark ? QStringLiteral("#E5E5EA") : QStringLiteral("#1A1A1E"));
    for (auto* lbl : fieldLabels_) {
        if (lbl) lbl->setStyleSheet(lblCss);
    }

    const QString divCss =
        QStringLiteral("background:%1; border:none;")
            .arg(dark ? QStringLiteral("#343439") : QStringLiteral("#ECECF0"));
    for (auto* d : dividers_) {
        if (d) d->setStyleSheet(divCss);
    }

    if (auto* c = static_cast<PrintComboBox*>(printerCombo_)) c->setDarkTheme(dark);
    if (auto* c = static_cast<PrintComboBox*>(paperCombo_)) c->setDarkTheme(dark);
    if (auto* c = static_cast<PrintComboBox*>(orientCombo_)) c->setDarkTheme(dark);
    if (auto* sp = static_cast<PrintSpinBox*>(copiesSpin_)) sp->setDarkTheme(dark);
    if (auto* sw = static_cast<PrintSwitch*>(autoFillSwitch_)) sw->setDarkTheme(dark);
    if (auto* sw = static_cast<PrintSwitch*>(autoRotateSwitch_)) sw->setDarkTheme(dark);

    if (cancelBtn_) {
        cancelBtn_->setStyleSheet(dark
            ? QStringLiteral("QPushButton { background:#2D2D31; color:#E5E5EA; border:1px solid #3C3C42; "
                             "border-radius:6px; font-size:13px; }"
                             "QPushButton:hover { background:#38383E; }")
            : QStringLiteral("QPushButton { background:#FFFFFF; color:#1A1A1E; border:1px solid #D5D5DC; "
                             "border-radius:6px; font-size:13px; }"
                             "QPushButton:hover { background:#EFEFF4; }"));
    }
}

bool PrintPreviewDialog::eventFilter(QObject* watched, QEvent* event) {
    if (watched == titleBar_ || qobject_cast<QLabel*>(watched)) {
        if (event->type() == QEvent::MouseButtonPress) {
            auto* me = static_cast<QMouseEvent*>(event);
            if (me->button() == Qt::LeftButton && !isMaximized()) {
                if (watched == titleBar_) {
                    QWidget* child = titleBar_->childAt(me->pos());
                    if (qobject_cast<QAbstractButton*>(child))
                        return QDialog::eventFilter(watched, event);
                }
                if (windowHandle() && windowHandle()->startSystemMove()) return true;
                draggingWin_ = true;
                dragWinOffset_ = me->globalPosition().toPoint() - frameGeometry().topLeft();
                return true;
            }
        } else if (event->type() == QEvent::MouseMove) {
            auto* me = static_cast<QMouseEvent*>(event);
            if (draggingWin_ && (me->buttons() & Qt::LeftButton) && !isMaximized()) {
                move(me->globalPosition().toPoint() - dragWinOffset_);
                return true;
            }
        } else if (event->type() == QEvent::MouseButtonRelease) {
            draggingWin_ = false;
        } else if (event->type() == QEvent::MouseButtonDblClick) {
            auto* me = static_cast<QMouseEvent*>(event);
            if (me->button() == Qt::LeftButton) {
                toggleMaximizeRestore();
                return true;
            }
        }
    }
    return QDialog::eventFilter(watched, event);
}

bool PrintPreviewDialog::nativeEvent(const QByteArray& eventType, void* message, qintptr* result) {
#ifdef Q_OS_WIN
    if (eventType == "windows_generic_MSG" && frame_) {
        auto* msg = static_cast<MSG*>(message);
        if (msg->message == WM_NCHITTEST && !isMaximized()) {
            const int border = 7;
            const QPoint local = mapFromGlobal(QPoint(GET_X_LPARAM(msg->lParam),
                                                      GET_Y_LPARAM(msg->lParam)));
            const QRect r = frame_->geometry();
            if (r.adjusted(-border, -border, border, border).contains(local)) {
                const bool left = local.x() <= r.left() + border;
                const bool right = local.x() >= r.right() - border;
                const bool top = local.y() <= r.top() + border;
                const bool bottom = local.y() >= r.bottom() - border;
                if (top && left) *result = HTTOPLEFT;
                else if (top && right) *result = HTTOPRIGHT;
                else if (bottom && left) *result = HTBOTTOMLEFT;
                else if (bottom && right) *result = HTBOTTOMRIGHT;
                else if (left) *result = HTLEFT;
                else if (right) *result = HTRIGHT;
                else if (top) *result = HTTOP;
                else if (bottom) *result = HTBOTTOM;
                else return QDialog::nativeEvent(eventType, message, result);
                return true;
            }
        }
    }
#endif
    return QDialog::nativeEvent(eventType, message, result);
}

void PrintPreviewDialog::changeEvent(QEvent* e) {
    QDialog::changeEvent(e);
    if (e->type() == QEvent::WindowStateChange) {
        updateWindowChromeState();
    }
}

// ---------- ScreenCapture ----------

ScreenCapture::ScreenCapture(QWidget* parent) : QWidget(parent) {
    setWindowFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool);
    setAttribute(Qt::WA_DeleteOnClose, true);
    setCursor(Qt::CrossCursor);
    setFocusPolicy(Qt::StrongFocus);
    QScreen* screen = QGuiApplication::primaryScreen();
    if (screen) {
        screenGeom_ = screen->geometry();
        screen_ = screen->grabWindow(0);
        mosaicSource_ = screen_.toImage().scaled(qMax(1, screen_.width() / 16),
                                                qMax(1, screen_.height() / 16),
                                                Qt::IgnoreAspectRatio,
                                                Qt::FastTransformation);
    }
    setGeometry(screenGeom_);
    buildToolbar();
}

void ScreenCapture::buildToolbar() {
    toolbar_ = new QWidget(this);
    toolbar_->setObjectName(QStringLiteral("CaptureToolbar"));
    toolbar_->setStyleSheet(QStringLiteral(
        "#CaptureToolbar { background: rgba(28,28,30,238); border: 1px solid rgba(255,255,255,38);"
        " border-radius: 14px; }"
        "#CaptureToolbar QToolButton { color: #E5E5EA; background: transparent; border: none;"
        " border-radius: 8px; font-size: 12px; font-weight: 500; }"
        "#CaptureToolbar QToolButton:hover { background: rgba(255,255,255,22); }"
        "#CaptureToolbar QToolButton:checked { background: #07C160; color: white; }"
        "#CaptureToolbar QToolButton#CaptureDone { background: #07C160; color: white; }"
        "#CaptureToolbar QToolButton#CaptureCancel { color: #C7C7CC; }"));
    auto* row = new QHBoxLayout(toolbar_);
    row->setContentsMargins(8, 8, 8, 8);
    row->setSpacing(6);
    const struct {
        const char* label;
        int width;
        Action action;
        bool checkable;
    } specs[] = {
        {"矩形", 58, Action::Rect, true},   {"画笔", 58, Action::Pen, true},
        {"马赛克", 68, Action::Mosaic, true}, {"箭头", 58, Action::Arrow, true},
        {"撤销", 58, Action::Undo, false},  {"取消", 58, Action::Cancel, false},
        {"完成", 58, Action::Done, false},
    };
    for (const auto& spec : specs) {
        auto* b = new QToolButton(toolbar_);
        b->setText(QString::fromUtf8(spec.label));
        b->setFixedSize(spec.width, 32);
        b->setCursor(Qt::PointingHandCursor);
        b->setCheckable(spec.checkable);
        if (spec.action == Action::Done) b->setObjectName(QStringLiteral("CaptureDone"));
        if (spec.action == Action::Cancel) b->setObjectName(QStringLiteral("CaptureCancel"));
        connect(b, &QToolButton::clicked, this, [this, action = spec.action]() {
            perform(action);
        });
        row->addWidget(b);
        if (spec.checkable) toolButtons_.append(b);
        if (spec.action == Action::Undo) undoBtn_ = b;
        if (spec.action == Action::Done) doneBtn_ = b;
    }
    toolbar_->setFixedSize(468, 48);
    toolbar_->hide();
    syncToolButtons();
}

void ScreenCapture::syncToolButtons() {
    for (int i = 0; i < toolButtons_.size() && i < 4; ++i)
        toolButtons_[i]->setChecked(static_cast<int>(tool_) == i + 1);
}

void ScreenCapture::updateToolbar() {
    if (!toolbar_ || sel_.isEmpty()) return;
    toolbar_->setGeometry(toolbarRect());
    syncToolButtons();
    toolbar_->show();
    toolbar_->raise();
}

void ScreenCapture::begin(std::function<void(const QPixmap&)> cb) {
    auto* cap = new ScreenCapture();
    QObject::connect(cap, &ScreenCapture::captured, cap, [cb](const QPixmap& pm) {
        if (cb) cb(pm);
    });
    cap->showFullScreen();
    cap->raise();
    cap->activateWindow();
    cap->setFocus();
}

QRect ScreenCapture::toolbarRect() const {
    if (sel_.isEmpty()) return {};
    const int w = 468;
    const int h = 48;
    int x = sel_.center().x() - w / 2;
    x = qBound(12, x, qMax(12, width() - w - 12));
    int y = sel_.bottom() + 12;
    if (y + h > height() - 12) y = sel_.top() - h - 12;
    y = qBound(12, y, qMax(12, height() - h - 12));
    return QRect(x, y, w, h);
}

QVector<QPair<QRect, ScreenCapture::Action>> ScreenCapture::toolbarButtons() const {
    QVector<QPair<QRect, Action>> out;
    const QRect bar = toolbarRect();
    if (bar.isEmpty()) return out;
    const Action actions[] = {Action::Rect, Action::Pen,   Action::Mosaic, Action::Arrow,
                              Action::Undo, Action::Cancel, Action::Done};
    const int widths[] = {58, 58, 68, 58, 58, 58, 58};
    int x = bar.left() + 8;
    const int y = bar.top() + 8;
    for (int i = 0; i < 7; ++i) {
        out.append({QRect(x, y, widths[i], 32), actions[i]});
        x += widths[i] + 6;
    }
    return out;
}

ScreenCapture::Action ScreenCapture::actionAt(const QPoint& pos) const {
    for (const auto& b : toolbarButtons())
        if (b.first.contains(pos)) return b.second;
    return Action::Rect; // unused sentinel when no button is hit
}

void ScreenCapture::drawToolbar(QPainter& p) const {
    const QRect bar = toolbarRect();
    if (bar.isEmpty()) return;
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(QColor(255, 255, 255, 38), 1));
    p.setBrush(QColor(28, 28, 30, 238));
    p.drawRoundedRect(bar, 14, 14);
    QFont f = p.font();
    f.setPixelSize(12);
    f.setWeight(QFont::Medium);
    p.setFont(f);
    for (const auto& b : toolbarButtons()) {
        const bool active =
            (b.second == Action::Rect && tool_ == Tool::Rect) ||
            (b.second == Action::Pen && tool_ == Tool::Pen) ||
            (b.second == Action::Mosaic && tool_ == Tool::Mosaic) ||
            (b.second == Action::Arrow && tool_ == Tool::Arrow);
        QColor fill = active ? QColor("#07C160") : QColor(255, 255, 255, 14);
        if (b.second == Action::Done) fill = QColor("#07C160");
        if (b.second == Action::Cancel) fill = QColor(255, 255, 255, 10);
        p.setPen(Qt::NoPen);
        p.setBrush(fill);
        p.drawRoundedRect(b.first, 8, 8);
        p.setPen(active || b.second == Action::Done ? Qt::white : QColor("#E5E5EA"));
        QString label;
        switch (b.second) {
        case Action::Rect: label = QStringLiteral("矩形"); break;
        case Action::Pen: label = QStringLiteral("画笔"); break;
        case Action::Mosaic: label = QStringLiteral("马赛克"); break;
        case Action::Arrow: label = QStringLiteral("箭头"); break;
        case Action::Undo: label = QStringLiteral("撤销"); break;
        case Action::Cancel: label = QStringLiteral("取消"); break;
        case Action::Done: label = QStringLiteral("完成"); break;
        }
        p.drawText(b.first, Qt::AlignCenter, label);
    }
    p.restore();
}

void ScreenCapture::drawMarks(QPainter& p, const QRect& clip) const {
    p.save();
    p.setClipRect(clip);
    p.setRenderHint(QPainter::Antialiasing, true);
    for (const auto& m : marks_) {
        if (m.points.isEmpty()) continue;
        QPen pen(QColor("#FF3B30"), 3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);
        switch (m.tool) {
        case Tool::Rect: {
            if (m.points.size() >= 2) p.drawRect(QRect(m.points.first(), m.points.last()).normalized());
            break;
        }
        case Tool::Pen: {
            QPainterPath path(m.points.first());
            for (int i = 1; i < m.points.size(); ++i) path.lineTo(m.points[i]);
            p.drawPath(path);
            break;
        }
        case Tool::Arrow: {
            if (m.points.size() < 2) break;
            const QPoint a = m.points.first();
            const QPoint b = m.points.last();
            p.drawLine(a, b);
            const double ang = std::atan2(double(b.y() - a.y()), double(b.x() - a.x()));
            const int head = 14;
            const QPoint h1(b.x() - int(head * std::cos(ang - 0.45)),
                            b.y() - int(head * std::sin(ang - 0.45)));
            const QPoint h2(b.x() - int(head * std::cos(ang + 0.45)),
                            b.y() - int(head * std::sin(ang + 0.45)));
            p.drawLine(b, h1);
            p.drawLine(b, h2);
            break;
        }
        case Tool::Mosaic: {
            const int block = 14;
            if (mosaicSource_.isNull()) break;
            for (const QPoint& pt : m.points) {
                if (!clip.contains(pt)) continue;
                const int sx = qBound(0, pt.x() * mosaicSource_.width() / qMax(1, width()),
                                      mosaicSource_.width() - 1);
                const int sy = qBound(0, pt.y() * mosaicSource_.height() / qMax(1, height()),
                                      mosaicSource_.height() - 1);
                const QColor c = mosaicSource_.pixelColor(sx, sy);
                const int bx = (pt.x() / block) * block;
                const int by = (pt.y() / block) * block;
                p.fillRect(QRect(bx, by, block, block), c);
            }
            break;
        }
        default: break;
        }
    }
    p.restore();
}

void ScreenCapture::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.drawPixmap(rect(), screen_);
    p.fillRect(rect(), QColor(0, 0, 0, 105));

    if (sel_.isEmpty()) {
        if (!dragging_) {
            const QString tip = QStringLiteral("拖动选择截屏区域 · Esc 取消");
            QFont f = p.font();
            f.setPixelSize(13);
            p.setFont(f);
            const QFontMetrics fm(f);
            QRect box(0, 28, fm.horizontalAdvance(tip) + 32, 34);
            box.moveLeft((width() - box.width()) / 2);
            p.setPen(QPen(QColor(255, 255, 255, 36), 1));
            p.setBrush(QColor(0, 0, 0, 172));
            p.drawRoundedRect(box, 10, 10);
            p.setPen(Qt::white);
            p.drawText(box, Qt::AlignCenter, tip);
        }
        if (!dragging_) return;
    }

    QRect live = dragging_ ? QRect(origin_, current_).normalized().intersected(rect()) : sel_;
    if (live.width() <= 0 || live.height() <= 0) return;
    const qreal dpr = screen_.isNull() ? 1.0 : screen_.devicePixelRatio();
    p.drawPixmap(live, screen_,
                 QRect(qRound(live.left() * dpr), qRound(live.top() * dpr),
                       qRound(live.width() * dpr), qRound(live.height() * dpr)));
    p.setPen(QPen(QColor("#07C160"), 2));
    p.setBrush(Qt::NoBrush);
    p.drawRect(live.adjusted(0, 0, -1, -1));

    if (annotating_) {
        drawMarks(p, sel_);
    }

    const QString label = QStringLiteral("%1 × %2").arg(live.width()).arg(live.height());
    QFont f = p.font();
    f.setPixelSize(12);
    p.setFont(f);
    const QFontMetrics fm(f);
    QRect textRect(live.left(), live.top() - 26, fm.horizontalAdvance(label) + 16, 22);
    if (textRect.top() < 0) textRect.moveTop(live.bottom() + 6);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0, 0, 0, 180));
    p.drawRoundedRect(textRect, 4, 4);
    p.setPen(Qt::white);
    p.drawText(textRect, Qt::AlignCenter, label);
}

void ScreenCapture::mousePressEvent(QMouseEvent* e) {
    if (!annotating_) {
        if (e->button() == Qt::LeftButton) {
            dragging_ = true;
            origin_ = e->pos();
            current_ = origin_;
            update();
        } else if (e->button() == Qt::RightButton) {
            close();
        }
        return;
    }
    if (e->button() == Qt::RightButton) {
        close();
        return;
    }
    if (e->button() != Qt::LeftButton) return;
    const auto buttons = toolbarButtons();
    for (const auto& b : buttons) {
        if (b.first.contains(e->pos())) {
            perform(b.second);
            return;
        }
    }
    if (!sel_.contains(e->pos())) return;
    marking_ = true;
    markStart_ = e->pos();
    Mark m;
    m.tool = tool_;
    m.points.append(markStart_);
    marks_.append(m);
    update();
}

void ScreenCapture::mouseMoveEvent(QMouseEvent* e) {
    if (!annotating_) {
        if (dragging_) {
            current_ = e->pos();
            update();
        }
        return;
    }
    setCursor(toolbarRect().contains(e->pos()) ? Qt::ArrowCursor : Qt::CrossCursor);
    if (!marking_ || marks_.isEmpty()) return;
    Mark& m = marks_.last();
    const QPoint pos = e->pos();
    if (m.tool == Tool::Pen) {
        if (m.points.last() != pos) m.points.append(pos);
    } else if (m.tool == Tool::Mosaic) {
        const QPoint last = m.points.last();
        const int dist = qMax(qAbs(pos.x() - last.x()), qAbs(pos.y() - last.y()));
        const int steps = qMax(1, dist / 7);
        for (int i = 1; i <= steps; ++i) {
            m.points.append(QPoint(last.x() + (pos.x() - last.x()) * i / steps,
                                   last.y() + (pos.y() - last.y()) * i / steps));
        }
    } else {
        if (m.points.size() == 1) m.points.append(pos);
        else m.points[1] = pos;
    }
    update();
}

void ScreenCapture::mouseReleaseEvent(QMouseEvent* e) {
    if (annotating_) {
        marking_ = false;
        return;
    }
    if (e->button() != Qt::LeftButton || !dragging_) return;
    dragging_ = false;
    QRect sel = QRect(origin_, e->pos()).normalized().intersected(rect());
    if (sel.width() < 8 || sel.height() < 8) {
        close();
        return;
    }
    sel_ = sel;
    annotating_ = true;
    tool_ = Tool::Pen;
    marks_.clear();
    syncToolButtons();
    updateToolbar();
    update();
}

void ScreenCapture::perform(Action action) {
    switch (action) {
    case Action::Rect: tool_ = Tool::Rect; syncToolButtons(); update(); return;
    case Action::Pen: tool_ = Tool::Pen; syncToolButtons(); update(); return;
    case Action::Mosaic: tool_ = Tool::Mosaic; syncToolButtons(); update(); return;
    case Action::Arrow: tool_ = Tool::Arrow; syncToolButtons(); update(); return;
    case Action::Undo:
        if (!marks_.isEmpty()) marks_.removeLast();
        update();
        return;
    case Action::Cancel: close(); return;
    case Action::Done: break;
    }
    if (sel_.isEmpty()) return;
    const qreal dpr = screen_.isNull() ? 1.0 : screen_.devicePixelRatio();
    QPixmap out(qMax(1, qRound(sel_.width() * dpr)), qMax(1, qRound(sel_.height() * dpr)));
    out.setDevicePixelRatio(dpr);
    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.drawPixmap(QRect(0, 0, sel_.width(), sel_.height()), screen_,
                 QRect(qRound(sel_.left() * dpr), qRound(sel_.top() * dpr),
                       qRound(sel_.width() * dpr), qRound(sel_.height() * dpr)));
    p.translate(-sel_.topLeft());
    drawMarks(p, sel_);
    p.end();
    emit captured(out);
    close();
}

void ScreenCapture::keyPressEvent(QKeyEvent* e) {
    if (e->key() == Qt::Key_Escape) {
        close();
        return;
    }
    if (!annotating_) return;
    if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) {
        perform(Action::Done);
    } else if (e->key() == Qt::Key_R) {
        perform(Action::Rect);
    } else if (e->key() == Qt::Key_P) {
        perform(Action::Pen);
    } else if (e->key() == Qt::Key_M) {
        perform(Action::Mosaic);
    } else if (e->key() == Qt::Key_A) {
        perform(Action::Arrow);
    } else if (e->key() == Qt::Key_Z && (e->modifiers() & Qt::ControlModifier)) {
        perform(Action::Undo);
    }
}

// ---------- SafetyDialog ----------

static QPixmap makeQrPixmap(const QString& payload, int size) {
    QPixmap pm(size, size);
    pm.fill(Qt::white);
    if (payload.isEmpty()) return pm;
    try {
        const qrcodegen::QrCode qr =
            qrcodegen::QrCode::encodeText(payload.toUtf8().constData(),
                                          qrcodegen::QrCode::Ecc::MEDIUM);
        const int modules = qr.getSize();
        const int quiet = 4;
        const int total = modules + quiet * 2;
        const int cell = qMax(1, size / total);
        const int offset = (size - cell * total) / 2;
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing, false);
        p.setPen(Qt::NoPen);
        p.setBrush(Qt::black);
        for (int y = 0; y < modules; ++y) {
            for (int x = 0; x < modules; ++x) {
                if (qr.getModule(x, y))
                    p.fillRect(QRect(offset + (x + quiet) * cell,
                                     offset + (y + quiet) * cell, cell, cell),
                               Qt::black);
            }
        }
    } catch (...) {
        // Payload too large for a QR symbol: leave the white placeholder.
    }
    return pm;
}

SafetyDialog::SafetyDialog(const ipc::SafetyInfo& info, QWidget* parent) : QDialog(parent) {
    setWindowTitle(QStringLiteral("好友核验"));
    setFixedSize(420, 700);
    setStyleSheet(QStringLiteral("QDialog { background: palette(window); }"));
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(28, 24, 28, 20);
    root->setSpacing(12);

    auto* title = new QLabel(QStringLiteral("好友核验"), this);
    title->setStyleSheet(QStringLiteral("font-size:20px; font-weight:600;"));
    root->addWidget(title);
    auto* sub = new QLabel(
        QStringLiteral("与 %1 当面核对以下 60 位核验编号以确认身份一致。")
            .arg(QString::fromStdString(info.peer_id)),
        this);
    sub->setObjectName(QStringLiteral("Sub"));
    sub->setWordWrap(true);
    root->addWidget(sub);

    auto* qr = new QLabel(this);
    qr->setPixmap(makeQrPixmap(QString::fromStdString(info.qr_payload), 148));
    qr->setAlignment(Qt::AlignCenter);
    qr->setStyleSheet(QStringLiteral(
        "background:#FFFFFF; border:1px solid rgba(0,0,0,0.08); border-radius:10px; padding:8px;"));
    qr->setFixedSize(166, 166);
    root->addWidget(qr, 0, Qt::AlignHCenter);

    auto* digits = new QLabel(this);
    QString formatted;
    const QString raw = QString::fromStdString(info.digits);
    QString clean;
    for (const QChar ch : raw) {
        if (ch.isDigit()) clean += ch;
    }
    for (int i = 0; i < clean.size(); ++i) {
        formatted += clean.at(i);
        if ((i + 1) % 5 == 0 && i + 1 < clean.size()) {
            if ((i + 1) % 20 == 0)
                formatted += QLatin1Char('\n');
            else
                formatted += QStringLiteral("  ");
        }
    }
    digits->setText(formatted);
    digits->setAlignment(Qt::AlignCenter);
    digits->setTextInteractionFlags(Qt::TextSelectableByMouse);
    digits->setStyleSheet(QStringLiteral(
        "font-family: 'Cascadia Mono','Consolas',monospace; font-size:14px;"
        "background: rgba(127,127,127,0.10); border-radius:8px; padding:14px;"));
    root->addWidget(digits);

    QString dh;
    const QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(info.qr_payload));
    if (doc.isObject()) dh = doc.object().value(QStringLiteral("dh")).toString();
    if (!dh.isEmpty()) {
        auto* fpTitle = new QLabel(QStringLiteral("设备识别码"), this);
        fpTitle->setObjectName(QStringLiteral("SectionTitle"));
        root->addWidget(fpTitle);
        QString pretty;
        for (int i = 0; i < dh.size(); i += 4) {
            if (i > 0) pretty += (i % 32 == 0) ? QLatin1Char('\n') : QLatin1Char(' ');
            pretty += dh.mid(i, 4);
        }
        auto* fp = new QLabel(pretty, this);
        fp->setWordWrap(true);
        fp->setTextInteractionFlags(Qt::TextSelectableByMouse);
        fp->setStyleSheet(
            QStringLiteral("font-family:'Cascadia Mono','Consolas',monospace; font-size:10px;"));
        fp->setObjectName(QStringLiteral("Sub"));
        root->addWidget(fp);
    }
    root->addStretch(1);

    verified_ = new QCheckBox(QStringLiteral("我已核对，标记为已验证"), this);
    verified_->setChecked(info.verified);
    root->addWidget(verified_);
    connect(verified_, &QCheckBox::toggled, this, &SafetyDialog::verifiedChanged);

    auto* closeBtn = new QPushButton(QStringLiteral("关闭"), this);
    closeBtn->setObjectName(QStringLiteral("Ghost"));
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::accept);
    root->addWidget(closeBtn, 0, Qt::AlignRight);
}

// ---------- GroupCreateDialog ----------

GroupCreateDialog::GroupCreateDialog(const QVector<ipc::Contact>& contacts, QWidget* parent)
    : QDialog(parent) {
    setWindowTitle(QStringLiteral("发起群聊"));
    resize(380, 540);
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(18, 18, 18, 16);
    root->setSpacing(10);

    auto* title = new QLabel(QStringLiteral("发起群聊"), this);
    title->setObjectName(QStringLiteral("PageTitle"));
    root->addWidget(title);

    name_ = new QLineEdit(this);
    name_->setObjectName(QStringLiteral("FormInput"));
    name_->setPlaceholderText(QStringLiteral("群名称（可稍后修改）"));
    root->addWidget(name_);

    search_ = new QLineEdit(this);
    search_->setObjectName(QStringLiteral("SearchBox"));
    search_->setPlaceholderText(QStringLiteral("搜索联系人"));
    root->addWidget(search_);

    list_ = new QListWidget(this);
    list_->setStyleSheet(QStringLiteral(
        "QListWidget { background: transparent; border: none; }"
        "QListWidget::item { padding: 6px 2px; }"));
    for (const auto& c : contacts) {
        auto* item = new QListWidgetItem(list_);
        QString name = QString::fromStdString(c.remark.empty() ? c.nickname : c.remark);
        if (name.isEmpty()) name = QString::fromStdString(c.user_id);
        item->setText(name + QStringLiteral("  (") + QString::fromStdString(c.user_id) + ")");
        item->setData(Qt::UserRole, QString::fromStdString(c.user_id));
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(Qt::Unchecked);
    }
    root->addWidget(list_, 1);

    connect(search_, &QLineEdit::textChanged, this, [this](const QString& q) {
        for (int i = 0; i < list_->count(); ++i)
            list_->item(i)->setHidden(!q.isEmpty() &&
                                      !list_->item(i)->text().contains(q, Qt::CaseInsensitive));
    });

    auto* btns = new QHBoxLayout();
    btns->addStretch(1);
    auto* cancel = new QPushButton(QStringLiteral("取消"), this);
    cancel->setObjectName(QStringLiteral("Ghost"));
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    btns->addWidget(cancel);
    auto* ok = new QPushButton(QStringLiteral("创建"), this);
    ok->setObjectName(QStringLiteral("Primary"));
    connect(ok, &QPushButton::clicked, this, [this]() {
        if (selectedMembers().isEmpty()) {
            Toast::showMessage(this, QStringLiteral("请至少选择一位成员"));
            return;
        }
        accept();
    });
    btns->addWidget(ok);
    root->addLayout(btns);
}

QString GroupCreateDialog::groupName() const { return name_->text().trimmed(); }

QStringList GroupCreateDialog::selectedMembers() const {
    QStringList ids;
    for (int i = 0; i < list_->count(); ++i) {
        if (list_->item(i)->checkState() == Qt::Checked)
            ids << list_->item(i)->data(Qt::UserRole).toString();
    }
    return ids;
}

// ---------- ChatFilesWidget & ChatFilesDialog ----------

static QPixmap makeRoundedThumb(const QString& path, int size) {
    QPixmap src;
    if (!path.isEmpty()) src.load(path);
    if (src.isNull()) return {};
    const QPixmap scaled =
        src.scaled(size, size, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    const QRect crop((scaled.width() - size) / 2, (scaled.height() - size) / 2, size, size);
    QPixmap out(size, size);
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing, true);
    QPainterPath clip;
    clip.addRoundedRect(QRectF(0, 0, size, size), 6, 6);
    p.setClipPath(clip);
    p.drawPixmap(0, 0, scaled.copy(crop));
    return out;
}

ChatFilesWidget::ChatFilesWidget(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(10);

    auto* topRow = new QHBoxLayout();
    topRow->setSpacing(8);

    search_ = new QLineEdit(this);
    search_->setObjectName(QStringLiteral("SearchBox"));
    search_->setPlaceholderText(QStringLiteral("搜索文件名"));
    search_->setClearButtonEnabled(true);
    search_->setFixedHeight(32);
    search_->addAction(makeIcon(Icon::Search, ThemeManager::instance().theme().muted, 15),
                       QLineEdit::LeadingPosition);
    topRow->addWidget(search_, 1);

    refreshBtn_ = new QPushButton(QStringLiteral("刷新"), this);
    refreshBtn_->setObjectName(QStringLiteral("Ghost"));
    refreshBtn_->setFixedHeight(32);
    topRow->addWidget(refreshBtn_);
    root->addLayout(topRow);

    auto* filterRow = new QHBoxLayout();
    filterRow->setSpacing(6);

    auto makeTab = [this](const QString& text) {
        auto* b = new QPushButton(text, this);
        b->setObjectName(QStringLiteral("FilterTab"));
        b->setCheckable(true);
        b->setCursor(Qt::PointingHandCursor);
        return b;
    };
    tabAll_ = makeTab(QStringLiteral("全部"));
    tabFiles_ = makeTab(QStringLiteral("文件"));
    tabImages_ = makeTab(QStringLiteral("图片"));
    tabAll_->setChecked(true);
    filterRow->addWidget(tabAll_);
    filterRow->addWidget(tabFiles_);
    filterRow->addWidget(tabImages_);

    scopeWrap_ = new QWidget(this);
    auto* sw = new QHBoxLayout(scopeWrap_);
    sw->setContentsMargins(8, 0, 0, 0);
    sw->setSpacing(4);
    scopeCurrentBtn_ = new QPushButton(QStringLiteral("当前聊天"), scopeWrap_);
    scopeCurrentBtn_->setObjectName(QStringLiteral("FilterTab"));
    scopeCurrentBtn_->setCheckable(true);
    scopeCurrentBtn_->setCursor(Qt::PointingHandCursor);
    scopeAllBtn_ = new QPushButton(QStringLiteral("全部文件"), scopeWrap_);
    scopeAllBtn_->setObjectName(QStringLiteral("FilterTab"));
    scopeAllBtn_->setCheckable(true);
    scopeAllBtn_->setCursor(Qt::PointingHandCursor);
    sw->addWidget(scopeCurrentBtn_);
    sw->addWidget(scopeAllBtn_);
    scopeWrap_->hide();
    filterRow->addWidget(scopeWrap_);

    filterRow->addStretch(1);
    countLabel_ = new QLabel(this);
    countLabel_->setObjectName(QStringLiteral("Hint"));
    filterRow->addWidget(countLabel_);
    root->addLayout(filterRow);

    list_ = new QListWidget(this);
    list_->setSelectionMode(QAbstractItemView::SingleSelection);
    list_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    root->addWidget(list_, 1);

    auto setFilter = [this](FilterKind kind) {
        filter_ = kind;
        tabAll_->setChecked(kind == FilterKind::All);
        tabFiles_->setChecked(kind == FilterKind::Files);
        tabImages_->setChecked(kind == FilterKind::Images);
        rebuildList();
    };
    connect(tabAll_, &QPushButton::clicked, this, [setFilter]() { setFilter(FilterKind::All); });
    connect(tabFiles_, &QPushButton::clicked, this, [setFilter]() { setFilter(FilterKind::Files); });
    connect(tabImages_, &QPushButton::clicked, this,
            [setFilter]() { setFilter(FilterKind::Images); });

    connect(scopeCurrentBtn_, &QPushButton::clicked, this, [this]() {
        setCurrentScope(true);
        emit scopeChanged(true);
    });
    connect(scopeAllBtn_, &QPushButton::clicked, this, [this]() {
        setCurrentScope(false);
        emit scopeChanged(false);
    });

    connect(search_, &QLineEdit::textChanged, this, [this](const QString&) { rebuildList(); });
    connect(refreshBtn_, &QPushButton::clicked, this, &ChatFilesWidget::refreshRequested);
    connect(list_, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* item) {
        if (!item) return;
        const QVariant v = item->data(Qt::UserRole);
        if (!v.isValid()) return;
        const int idx = v.toInt();
        if (idx >= 0 && idx < allAttachments_.size()) emit openRequested(allAttachments_.at(idx));
    });
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this,
            &ChatFilesWidget::refreshTheme);

    refreshTheme();
}

void ChatFilesWidget::setScopeToggleVisible(bool visible) {
    if (scopeWrap_) scopeWrap_->setVisible(visible);
}

void ChatFilesWidget::setCurrentScope(bool currentOnly) {
    currentOnly_ = currentOnly;
    if (scopeCurrentBtn_) scopeCurrentBtn_->setChecked(currentOnly);
    if (scopeAllBtn_) scopeAllBtn_->setChecked(!currentOnly);
}

void ChatFilesWidget::setLocateVisible(bool visible) {
    if (locateVisible_ == visible) return;
    locateVisible_ = visible;
    rebuildList();
}

void ChatFilesWidget::setAttachments(const QVector<ipc::Attachment>& list) {
    allAttachments_ = list;
    rebuildList();
}

void ChatFilesWidget::refreshTheme() {
    const auto& t = ThemeManager::instance().theme();
    if (list_) {
        list_->setStyleSheet(QStringLiteral(
                                 "QListWidget { background: transparent; border: none; outline: none; }"
                                 "QListWidget::item { background: %1; border: 1px solid %2; "
                                 "border-radius: 8px; margin: 3px 0; }"
                                 "QListWidget::item:hover { border-color: %3; }"
                                 "QListWidget::item:selected { background: %4; border-color: %3; }")
                                 .arg(t.cardBg.name(), t.border.name(), t.accent.name(),
                                      t.hoverBg.name()));
    }
    rebuildList();
}

void ChatFilesWidget::updateTabStyles() {}

void ChatFilesWidget::rebuildList() {
    if (!list_) return;
    list_->clear();
    const auto& t = ThemeManager::instance().theme();
    const QString query = search_ ? search_->text().trimmed() : QString();

    int shownCount = 0;
    for (int i = 0; i < allAttachments_.size(); ++i) {
        const auto& a = allAttachments_.at(i);
        if (filter_ == FilterKind::Files && a.is_image) continue;
        if (filter_ == FilterKind::Images && !a.is_image) continue;
        const QString fileName = QString::fromStdString(a.file_name);
        if (!query.isEmpty() && !fileName.contains(query, Qt::CaseInsensitive)) continue;

        ++shownCount;
        auto* item = new QListWidgetItem(list_);
        item->setData(Qt::UserRole, i);

        auto* row = new QWidget(list_);
        auto* h = new QHBoxLayout(row);
        h->setContentsMargins(12, 10, 12, 10);
        h->setSpacing(12);

        auto* thumb = new QLabel(row);
        thumb->setFixedSize(44, 44);
        thumb->setAlignment(Qt::AlignCenter);
        if (a.is_image) {
            QString imgPath = QString::fromStdString(a.thumb_path);
            if (imgPath.isEmpty() || !QFileInfo::exists(imgPath))
                imgPath = QString::fromStdString(a.local_path);
            const QPixmap pm = makeRoundedThumb(imgPath, 44);
            if (!pm.isNull()) {
                thumb->setPixmap(pm);
            } else {
                thumb->setStyleSheet(
                    QStringLiteral("background:%1; border-radius:6px;").arg(t.accentSoft.name()));
                thumb->setPixmap(iconPixmap(Icon::Image, t.accent, 22));
            }
        } else {
            thumb->setPixmap(renderFileBadge(fileName, 36, 42));
        }
        h->addWidget(thumb, 0, Qt::AlignTop);

        auto* col = new QVBoxLayout();
        col->setSpacing(4);
        auto* nameLbl = new QLabel(fileName, row);
        nameLbl->setToolTip(fileName);
        nameLbl->setWordWrap(true);
        nameLbl->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        nameLbl->setStyleSheet(
            QStringLiteral("font-size:13px; font-weight:500; color:%1;").arg(t.text.name()));
        col->addWidget(nameLbl);

        const QString rawState = QString::fromStdString(a.transfer_state).toLower();
        QString stateText = QStringLiteral("已完成");
        if (rawState == QStringLiteral("preparing")) {
            const int pct = a.total_bytes ? int(100.0 * a.transferred_bytes / a.total_bytes) : 0;
            stateText = QStringLiteral("校验中 %1%").arg(pct);
        } else if (rawState == QStringLiteral("active") || rawState == QStringLiteral("pending")) {
            const int pct = a.total_bytes ? int(100.0 * a.transferred_bytes / a.total_bytes) : 0;
            stateText = QStringLiteral("传输中 %1%").arg(pct);
        } else if (rawState == QStringLiteral("paused")) {
            const int pct = a.total_bytes ? int(100.0 * a.transferred_bytes / a.total_bytes) : 0;
            stateText = QStringLiteral("已暂停 %1%").arg(pct);
        } else if (rawState == QStringLiteral("failed")) {
            stateText = QStringLiteral("传输失败");
        } else if (rawState == QStringLiteral("cancelled")) {
            stateText = QStringLiteral("已取消");
        }
        const QString dirTag = a.is_mine ? QStringLiteral("我发送") : QStringLiteral("对方发送");
        auto* meta = new QLabel(
            QStringLiteral("%1 · %2 · %3").arg(formatFileSize(a.file_size), stateText, dirTag), row);
        meta->setStyleSheet(QStringLiteral("font-size:11px; color:%1;").arg(t.subText.name()));
        col->addWidget(meta);
        h->addLayout(col, 1);

        const QString local = QString::fromStdString(a.local_path);
        const bool transferDone =
            rawState.isEmpty() || rawState == QStringLiteral("done") ||
            rawState == QStringLiteral("completed");
        const bool exists = transferDone && !local.isEmpty() && QFileInfo::exists(local);

        auto makeActionBtn = [&](const QString& text, const QString& tip) {
            auto* b = new QPushButton(text, row);
            b->setObjectName(QStringLiteral("Ghost"));
            b->setToolTip(tip);
            b->setCursor(Qt::PointingHandCursor);
            b->setFixedHeight(26);
            b->setStyleSheet(
                QStringLiteral("QPushButton { padding: 2px 10px; font-size: 11px; border-radius: 5px; }"));
            return b;
        };

        QString primaryLabel = exists ? QStringLiteral("打开") : QStringLiteral("下载");
        QString primaryTip = exists ? QStringLiteral("打开文件") : QStringLiteral("下载文件");
        if (rawState == QStringLiteral("preparing") || rawState == QStringLiteral("active") ||
            rawState == QStringLiteral("pending")) {
            primaryLabel = QStringLiteral("暂停");
            primaryTip = QStringLiteral("暂停传输");
        } else if (rawState == QStringLiteral("paused")) {
            primaryLabel = QStringLiteral("继续");
            primaryTip = QStringLiteral("继续断点续传");
        } else if (rawState == QStringLiteral("failed")) {
            primaryLabel = QStringLiteral("重试");
            primaryTip = QStringLiteral("重新尝试断点续传");
        }
        auto* openBtn = makeActionBtn(primaryLabel, primaryTip);
        connect(openBtn, &QPushButton::clicked, this, [this, a]() { emit openRequested(a); });
        h->addWidget(openBtn);

        if (exists) {
            auto* dirBtn = makeActionBtn(QStringLiteral("文件夹"), QStringLiteral("打开所在文件夹"));
            connect(dirBtn, &QPushButton::clicked, this, [local]() {
                QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(local).absolutePath()));
            });
            h->addWidget(dirBtn);
        }

        auto* saveBtn = makeActionBtn(QStringLiteral("另存为"), QStringLiteral("另存为…"));
        connect(saveBtn, &QPushButton::clicked, this, [this, a]() { emit saveRequested(a); });
        h->addWidget(saveBtn);

        if (locateVisible_ && !a.msg_uuid.empty()) {
            auto* locBtn = makeActionBtn(QStringLiteral("定位"), QStringLiteral("定位到聊天记录"));
            connect(locBtn, &QPushButton::clicked, this, [this, a]() { emit locateRequested(a); });
            h->addWidget(locBtn);
        }

        const int estNameW = qMax(180, (list_->viewport()->width() > 360 ? list_->viewport()->width() - 300 : 280));
        QFont nf = nameLbl->font();
        nf.setPixelSize(13);
        const int nameH = QFontMetrics(nf).boundingRect(
            QRect(0, 0, estNameW, 1000), Qt::TextWordWrap | Qt::TextWrapAnywhere, fileName).height();
        item->setSizeHint(QSize(0, qMax(68, nameH + 42)));
        list_->setItemWidget(item, row);
    }

    if (countLabel_) {
        countLabel_->setText(QStringLiteral("共 %1 项").arg(shownCount));
    }

    if (shownCount == 0) {
        auto* emptyItem = new QListWidgetItem(list_);
        emptyItem->setFlags(Qt::NoItemFlags);
        emptyItem->setData(Qt::UserRole, -1);
        emptyItem->setSizeHint(QSize(0, 140));
        auto* emptyLbl = new QLabel(
            query.isEmpty() ? QStringLiteral("暂无聊天文件") : QStringLiteral("未找到匹配的文件"),
            list_);
        emptyLbl->setAlignment(Qt::AlignCenter);
        emptyLbl->setStyleSheet(QStringLiteral("font-size:13px; color:%1;").arg(t.muted.name()));
        list_->setItemWidget(emptyItem, emptyLbl);
    }
}

ChatFilesDialog::ChatFilesDialog(const QString& title, QWidget* parent) : QDialog(parent) {
    setWindowTitle(title);
    resize(780, 560);
    setMinimumSize(620, 440);
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(22, 18, 22, 18);
    root->setSpacing(12);

    auto* head = new QHBoxLayout();
    auto* lbl = new QLabel(title, this);
    lbl->setObjectName(QStringLiteral("PageTitle"));
    head->addWidget(lbl);
    head->addStretch(1);
    auto* closeBtn = new QToolButton(this);
    closeBtn->setIcon(makeIcon(Icon::Close, ThemeManager::instance().theme().subText, 14));
    closeBtn->setFixedSize(28, 28);
    closeBtn->setToolTip(QStringLiteral("关闭"));
    connect(closeBtn, &QToolButton::clicked, this, &QDialog::accept);
    head->addWidget(closeBtn);
    root->addLayout(head);

    files_ = new ChatFilesWidget(this);
    files_->setScopeToggleVisible(true);
    files_->setCurrentScope(true);
    files_->setLocateVisible(true);
    root->addWidget(files_, 1);
}

// ---------- Toast ----------

Toast::Toast(QWidget* parent, const QString& text, int level)
    : QWidget(parent), text_(text), level_(level) {
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
    setAttribute(Qt::WA_ShowWithoutActivating, true);
    QFont f = font();
    f.setPixelSize(13);
    setFont(f);
    const QFontMetrics fm(f);
    setFixedSize(qMin(520, fm.horizontalAdvance(text_) + 46), 42);
}

void Toast::showMessage(QWidget* parent, const QString& text, int level) {
    if (!parent) {
        if (auto* w = QApplication::activeWindow()) parent = w;
    }
    if (!parent) return;
    auto* t = new Toast(parent, text, level);
    const QPoint pos((parent->width() - t->width()) / 2, parent->height() - 96);
    t->move(pos);
    t->show();
    t->raise();
    QTimer::singleShot(2600, t, [t]() { t->deleteLater(); });
}

void Toast::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(28, 28, 28, 235));
    p.drawRoundedRect(rect(), 8, 8);
    const QColor iconColor = level_ > 0 ? QColor("#FA5151") : QColor("#07C160");
    p.drawPixmap(14, (height() - 18) / 2,
                 iconPixmap(level_ > 0 ? Icon::Info : Icon::Check, iconColor, 18));
    p.setPen(QColor("#F2F2F2"));
    p.drawText(rect().adjusted(40, 0, -14, 0), Qt::AlignLeft | Qt::AlignVCenter, text_);
}

} // namespace lanwechat::ui
