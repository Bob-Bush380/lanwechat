#pragma once

#include "ipc/ipc_client.hpp"
#include "models.hpp"
#include "theme_bridge.hpp"

#include <QObject>
#include <QPointer>
#include <QSet>
#include <QSystemTrayIcon>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>
#include <optional>

class QQuickWindow;

namespace ipc = lanwechat::ipc;

namespace lw {

class AppController : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString screen READ screen NOTIFY screenChanged)
    Q_PROPERTY(bool loggedIn READ loggedIn NOTIFY loggedInChanged)
    Q_PROPERTY(QString splashStatus READ splashStatus NOTIFY splashStatusChanged)
    Q_PROPERTY(bool coreReady READ coreReady NOTIFY coreReadyChanged)
    Q_PROPERTY(QString myId READ myId NOTIFY profileChanged)
    Q_PROPERTY(QString myNick READ myNick NOTIFY profileChanged)
    Q_PROPERTY(QString myAvatar READ myAvatar NOTIFY profileChanged)
    Q_PROPERTY(QString avatarRevision READ avatarRevision NOTIFY avatarRevisionChanged)
    Q_PROPERTY(QString versionText READ versionText CONSTANT)

    Q_PROPERTY(bool accountExists READ accountExists NOTIFY loginStateChanged)
    Q_PROPERTY(bool passwordSet READ passwordSet NOTIFY loginStateChanged)
    Q_PROPERTY(bool loginBusy READ loginBusy NOTIFY loginStateChanged)
    Q_PROPERTY(QString loginError READ loginError NOTIFY loginStateChanged)
    Q_PROPERTY(QString serverAddr READ serverAddr NOTIFY loginStateChanged)
    Q_PROPERTY(QString discoveryStatus READ discoveryStatus NOTIFY loginStateChanged)
    Q_PROPERTY(bool discovering READ discovering NOTIFY loginStateChanged)
    Q_PROPERTY(bool serverAvailable READ serverAvailable NOTIFY loginStateChanged)
    Q_PROPERTY(QVariantList discoveredServers READ discoveredServers NOTIFY loginStateChanged)

    Q_PROPERTY(QString connectionState READ connectionState NOTIFY connectionChanged)
    Q_PROPERTY(QString connectionBannerText READ connectionBannerText NOTIFY connectionChanged)
    Q_PROPERTY(QString connectionLabelText READ connectionLabelText NOTIFY connectionChanged)
    Q_PROPERTY(bool connectionOk READ connectionOk NOTIFY connectionChanged)
    Q_PROPERTY(bool windowActive READ windowActive WRITE setWindowActive NOTIFY windowActiveChanged)

    Q_PROPERTY(QString currentConvId READ currentConvId NOTIFY currentConversationChanged)
    Q_PROPERTY(QString currentConvTitle READ currentConvTitle NOTIFY currentConversationChanged)
    Q_PROPERTY(QString currentConvSubtitle READ currentConvSubtitle NOTIFY currentConversationChanged)
    Q_PROPERTY(bool hasConversation READ hasConversation NOTIFY currentConversationChanged)
    Q_PROPERTY(bool currentIsGroup READ currentIsGroup NOTIFY currentConversationChanged)
    Q_PROPERTY(QString chatFilesTitle READ chatFilesTitle NOTIFY chatFilesChanged)
    Q_PROPERTY(QString chatFilesConvId READ chatFilesConvId NOTIFY chatFilesChanged)
    Q_PROPERTY(bool chatFilesCurrentOnly READ chatFilesCurrentOnly NOTIFY chatFilesChanged)

    Q_PROPERTY(QVariantMap selectedContact READ selectedContact NOTIFY selectedContactChanged)
    Q_PROPERTY(QVariantList contactGroupsList READ contactGroupsList NOTIFY contactGroupsChanged)
    Q_PROPERTY(QVariantList profileGroups READ profileGroups NOTIFY contactGroupsChanged)
    Q_PROPERTY(QVariantList presetAvatarList READ presetAvatarList CONSTANT)
    Q_PROPERTY(QVariantMap profileInfo READ profileInfo NOTIFY profileChanged)

    Q_PROPERTY(QString settingsServer READ settingsServer NOTIFY settingsChanged)
    Q_PROPERTY(QString dataDir READ dataDir NOTIFY settingsChanged)
    Q_PROPERTY(bool enterSends READ enterSends NOTIFY settingsChanged)
    Q_PROPERTY(bool closeToTray READ closeToTray NOTIFY settingsChanged)
    Q_PROPERTY(bool notifications READ notifications NOTIFY settingsChanged)
    Q_PROPERTY(bool trayAvailable READ trayAvailable NOTIFY trayChanged)
    Q_PROPERTY(bool quitting READ quitting NOTIFY quittingChanged)
    Q_PROPERTY(bool alwaysOnTop READ alwaysOnTop NOTIFY alwaysOnTopChanged)
    Q_PROPERTY(int totalUnread READ totalUnread NOTIFY unreadChanged)

    Q_PROPERTY(QVariantList searchResults READ searchResults NOTIFY searchResultsChanged)
    Q_PROPERTY(QVariantList directoryResults READ directoryResults NOTIFY directoryResultsChanged)
    Q_PROPERTY(QVariantMap groupInfo READ groupInfo NOTIFY groupInfoChanged)
    Q_PROPERTY(QVariantMap chatInfo READ chatInfo NOTIFY chatInfoChanged)
    Q_PROPERTY(QVariantList forwardTargets READ forwardTargets NOTIFY forwardTargetsChanged)
    Q_PROPERTY(bool ocrBusy READ ocrBusy NOTIFY ocrStateChanged)
    Q_PROPERTY(QString ocrText READ ocrText NOTIFY ocrStateChanged)
    Q_PROPERTY(QString ocrEngine READ ocrEngine NOTIFY ocrStateChanged)
    Q_PROPERTY(QString ocrError READ ocrError NOTIFY ocrStateChanged)
    Q_PROPERTY(QString ocrImagePath READ ocrImagePath NOTIFY ocrStateChanged)
    Q_PROPERTY(bool viewerOcrBusy READ viewerOcrBusy NOTIFY viewerOcrChanged)
    Q_PROPERTY(QVariantList viewerOcrBlocks READ viewerOcrBlocks NOTIFY viewerOcrChanged)
    Q_PROPERTY(QString viewerOcrText READ viewerOcrText NOTIFY viewerOcrChanged)
    Q_PROPERTY(QString viewerOcrEngine READ viewerOcrEngine NOTIFY viewerOcrChanged)
    Q_PROPERTY(QString viewerOcrPath READ viewerOcrPath NOTIFY viewerOcrChanged)
    Q_PROPERTY(QString viewerOcrError READ viewerOcrError NOTIFY viewerOcrChanged)

    Q_PROPERTY(QObject* conversationsModel READ conversationsModel CONSTANT)
    Q_PROPERTY(QObject* messagesModel READ messagesModel CONSTANT)
    Q_PROPERTY(QObject* contactsModel READ contactsModel CONSTANT)
    Q_PROPERTY(QObject* filesModel READ filesModel CONSTANT)
    Q_PROPERTY(QObject* chatFilesModel READ chatFilesModel CONSTANT)

