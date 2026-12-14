#pragma once

#include "ipc/pb_wire.hpp"

#include <QDialog>
#include <QImage>
#include <QPixmap>
#include <QVector>
#include <QWidget>
#include <functional>

class QAbstractButton;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QToolButton;
class QVBoxLayout;

namespace lanwechat::ui {

class ImageCanvas;

struct ImageViewerItem {
    QString path;
    QString title;
    QString convId;
    QString msgUuid;
    QString attachmentId;
};

class ImageViewer : public QDialog {
    Q_OBJECT
public:
    explicit ImageViewer(const QStringList& paths, int index, const QString& title,
                         QWidget* parent = nullptr);
    explicit ImageViewer(const QVector<ImageViewerItem>& items, int index, const QString& title,
                         QWidget* parent = nullptr);
    static void open(const QStringList& paths, int index, const QString& title, QWidget* parent);
    static void openImage(const QImage& image, const QString& title, QWidget* parent);
    static void openItems(const QVector<ImageViewerItem>& items, int index, const QString& title,
                          QWidget* parent,
                          std::function<void(const ImageViewerItem&, const QImage&)> onForward = {},
                          std::function<void(const ImageViewerItem&)> onLocate = {});

    void setForwardCallback(std::function<void(const ImageViewerItem&, const QImage&)> cb);
    void setLocateCallback(std::function<void(const ImageViewerItem&)> cb);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    bool nativeEvent(const QByteArray& eventType, void* message, qintptr* result) override;
    void changeEvent(QEvent* e) override;
    void resizeEvent(QResizeEvent* e) override;
    void keyPressEvent(QKeyEvent* e) override;

private:
    void initUi(const QString& title, QWidget* parent);
    void showImage(int index);
    void copyCurrent();
    void saveCurrent();
    void printCurrent();
    void forwardCurrent();
    void locateCurrent();
    void openWithSystemDefault();
    void toggleEditMode(bool enabled);
    void extractTextCurrent();
    void startOcrRecognition();
    void copyOcrSelection();
    void updateHintLabel();
    void showContextMenu(const QPoint& globalPos);
    void syncEditToolbar();
    void beginWindowDrag(const QPoint& globalPos);
    void toggleMaximizeRestore();
    void updateWindowChromeState();
    void applyTheme();
    QString materializeCurrentTempFile() const;
    ImageViewerItem currentItem() const;

    QVector<ImageViewerItem> items_;
    int index_ = 0;
    QString baseTitle_;
    QVBoxLayout* outerLayout_ = nullptr;
    QWidget* frame_ = nullptr;
    QWidget* titleBar_ = nullptr;
    ImageCanvas* canvas_ = nullptr;
    QLabel* titleLabel_ = nullptr;
    QLabel* counterLabel_ = nullptr;
    QLabel* hintLabel_ = nullptr;
    QWidget* editBar_ = nullptr;
    QWidget* ocrPanel_ = nullptr;
    QLabel* ocrTitleLabel_ = nullptr;
    QLabel* ocrStatusLabel_ = nullptr;
    QPlainTextEdit* ocrEdit_ = nullptr;
    QPushButton* ocrRetryBtn_ = nullptr;
    QPushButton* ocrCopySelBtn_ = nullptr;
    QPushButton* ocrCopyBtn_ = nullptr;
    QToolButton* ocrCloseBtn_ = nullptr;
    QToolButton* editBtn_ = nullptr;
    QToolButton* ocrBtn_ = nullptr;
    QToolButton* locateBtn_ = nullptr;
    QToolButton* maxBtn_ = nullptr;
    QToolButton* closeBtn_ = nullptr;
    QToolButton* prevBtn_ = nullptr;
    QToolButton* nextBtn_ = nullptr;
    QVector<QToolButton*> topBarBtns_;
    QVector<QToolButton*> toolBtns_;
    QVector<QToolButton*> colorBtns_;
    QVector<QToolButton*> editActionBtns_;
    QToolButton* editDoneBtn_ = nullptr;
    quint64 ocrSeq_ = 0;
    bool draggingWin_ = false;
    QPoint dragWinOffset_;
    std::function<void(const ImageViewerItem&, const QImage&)> onForward_;
    std::function<void(const ImageViewerItem&)> onLocate_;
};

class PrintPreviewDialog : public QDialog {
    Q_OBJECT
public:
    explicit PrintPreviewDialog(const QImage& image, const QString& title,
                                QWidget* parent = nullptr);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    bool nativeEvent(const QByteArray& eventType, void* message, qintptr* result) override;
    void changeEvent(QEvent* e) override;

private:
    void updatePreview();
    void executePrint();
    void toggleMaximizeRestore();
    void updateWindowChromeState();
    void applyTheme();

    QImage image_;
    QString title_;
    QVBoxLayout* outerLayout_ = nullptr;
    QWidget* frame_ = nullptr;
    QWidget* titleBar_ = nullptr;
    QLabel* hdrTitle_ = nullptr;
    QWidget* previewWidget_ = nullptr;
    QComboBox* printerCombo_ = nullptr;
    QSpinBox* copiesSpin_ = nullptr;
    QComboBox* paperCombo_ = nullptr;
    QComboBox* orientCombo_ = nullptr;
    QAbstractButton* autoFillSwitch_ = nullptr;
    QAbstractButton* autoRotateSwitch_ = nullptr;
    QToolButton* minBtn_ = nullptr;
    QToolButton* maxBtn_ = nullptr;
    QToolButton* closeBtn_ = nullptr;
    QPushButton* cancelBtn_ = nullptr;
    QPushButton* okBtn_ = nullptr;
    QVector<QWidget*> cards_;
    QVector<QLabel*> fieldLabels_;
    QVector<QWidget*> dividers_;
    bool draggingWin_ = false;
    QPoint dragWinOffset_;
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

class ChatFilesWidget : public QWidget {
    Q_OBJECT
public:
    explicit ChatFilesWidget(QWidget* parent = nullptr);
    void setScopeToggleVisible(bool visible);
    void setCurrentScope(bool currentOnly);
    bool isCurrentScope() const { return currentOnly_; }
    void setLocateVisible(bool visible);
    void setAttachments(const QVector<ipc::Attachment>& list);
    void refreshTheme();

signals:
    void scopeChanged(bool currentOnly);
    void refreshRequested();
    void openRequested(const lanwechat::ipc::Attachment& att);
    void saveRequested(const lanwechat::ipc::Attachment& att);
    void locateRequested(const lanwechat::ipc::Attachment& att);

private:
    void rebuildList();
    void updateTabStyles();

    enum class FilterKind { All, Files, Images };
    QLineEdit* search_ = nullptr;
    QWidget* scopeWrap_ = nullptr;
    QPushButton* scopeCurrentBtn_ = nullptr;
    QPushButton* scopeAllBtn_ = nullptr;
    QPushButton* tabAll_ = nullptr;
    QPushButton* tabFiles_ = nullptr;
    QPushButton* tabImages_ = nullptr;
    QPushButton* refreshBtn_ = nullptr;
    QLabel* countLabel_ = nullptr;
    QListWidget* list_ = nullptr;
    QVector<ipc::Attachment> allAttachments_;
    FilterKind filter_ = FilterKind::All;
    bool currentOnly_ = false;
    bool locateVisible_ = false;
};

class ChatFilesDialog : public QDialog {
    Q_OBJECT
public:
    explicit ChatFilesDialog(const QString& title, QWidget* parent = nullptr);
    ChatFilesWidget* filesWidget() const { return files_; }

private:
    ChatFilesWidget* files_ = nullptr;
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
