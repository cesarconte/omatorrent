#include "backend.h"
#include "portalfilepicker.h"

#include <QFileInfo>
#include <QStandardPaths>
#include <QTimer>

Backend::Backend(const QString &novaDir, const QString &settingsPath, FilePicker *filePicker, QObject *parent)
    : QObject(parent)
    , m_sourceModel(this)
    , m_proxyModel(this)
    , m_settings(settingsPath.isEmpty()
                     ? new QSettings(QStringLiteral("omatorrent"), QStringLiteral("omatorrent"), this)
                     : new QSettings(settingsPath, QSettings::IniFormat, this))
    , m_engineManager(this)
    , m_launcher(this)
    , m_filePicker(filePicker ? filePicker : new PortalFilePicker(this)) {
    if (!m_filePicker->parent())
        m_filePicker->setParent(this);

    m_proxyModel.setSourceModel(&m_sourceModel);

    connect(&m_sourceModel, &TorrentListModel::countChanged, this, &Backend::totalResultsCountChanged);
    connect(&m_proxyModel, &TorrentFilterProxyModel::countChanged, this, &Backend::filteredResultsCountChanged);

    connect(&m_engineManager, &TorrentEngineManager::enginesChanged, this, [this]() {
        emit enginesChanged();
        if (m_statusKind == StatusKind::Ready)
            updateStatusText();
    });
    connect(&m_engineManager, &TorrentEngineManager::capabilitiesLoaded, this, [this]() {
        if (!m_pendingQuery.isEmpty()) {
            const QString queued = m_pendingQuery;
            m_pendingQuery.clear();
            search(queued);
        }
    });
    connect(&m_engineManager, &TorrentEngineManager::updatingEnginesChanged,
            this, &Backend::updatingEnginesChanged);
    connect(&m_engineManager, &TorrentEngineManager::statusMessageRequested,
            this, [this](const QString &msg) { setStatusKind(StatusKind::Custom, msg); });
    connect(&m_engineManager, &TorrentEngineManager::toastRequested,
            this, &Backend::toastNotification);

    connect(&m_launcher, &TorrentClientLauncher::statusMessageRequested,
            this, [this](const QString &msg) { setStatusKind(StatusKind::Custom, msg); });
    connect(&m_launcher, &TorrentClientLauncher::toastRequested,
            this, &Backend::toastNotification);

    connect(m_filePicker, &FilePicker::pluginSelected, this, [this](const QUrl &url) {
        installPluginFromFile(url.toString());
    });
    connect(m_filePicker, &FilePicker::failed, this, [this](const QString &message) {
        setStatusKind(StatusKind::Custom, message);
        emit toastNotification(message, true);
    });

    m_recentSearches = m_settings->value(QStringLiteral("recentSearches")).toStringList();
    m_sidebarVisible = m_settings->value(QStringLiteral("ui/sidebarVisible"), true).toBool();

    m_novaDir = novaDir.isEmpty()
        ? QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/nova3")
        : novaDir;

    m_engineManager.ensureNovaRuntime(m_novaDir, m_settings);
    m_engineManager.loadEnginesCapabilities(m_novaDir, m_settings);

    setStatusKind(StatusKind::Ready);
}

Backend::~Backend() {
    const auto procs = m_activeProcesses;
    m_activeProcesses.clear();
    m_processBuffers.clear();
    for (const QPointer<QProcess> &proc : procs) {
        if (proc) {
            proc->disconnect(this);
            if (proc->state() != QProcess::NotRunning) {
                proc->kill();
                proc->waitForFinished(300);
            }
        }
    }
}

double Backend::searchProgress() const {
    if (m_totalEnginesInSearch <= 0)
        return 0.0;
    return qBound(0.0, static_cast<double>(m_completedEngines) / static_cast<double>(m_totalEnginesInSearch), 1.0);
}

void Backend::setCurrentCategory(const QString &category) {
    const QString norm = category.trimmed().isEmpty() ? QStringLiteral("all") : category.trimmed().toLower();
    if (m_currentCategory == norm)
        return;
    m_currentCategory = norm;
    emit currentCategoryChanged();

    if (!m_lastSearchQuery.trimmed().isEmpty())
        search(m_lastSearchQuery);
}

