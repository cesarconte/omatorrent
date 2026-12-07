#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QtTest>

#include "backend.h"
#include "filepicker.h"
#include "theme.h"
#include "translator.h"

namespace {

bool write(const QString &path, const QByteArray &contents) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

int lines(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll().count('\n') : 0;
}

QQuickItem *item(QQuickItem *from, const QString &name) {
    for (auto *child : from->childItems()) {
        if (child->objectName() == name)
            return child;
        if (auto *found = item(child, name))
            return found;
    }
    return nullptr;
}

QString fakeHyprctl(const QString &directory) {
    const QString command = directory + "/hyprctl";
    write(command, "#!/bin/bash\necho >> '" + directory.toUtf8() + "/calls'\ncat '" + directory.toUtf8()
                       + "/response.json'\n");
    QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return command;
}

QJsonObject readCatalog(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
}

QStringList placeholders(const QString &text) {
    static const QRegularExpression placeholder("%L?(?:[1-9][0-9]?|n)");
    QStringList found;
    for (auto it = placeholder.globalMatch(text); it.hasNext();)
        found << it.next().captured();
    found.sort();
    return found;
}

QMap<QString, bool> translatables(const QString &folder, QStringList *problems) {
    QMap<QString, bool> found;
    for (const QFileInfo &info : QDir(folder).entryInfoList({"*.qml", "*.js", "*.cpp", "*.h"}, QDir::Files)) {
        QFile file(info.filePath());
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QString code = QString::fromUtf8(file.readAll());
        qsizetype i = 0;
        auto literal = [&](QString *text) {
            const QChar quote = code[i++];
            for (; i < code.size() && code[i] != quote; ++i) {
                if (code[i] == '\\' && i + 1 < code.size()) {
                    const QChar escaped = code[++i];
                    const int digits = escaped == 'u' ? 4 : escaped == 'x' ? 2 : 0;
                    bool hex = false;
                    const ushort unit = code.mid(i + 1, digits).toUShort(&hex, 16);
                    if (digits && hex) {
                        *text += QChar(unit);
                        i += digits;
                    } else {
                        *text += escaped == 'n' ? QChar('\n') : escaped == 't' ? QChar('\t') : escaped;
                    }
                } else {
                    *text += code[i];
                }
            }
            ++i;
        };
        auto skipSpace = [&] {
            while (i < code.size() && code[i].isSpace())
                ++i;
        };
        while (i < code.size()) {
            const QChar c = code[i];
            if (code.mid(i, 2) == "//") {
                i = code.indexOf('\n', i);
                if (i < 0)
                    break;
            } else if (code.mid(i, 2) == "/*") {
                i = code.indexOf("*/", i + 2);
                if (i < 0)
                    break;
                i += 2;
            } else if (c == '"' || c == '\'') {
                QString skipped;
                literal(&skipped);
            } else if (c.isLetter() || c == '_') {
                const qsizetype start = i;
                while (i < code.size() && (code[i].isLetterOrNumber() || code[i] == '_'))
                    ++i;
                const QString word = code.mid(start, i - start);
                skipSpace();
                if ((word != "qsTr" && word != "tr") || i >= code.size() || code[i] != '(')
                    continue;
                ++i;
                skipSpace();
                if (i >= code.size() || (code[i] != '"' && code[i] != '\'')) {
                    *problems << info.fileName() + ": not a literal: " + code.mid(start, 40);
                    continue;
                }
                QString text;
                do {
                    literal(&text);
                    skipSpace();
                } while (i < code.size() && code[i] == '"');
                int depth = 0, commas = 0;
                while (i < code.size()) {
                    const QChar d = code[i];
                    if (d == '"' || d == '\'') {
                        QString skipped;
                        literal(&skipped);
                        continue;
                    }
                    if (d == '(' || d == '[' || d == '{')
                        ++depth;
                    else if ((d == ')' || d == ']' || d == '}') && depth-- == 0)
                        break;
                    else if (d == ',' && depth == 0)
                        ++commas;
                    ++i;
                }
                found[text] = found.value(text) || commas >= 2;
            } else {
                ++i;
            }
        }
    }
    return found;
}

class FakeFilePicker : public FilePicker {
    Q_OBJECT

public:
    explicit FakeFilePicker(QObject *parent = nullptr) : FilePicker(parent) {}

