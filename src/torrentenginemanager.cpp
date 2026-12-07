#include "torrentenginemanager.h"

#include <QCoreApplication>
#include <QDir>
#include <QEventLoopLocker>
#include <QFile>
#include <QFileInfo>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QXmlStreamReader>
#include <memory>

TorrentEngineManager::TorrentEngineManager(QObject *parent)
    : QObject(parent) {
    m_capTimeout.setSingleShot(true);
    m_capTimeout.setInterval(8000);
    connect(&m_capTimeout, &QTimer::timeout, this, [this] {
        if (m_capProcess && m_capProcess->state() != QProcess::NotRunning)
            m_capProcess->kill();
    });
}

TorrentEngineManager::~TorrentEngineManager() {
    m_capTimeout.stop();
    if (m_capProcess) {
        m_capProcess->disconnect(this);
        if (m_capProcess->state() != QProcess::NotRunning) {
            m_capProcess->kill();
            m_capProcess->waitForFinished(500);
        }
    }
}

QProcessEnvironment TorrentEngineManager::pythonEnvironment() {
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    if (!env.contains(QStringLiteral("SSL_CERT_FILE"))) {
        for (const QString &bundle : {QStringLiteral("/etc/ssl/certs/ca-certificates.crt"),
                                      QStringLiteral("/etc/ca-certificates/extracted/tls-ca-bundle.pem")}) {
            if (QFileInfo::exists(bundle)) {
                env.insert(QStringLiteral("SSL_CERT_FILE"), bundle);
                break;
            }
        }
    }
    env.insert(QStringLiteral("PYTHONUNBUFFERED"), QStringLiteral("1"));
    return env;
}

void TorrentEngineManager::copyDirectoryFiles(const QString &srcDirPath, const QString &dstDirPath,
                                                bool overwrite, const QSet<QString> &excludedBaseNames) {
    QDir srcDir(srcDirPath);
    if (!srcDir.exists())
        return;

    QDir dstDir(dstDirPath);
    if (!dstDir.exists())
        dstDir.mkpath(QStringLiteral("."));

    const QFileInfoList entries = srcDir.entryInfoList(QDir::Files | QDir::NoDotAndDotDot);
    for (const QFileInfo &fi : entries) {
        if (excludedBaseNames.contains(fi.completeBaseName()) || excludedBaseNames.contains(fi.baseName()))
            continue;
        const QString dstFile = dstDir.filePath(fi.fileName());
        const bool shouldReplace = QFile::exists(dstFile)
            && (overwrite
                || (fi.suffix() == QLatin1String("py")
                    && compareVersions(pluginVersion(fi.absoluteFilePath()), pluginVersion(dstFile)) > 0));
        if (!QFile::exists(dstFile) || shouldReplace) {
            QFile src(fi.absoluteFilePath());
            if (!src.open(QIODevice::ReadOnly))
                continue;
            QSaveFile out(dstFile);
            out.setDirectWriteFallback(false);
            if (out.open(QIODevice::WriteOnly)) {
                const QByteArray bytes = src.readAll();
                if (out.write(bytes) == bytes.size())
                    out.commit();
            }
        }
    }
}

QVector<SearchEngineInfo> TorrentEngineManager::parseCapabilitiesXml(const QString &xmlContent) {
    QVector<SearchEngineInfo> parsed;
    if (xmlContent.trimmed().isEmpty())
        return parsed;

    QXmlStreamReader xml(xmlContent);
    while (!xml.atEnd() && !xml.hasError()) {
        const QXmlStreamReader::TokenType token = xml.readNext();
        if (token == QXmlStreamReader::StartElement) {
            if (xml.name() == QStringView(u"capabilities"))
                continue;

            SearchEngineInfo info;
            info.id = xml.name().toString().trimmed();
            if (info.id.isEmpty())
                continue;

            while (!(xml.tokenType() == QXmlStreamReader::EndElement && xml.name() == info.id)
                   && !xml.atEnd()) {
                xml.readNext();
                if (xml.tokenType() == QXmlStreamReader::StartElement) {
                    const QString tagName = xml.name().toString();
                    const QString text = xml.readElementText().trimmed();
                    if (tagName == QStringLiteral("name"))
                        info.name = text;
                    else if (tagName == QStringLiteral("url"))
                        info.url = text;
                    else if (tagName == QStringLiteral("categories"))
                        info.categories = text.split(QLatin1Char(' '), Qt::SkipEmptyParts);
                }
            }

            if (info.name.isEmpty())
                info.name = info.id;
            parsed.push_back(info);
        }
    }

    return parsed;
}

QString TorrentEngineManager::pluginVersion(const QString &filePath) {
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return versionFromHeader(file.read(256));
}

