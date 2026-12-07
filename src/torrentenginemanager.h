#pragma once

#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QProcessEnvironment>
#include <QSet>
#include <QSettings>
#include <QStringList>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <QVector>

struct SearchEngineInfo {
    QString id;
    QString name;
    QString url;
    QStringList categories;
    bool enabled = true;
    int resultCount = 0;
    bool running = false;
};

class TorrentEngineManager : public QObject {
    Q_OBJECT

public:
    explicit TorrentEngineManager(QObject *parent = nullptr);
    ~TorrentEngineManager() override;

    static QProcessEnvironment pythonEnvironment();
    static void copyDirectoryFiles(const QString &srcDirPath, const QString &dstDirPath,
                                   bool overwrite = false, const QSet<QString> &excludedBaseNames = {});

    static QVector<SearchEngineInfo> parseCapabilitiesXml(const QString &xmlContent);
    static QString pluginVersion(const QString &filePath);
    static QString versionFromHeader(const QByteArray &head);
    static int compareVersions(const QString &a, const QString &b);
    static QUrl upstreamPluginUrl(const QString &engineId);

    void ensureNovaRuntime(const QString &novaDir, QSettings *settings = nullptr);
    void loadEnginesCapabilities(const QString &novaDir, QSettings *settings);
    bool capabilitiesLoadedOnce() const { return m_capabilitiesLoadedOnce; }

    QVector<SearchEngineInfo> &enginesList() { return m_engines; }
    const QVector<SearchEngineInfo> &enginesList() const { return m_engines; }

    QVariantList enginesVariantList() const;
    int enabledEnginesCount() const;
    bool isUpdatingEngines() const { return m_updatingEngines; }

    void setEngineEnabled(const QString &engineId, bool enabled, QSettings *settings);
    void setAllEnginesEnabled(bool enabled, QSettings *settings);
    bool installPluginFromFile(const QString &fileUrlOrPath, const QString &novaDir, QSettings *settings = nullptr);
    bool removeEngine(const QString &engineId, const QString &novaDir, QSettings *settings);
    void updateEngines(const QString &novaDir, QSettings *settings);

signals:
    void enginesChanged();
    void capabilitiesLoaded();
    void updatingEnginesChanged();
    void statusMessageRequested(const QString &msg);
    void toastRequested(const QString &msg, bool isError);

private:
    QVector<SearchEngineInfo> m_engines;
    QNetworkAccessManager m_network;
    QPointer<QProcess> m_capProcess;
    QTimer m_capTimeout;
    bool m_capabilitiesLoadedOnce = false;
    bool m_updatingEngines = false;
    int m_updatePending = 0;
    int m_updateFailures = 0;
    QStringList m_updatedEngines;
};