void Backend::search(const QString &query) {
    const QString cleanQuery = query.trimmed();
    if (cleanQuery.isEmpty()) {
        setStatusKind(StatusKind::EnterQuery);
        return;
    }

    if (!m_engineManager.capabilitiesLoadedOnce()) {
        m_pendingQuery = cleanQuery;
        m_lastSearchQuery = cleanQuery;
        emit searchStateChanged();
        return;
    }

    stopSearch();
    m_sourceModel.clear();
    m_lastSearchQuery = cleanQuery;
    addRecentSearch(cleanQuery);

    const QString novaScript = m_novaDir + QStringLiteral("/nova2.py");
    if (!QFileInfo::exists(novaScript)) {
        setStatusKind(StatusKind::NovaMissing);
        emit toastNotification(m_statusMessage, true);
        return;
    }

    auto &engines = m_engineManager.enginesList();
    QVector<int> activeIndices;
    for (int i = 0; i < engines.size(); ++i) {
        engines[i].resultCount = 0;
        engines[i].running = false;
        if (!engines[i].enabled)
            continue;
        if (m_currentCategory != QStringLiteral("all")
            && !engines[i].categories.isEmpty()
            && !engines[i].categories.contains(m_currentCategory)) {
            continue;
        }
        activeIndices.push_back(i);
    }

    if (activeIndices.isEmpty()) {
        setStatusKind(StatusKind::NoCategoryEngines);
        emit enginesChanged();
        emit searchStateChanged();
        return;
    }

    m_completedEngines = 0;
    m_totalEnginesInSearch = activeIndices.size();

    for (int idx : activeIndices) {
        SearchEngineInfo &eng = engines[idx];
        eng.running = true;

        auto *proc = new QProcess(this);
        proc->setWorkingDirectory(m_novaDir);
        proc->setProcessEnvironment(TorrentEngineManager::pythonEnvironment());
        m_activeProcesses.push_back(proc);
        m_processBuffers.insert(proc, QByteArray());

        const QString engineId = eng.id;
        const QString engineName = eng.name;

        auto consumeBuffer = [this, proc, engineId, engineName](bool flushRemainder) {
            QByteArray &buf = m_processBuffers[proc];
            buf.append(proc->readAllStandardOutput());

            int newlineIdx = -1;
            while ((newlineIdx = buf.indexOf('\n')) != -1) {
                const QByteArray rawLine = buf.left(newlineIdx).trimmed();
                buf.remove(0, newlineIdx + 1);
                if (rawLine.isEmpty())
                    continue;
                const QString lineStr = QString::fromUtf8(rawLine);
                if (auto parsed = TorrentListModel::parseNovaLine(lineStr, engineId, engineName)) {
                    if (m_sourceModel.addOrMergeItem(*parsed)) {
                        for (SearchEngineInfo &e : m_engineManager.enginesList()) {
                            if (e.id == engineId) {
                                e.resultCount++;
                                break;
                            }
                        }
                    }
                }
            }

            if (flushRemainder && !buf.trimmed().isEmpty()) {
                const QString lineStr = QString::fromUtf8(buf.trimmed());
                buf.clear();
                if (auto parsed = TorrentListModel::parseNovaLine(lineStr, engineId, engineName)) {
                    if (m_sourceModel.addOrMergeItem(*parsed)) {
                        for (SearchEngineInfo &e : m_engineManager.enginesList()) {
                            if (e.id == engineId) {
                                e.resultCount++;
                                break;
                            }
                        }
                    }
                }
            }
        };

        connect(proc, &QProcess::readyReadStandardOutput, this, [consumeBuffer]() {
            consumeBuffer(false);
        });

        connect(proc, &QProcess::finished, this, [this, proc, engineId, consumeBuffer](int, QProcess::ExitStatus) {
            consumeBuffer(true);
            m_processBuffers.remove(proc);
            m_activeProcesses.removeAll(proc);
            proc->deleteLater();

            for (SearchEngineInfo &e : m_engineManager.enginesList()) {
                if (e.id == engineId) {
                    e.running = false;
                    break;
                }
            }

            m_completedEngines++;
            if (m_activeProcesses.isEmpty())
                setStatusKind(StatusKind::Completed);
            else
                setStatusKind(StatusKind::Searching);

            emit enginesChanged();
            emit searchStateChanged();
        });

        QTimer::singleShot(15000, proc, [proc]() {
            if (proc->state() != QProcess::NotRunning)
                proc->kill();
        });

        QStringList args = {
            QStringLiteral("-I"),
            novaScript,
            engineId,
            m_currentCategory,
        };
        args.append(cleanQuery.split(QLatin1Char(' '), Qt::SkipEmptyParts));
        proc->start(QStringLiteral("python3"), args);
    }

    setStatusKind(StatusKind::Searching);
    emit enginesChanged();
    emit searchStateChanged();
}

