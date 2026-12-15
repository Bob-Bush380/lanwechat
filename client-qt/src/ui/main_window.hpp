#pragma once

#include "chat_widgets.hpp"
#include "ipc/ipc_client.hpp"
#include "models.hpp"

#include <QHash>
#include <QMainWindow>
#include <QSystemTrayIcon>
#include <QVector>
#include <functional>

class QAction;
class QCheckBox;
class QButtonGroup;
class QFrame;
class QLabel;
class QLineEdit;
class QListView;
class QListWidget;
class QPushButton;
class QStackedWidget;
class QToolButton;

namespace lanwechat::ui {

class LoginWindow;
class SearchOverlay;
class NavBar;
class AvatarWidget;
class ChatFilesWidget;
class StyledComboBox;
struct ImageViewerItem;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(ipc::IpcClient* ipc, QWidget* parent = nullptr);
    ~MainWindow() override;

    void start();
    void openDirectChat(const QString& peerId, const QString& title);
    void openConversation(const QString& convId, const QString& msgUuid = {});
    void showLogin();

signals:
    void loggedOut();

protected:
    void closeEvent(QCloseEvent* e) override;
    void resizeEvent(QResizeEvent* e) override;
    bool nativeEvent(const QByteArray& eventType, void* message, qintptr* result) override;
    void changeEvent(QEvent* e) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void buildUi();
    QWidget* buildWindowControls(QWidget* parent);
    QWidget* buildChatsPage();
    QWidget* buildContactsPage();
    QWidget* buildFilesPage();
    QWidget* buildSettingsPage();
    void buildTray();

    void bootstrap();
    void loadAll();
    void loadConversations();
    void loadContacts();
    void loadContactGroups();
    void loadFiles();
    void loadSettings();
    void applySessionFilter();
    void rebuildContacts();
    void rebuildFiles();
    void updateNavBadge();
    void updateConnectionState(const QString& state, const QString& detail);
    void showContactGroupMenu(const QPoint& globalPos, const QString& contactId);
    void showManageGroupsMenu();
    void createContactGroup(const QStringList& members = {});
    void assignContactToGroup(const QString& contactId, const QString& groupId);
    QString contactGroupFor(const QString& userId) const;
    QString contactGroupNameFor(const QString& userId) const;
    void persistContactGroups(const QString& preferredGroup = {},
                              std::function<void(bool)> onDone = {});

    void selectConversation(const QString& convId, const QString& scrollToUuid = {});
    void fetchOlderAndLocate(const QString& convId, const QString& msgUuid, qint64 beforeId,
                             int remainingPages);
    void selectSessionRow(const QModelIndex& index);
    void upsertConversation(const ipc::Conversation& conv);
    void removeConversation(const QString& convId);
    void markConversationRead(const QString& convId);

    void handleEvent(const ipc::CoreEvent& event);
    void handleMessage(const ipc::Message& msg);
    void handleMessageUpdated(const ipc::Message& msg);
    void handleTransfer(const ipc::TransferProgressEvent& e);
    void handleContactChanged(const ipc::Contact& contact);
    void handleGroupChanged(const ipc::Group& group);

    void sendText(const QString& convId, const QString& text, const QString& replyUuid);
    void sendFiles(const QString& convId, const QStringList& paths);
    void sendImage(const QString& convId, const QImage& image);
    void pickFiles(const QString& convId);
    void pickImage(const QString& convId);
    void sendAttachment(const QString& convId, const QString& path);
    void handleMessageAction(const ipc::Message& msg, MsgAction action);
    void showMessageMenu(const QPoint& globalPos, const ipc::Message& msg);
    void openAttachment(const ipc::Attachment& att, bool saveAs,
                        const QString& knownConvId = QString());
    void forwardImageToTarget(const ImageViewerItem& item, const QImage& editedImage);

    void showSearch();
    void showChatFiles(const QString& convId);
    void startScreenshot();
    void showGroupCreate();
    void showGroupInfo(const QString& convId);
    void showChatInfo(const QString& convId);
    void showAddContact();
    void showProfileMenu();
    void notify(const QString& title, const QString& body);
    void startTaskbarFlash();
    void stopTaskbarFlash();
    void updateTrayIcon(bool unread);

