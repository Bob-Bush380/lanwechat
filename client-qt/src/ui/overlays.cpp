#include "overlays.hpp"
#include "ui_common.hpp"
#include "third_party/qrcodegen/qrcodegen.hpp"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QCryptographicHash>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QResizeEvent>
#include <QScreen>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <cmath>
#include <QWindow>

namespace lanwechat::ui {

// ---------- ImageViewer ----------

class ImageCanvas : public QWidget {
public:
    explicit ImageCanvas(QWidget* parent = nullptr) : QWidget(parent) {
        setMouseTracking(true);
        setCursor(Qt::OpenHandCursor);
        setFocusPolicy(Qt::StrongFocus);
        setMinimumSize(320, 240);
    }

    void setImage(const QPixmap& pm) {
        image_ = pm;
        rotation_ = 0;
        fit_ = true;
        offset_ = QPointF();
        recalcFit();
        update();
    }
    bool isNull() const { return image_.isNull(); }
    const QPixmap& image() const { return image_; }
    int rotation() const { return rotation_; }

    void rotate() {
        rotation_ = (rotation_ + 90) % 360;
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
    std::function<void(int)> onZoomChanged;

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
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.fillRect(rect(), QColor("#0E0E10"));
        if (image_.isNull()) {
            p.setPen(QColor("#8E8E93"));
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
        p.restore();
    }
    void resizeEvent(QResizeEvent*) override {
        if (fit_) {
            recalcFit();
            notifyZoom();
        }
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
        if (e->button() == Qt::LeftButton) {
            dragging_ = true;
            last_ = e->pos();
            setCursor(Qt::ClosedHandCursor);
        }
    }
    void mouseMoveEvent(QMouseEvent* e) override {
        if (dragging_) {
            offset_ += e->pos() - last_;
            last_ = e->pos();
            update();
        }
    }
    void mouseReleaseEvent(QMouseEvent* e) override {
        Q_UNUSED(e);
        dragging_ = false;
        setCursor(Qt::OpenHandCursor);
    }
    void mouseDoubleClickEvent(QMouseEvent*) override { toggleActualSize(); }

private:
    QPixmap image_;
    double zoom_ = 1.0;
    int rotation_ = 0;
    bool fit_ = true;
    QPointF offset_;
    bool dragging_ = false;
    QPoint last_;
};

ImageViewer::ImageViewer(const QStringList& paths, int index, const QString& title, QWidget* parent)
    : QDialog(parent), paths_(paths), index_(qBound(0, index, qMax(0, paths.size() - 1))) {
    setWindowFlags(Qt::Dialog | Qt::FramelessWindowHint);
    setAttribute(Qt::WA_DeleteOnClose, true);
    setAttribute(Qt::WA_TranslucentBackground, true);
    setModal(false);
    setWindowTitle(title);

    QScreen* screen = parent ? parent->screen() : QGuiApplication::primaryScreen();
    const QRect avail = screen ? screen->availableGeometry() : QRect(0, 0, 1280, 800);
    const QSize sz(qMin(1000, int(avail.width() * 0.86)), qMin(720, int(avail.height() * 0.86)));
    resize(sz);

    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(18, 18, 18, 18);
    auto* frame = new QFrame(this);
    frame->setObjectName(QStringLiteral("ViewerFrame"));
    frame->setStyleSheet(QStringLiteral(
        "#ViewerFrame { background:#111113; border:1px solid #2C2C30; border-radius:14px; }"));
    outer->addWidget(frame);

    auto* root = new QVBoxLayout(frame);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    auto* bar = new QWidget(frame);
    bar->setFixedHeight(52);
    bar->setStyleSheet(QStringLiteral("background:transparent;"));
    auto* bl = new QHBoxLayout(bar);
    bl->setContentsMargins(16, 0, 10, 0);
    bl->setSpacing(8);
    auto* name = new QLabel(title, bar);
    name->setStyleSheet(QStringLiteral("color:#F2F2F7; font-size:13px; font-weight:600;"));
    name->setMinimumWidth(80);
    name->setMaximumWidth(420);
    name->setTextInteractionFlags(Qt::TextSelectableByMouse);
    bl->addWidget(name, 0, Qt::AlignVCenter);
    auto* counter = new QLabel(bar);
    counter->setObjectName(QStringLiteral("ViewerCounter"));
    counter->setStyleSheet(QStringLiteral("color:#8E8E93; font-size:11px;"));
    bl->addWidget(counter, 0, Qt::AlignVCenter);
    bl->addStretch(1);

    auto addBtn = [&](const QString& text, const QString& tip) {
        auto* b = new QToolButton(bar);
        b->setText(text);
        b->setToolTip(tip);
        b->setAccessibleName(tip);
        b->setFixedSize(32, 32);
        b->setCursor(Qt::PointingHandCursor);
        b->setStyleSheet(QStringLiteral(
            "QToolButton { color:#D1D1D6; border:0; border-radius:7px; font-size:15px; }"
            "QToolButton:hover { background:#2A2A2E; color:#FFFFFF; }"
            "QToolButton:pressed { background:#3A3A3E; }"));
        bl->addWidget(b);
        return b;
    };
    auto* rotateBtn = addBtn(QStringLiteral("↻"), QStringLiteral("顺时针旋转 90° (R)"));
    auto* actualBtn = addBtn(QStringLiteral("1:1"), QStringLiteral("原始尺寸 / 适应窗口"));
    actualBtn->setStyleSheet(QStringLiteral(
        "QToolButton { color:#D1D1D6; border:0; border-radius:7px; font-size:11px; font-weight:600; }"
        "QToolButton:hover { background:#2A2A2E; color:#FFFFFF; }"));
    auto* copyBtn = addBtn(QStringLiteral("⧉"), QStringLiteral("复制图片 (Ctrl+C)"));
    auto* saveBtn = addBtn(QStringLiteral("↓"), QStringLiteral("另存为… (Ctrl+S)"));
    auto* closeBtn = addBtn(QStringLiteral("✕"), QStringLiteral("关闭 (Esc)"));
    root->addWidget(bar);

    auto* canvas = new ImageCanvas(frame);
    canvas_ = canvas;
    root->addWidget(canvas, 1);

    auto* hint = new QLabel(QStringLiteral("滚轮缩放 · 拖动平移 · ← → 切换 · 双击 1:1"), frame);
    hint->setAlignment(Qt::AlignCenter);
    hint->setFixedHeight(30);
    hint->setStyleSheet(QStringLiteral("color:#7C7C80; font-size:11px; background:transparent;"));
    root->addWidget(hint);

    auto addNav = [&](const QString& text, const QString& tip) {
        auto* b = new QToolButton(canvas);
        b->setText(text);
        b->setToolTip(tip);
        b->setAccessibleName(tip);
        b->setFixedSize(40, 40);
        b->setCursor(Qt::PointingHandCursor);
        b->setStyleSheet(QStringLiteral(
            "QToolButton { color:#FFFFFF; background:rgba(28,28,30,0.72); border:1px solid "
            "rgba(255,255,255,0.12); border-radius:20px; font-size:22px; }"
            "QToolButton:hover { background:rgba(58,58,60,0.92); }"));
        b->raise();
        return b;
    };
    prevBtn_ = addNav(QStringLiteral("‹"), QStringLiteral("上一张 (←)"));
    nextBtn_ = addNav(QStringLiteral("›"), QStringLiteral("下一张 (→)"));
    prevBtn_->hide();
    nextBtn_->hide();
    root->setStretchFactor(canvas, 1);

    connect(rotateBtn, &QToolButton::clicked, canvas, &ImageCanvas::rotate);
    connect(actualBtn, &QToolButton::clicked, canvas, &ImageCanvas::toggleActualSize);
    connect(closeBtn, &QToolButton::clicked, this, &QDialog::accept);
    connect(prevBtn_, &QToolButton::clicked, this, [this]() { showImage(index_ - 1); });
    connect(nextBtn_, &QToolButton::clicked, this, [this]() { showImage(index_ + 1); });
    connect(copyBtn, &QToolButton::clicked, this, [this]() { copyCurrent(); });
    connect(saveBtn, &QToolButton::clicked, this, [this]() { saveCurrent(); });

    QTimer::singleShot(0, this, [this, parent, avail, sz]() {
        if (parent) {
            const QPoint center = parent->mapToGlobal(parent->rect().center());
            move(center.x() - sz.width() / 2, center.y() - sz.height() / 2);
        } else {
            move(avail.center().x() - sz.width() / 2, avail.center().y() - sz.height() / 2);
        }
        canvas_->setFocus();
    });

    canvas->onZoomChanged = [actualBtn](int pct) {
        actualBtn->setToolTip(QStringLiteral("缩放 %1% · 点击切换 1:1").arg(pct));
    };
    showImage(index_);
}

void ImageViewer::resizeEvent(QResizeEvent* e) {
    QDialog::resizeEvent(e);
    if (!canvas_ || !prevBtn_ || !nextBtn_) return;
    const int y = qMax(8, (canvas_->height() - 40) / 2);
    prevBtn_->move(14, y);
    nextBtn_->move(canvas_->width() - 54, y);
}

void ImageViewer::showImage(int index) {
    if (paths_.isEmpty()) return;
    index_ = qBound(0, index, paths_.size() - 1);
    const QString path = paths_.at(index_);
    QPixmap pm(path);
    canvas_->setImage(pm);
    if (auto* counter = findChild<QLabel*>(QStringLiteral("ViewerCounter"))) {
        counter->setText(QStringLiteral("%1 / %2").arg(index_ + 1).arg(paths_.size()));
    }
    prevBtn_->setVisible(paths_.size() > 1 && index_ > 0);
    nextBtn_->setVisible(paths_.size() > 1 && index_ < paths_.size() - 1);
}

void ImageViewer::copyCurrent() {
    if (canvas_->isNull()) return;
    QApplication::clipboard()->setPixmap(canvas_->image());
    Toast::showMessage(this, QStringLiteral("已复制到剪贴板"));
}

void ImageViewer::saveCurrent() {
    if (canvas_->isNull()) return;
    const QString suggested =
        paths_.isEmpty() ? QStringLiteral("image.png") : QFileInfo(paths_.at(index_)).fileName();
    const QString target = QFileDialog::getSaveFileName(this, QStringLiteral("保存图片"),
                                                       QDir::homePath() + "/" + suggested);
    if (!target.isEmpty() && !canvas_->image().save(target))
        Toast::showMessage(this, QStringLiteral("保存失败"), 1);
}

void ImageViewer::keyPressEvent(QKeyEvent* e) {
    switch (e->key()) {
        case Qt::Key_Escape:
            accept();
            return;
        case Qt::Key_Left:
            if (index_ > 0) showImage(index_ - 1);
            return;
        case Qt::Key_Right:
            if (index_ + 1 < paths_.size()) showImage(index_ + 1);
            return;
        case Qt::Key_R:
            canvas_->rotate();
            return;
        case Qt::Key_0:
            canvas_->fitToWindow();
            return;
        case Qt::Key_C:
            if (e->modifiers() & Qt::ControlModifier) copyCurrent();
            return;
        case Qt::Key_S:
            if (e->modifiers() & Qt::ControlModifier) saveCurrent();
            return;
        default:
            break;
    }
    QDialog::keyPressEvent(e);
}

void ImageViewer::open(const QStringList& paths, int index, const QString& title, QWidget* parent) {
    if (paths.isEmpty()) return;
    if (parent) {
        const auto existing = parent->findChildren<ImageViewer*>();
        for (auto* old : existing) {
            old->close();
            old->deleteLater();
        }
    }
    auto* v = new ImageViewer(paths, index, title, parent);
    v->show();
    v->raise();
    v->activateWindow();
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
    setWindowTitle(QStringLiteral("安全码"));
    setFixedSize(420, 700);
    setStyleSheet(QStringLiteral("QDialog { background: palette(window); }"));
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(28, 24, 28, 20);
    root->setSpacing(12);

    auto* title = new QLabel(QStringLiteral("安全码"), this);
    title->setStyleSheet(QStringLiteral("font-size:20px; font-weight:600;"));
    root->addWidget(title);
    auto* sub = new QLabel(
        QStringLiteral("与 %1 当面或通过可信渠道比对以下 60 位数字。一致则说明没有中间人。")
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
        auto* fpTitle = new QLabel(QStringLiteral("对方身份密钥指纹（DH）"), this);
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
