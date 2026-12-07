#include "torrentclientlauncher.h"
#include "torrentenginemanager.h"

#include <QClipboard>
#include <QDesktopServices>
#include <QEventLoopLocker>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QProcess>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>
#include <memory>

TorrentClientLauncher::TorrentClientLauncher(QObject *parent)
    : QObject(parent) {}

QString TorrentClientLauncher::findTransmissionExecutable(const QStringList &overrideCandidates) {
    const QStringList candidates = overrideCandidates.isEmpty()
        ? QStringList{QStringLiteral("transmission-gtk"), QStringLiteral("transmission-qt")}
        : overrideCandidates;

    for (const QString &candidate : candidates) {
        const QString found = QStandardPaths::findExecutable(candidate);
        if (!found.isEmpty())
            return found;
    }
    return {};
}

bool TorrentClientLauncher::isTransmissionInstalled() const {
    return !findTransmissionExecutable(m_candidateExecutables).isEmpty();
}

bool TorrentClientLauncher::launchDetached(const QString &program, const QStringList &arguments) const {
    if (m_launchHandler)
        return m_launchHandler(program, arguments);
    return QProcess::startDetached(program, arguments);
}

void TorrentClientLauncher::downloadTorrent(int proxyRow, TorrentFilterProxyModel *proxyModel, const QString &novaDir) {
    if (!proxyModel)
        return;
    const QVariantMap row = proxyModel->getRow(proxyRow);
    if (row.isEmpty())
        return;
    downloadByLink(row.value(QStringLiteral("link")).toString(),
                   row.value(QStringLiteral("engineId")).toString(),
                   row.value(QStringLiteral("name")).toString(),
                   novaDir);
}

void TorrentClientLauncher::downloadByLink(const QString &link, const QString &engineId, const QString &title,
                                           const QString &novaDir) {
    const QString trimmedLink = link.trimmed();
    if (trimmedLink.isEmpty())
        return;

    const QString displayTitle = title.isEmpty() ? trimmedLink.left(48) : title;

    if (trimmedLink.startsWith(QStringLiteral("magnet:"), Qt::CaseInsensitive)) {
        launchInTransmission(trimmedLink, displayTitle);
        return;
    }

    const QString novaDlScript = novaDir + QStringLiteral("/nova2dl.py");
    if (!QFileInfo::exists(novaDlScript) || engineId.isEmpty()) {
        launchInTransmission(trimmedLink, displayTitle);
        return;
    }

    emit statusMessageRequested(tr("Downloading .torrent file for \"%1\"...").arg(displayTitle));

    auto locker = std::make_shared<QEventLoopLocker>();
    auto *dlProc = new QProcess(this);
    dlProc->setWorkingDirectory(novaDir);
    dlProc->setProcessEnvironment(TorrentEngineManager::pythonEnvironment());

    QTimer::singleShot(15000, dlProc, [dlProc]() {
        if (dlProc->state() != QProcess::NotRunning)
            dlProc->kill();
    });

    connect(dlProc, &QProcess::finished, this, [this, dlProc, trimmedLink, displayTitle, locker](int exitCode, QProcess::ExitStatus) {
        const QString stdoutStr = QString::fromUtf8(dlProc->readAllStandardOutput()).trimmed();
        dlProc->deleteLater();

        if (exitCode == 0 && !stdoutStr.isEmpty()) {
            const QString firstToken = stdoutStr.section(QLatin1Char(' '), 0, 0).trimmed();
            if (firstToken.startsWith(QStringLiteral("magnet:"), Qt::CaseInsensitive)) {
                launchInTransmission(firstToken, displayTitle);
                return;
            }
            if (QFileInfo::exists(firstToken)) {
                QString torrentPath = firstToken;
                if (!torrentPath.endsWith(QStringLiteral(".torrent"), Qt::CaseInsensitive)) {
                    const QString renamedPath = firstToken + QStringLiteral(".torrent");
                    QFile::remove(renamedPath);
                    if (QFile::rename(firstToken, renamedPath))
                        torrentPath = renamedPath;
                }
                launchInTransmission(torrentPath, displayTitle);
                return;
            }
        }

        launchInTransmission(trimmedLink, displayTitle);
    });

    dlProc->start(QStringLiteral("python3"), {QStringLiteral("-I"), novaDlScript, engineId, trimmedLink});
}

void TorrentClientLauncher::launchInTransmission(const QString &targetUriOrPath, const QString &displayName) {
    const QString transmissionBin = findTransmissionExecutable(m_candidateExecutables);
    if (!transmissionBin.isEmpty()) {
        if (launchDetached(transmissionBin, {targetUriOrPath})) {
            emit statusMessageRequested(tr("Sent to Transmission: %1").arg(displayName));
            emit toastRequested(tr("Added to Transmission: %1").arg(displayName), false);
        } else {
            const QString err = tr("Could not launch Transmission.");
            emit statusMessageRequested(err);
            emit toastRequested(err, true);
        }
        return;
    }

    if (QDesktopServices::openUrl(QUrl::fromUserInput(targetUriOrPath))) {
        emit statusMessageRequested(tr("Opened with default handler: %1").arg(displayName));
        emit toastRequested(tr("Opened link: %1").arg(displayName), false);
    } else {
        const QString err = tr("Transmission is not installed.");
        emit statusMessageRequested(err);
        emit toastRequested(err, true);
    }
}

void TorrentClientLauncher::copyMagnetOrLink(const QString &link) {
    if (link.trimmed().isEmpty())
        return;
    if (QClipboard *cb = QGuiApplication::clipboard()) {
        cb->setText(link.trimmed());
        emit statusMessageRequested(tr("Link copied to clipboard."));
        emit toastRequested(tr("Link copied to clipboard"), false);
    }
}

void TorrentClientLauncher::openDescriptionPage(const QString &descLink) {
    const QString trimmed = descLink.trimmed();
    if (trimmed.isEmpty())
        return;
    QDesktopServices::openUrl(QUrl::fromUserInput(trimmed));
}

void TorrentClientLauncher::openTransmission() {
    const QString transmissionBin = findTransmissionExecutable(m_candidateExecutables);
    if (transmissionBin.isEmpty()) {
        const QString err = tr("Transmission is not installed.");
        emit statusMessageRequested(err);
        emit toastRequested(err, true);
        return;
    }

    if (!launchDetached(transmissionBin, {})) {
        const QString err = tr("Could not launch Transmission.");
        emit statusMessageRequested(err);
        emit toastRequested(err, true);
    }
}