void Backend::stopSearch() {
    if (m_activeProcesses.isEmpty())
        return;

    const auto procs = m_activeProcesses;
    m_activeProcesses.clear();
    m_processBuffers.clear();

    for (const QPointer<QProcess> &proc : procs) {
        if (proc) {
            proc->disconnect(this);
            if (proc->state() != QProcess::NotRunning) {
                connect(proc, &QProcess::finished, proc, &QObject::deleteLater);
                proc->kill();
            } else {
                proc->deleteLater();
            }
        }
    }

    for (SearchEngineInfo &e : m_engineManager.enginesList())
        e.running = false;

    setStatusKind(StatusKind::Stopped);
    emit enginesChanged();
    emit searchStateChanged();
}

void Backend::clearResults() {
    stopSearch();
    m_sourceModel.clear();
    m_lastSearchQuery.clear();
    for (SearchEngineInfo &e : m_engineManager.enginesList())
        e.resultCount = 0;
    setStatusKind(StatusKind::Cleared);
    emit enginesChanged();
    emit searchStateChanged();
}

void Backend::downloadTorrent(int proxyRow) {
    m_launcher.downloadTorrent(proxyRow, &m_proxyModel, m_novaDir);
}

void Backend::downloadByLink(const QString &link, const QString &engineId, const QString &title) {
    m_launcher.downloadByLink(link, engineId, title, m_novaDir);
}

void Backend::copyMagnetOrLink(const QString &link) {
    m_launcher.copyMagnetOrLink(link);
}

void Backend::openDescriptionPage(const QString &descLink) {
    m_launcher.openDescriptionPage(descLink);
}

void Backend::openTransmission() {
    m_launcher.openTransmission();
}

void Backend::setSidebarVisible(bool visible) {
    if (m_sidebarVisible == visible)
        return;
    m_sidebarVisible = visible;
    if (m_settings) {
        m_settings->setValue(QStringLiteral("ui/sidebarVisible"), visible);
        m_settings->sync();
    }
    emit sidebarVisibleChanged();
}

void Backend::toggleSidebar() {
    setSidebarVisible(!m_sidebarVisible);
}

void Backend::setEngineEnabled(const QString &engineId, bool enabled) {
    m_engineManager.setEngineEnabled(engineId, enabled, m_settings);
}

void Backend::setAllEnginesEnabled(bool enabled) {
    m_engineManager.setAllEnginesEnabled(enabled, m_settings);
}

void Backend::requestInstallPlugin() {
    if (m_filePicker)
        m_filePicker->openPlugin();
}

bool Backend::installPluginFromFile(const QString &fileUrlOrPath) {
    const bool ok = m_engineManager.installPluginFromFile(fileUrlOrPath, m_novaDir, m_settings);
    if (ok)
        m_engineManager.loadEnginesCapabilities(m_novaDir, m_settings);
    return ok;
}

bool Backend::removeEngine(const QString &engineId) {
    const bool ok = m_engineManager.removeEngine(engineId, m_novaDir, m_settings);
    if (ok && m_proxyModel.engineFilter().compare(engineId.trimmed(), Qt::CaseInsensitive) == 0)
        m_proxyModel.setEngineFilter(QStringLiteral("all"));
    return ok;
}

void Backend::updateEngines() {
    m_engineManager.updateEngines(m_novaDir, m_settings);
}

void Backend::refreshEngines() {
    m_engineManager.ensureNovaRuntime(m_novaDir, m_settings);
    m_engineManager.loadEnginesCapabilities(m_novaDir, m_settings);
    setStatusKind(StatusKind::Ready);
}

void Backend::clearRecentSearches() {
    m_recentSearches.clear();
    if (m_settings) {
        m_settings->setValue(QStringLiteral("recentSearches"), m_recentSearches);
        m_settings->sync();
    }
    emit recentSearchesChanged();
}