QString TorrentEngineManager::versionFromHeader(const QByteArray &head) {
    static const QRegularExpression re(QStringLiteral("^#\\s*VERSION:\\s*([0-9][0-9.]*)"),
                                       QRegularExpression::CaseInsensitiveOption);
    const QString firstLine = QString::fromUtf8(head.left(head.indexOf('\n'))).trimmed();
    const auto match = re.match(firstLine);
    return match.hasMatch() ? match.captured(1) : QString();
}

int TorrentEngineManager::compareVersions(const QString &a, const QString &b) {
    const QStringList pa = a.split(QLatin1Char('.'), Qt::SkipEmptyParts);
    const QStringList pb = b.split(QLatin1Char('.'), Qt::SkipEmptyParts);
    const int n = qMax(pa.size(), pb.size());
    for (int i = 0; i < n; ++i) {
        const int va = i < pa.size() ? pa.at(i).toInt() : 0;
        const int vb = i < pb.size() ? pb.at(i).toInt() : 0;
        if (va != vb)
            return va < vb ? -1 : 1;
    }
    return 0;
}

QUrl TorrentEngineManager::upstreamPluginUrl(const QString &engineId) {
    static const QHash<QString, QString> unofficial = {
        {QStringLiteral("therarbg"),
         QStringLiteral("https://raw.githubusercontent.com/BurningMop/qBittorrent-Search-Plugins/main/therarbg.py")},
        {QStringLiteral("kickasstorrents"),
         QStringLiteral("https://raw.githubusercontent.com/LightDestory/qBittorrent-Search-Plugins/master/src/engines/kickasstorrents.py")},
    };
    const auto it = unofficial.constFind(engineId);
    if (it != unofficial.constEnd())
        return QUrl(it.value());
    return QUrl(QStringLiteral("https://raw.githubusercontent.com/qbittorrent/search-plugins/master/nova3/engines/%1.py")
                    .arg(engineId));
}

void TorrentEngineManager::ensureNovaRuntime(const QString &novaDir, QSettings *settings) {
    QDir().mkpath(novaDir + QStringLiteral("/engines"));

    QSet<QString> removed;
    if (settings) {
        const QStringList list = settings->value(QStringLiteral("removedEngines")).toStringList();
        removed = QSet<QString>(list.cbegin(), list.cend());
    }

    QStringList candidateRoots;
    candidateRoots << QCoreApplication::applicationDirPath() + QStringLiteral("/../share/omatorrent/nova3");
    candidateRoots << QStandardPaths::locateAll(QStandardPaths::GenericDataLocation,
                                                QStringLiteral("omatorrent/nova3"),
                                                QStandardPaths::LocateDirectory);
#ifdef OMATORRENT_SOURCE_NOVA_DIR
    candidateRoots << QStringLiteral(OMATORRENT_SOURCE_NOVA_DIR);
#endif
    candidateRoots.removeDuplicates();

    for (const QString &srcRoot : std::as_const(candidateRoots)) {
        if (QFileInfo::exists(srcRoot + QStringLiteral("/nova2.py"))) {
            copyDirectoryFiles(srcRoot, novaDir, false);
            copyDirectoryFiles(srcRoot + QStringLiteral("/engines"), novaDir + QStringLiteral("/engines"), false, removed);
        }
    }
}

void TorrentEngineManager::loadEnginesCapabilities(const QString &novaDir, QSettings *settings) {
    if (m_capProcess) {
        m_capTimeout.stop();
        m_capProcess->disconnect(this);
        if (m_capProcess->state() != QProcess::NotRunning) {
            connect(m_capProcess, &QProcess::finished, m_capProcess, &QObject::deleteLater);
            m_capProcess->kill();
        } else {
            m_capProcess->deleteLater();
        }
        m_capProcess = nullptr;
    }

    const QString novaScript = novaDir + QStringLiteral("/nova2.py");
    if (!QFileInfo::exists(novaScript)) {
        m_capabilitiesLoadedOnce = true;
        emit capabilitiesLoaded();
        return;
    }

    auto *proc = new QProcess(this);
    m_capProcess = proc;
    proc->setWorkingDirectory(novaDir);
    proc->setProcessEnvironment(pythonEnvironment());

    QPointer<QSettings> safeSettings(settings);
    connect(proc, &QProcess::finished, this, [this, proc, safeSettings](int, QProcess::ExitStatus) {
        m_capTimeout.stop();
        if (m_capProcess == proc)
            m_capProcess = nullptr;

        const QString xmlOut = QString::fromUtf8(proc->readAllStandardOutput());
        proc->deleteLater();

        QVector<SearchEngineInfo> discovered = parseCapabilitiesXml(xmlOut);
        for (SearchEngineInfo &eng : discovered) {
            const bool defaultEnabled = (eng.id != QStringLiteral("jackett"));
            eng.enabled = safeSettings
                ? safeSettings->value(QStringLiteral("engines/") + eng.id, defaultEnabled).toBool()
                : defaultEnabled;
        }

        m_engines = discovered;
        m_capabilitiesLoadedOnce = true;
        emit enginesChanged();
        emit capabilitiesLoaded();
    });

    connect(proc, &QProcess::errorOccurred, this, [this, proc](QProcess::ProcessError) {
        m_capTimeout.stop();
        if (m_capProcess == proc)
            m_capProcess = nullptr;
        proc->deleteLater();
        m_capabilitiesLoadedOnce = true;
        emit capabilitiesLoaded();
    });

    m_capTimeout.start();
    proc->start(QStringLiteral("python3"), {QStringLiteral("-I"), novaScript, QStringLiteral("--capabilities")});
}

