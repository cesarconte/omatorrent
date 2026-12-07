#pragma once

#include "torrentmodel.h"

#include <QObject>
#include <QString>
#include <QStringList>
#include <functional>

class TorrentClientLauncher : public QObject {
    Q_OBJECT

public:
    using LaunchHandler = std::function<bool(const QString &program, const QStringList &arguments)>;

    explicit TorrentClientLauncher(QObject *parent = nullptr);
    ~TorrentClientLauncher() override = default;

    static QString findTransmissionExecutable(const QStringList &overrideCandidates = {});
    bool isTransmissionInstalled() const;

    // Tests can inject a custom launcher so they never spawn a real GUI client.
    void setLaunchHandler(LaunchHandler handler) { m_launchHandler = std::move(handler); }
    void setCandidateExecutables(const QStringList &candidates) { m_candidateExecutables = candidates; }

    void downloadTorrent(int proxyRow, TorrentFilterProxyModel *proxyModel, const QString &novaDir);
    void downloadByLink(const QString &link, const QString &engineId, const QString &title, const QString &novaDir);
    void launchInTransmission(const QString &targetUriOrPath, const QString &displayName);
    void copyMagnetOrLink(const QString &link);
    void openDescriptionPage(const QString &descLink);
    void openTransmission();

signals:
    void statusMessageRequested(const QString &msg);
    void toastRequested(const QString &msg, bool isError);

private:
    bool launchDetached(const QString &program, const QStringList &arguments) const;

    LaunchHandler m_launchHandler;
    QStringList m_candidateExecutables;
};