void Backend::loadDemoResults() {
    stopSearch();
    m_sourceModel.clear();
    m_lastSearchQuery = QStringLiteral("Linux");

    const QStringList samples = {
        QStringLiteral("magnet:?xt=urn:btih:1111111111111111111111111111111111111111|Arch%20Linux%202026.12.01%20x86_64%20ISO|1240000000|482|31|https://archlinux.org|https://archlinux.org/download/|1764547200"),
        QStringLiteral("magnet:?xt=urn:btih:2222222222222222222222222222222222222222|Ubuntu%2024.04.3%20LTS%20Desktop%20amd64|6120000000|915|64|https://ubuntu.com|https://ubuntu.com/download|1763942400"),
        QStringLiteral("magnet:?xt=urn:btih:3333333333333333333333333333333333333333|Blender%204.3%20Open%20Movie%20Production%20Archive|3450000000|148|19|https://blender.org|https://www.blender.org/download/|1763510400"),
        QStringLiteral("magnet:?xt=urn:btih:4444444444444444444444444444444444444444|Fedora%20Workstation%2042%20Live%20x86_64|2580000000|304|22|https://fedoraproject.org|https://fedoraproject.org/workstation/|1763164800"),
        QStringLiteral("magnet:?xt=urn:btih:5555555555555555555555555555555555555555|Debian%2013%20Trixie%20Netinst%20amd64|695000000|210|14|https://debian.org|https://www.debian.org/distrib/|1762819200"),
    };

    const QList<QPair<QString, QString>> meta = {
        {QStringLiteral("torrentscsv"), QStringLiteral("torrents-csv")},
        {QStringLiteral("piratebay"), QStringLiteral("The Pirate Bay")},
        {QStringLiteral("solidtorrents"), QStringLiteral("Solid Torrents")},
        {QStringLiteral("limetorrents"), QStringLiteral("LimeTorrents")},
        {QStringLiteral("torrentproject"), QStringLiteral("TorrentProject")},
    };

    for (int i = 0; i < samples.size(); ++i) {
        if (auto parsed = TorrentListModel::parseNovaLine(samples.at(i), meta.at(i).first, meta.at(i).second))
            m_sourceModel.addOrMergeItem(*parsed);
    }

    setStatusKind(StatusKind::DemoLoaded);
    emit searchStateChanged();
}

void Backend::retranslate() {
    m_sourceModel.refreshLocaleFormatting();
    updateStatusText();
}

void Backend::setStatusKind(StatusKind kind, const QString &custom) {
    m_statusKind = kind;
    m_customStatus = custom;
    updateStatusText();
}

void Backend::updateStatusText() {
    QString msg;
    switch (m_statusKind) {
    case StatusKind::Ready:
        msg = tr("Ready · %Ln active engines · Transmission", "", enabledEnginesCount());
        break;
    case StatusKind::Searching:
        if (m_sourceModel.rowCount() > 0) {
            msg = tr("Searching \"%1\"... %2 results (%3/%4)")
                      .arg(m_lastSearchQuery)
                      .arg(m_sourceModel.rowCount())
                      .arg(m_completedEngines)
                      .arg(m_totalEnginesInSearch);
        } else {
            msg = tr("Searching \"%1\" across %Ln engines...", "", m_totalEnginesInSearch).arg(m_lastSearchQuery);
        }
        break;
    case StatusKind::Completed:
        msg = tr("%Ln results found", "", m_sourceModel.rowCount());
        break;
    case StatusKind::Stopped:
        msg = tr("Search stopped · %Ln results", "", m_sourceModel.rowCount());
        break;
    case StatusKind::Cleared:
        msg = tr("Results cleared");
        break;
    case StatusKind::EnterQuery:
        msg = tr("Enter a search query.");
        break;
    case StatusKind::NovaMissing:
        msg = tr("nova2.py was not found in %1").arg(m_novaDir);
        break;
    case StatusKind::NoCategoryEngines:
        msg = tr("No enabled engines support the \"%1\" category.").arg(m_currentCategory);
        break;
    case StatusKind::DemoLoaded:
        msg = tr("Demo · %Ln sample torrents", "", m_sourceModel.rowCount());
        break;
    case StatusKind::Custom:
        msg = m_customStatus;
        break;
    }

    if (m_statusMessage != msg) {
        m_statusMessage = msg;
        emit statusMessageChanged();
    }
}

void Backend::addRecentSearch(const QString &query) {
    m_recentSearches.removeAll(query);
    m_recentSearches.prepend(query);
    while (m_recentSearches.size() > 10)
        m_recentSearches.removeLast();
    if (m_settings) {
        m_settings->setValue(QStringLiteral("recentSearches"), m_recentSearches);
        m_settings->sync();
    }
    emit recentSearchesChanged();
}
