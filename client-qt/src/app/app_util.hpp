#pragma once

#include <QIcon>
#include <QImage>
#include <QPixmap>
#include <QString>
#include <QVector>

namespace lw {

struct PresetAvatar {
    QString id;
    QString label;
    QString resourcePath;
};

QString formatSessionTime(qint64 ms);
QString formatMessageTime(qint64 ms);
QString formatFileSize(quint64 bytes);
QString initialsFor(const QString& name);
QString displayNameForContact(const QString& nickname, const QString& remark, const QString& userId);
/// Extracts a server attachment error code (FILE_EXPIRED / FILE_NOT_FOUND /
/// FILE_QUOTA_EXCEEDED) from a core error string; empty when not coded.
QString attachmentErrorCode(const QString& raw);
/// Converts a core error string (`CODE|prompt` or legacy text) into the
/// specific user-facing prompt without collapsing everything into "network error".
QString attachmentErrorMessage(const QString& raw);
const QVector<PresetAvatar>& presetAvatars();
QString encodeAvatarImage(const QImage& image);
QPixmap appLogoPixmap(int size);
QIcon appLogoIcon();
QIcon unreadTrayIcon();
QPixmap renderFileBadge(const QString& fileName, int w, int h, bool dark);

} // namespace lw