    void applyTheme(const QString& name);
    void persistSettings();
    void refreshProfileCard();
    void refreshProfileGroupOptions(const QString& preferredGroup = {});
    void saveProfile();
    void pickProfileAvatar();

    ipc::IpcClient* ipc_;
    NavBar* nav_ = nullptr;
    QWidget* winControls_ = nullptr;
    QStackedWidget* pages_ = nullptr;
    QToolButton* pinBtn_ = nullptr;
    QToolButton* maxBtn_ = nullptr;
    bool alwaysOnTop_ = false;

    // chats
    SessionListModel* sessionModel_ = nullptr;
    QListView* sessionList_ = nullptr;
    QLineEdit* sessionSearch_ = nullptr;
    QLabel* connectionLabel_ = nullptr;
    QFrame* connBanner_ = nullptr;
    QLabel* connBannerLabel_ = nullptr;
    ChatPanel* chat_ = nullptr;

    // contacts
    ContactListModel* contactModel_ = nullptr;
    QListWidget* contactList_ = nullptr;
    QLineEdit* contactSearch_ = nullptr;
    QWidget* contactDetail_ = nullptr;
    AvatarWidget* contactAvatar_ = nullptr;
    QLabel* contactName_ = nullptr;
    QLabel* contactId_ = nullptr;
    QLabel* contactStatus_ = nullptr;
    QLabel* contactGroupsLabel_ = nullptr;
    QPushButton* contactChatBtn_ = nullptr;
    QToolButton* groupBtn_ = nullptr;
    QVector<ipc::Contact> contacts_;
    QVector<ipc::ContactGroup> contactGroups_;
    QString selectedContact_;

    // files
    ChatFilesWidget* filesView_ = nullptr;
    AttachmentListModel* attachmentModel_ = nullptr;

    // settings
    AvatarWidget* profileAvatarPreview_ = nullptr;
    QLabel* profileIdLabel_ = nullptr;
    QLineEdit* profileNickEdit_ = nullptr;
    StyledComboBox* profileGroupCombo_ = nullptr;
    QButtonGroup* profileAvatarGroup_ = nullptr;
    QVector<QToolButton*> profilePresetBtns_;
    QPushButton* profileSaveBtn_ = nullptr;
    QString draftAvatarSpec_;
    QPushButton* themeLightBtn_ = nullptr;
    QPushButton* themeDarkBtn_ = nullptr;
    QCheckBox* enterSendsBox_ = nullptr;
    QCheckBox* closeTrayBox_ = nullptr;
    QCheckBox* notifyBox_ = nullptr;
    QLabel* serverInfoLabel_ = nullptr;
    QLabel* dataDirLabel_ = nullptr;
    QPushButton* openDataDirBtn_ = nullptr;
    QLabel* versionLabel_ = nullptr;

    // state
    QVector<ipc::Conversation> allConversations_;
    QHash<QString, ipc::Conversation> convCache_;
    QHash<QString, ipc::Group> groups_;
    QString currentConvId_;
    QString pendingScrollUuid_;
    QString myId_;
    QString myNick_;
    QString myAvatar_;
    QString dataDir_;
    QString serverAddr_;
    QString serverFp_;
    QString themeName_ = QStringLiteral("light");
    bool enterSends_ = true;
    bool closeToTray_ = true;
    bool notifications_ = true;
    bool passwordSet_ = false;
    bool loggedIn_ = false;
    bool quitting_ = false;
    bool bootstrapStarted_ = false;
    LoginWindow* login_ = nullptr;
    SearchOverlay* search_ = nullptr;
    QSystemTrayIcon* tray_ = nullptr;
    QAction* showAction_ = nullptr;
    QAction* quitAction_ = nullptr;
    QTimer* trayBlinkTimer_ = nullptr;
    bool trayBlinkOn_ = false;
    bool taskbarFlashing_ = false;
    QString lastNotifyConvId_;
    QString connBannerState_;
    QString connBannerDetail_;
};

} // namespace lanwechat::ui
