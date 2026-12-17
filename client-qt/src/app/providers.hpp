#pragma once

#include <QHash>
#include <QImage>
#include <QMutex>
#include <QQuickImageProvider>
#include <QString>
#include <QStringList>

namespace lw {

class AvatarStore {
public:
    static AvatarStore& instance();

    void setUser(const QString& id, const QString& spec, const QString& name);
    void setName(const QString& id, const QString& name);
    void setGroup(const QString& convId, const QString& name, const QStringList& memberIds);
    QString spec(const QString& id) const;
    QString name(const QString& id) const;
    QStringList groupMembers(const QString& convId) const;
    int generation() const;

private:
    mutable QMutex mutex_;
    QHash<QString, QString> specs_;
    QHash<QString, QString> names_;
    QHash<QString, QStringList> groups_;
    int generation_ = 0;
};

class IconImageProvider : public QQuickImageProvider {
public:
    IconImageProvider();
    QImage requestImage(const QString& id, QSize* size, const QSize& requestedSize) override;
};

class AvatarImageProvider : public QQuickImageProvider {
public:
    AvatarImageProvider();
    QImage requestImage(const QString& id, QSize* size, const QSize& requestedSize) override;
};

} // namespace lw
