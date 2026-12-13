#pragma once

#include "ipc/pb_wire.hpp"

#include <QDialog>
#include <QImage>
#include <QPixmap>
#include <QVector>
#include <QWidget>
#include <functional>

class QCheckBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QToolButton;

namespace lanwechat::ui {

class ImageCanvas;

class ImageViewer : public QDialog {
    Q_OBJECT
public:
    explicit ImageViewer(const QStringList& paths, int index, const QString& title,
                         QWidget* parent = nullptr);
    static void open(const QStringList& paths, int index, const QString& title, QWidget* parent);

protected:
    void resizeEvent(QResizeEvent* e) override;
    void keyPressEvent(QKeyEvent* e) override;

private:
    void showImage(int index);
    void copyCurrent();
    void saveCurrent();

    QStringList paths_;
    int index_ = 0;
    ImageCanvas* canvas_ = nullptr;
    QToolButton* prevBtn_ = nullptr;
    QToolButton* nextBtn_ = nullptr;
};

class ScreenCapture : public QWidget {
    Q_OBJECT
public:
    explicit ScreenCapture(QWidget* parent = nullptr);
    static void begin(std::function<void(const QPixmap&)> onCaptured);

signals:
    void captured(const QPixmap& pixmap);

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent* e) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void mouseReleaseEvent(QMouseEvent* e) override;
    void keyPressEvent(QKeyEvent* e) override;

private:
    enum class Tool { None, Rect, Pen, Mosaic, Arrow };
    enum class Action { Rect, Pen, Mosaic, Arrow, Undo, Cancel, Done };
    struct Mark {
        Tool tool = Tool::None;
        QVector<QPoint> points;
    };
    QRect toolbarRect() const;
    QVector<QPair<QRect, Action>> toolbarButtons() const;
    Action actionAt(const QPoint& pos) const;
    void buildToolbar();
    void updateToolbar();
    void syncToolButtons();
    void perform(Action action);
    void drawMarks(QPainter& p, const QRect& clip) const;
    void drawToolbar(QPainter& p) const;

    QPixmap screen_;
    QImage mosaicSource_;
    QRect screenGeom_;
    QRect sel_;
    QPoint origin_;
    QPoint current_;
    QPoint markStart_;
    bool dragging_ = false;
    bool annotating_ = false;
    bool marking_ = false;
    Tool tool_ = Tool::Pen;
    QVector<Mark> marks_;
    QWidget* toolbar_ = nullptr;
    QVector<QToolButton*> toolButtons_;
    QToolButton* undoBtn_ = nullptr;
    QToolButton* doneBtn_ = nullptr;
};

class SafetyDialog : public QDialog {
    Q_OBJECT
public:
    explicit SafetyDialog(const ipc::SafetyInfo& info, QWidget* parent = nullptr);

signals:
    void verifiedChanged(bool verified);

private:
    QCheckBox* verified_;
};

class GroupCreateDialog : public QDialog {
    Q_OBJECT
public:
    explicit GroupCreateDialog(const QVector<ipc::Contact>& contacts, QWidget* parent = nullptr);
    QString groupName() const;
    QStringList selectedMembers() const;

private:
    QLineEdit* name_;
    QLineEdit* search_;
    QListWidget* list_;
};

class Toast : public QWidget {
    Q_OBJECT
public:
    static void showMessage(QWidget* parent, const QString& text, int level = 0);

protected:
    void paintEvent(QPaintEvent*) override;

private:
    explicit Toast(QWidget* parent, const QString& text, int level);
    QString text_;
    int level_;
};

} // namespace lanwechat::ui