public:
    explicit AppController(ipc::IpcClient* ipc, ThemeBridge* theme, QObject* parent = nullptr);

    void start();

protected:     bool eventFilter(QObject* watched, QEvent* event) override;

public:
    QString screen() const { return screen_; }
    bool loggedIn() const { return loggedIn_; }
    QString splashStatus() const { return splashStatus_; }
    bool coreReady() const { return coreReady_; }
    QString myId() const { return myId_; }
    QString myNick() const { return myNick_; }
    QString myAvatar() const { return myAvatar_; }
    QString avatarRevision() const;
    QString versionText() const { return QStringLiteral("邻犀 0.1.0 · IPC 协议 v2"); }

    bool accountExists() const { return accountExists_; }
    bool passwordSet() const { return passwordSet_; }
    bool loginBusy() const { return loginBusy_; }
    QString loginError() const { return loginError_; }
    QString serverAddr() const { return selectedAddr_; }
    QString discoveryStatus() const { return discoveryStatus_; }
    bool discovering() const { return discovering_; }
    bool serverAvailable() const { return !selectedAddr_.isEmpty(); }
    QVariantList discoveredServers() const { return discoveredServers_; }

    QString connectionState() const { return connState_; }
    QString connectionBannerText() const { return connBannerText_; }
    QString connectionLabelText() const { return connLabelText_; }
    bool connectionOk() const { return connOk_; }
    bool windowActive() const { return windowActive_; }
    void setWindowActive(bool active);

    QString currentConvId() const { return currentConvId_; }
    QString currentConvTitle() const { return currentConvTitle_; }
    QString currentConvSubtitle() const { return currentConvSubtitle_; }
    bool hasConversation() const { return !currentConvId_.isEmpty(); }
    bool currentIsGroup() const { return currentIsGroup_; }
    QString chatFilesTitle() const { return chatFilesTitle_; }
    QString chatFilesConvId() const { return chatFilesConvId_; }
    bool chatFilesCurrentOnly() const { return chatFilesCurrentOnly_; }

    QVariantMap selectedContact() const { return selectedContact_; }
    QVariantList contactGroupsList() const;
    QVariantList profileGroups() const;
    QVariantList presetAvatarList() const;
    QVariantMap profileInfo() const;

    QString settingsServer() const { return settingsServer_; }
    QString dataDir() const { return dataDir_; }
    bool enterSends() const { return enterSends_; }
    bool closeToTray() const { return closeToTray_; }
    bool notifications() const { return notifications_; }
    bool trayAvailable() const;
    bool quitting() const { return quitting_; }
    bool alwaysOnTop() const { return alwaysOnTop_; }
    int totalUnread() const { return totalUnread_; }

    QVariantList searchResults() const { return searchResults_; }
    QVariantList directoryResults() const { return directoryResults_; }
    QVariantMap groupInfo() const { return groupInfo_; }
    QVariantMap chatInfo() const { return chatInfo_; }
    QVariantList forwardTargets() const { return forwardTargets_; }
    bool ocrBusy() const { return ocrBusy_; }
    QString ocrText() const { return ocrText_; }
    QString ocrEngine() const { return ocrEngine_; }
    QString ocrError() const { return ocrError_; }
    QString ocrImagePath() const { return ocrImagePath_; }
    bool viewerOcrBusy() const { return viewerOcrBusy_; }
    QVariantList viewerOcrBlocks() const { return viewerOcrBlocks_; }
    QString viewerOcrText() const { return viewerOcrText_; }
    QString viewerOcrEngine() const { return viewerOcrEngine_; }
    QString viewerOcrPath() const { return viewerOcrPath_; }
    QString viewerOcrError() const { return viewerOcrError_; }

    QObject* conversationsModel() const { return conversations_; }
    QObject* messagesModel() const { return messages_; }
    QObject* contactsModel() const { return contacts_; }
    QObject* filesModel() const { return files_; }
    QObject* chatFilesModel() const { return chatFiles_; }

    // ---- window / platform integration ----
    Q_INVOKABLE void attachWindow(QObject* window);
    Q_INVOKABLE void setAlwaysOnTop(bool on);
    Q_INVOKABLE void toggleMaximize();
    Q_INVOKABLE void minimizeWindow();
    Q_INVOKABLE void quitApp();
    Q_INVOKABLE QString fileUrl(const QString& path) const;
    Q_INVOKABLE QString defaultSaveUrl(const QString& fileName) const;
    Q_INVOKABLE QString localPath(const QString& urlOrPath) const;
    Q_INVOKABLE QString avatarUrl(const QString& key, bool group) const;
    Q_INVOKABLE QString iconUrl(const QString& name, const QString& colorHex) const;

    // ---- login ----
    Q_INVOKABLE void discoverServers();
    Q_INVOKABLE void setServerManual(const QString& addr);
    Q_INVOKABLE void submitLogin(const QString& userId, const QString& password);
    Q_INVOKABLE void submitRegister(const QString& userId, const QString& nickname,
                                    const QString& password, const QString& confirm);
    Q_INVOKABLE void clearLoginError();
    Q_INVOKABLE void logout();

    // ---- conversations / chat ----
    Q_INVOKABLE void setSessionSearch(const QString& text);
    Q_INVOKABLE void selectConversation(const QString& convId, const QString& msgUuid = {});
    Q_INVOKABLE void openDirectChat(const QString& peerId, const QString& title);
    Q_INVOKABLE void loadMoreMessages();
    Q_INVOKABLE void markCurrentRead();
    Q_INVOKABLE void markReadConversation(const QString& convId);
    Q_INVOKABLE void sendText(const QString& text, const QString& replyUuid = {});
    Q_INVOKABLE void saveDraft(const QString& text);
    Q_INVOKABLE bool clipboardHasImage() const;
    Q_INVOKABLE QVariantList clipboardFiles() const;
    Q_INVOKABLE bool sendImageFromClipboard();
    Q_INVOKABLE void sendFilesFromUrls(const QVariantList& urls);
    Q_INVOKABLE void sendLocalPaths(const QVariantList& paths);
    Q_INVOKABLE QString saveDataUrlToTemp(const QString& dataUrl, const QString& fileName);
    Q_INVOKABLE void attachmentAction(const QString& attachmentId, const QString& action);
    Q_INVOKABLE void openAttachmentById(const QString& attachmentId);
    Q_INVOKABLE void saveAttachmentToUrl(const QString& attachmentId, const QString& url);
    Q_INVOKABLE QString attachmentFileName(const QString& attachmentId) const;
    Q_INVOKABLE void deleteMessage(const QString& uuid);
    Q_INVOKABLE void setConversationFlags(const QString& convId, bool pinned, bool muted);
    Q_INVOKABLE void deleteConversation(const QString& convId);
    Q_INVOKABLE QVariantMap conversationInfo(const QString& convId) const;

    // ---- contacts / groups ----
    Q_INVOKABLE void selectContact(const QString& userId);
    Q_INVOKABLE void setContactSearch(const QString& text);
    Q_INVOKABLE void createContactGroup(const QString& name);
    Q_INVOKABLE void assignMyGroup(const QString& groupId);
    Q_INVOKABLE void directorySearch(const QString& query);
    Q_INVOKABLE void addContact(const QString& userId, const QString& nickname);
    Q_INVOKABLE void requestGroupInfo(const QString& convId);
    Q_INVOKABLE void requestChatInfo(const QString& convId);
    Q_INVOKABLE QVariantList groupMemberCandidates(const QString& convId) const;
    Q_INVOKABLE void createGroup(const QString& name, const QVariantList& memberIds);
    Q_INVOKABLE void updateGroupAnnouncement(const QString& convId, const QString& text);
    Q_INVOKABLE void updateGroupAlias(const QString& convId, const QString& alias);
    Q_INVOKABLE void groupAddMembers(const QString& convId, const QVariantList& memberIds);
    Q_INVOKABLE void groupRemoveMember(const QString& convId, const QString& userId);
    Q_INVOKABLE void groupLeave(const QString& convId);
    Q_INVOKABLE void groupDissolve(const QString& convId);

    // ---- search / files ----
    Q_INVOKABLE void searchChanged(const QString& query);
    Q_INVOKABLE void openSearchResult(const QVariantMap& item);
    Q_INVOKABLE void setFilesFilter(const QString& kind, const QString& query);
    Q_INVOKABLE void reloadFiles();
    Q_INVOKABLE void loadChatFiles(const QString& convId, bool currentOnly);
    Q_INVOKABLE void setChatFilesFilter(const QString& kind, const QString& query);
    Q_INVOKABLE void locateMessageInChat(const QString& convId, const QString& msgUuid);

    // ---- settings / profile ----
    Q_INVOKABLE QString pickAvatarFromUrl(const QString& url);
    Q_INVOKABLE void setDraftAvatar(const QString& nickname, const QString& spec);
    Q_INVOKABLE void saveProfile(const QString& nickname, const QString& avatarSpec,
                                 const QString& groupId);
    Q_INVOKABLE void applyTheme(const QString& name);
    Q_INVOKABLE void toggleTheme();
    Q_INVOKABLE void applyAccentColor(const QString& id);
    Q_INVOKABLE void setEnterSends(bool value);
    Q_INVOKABLE void setCloseToTray(bool value);
    Q_INVOKABLE void setNotifications(bool value);
    Q_INVOKABLE void openDataDir();
    Q_INVOKABLE void exportBackup(const QString& passphrase, const QString& url);
    Q_INVOKABLE void exportMigrationBackup(const QString& passphrase, const QString& url);
    Q_INVOKABLE void importBackup(const QString& url, const QString& passphrase);
    Q_INVOKABLE void uploadMigrationBackup(const QString& passphrase, bool overwrite = true);
    Q_INVOKABLE void restoreMigrationBackupFromServer(const QString& userId, const QString& passphrase);

    // ---- viewer / print / screenshot ----
    Q_INVOKABLE void copyText(const QString& text);
    Q_INVOKABLE bool copyImageFile(const QString& path);
    Q_INVOKABLE void openWithSystem(const QString& path);
    Q_INVOKABLE void openInFolder(const QString& path);
    Q_INVOKABLE void forwardImage(const QString& path, const QString& targetConvId);
    Q_INVOKABLE void prepareForwardTargets();
    Q_INVOKABLE QVariantList printers() const;
    Q_INVOKABLE QString defaultPrinterName() const;
    Q_INVOKABLE bool printImage(const QString& path, const QString& printerName, int copies,
                                const QString& paperSize, bool landscape, bool autoFill,
                                bool autoRotate);
    Q_INVOKABLE bool exportImagePdf(const QString& path, const QString& targetUrl,
                                    const QString& paperSize, bool landscape, bool autoFill,
                                    bool autoRotate);
    Q_INVOKABLE QString startScreenshot();
    Q_INVOKABLE void endScreenshot();
    Q_INVOKABLE void sendToast(const QString& text, int level = 0);
    Q_INVOKABLE int messageRow(const QString& uuid) const;
    Q_INVOKABLE void clearMessageHighlight();
    Q_INVOKABLE bool copyFileTo(const QString& sourcePath, const QString& targetUrl);
    Q_INVOKABLE QString prepareScreenshotMosaic(const QString& sourcePath, int logicalW,
                                                int logicalH, int blockSize = 12);
    Q_INVOKABLE QString renderScreenshot(const QString& sourcePath, int sx, int sy, int sw, int sh,
                                         double logicalW, double logicalH,
                                         const QVariantList& marks);
    Q_INVOKABLE void recognizeImageText(const QString& pathOrUrl);
    Q_INVOKABLE void recognizeAttachmentText(const QString& attachmentId);
    Q_INVOKABLE void clearOcrResult();
    Q_INVOKABLE void insertTextIntoComposer(const QString& text);
    Q_INVOKABLE void startViewerOcr(const QString& pathOrUrl);
    Q_INVOKABLE void clearViewerOcr();
    Q_INVOKABLE void showViewerOcrDialog();