QVariantList TorrentEngineManager::enginesVariantList() const {
    QVariantList list;
    list.reserve(m_engines.size());
    for (const SearchEngineInfo &eng : m_engines) {
        QVariantMap map;
        map.insert(QStringLiteral("id"), eng.id);
        map.insert(QStringLiteral("name"), eng.name);
        map.insert(QStringLiteral("url"), eng.url);
        map.insert(QStringLiteral("categories"), eng.categories);
        map.insert(QStringLiteral("enabled"), eng.enabled);
        map.insert(QStringLiteral("resultCount"), eng.resultCount);
        map.insert(QStringLiteral("running"), eng.running);
        list.push_back(map);
    }
    return list;
}

int TorrentEngineManager::enabledEnginesCount() const {
    int count = 0;
    for (const SearchEngineInfo &eng : m_engines) {
        if (eng.enabled)
            ++count;
    }
    return count;
}

void TorrentEngineManager::setEngineEnabled(const QString &engineId, bool enabled, QSettings *settings) {
    for (SearchEngineInfo &eng : m_engines) {
        if (eng.id == engineId) {
            if (eng.enabled == enabled)
                return;
            eng.enabled = enabled;
            if (settings) {
                settings->setValue(QStringLiteral("engines/") + engineId, enabled);
                settings->sync();
            }
            emit enginesChanged();
            return;
        }
    }
}

void TorrentEngineManager::setAllEnginesEnabled(bool enabled, QSettings *settings) {
    for (SearchEngineInfo &eng : m_engines) {
        if (enabled && eng.id == QStringLiteral("jackett"))
            continue;
        eng.enabled = enabled;
        if (settings)
            settings->setValue(QStringLiteral("engines/") + eng.id, enabled);
    }
    if (settings)
        settings->sync();
    emit enginesChanged();
}

bool TorrentEngineManager::installPluginFromFile(const QString &fileUrlOrPath, const QString &novaDir,
                                                 QSettings *settings) {
    QString localPath = fileUrlOrPath.trimmed();
    if (localPath.startsWith(QStringLiteral("file://")))
        localPath = QUrl(localPath).toLocalFile();

    QFileInfo fi(localPath);
    if (!fi.exists() || fi.suffix().toLower() != QStringLiteral("py")) {
        const QString msg = tr("Select a valid plugin file (.py).");
        emit statusMessageRequested(msg);
        emit toastRequested(msg, true);
        return false;
    }

    QFile src(fi.absoluteFilePath());
    if (!src.open(QIODevice::ReadOnly)) {
        const QString msg = tr("Could not read plugin %1.").arg(fi.fileName());
        emit statusMessageRequested(msg);
        emit toastRequested(msg, true);
        return false;
    }
    const QByteArray bytes = src.readAll();

    QDir().mkpath(novaDir + QStringLiteral("/engines"));
    const QString dstPath = novaDir + QStringLiteral("/engines/") + fi.fileName();
    QSaveFile out(dstPath);
    out.setDirectWriteFallback(false);
    if (!out.open(QIODevice::WriteOnly) || out.write(bytes) != bytes.size() || !out.commit()) {
        const QString msg = tr("Could not install plugin to %1.").arg(dstPath);
        emit statusMessageRequested(msg);
        emit toastRequested(msg, true);
        return false;
    }

    if (settings) {
        QStringList removed = settings->value(QStringLiteral("removedEngines")).toStringList();
        if (removed.removeAll(fi.baseName()) > 0) {
            settings->setValue(QStringLiteral("removedEngines"), removed);
            settings->sync();
        }
    }

    const QString msg = tr("Plugin \"%1\" installed.").arg(fi.baseName());
    emit statusMessageRequested(msg);
    emit toastRequested(msg, false);
    return true;
}