    void openPlugin() override {
        openCalled = true;
        if (!nextUrl.isEmpty())
            emit pluginSelected(nextUrl);
    }

    bool openCalled = false;
    QUrl nextUrl;
};

} // namespace

class OmatorrentTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

    void themeFallsBack() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QColor("black"));
        QVERIFY(!theme.light());
        QCOMPARE(theme.radius(), 0);
    }

    void themeReadsThePalette() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("theme"));
        QVERIFY(write(dir.path() + "/theme/colors.toml", "mode = \"light\"\n"
                                                         "theme_type = \"dark\"\n"
                                                         "accent = \"#112233\"\n"
                                                         "bg = #fafafa # paper\n"
                                                         "foreground = '#202020'\n"
                                                         "color1 = \"#aa0000\"\n"));

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#112233"));
        QCOMPARE(theme.accentForeground(), QColor("white"));
        QCOMPARE(theme.background(), QColor("#fafafa"));
        QCOMPARE(theme.foreground(), QColor("#202020"));
        QCOMPARE(theme.colors().value("red").value<QColor>(), QColor("#aa0000"));
        QVERIFY(theme.light());
    }

    void themeAsksHyprlandAgainOnlyWhenItReloads() {
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));

        Theme theme(dir.path(), nullptr, command, events.fullServerName());
        QTRY_VERIFY(events.hasPendingConnections());
        QLocalSocket *hyprland = events.nextPendingConnection();
        QTRY_COMPARE(lines(hypr.filePath("calls")), 2);
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":10}"));
        QTest::qWait(300);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        hyprland->write("activewindow>>kitty,~\nconfigrel");
        hyprland->flush();
        QTest::qWait(100);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        hyprland->write("oaded>>\n");
        QTRY_COMPARE(theme.radius(), 10);
        QCOMPARE(lines(hypr.filePath("calls")), 3);
    }

    void themeReachesHyprlandOnceItListens() {
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        Theme theme(dir.path(), nullptr, command, hypr.filePath("events.sock"));
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":8}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));
        QTRY_VERIFY_WITH_TIMEOUT(events.hasPendingConnections(), 5000);
        QTRY_COMPARE(theme.radius(), 8);
    }

    void translatorFallsBackToEnglish() {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Save").isNull());
    }

    void translatorFollowsTheLanguageFile() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "pt-BR\n"));
        QVERIFY(write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})"));
        QVERIFY(write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("pt-BR"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
        QVERIFY(translator.translate("Main", "Quit").isNull());
    }

    void translatorSeesAFirstPick() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/da.json", R"({"Save": "Gem"})"));
        Translator translator(dir.path() + "/omarchy/language", dir.path());
        QVERIFY(QDir(dir.path()).mkpath("omarchy"));
        QVERIFY(write(dir.path() + "/omarchy/language", "da\n"));
        QTRY_COMPARE(translator.translate("Main", "Save"), QString("Gem"));
    }

    void translatorPicksPluralForms() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "ru\n"));
        QVERIFY(write(dir.path() + "/en.json", R"({"%n clips": {"one": "%n clip", "other": "%n clips"},
                                                   "%n files": {"one": "%n file", "other": "%n files"}})"));
        QVERIFY(write(dir.path() + "/ru.json", R"({"%n clips": {"one": "%n клип", "few": "%n клипа", "many": "%n клипов", "other": "%n клипа"}})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 21), QString("%n клип"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 22), QString("%n клипа"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 25), QString("%n клипов"));
        QCOMPARE(translator.translate("Main", "%n files", nullptr, 21), QString("%n files"));
    }

    void englishCatalogListsEveryString() {
        const QString sources = QFileInfo(QFINDTESTDATA("../src/Main.qml")).absolutePath();
        QStringList problems;
        const QMap<QString, bool> used = translatables(sources, &problems);
        const QJsonObject english = readCatalog(sources + "/i18n/en.json");
        for (auto it = used.begin(); it != used.end(); ++it) {
            const QJsonValue value = english.value(it.key());
            if (value.isUndefined())
                problems << "missing from en.json: " + it.key();
            else if (it.value() && (value.toObject().keys() != QStringList{"one", "other"}
                                    || value.toObject().value("other").toString() != it.key()))
                problems << "counted, so needs its one and other forms: " + it.key();
            else if (!it.value() && value.toString() != it.key())
                problems << "should be itself: " + it.key();
        }
        for (const QString &key : english.keys())
            if (!used.contains(key))
                problems << "in en.json but no source translates it: " + key;
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void catalogsMatchTheEnglishOne() {
        const QString folder = QFileInfo(QFINDTESTDATA("../src/i18n/en.json")).absolutePath();
        const QJsonObject english = readCatalog(folder + "/en.json");
        QStringList problems;
        for (const QFileInfo &file : QDir(folder).entryInfoList({"*.json"}, QDir::Files)) {
            const QString code = file.completeBaseName();
            const QJsonObject catalog = readCatalog(file.filePath());
            if (catalog.isEmpty())
                problems << code + ": not a JSON object, or empty";
            QSet<QString> categories{"other", Translator::pluralCategory(code, 1000000)};
            for (long long n = 0; n <= 1000; ++n)
                categories << Translator::pluralCategory(code, n);
            for (auto it = catalog.begin(); it != catalog.end(); ++it) {
                const QString where = code + ": " + it.key() + ": ";
                const QJsonValue source = english.value(it.key());
                if (source.isUndefined()) {
                    problems << where + "not in en.json";
                } else if (source.isString()) {
                    if (!it.value().isString() || it.value().toString().isEmpty())
                        problems << where + "needs a translation";
                    else if (placeholders(it.value().toString()) != placeholders(it.key()))
                        problems << where + "has other placeholders than the English";
                } else {
                    const QJsonObject forms = it.value().toObject();
                    const QStringList wanted = placeholders(source.toObject().value("other").toString());
                    for (const QString &category : categories)
                        if (forms.value(category).toString().isEmpty())
                            problems << where + "needs its " + category + " form";
                    for (auto form = forms.begin(); form != forms.end(); ++form) {
                        const QStringList has = placeholders(form.value().toString());
                        QStringList needed = wanted;
                        if (form.key() != "other")
                            needed.removeIf([&](const QString &p) { return p.endsWith('n') && !has.contains(p); });
                        if (has != needed)
                            problems << where + form.key() + " has other placeholders than the English";
                    }
                }
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void parseNovaLineMagnet() {
        const QString line = QStringLiteral(
            "magnet:?xt=urn:btih:2C6B6858D61DA9543D4231A71DB4B1C9264B0685&dn=Ubuntu+22.04+LTS"
            "|Ubuntu%2022.04%20LTS%20%28x86_64%29|3654957056|34|11|https://thepiratebay.org"
            "|https://thepiratebay.org/description.php?id=59191690|1652877231");

        auto itemOpt = TorrentListModel::parseNovaLine(line, QStringLiteral("piratebay"), QStringLiteral("The Pirate Bay"));
        QVERIFY(itemOpt.has_value());
        QCOMPARE(itemOpt->name, QStringLiteral("Ubuntu 22.04 LTS (x86_64)"));
        QCOMPARE(itemOpt->sizeBytes, 3654957056LL);
        QCOMPARE(itemOpt->seeds, 34);
        QCOMPARE(itemOpt->leechers, 11);
        QCOMPARE(itemOpt->engineId, QStringLiteral("piratebay"));
        QCOMPARE(itemOpt->engineName, QStringLiteral("The Pirate Bay"));
        QVERIFY(itemOpt->isMagnet);
        QCOMPARE(itemOpt->dedupKey, QStringLiteral("btih:2c6b6858d61da9543d4231a71db4b1c9264b0685"));
    }

    void parseNovaLineInvalid() {
        QVERIFY(!TorrentListModel::parseNovaLine(QString()).has_value());
        QVERIFY(!TorrentListModel::parseNovaLine(QStringLiteral("invalid line without pipes")).has_value());
        QVERIFY(!TorrentListModel::parseNovaLine(QStringLiteral("only|three|fields")).has_value());
    }

    void deduplicationAndMerge() {
        TorrentListModel model;
        auto item1 = TorrentListModel::parseNovaLine(
            QStringLiteral("magnet:?xt=urn:btih:AABBCCDDEEFF00112233445566778899AABBCCDD|Omarchy%20ISO|2147483648|25|5|https://thepiratebay.org||1700000000"),
            QStringLiteral("piratebay"), QStringLiteral("The Pirate Bay"));
        auto item2 = TorrentListModel::parseNovaLine(
            QStringLiteral("magnet:?xt=urn:btih:aabbccddeeff00112233445566778899aabbccdd|Omarchy%20ISO|2147483648|80|12|https://torrents-csv.com|https://torrents-csv.com/1|1700000000"),
            QStringLiteral("torrentscsv"), QStringLiteral("torrents-csv"));

        QVERIFY(item1.has_value());
        QVERIFY(item2.has_value());
        QVERIFY(model.addOrMergeItem(*item1));
        QCOMPARE(model.rowCount(), 1);
        QVERIFY(!model.addOrMergeItem(*item2));
        QCOMPARE(model.rowCount(), 1);

        const TorrentItem *merged = model.itemAt(0);
        QVERIFY(merged != nullptr);
        QCOMPARE(merged->seeds, 80);
        QCOMPARE(merged->leechers, 12);
        QVERIFY(merged->engineName.contains(QStringLiteral("The Pirate Bay")));
        QVERIFY(merged->engineName.contains(QStringLiteral("torrents-csv")));
        QCOMPARE(merged->descLink, QStringLiteral("https://torrents-csv.com/1"));
    }

    void filterAndSortProxy() {
        TorrentListModel source;
        TorrentFilterProxyModel proxy;
        proxy.setSourceModel(&source);

        auto t1 = TorrentListModel::parseNovaLine(
            QStringLiteral("magnet:?xt=urn:btih:1111111111111111111111111111111111111111|Ubuntu%2024.04%20Desktop|4000000000|10|2|https://e1.org||1700000100"),
            QStringLiteral("piratebay"), QStringLiteral("The Pirate Bay"));
        auto t2 = TorrentListModel::parseNovaLine(
            QStringLiteral("magnet:?xt=urn:btih:2222222222222222222222222222222222222222|Arch%20Linux%20ISO|3000000000|150|20|https://e2.org||1700000500"),
            QStringLiteral("yts"), QStringLiteral("YTS"));
        auto t3 = TorrentListModel::parseNovaLine(
            QStringLiteral("magnet:?xt=urn:btih:3333333333333333333333333333333333333333|Dead%20Torrent%20ISO|1000000000|0|0|https://e1.org||1600000000"),
            QStringLiteral("piratebay"), QStringLiteral("The Pirate Bay"));

        source.addOrMergeItem(*t1);
        source.addOrMergeItem(*t2);
        source.addOrMergeItem(*t3);
        QCOMPARE(proxy.rowCount(), 3);
        QCOMPARE(proxy.getRow(0).value("seeds").toInt(), 150);

        proxy.setMinSeeds(1);
        QCOMPARE(proxy.rowCount(), 2);

        proxy.setFilterText(QStringLiteral("arch iso"));
        QCOMPARE(proxy.rowCount(), 1);
        QCOMPARE(proxy.getRow(0).value("name").toString(), QStringLiteral("Arch Linux ISO"));

        proxy.setFilterText(QString());
        proxy.setEngineFilter(QStringLiteral("piratebay"));
        QCOMPARE(proxy.rowCount(), 1);

        proxy.setEngineFilter(QStringLiteral("all"));
        proxy.setSortField(QStringLiteral("size"));
        proxy.setSortDescending(true);
        QCOMPARE(proxy.getRow(0).value("name").toString(), QStringLiteral("Ubuntu 24.04 Desktop"));
    }

    void parseCapabilitiesXml() {
        const QString xml = QStringLiteral(
            "<capabilities>\n"
            "  <piratebay>\n"
            "    <name>The Pirate Bay</name>\n"
            "    <url>https://thepiratebay.org</url>\n"
            "    <categories>games movies music software</categories>\n"
            "  </piratebay>\n"
            "  <torrentscsv>\n"
            "    <name>torrents-csv</name>\n"
            "    <url>https://torrents-csv.com</url>\n"
            "    <categories />\n"
            "  </torrentscsv>\n"
            "</capabilities>");
        const QVector<SearchEngineInfo> engines = TorrentEngineManager::parseCapabilitiesXml(xml);
        QCOMPARE(engines.size(), 2);
        QCOMPARE(engines[0].id, QStringLiteral("piratebay"));
        QCOMPARE(engines[0].categories.size(), 4);
        QCOMPARE(engines[1].id, QStringLiteral("torrentscsv"));
        QVERIFY(engines[1].categories.isEmpty());
    }

    void pluginVersionAndUrls() {
        QCOMPARE(TorrentEngineManager::versionFromHeader(QByteArrayLiteral("# VERSION: 4.15\n# AUTHORS: x\n")),
                 QStringLiteral("4.15"));
        QCOMPARE(TorrentEngineManager::versionFromHeader(QByteArrayLiteral("#VERSION:1.3.2\r\nimport re")),
                 QStringLiteral("1.3.2"));
        QVERIFY(TorrentEngineManager::versionFromHeader(QByteArrayLiteral("<html>404</html>\n")).isEmpty());
        QVERIFY(TorrentEngineManager::compareVersions(QStringLiteral("1.10"), QStringLiteral("1.9")) > 0);
        QCOMPARE(TorrentEngineManager::compareVersions(QStringLiteral("2.0"), QStringLiteral("2")), 0);
        QVERIFY(TorrentEngineManager::upstreamPluginUrl(QStringLiteral("piratebay")).toString()
                    .contains(QStringLiteral("qbittorrent/search-plugins/master/nova3/engines/piratebay.py")));
        QVERIFY(TorrentEngineManager::upstreamPluginUrl(QStringLiteral("therarbg")).toString()
                    .contains(QStringLiteral("BurningMop")));
    }

    void transmissionExecutableDetectionAndLaunch() {
        // transmission-gtk is installed in Omarchy / this system or fallback check
        QTemporaryDir dir;
        const QString fakeBin = dir.filePath("transmission-gtk");
        QVERIFY(write(fakeBin, "#!/bin/sh\nexit 0\n"));
        QFile::setPermissions(fakeBin, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);

        TorrentClientLauncher launcher;
        launcher.setCandidateExecutables({fakeBin});
        QVERIFY(launcher.isTransmissionInstalled());

        QString launchedProg;
        QStringList launchedArgs;
        launcher.setLaunchHandler([&](const QString &prog, const QStringList &args) {
            launchedProg = prog;
            launchedArgs = args;
            return true;
        });

        const QString magnet = QStringLiteral("magnet:?xt=urn:btih:1111111111111111111111111111111111111111");
        launcher.downloadByLink(magnet, QStringLiteral("piratebay"), QStringLiteral("Arch ISO"), dir.path());
        QCOMPARE(launchedProg, fakeBin);
        QCOMPARE(launchedArgs, QStringList{magnet});
    }

    void backendInitializesStandaloneRuntimeInTempDir() {
        QTemporaryDir dir;
        Backend backend(dir.filePath("nova3"), dir.filePath("settings.ini"), new FakeFilePicker());
        QVERIFY(QFileInfo::exists(dir.filePath("nova3/nova2.py")));
        QTRY_VERIFY_WITH_TIMEOUT(backend.engines().size() >= 10, 5000);
        QVERIFY(backend.enabledEnginesCount() >= 10);
    }

    void installPluginViaFakeFilePicker() {
        QTemporaryDir dir;
        auto *picker = new FakeFilePicker();
        const QString pluginSrc = dir.filePath("customtracker.py");
        QVERIFY(write(pluginSrc, "# VERSION: 1.0\nclass customtracker(object):\n    url = 'https://example.org'\n    name = 'Custom'\n"));
        picker->nextUrl = QUrl::fromLocalFile(pluginSrc);

        Backend backend(dir.filePath("nova3"), dir.filePath("settings.ini"), picker);
        QTRY_VERIFY_WITH_TIMEOUT(backend.engines().size() >= 10, 5000);

        backend.requestInstallPlugin();
        QVERIFY(picker->openCalled);
        QVERIFY(QFileInfo::exists(dir.filePath("nova3/engines/customtracker.py")));
    }

    void demoResultsPopulateModel() {
        QTemporaryDir dir;
        Backend backend(dir.filePath("nova3"), dir.filePath("settings.ini"), new FakeFilePicker());
        backend.loadDemoResults();
        QCOMPARE(backend.totalResultsCount(), 5);
        QCOMPARE(backend.filteredResultsCount(), 5);
        QCOMPARE(backend.lastSearchQuery(), QStringLiteral("Linux"));
    }

    void removeEnginePersistsAcrossRuntimeRefresh() {
        QTemporaryDir dir;
        const QString novaDir = dir.filePath("nova3");
        const QString settingsPath = dir.filePath("settings.ini");
        Backend backend(novaDir, settingsPath, new FakeFilePicker());
        QTRY_VERIFY_WITH_TIMEOUT(backend.engines().size() >= 10, 5000);

        const QString eztvScript = novaDir + QStringLiteral("/engines/eztv.py");
        const QString backupScript = dir.filePath("eztv.py");
        QVERIFY(QFile::copy(eztvScript, backupScript));

        backend.resultsModel()->setEngineFilter(QStringLiteral("eztv"));
        QVERIFY(backend.removeEngine(QStringLiteral("eztv")));
        QVERIFY(!QFileInfo::exists(eztvScript));
        QCOMPARE(backend.resultsModel()->engineFilter(), QStringLiteral("all"));

        auto hasEngine = [](const Backend &b, const QString &id) {
            for (const QVariant &v : b.engines()) {
                if (v.toMap().value(QStringLiteral("id")).toString() == id)
                    return true;
            }
            return false;
        };
        QVERIFY(!hasEngine(backend, QStringLiteral("eztv")));

        // Bundled eztv.py must stay removed across refresh / restart
        QSignalSpy enginesSpy(&backend, &Backend::enginesChanged);
        backend.refreshEngines();
        QTRY_VERIFY_WITH_TIMEOUT(enginesSpy.count() >= 1, 5000);
        QVERIFY(!hasEngine(backend, QStringLiteral("eztv")));
        QVERIFY(!QFileInfo::exists(eztvScript));

        // Re-installing eztv.py clears the exclusion
        enginesSpy.clear();
        QVERIFY(backend.installPluginFromFile(backupScript));
        QTRY_VERIFY_WITH_TIMEOUT(enginesSpy.count() >= 1, 5000);
        QVERIFY(hasEngine(backend, QStringLiteral("eztv")));
        QVERIFY(QFileInfo::exists(eztvScript));
    }

    void sidebarTogglePersists() {
        QTemporaryDir dir;
        const QString novaDir = dir.filePath("nova3");
        const QString settingsPath = dir.filePath("settings.ini");
        {
            Backend backend(novaDir, settingsPath, new FakeFilePicker());
            QVERIFY(backend.sidebarVisible());
            backend.toggleSidebar();
            QVERIFY(!backend.sidebarVisible());
        }
        Backend reloaded(novaDir, settingsPath, new FakeFilePicker());
        QVERIFY(!reloaded.sidebarVisible());
    }

    void windowLoadsAndAnswersTheKeyboard() {
        QTemporaryDir dir;
        QVERIFY(write(dir.filePath("language"), "en\n"));
        Translator translator(dir.filePath("language"));
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        Backend backend(dir.filePath("nova3"), dir.filePath("settings.ini"), new FakeFilePicker());
        QTRY_VERIFY_WITH_TIMEOUT(backend.engines().size() >= 10, 5000);
        backend.loadDemoResults();

        QQmlApplicationEngine engine;
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
        connect(&translator, &Translator::changed, &backend, &Backend::retranslate);
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));

        // Highlighted search button reads on the accent
        auto *searchButton = item(window->contentItem(), "searchButton");
        QVERIFY(searchButton);
        QCOMPARE(searchButton->property("contentItem").value<QQuickItem *>()->property("color").value<QColor>(),
                 theme.accentForeground());

        // Results list responds to Down/Up when not typing
        auto *resultsList = item(window->contentItem(), "resultsList");
        QVERIFY(resultsList);
        QCOMPARE(resultsList->property("currentIndex").toInt(), 0);
        QTest::keyClick(window, Qt::Key_Down);
        QCOMPARE(resultsList->property("currentIndex").toInt(), 1);
        QTest::keyClick(window, Qt::Key_Up);
        QCOMPARE(resultsList->property("currentIndex").toInt(), 0);

        // Help popup opens on F1 and closes on Escape
        auto *help = window->findChild<QObject *>("help");
        QVERIFY(help);
        QTest::keyClick(window, Qt::Key_F1);
        QTRY_VERIFY(help->property("opened").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!help->property("visible").toBool());

        // Engines dialog opens on Ctrl+E and closes on Escape
        auto *enginesDialog = window->findChild<QObject *>("enginesDialog");
        QVERIFY(enginesDialog);
        QTest::keyClick(window, Qt::Key_E, Qt::ControlModifier);
        QTRY_VERIFY(enginesDialog->property("opened").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!enginesDialog->property("visible").toBool());

        // Sidebar toggles on Ctrl+B
        auto *sidebar = item(window->contentItem(), "sidebar");
        QVERIFY(sidebar);
        QVERIFY(sidebar->property("visible").toBool());
        QTest::keyClick(window, Qt::Key_B, Qt::ControlModifier);
        QVERIFY(!sidebar->property("visible").toBool());
        QTest::keyClick(window, Qt::Key_B, Qt::ControlModifier);
        QVERIFY(sidebar->property("visible").toBool());

        // Live language switch updates backend statusMessage
        QCOMPARE(backend.statusMessage(), QStringLiteral("Demo · 5 sample torrents"));
        QVERIFY(write(dir.filePath("language"), "es\n"));
        QTRY_COMPARE(translator.language(), QStringLiteral("es"));
        QTRY_COMPARE(backend.statusMessage(), QStringLiteral("Demo · 5 torrents de ejemplo"));

        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
        QCoreApplication::removeTranslator(&translator);
    }
};

QTEST_MAIN(OmatorrentTests)
#include "omatorrent_tests.moc"