signals:
    void screenChanged();
    void loggedInChanged();
    void splashStatusChanged();
    void coreReadyChanged();
    void profileChanged();
    void avatarRevisionChanged();
    void loginStateChanged();
    void connectionChanged();
    void windowActiveChanged();
    void currentConversationChanged();
    void conversationSwitched(const QString& convId);
    void chatFilesChanged();
    void selectedContactChanged();
    void contactGroupsChanged();
    void settingsChanged();
    void trayChanged();
    void quittingChanged();
    void alwaysOnTopChanged();
    void unreadChanged();
    void searchResultsChanged();
    void directoryResultsChanged();
    void groupInfoChanged();
    void chatInfoChanged();
    void forwardTargetsChanged();

    void toast(const QString& text, int level);
    void focusComposerRequested();
    void scrollToBottomRequested();
    void scrollToMessageRequested(const QString& uuid);
    void restoreComposerTextRequested(const QString& convId, const QString& text);
    void openImageViewerRequested(const QVariantList& items, int index, const QString& title);
    void screenshotReady(const QString& path, int x, int y, int w, int h);
    void serverDialogRequested();
    void activateWindowRequested();
    void openConversationRequested(const QString& convId, const QString& msgUuid);
    void loginShown();
    void sendFromComposerRequested();
    void ocrStateChanged();
    void ocrDialogRequested();
    void insertComposerTextRequested(const QString& text);
    void viewerOcrChanged();