bool TorrentEngineManager::removeEngine(const QString &engineId, const QString &novaDir, QSettings *settings) {
    const QString cleanId = engineId.trimmed();
    if (cleanId.isEmpty()
        || cleanId.contains(QLatin1Char('/'))
        || cleanId.contains(QLatin1Char('\\'))
        || cleanId.contains(QStringLiteral(".."))) {
        return false;
    }

    QString displayName = cleanId;
    int foundIdx = -1;
    for (int i = 0; i < m_engines.size(); ++i) {
        if (m_engines.at(i).id == cleanId) {
            displayName = m_engines.at(i).name;
            foundIdx = i;
            break;
        }
    }

    const QString enginesDir = novaDir + QStringLiteral("/engines/");
    const QString scriptPath = enginesDir + cleanId + QStringLiteral(".py");
    if (QFileInfo::exists(scriptPath) && !QFile::remove(scriptPath)) {
        const QString msg = tr("Could not remove engine \"%1\".").arg(displayName);
        emit statusMessageRequested(msg);
        emit toastRequested(msg, true);
        return false;
    }

    for (const QString &ext : {QStringLiteral(".ico"), QStringLiteral(".png"), QStringLiteral(".json")}) {
        const QString sidecar = enginesDir + cleanId + ext;
        if (QFileInfo::exists(sidecar))
            QFile::remove(sidecar);
    }

    if (foundIdx >= 0)
        m_engines.removeAt(foundIdx);

    if (settings) {
        settings->remove(QStringLiteral("engines/") + cleanId);
        QStringList removed = settings->value(QStringLiteral("removedEngines")).toStringList();
        if (!removed.contains(cleanId))
            removed.append(cleanId);
        settings->setValue(QStringLiteral("removedEngines"), removed);
        settings->sync();
    }

    emit enginesChanged();
    const QString msg = tr("Engine \"%1\" removed.").arg(displayName);
    emit statusMessageRequested(msg);
    emit toastRequested(msg, false);
    return true;
}

void TorrentEngineManager::updateEngines(const QString &novaDir, QSettings *settings) {
    if (m_updatingEngines)
        return;

    if (m_engines.isEmpty()) {
        emit statusMessageRequested(tr("No installed engines to update."));
        return;
    }

    m_updatingEngines = true;
    m_updatePending = m_engines.size();
    m_updatedEngines.clear();
    m_updateFailures = 0;
    emit updatingEnginesChanged();
    emit statusMessageRequested(tr("Checking updates for %Ln engines...", "", m_engines.size()));

    auto locker = std::make_shared<QEventLoopLocker>();
    QPointer<QSettings> safeSettings(settings);

    for (const SearchEngineInfo &eng : std::as_const(m_engines)) {
        const QString engineId = eng.id;
        const QString engineName = eng.name;
        QNetworkRequest req(upstreamPluginUrl(engineId));
        req.setTransferTimeout(12000);
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
        QNetworkReply *reply = m_network.get(req);

        connect(reply, &QNetworkReply::finished, this,
                [this, reply, engineId, engineName, novaDir, safeSettings, locker]() {
            reply->deleteLater();
            const QByteArray body = reply->error() == QNetworkReply::NoError ? reply->readAll() : QByteArray();

            const QString localPath = novaDir + QStringLiteral("/engines/") + engineId + QStringLiteral(".py");
            const QString remoteVersion = versionFromHeader(body);
            const bool looksValid = !remoteVersion.isEmpty()
                && body.contains(QByteArray("class " + engineId.toUtf8()));

            if (!looksValid) {
                if (reply->error() != QNetworkReply::NoError
                    && reply->error() != QNetworkReply::ContentNotFoundError) {
                    ++m_updateFailures;
                }
            } else if (compareVersions(remoteVersion, pluginVersion(localPath)) > 0) {
                QSaveFile out(localPath);
                out.setDirectWriteFallback(false);
                if (out.open(QIODevice::WriteOnly) && out.write(body) == body.size() && out.commit())
                    m_updatedEngines.append(QStringLiteral("%1 %2").arg(engineName, remoteVersion));
                else
                    ++m_updateFailures;
            }

            if (--m_updatePending > 0)
                return;

            m_updatingEngines = false;
            emit updatingEnginesChanged();
            loadEnginesCapabilities(novaDir, safeSettings.data());

            QString summary;
            if (!m_updatedEngines.isEmpty())
                summary = tr("Updated engines: %1").arg(m_updatedEngines.join(QStringLiteral(", ")));
            else if (m_updateFailures > 0)
                summary = tr("Could not check %Ln engines. Check your connection.", "", m_updateFailures);
            else
                summary = tr("All engines are up to date.");

            emit statusMessageRequested(summary);
            emit toastRequested(summary, m_updatedEngines.isEmpty() && m_updateFailures > 0);
        });
    }
}