private slots:
    void onAuthenticated(const QString& coreVersion);
    void onCoreEvent(const lanwechat::ipc::CoreEvent& event);
    void onIpcError(quint32 code, const QString& message);
    void onDisconnected();
    void onThemeChanged();

private:
    void setScreen(const QString& screen);
    void setLoginError(const QString& error);
    void updateAvatarRevision();
    void prepareLoginFromState(const ipc::AppState& st);
    void applyRestoredIdentity(const QString& uid, const QString& nick, const QString& avatar);
    void enterMain(const QString& uid);
    void loadAll();
    void loadConversations();
    void loadContacts();
    void loadContactGroups();
    void loadFiles();
    void loadSettings();
    void applySessionFilter();
    void rebuildContacts();
    void rebuildFiles();
    void rebuildChatFiles();
    void updateConnection(const QString& state, const QString& detail);
    void upsertConversation(const ipc::Conversation& conv);
    void removeConversationLocal(const QString& convId);
    void handleMessage(const ipc::Message& msg);
    void handleMessageUpdated(const ipc::Message& msg);
    void handleTransferEvent(const ipc::TransferProgressEvent& e);
    void handleContactChanged(const ipc::Contact& contact);
    void handleGroupChanged(const ipc::Group& group);
    void handleLoggedOut();
    void markConversationRead(const QString& convId);
    void fetchOlderAndLocate(const QString& convId, const QString& msgUuid, qint64 beforeId,
                             int remaining);
    void persistSettings();
    void rebuildSearchResults();
    void persistContactGroups(const QString& preferredGroup,
                              std::function<void(bool)> onDone = {});
    void resolveCurrentGroupMeta();
    void updateTrayState();
    void notify(const QString& title, const QString& body);
    void startTaskbarFlash();
    void stopTaskbarFlash();
    std::optional<ipc::Attachment> findAttachment(const QString& attachmentId) const;
    void tryOpenPendingImage(const QString& attachmentId);
    void sendAttachmentPath(const QString& convId, const QString& path);
    void openAttachment(const ipc::Attachment& att, bool saveAs, const QString& knownConvId = {});
    void setGroupInfoFrom(const ipc::Group& g);
    void showLoginInternal();
    QString contactGroupFor(const QString& userId) const;
    QString contactGroupNameFor(const QString& userId) const;
    QString convTitle(const ipc::Conversation& c) const;
    void updateForwardTargets();
    void updateWindowMask();

    ipc::IpcClient* ipc_;
    ThemeBridge* theme_;
    QPointer<QQuickWindow> window_;
    QPointer<QObject> keyFilterItem_;

    ConversationModel* conversations_;
    MessageModel* messages_;
    ContactModel* contacts_;
    AttachmentModel* files_;
    AttachmentModel* chatFiles_;

    QString screen_ = QStringLiteral("splash");
    bool loggedIn_ = false;
    bool coreReady_ = false;
    QString splashStatus_ = QStringLiteral("正在启动服务…");
    bool bootstrapDone_ = false;
    bool quitting_ = false;

    QString myId_, myNick_, myAvatar_;
    QString serverAddr_, serverFp_;

    bool accountExists_ = false;
    bool passwordSet_ = false;
    bool loginBusy_ = false;
    QString loginError_;
    QString discoveryStatus_ = QStringLiteral("正在搜索局域网服务器…");
    bool discovering_ = false;
    QString selectedAddr_, selectedFp_, selectedName_;
    QVariantList discoveredServers_;
    uint64_t discoverSeq_ = 0;

    QString connState_ = QStringLiteral("Connecting");
    QString connBannerText_;
    QString connLabelText_;
    bool connOk_ = false;
    bool windowActive_ = false;
    bool alwaysOnTop_ = false;

    QString sessionSearch_;
    bool screenshotActive_ = false;
    QSet<QString> pendingOpenImages_;
    ipc::SearchResult searchCoreResult_;
    bool searchCoreOk_ = false;
    bool searchFilesOk_ = false;
    QString currentConvId_;
    QString currentConvTitle_;
    QString currentConvSubtitle_;
    bool currentIsGroup_ = false;
    QString pendingScrollUuid_;
    bool hasMoreMessages_ = false;

    QVector<ipc::Conversation> allConversations_;
    QVector<ipc::Contact> contactList_;
    QVector<ipc::ContactGroup> contactGroups_;
    QString contactSearch_;
    QHash<QString, ipc::Group> groups_;
    QHash<QString, bool> onlineMap_;
    QString selectedContactId_;

    QVariantMap selectedContact_;
    QVariantList searchResults_;
    QVector<ipc::Attachment> matchedSearchFiles_;
    QVector<ipc::Attachment> allFiles_;
    QVector<ipc::Attachment> chatFilesAll_;
    QString filesFilterKind_ = QStringLiteral("all");
    QString filesFilterQuery_;
    QString chatFilesFilterKind_ = QStringLiteral("all");
    QString chatFilesFilterQuery_;
    QString chatFilesConvId_;
    QString chatFilesTitle_ = QStringLiteral("聊天文件");
    bool chatFilesCurrentOnly_ = false;
    uint64_t searchSeq_ = 0;

    QVariantList directoryResults_;
    QVariantMap groupInfo_;
    QVariantMap chatInfo_;
    QVariantList forwardTargets_;
    QString forwardPath_;

    QString settingsServer_;
    QString dataDir_;
    bool enterSends_ = true;
    bool closeToTray_ = true;
    bool notifications_ = true;

    QSystemTrayIcon* tray_ = nullptr;
    QTimer* trayBlinkTimer_ = nullptr;
    bool trayBlinkOn_ = false;
    bool taskbarFlashing_ = false;
    QString lastNotifyConvId_;
    QString lastAvatarRevision_;
    int totalUnread_ = 0;
    bool loadingOlder_ = false;
    bool ocrBusy_ = false;
    QString ocrText_;
    QString ocrEngine_;
    QString ocrError_;
    QString ocrImagePath_;
    quint64 ocrSeq_ = 0;

    bool viewerOcrBusy_ = false;
    QVariantList viewerOcrBlocks_;
    QString viewerOcrText_;
    QString viewerOcrEngine_;
    QString viewerOcrPath_;
    QString viewerOcrError_;
    quint64 viewerOcrSeq_ = 0;

    QHash<QString, QVariantMap> ocrCache_;
    QStringList ocrCacheOrder_;
};

} // namespace lw
