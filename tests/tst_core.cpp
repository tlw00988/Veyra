#include "core/Format.h"
#include "core/Mirrors.h"

#include <QRegularExpression>
#include "core/JavaDetector.h"
#include "core/launch/GameLauncher.h"
#include "core/launch/GameLog.h"
#include "core/launch/LaunchBuilder.h"
#include "core/launch/CrashReports.h"
#include "core/minecraft/DownloadManager.h"
#include "core/minecraft/ServerPing.h"
#include "core/InstanceManager.h"
#include "core/minecraft/VersionInstaller.h"
#include "core/minecraft/VersionCatalog.h"
#include "core/minecraft/VersionManifest.h"
#include "core/minecraft/VersionMeta.h"
#include "core/minecraft/ZipExtractor.h"
#include "core/auth/OfflineSession.h"
#include "core/Paths.h"
#include "core/Settings.h"
#include "core/InstanceContent.h"
#include "core/mods/MrpackExport.h"
#include "core/mods/LoaderManager.h"
#include "core/mods/ModManager.h"
#include "core/mods/LoaderProfile.h"
#include "core/Paths.h"
#include "core/auth/YggdrasilAuth.h"
#include "core/mods/ModpackInstaller.h"
#include "core/Paths.h"
#include "core/auth/YggdrasilAuth.h"
#include "core/mods/ModpackInstaller.h"
#include "core/minecraft/ZipWriter.h"
#include "core/modrinth/ModrinthApi.h"
#include "core/auth/AccountManager.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QHostAddress>
#include <QIcon>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest>
#include <QtEndian>
#include <QTranslator>

#include <zlib.h>

namespace {

QJsonObject download(const QString &path, const QString &url, const QString &sha1, qint64 size)
{
    return {
        {QStringLiteral("path"), path},
        {QStringLiteral("url"), url},
        {QStringLiteral("sha1"), sha1},
        {QStringLiteral("size"), static_cast<double>(size)},
    };
}

QJsonObject makeVersion(const QString &id, bool splitNatives = false)
{
    QJsonArray jvm;
    jvm.append(QJsonObject{
        {QStringLiteral("rules"),
         QJsonArray{QJsonObject{
             {QStringLiteral("action"), QStringLiteral("allow")},
             {QStringLiteral("os"), QJsonObject{{QStringLiteral("name"), QStringLiteral("linux")}}},
         }}},
        {QStringLiteral("value"), QStringLiteral("-Djava.library.path=${natives_directory}")},
    });
    if (splitNatives) {
        jvm.append(QStringLiteral("-Djava.library.path=${natives_directory}/java"));
    }
    jvm.append(QStringLiteral("-cp"));
    jvm.append(QStringLiteral("${classpath}"));

    QJsonArray game;
    game.append(QStringLiteral("--username"));
    game.append(QStringLiteral("${auth_player_name}"));
    game.append(QStringLiteral("--version"));
    game.append(QStringLiteral("${version_name}"));
    game.append(QStringLiteral("--gameDir"));
    game.append(QStringLiteral("${game_directory}"));
    game.append(QStringLiteral("--assetsDir"));
    game.append(QStringLiteral("${assets_root}"));
    game.append(QStringLiteral("--assetIndex"));
    game.append(QStringLiteral("${assets_index_name}"));
    game.append(QStringLiteral("--uuid"));
    game.append(QStringLiteral("${auth_uuid}"));
    game.append(QStringLiteral("--accessToken"));
    game.append(QStringLiteral("${auth_access_token}"));
    game.append(QStringLiteral("--clientId"));
    game.append(QStringLiteral("${clientid}"));
    game.append(QStringLiteral("--xuid"));
    game.append(QStringLiteral("${auth_xuid}"));
    game.append(QStringLiteral("--versionType"));
    game.append(QStringLiteral("${version_type}"));
    game.append(QJsonObject{
        {QStringLiteral("rules"),
         QJsonArray{QJsonObject{
             {QStringLiteral("action"), QStringLiteral("allow")},
             {QStringLiteral("features"),
              QJsonObject{{QStringLiteral("is_demo_user"), true}}},
         }}},
        {QStringLiteral("value"), QStringLiteral("--demo")},
    });
    // Quick Play, as the 1.20+ metadata declares it.
    game.append(QStringLiteral("--quickPlaySingleplayer"));
    game.append(QStringLiteral("${quickPlaySingleplayer}"));
    game.append(QStringLiteral("--quickPlayMultiplayer"));
    game.append(QStringLiteral("${quickPlayMultiplayer}"));

    QJsonArray libraries;
    libraries.append(QJsonObject{
        {QStringLiteral("name"), QStringLiteral("org.example:example:1.0")},
        {QStringLiteral("downloads"),
         QJsonObject{{QStringLiteral("artifact"),
                      download(QStringLiteral("org/example/example/1.0/example-1.0.jar"),
                               QStringLiteral("https://libraries.example/example.jar"),
                               QStringLiteral("1111"), 10)}}},
    });
    libraries.append(QJsonObject{
        {QStringLiteral("name"), QStringLiteral("org.lwjgl:lwjgl:3.3.1:natives-linux")},
        {QStringLiteral("rules"),
         QJsonArray{QJsonObject{
             {QStringLiteral("action"), QStringLiteral("allow")},
             {QStringLiteral("os"), QJsonObject{{QStringLiteral("name"), QStringLiteral("linux")}}},
         }}},
        {QStringLiteral("downloads"),
         QJsonObject{{QStringLiteral("artifact"),
                      download(QStringLiteral("org/lwjgl/lwjgl/3.3.1/lwjgl-3.3.1-natives-linux.jar"),
                               QStringLiteral("https://libraries.example/natives.jar"),
                               QStringLiteral("2222"), 20)}}},
    });
    libraries.append(QJsonObject{
        {QStringLiteral("name"), QStringLiteral("org.windows:only:1.0")},
        {QStringLiteral("rules"),
         QJsonArray{QJsonObject{
             {QStringLiteral("action"), QStringLiteral("allow")},
             {QStringLiteral("os"), QJsonObject{{QStringLiteral("name"), QStringLiteral("windows")}}},
         }}},
        {QStringLiteral("downloads"),
         QJsonObject{{QStringLiteral("artifact"),
                      download(QStringLiteral("org/windows/only/1.0/only-1.0.jar"),
                               QStringLiteral("https://libraries.example/windows.jar"),
                               QStringLiteral("3333"), 30)}}},
    });
    libraries.append(QJsonObject{
        {QStringLiteral("name"), QStringLiteral("org.legacy:lwjgl-platform:2.9.4")},
        {QStringLiteral("natives"), QJsonObject{{QStringLiteral("linux"), QStringLiteral("natives-linux")}}},
        {QStringLiteral("downloads"),
         QJsonObject{
             {QStringLiteral("classifiers"),
              QJsonObject{{QStringLiteral("natives-linux"),
                           download(QStringLiteral("org/legacy/natives-linux.jar"),
                                    QStringLiteral("https://libraries.example/legacy.jar"),
                                    QStringLiteral("4444"), 40)}}},
         }},
    });

    return {
        {QStringLiteral("id"), id},
        {QStringLiteral("type"), QStringLiteral("release")},
        {QStringLiteral("mainClass"), QStringLiteral("net.minecraft.client.main.Main")},
        {QStringLiteral("assets"), QStringLiteral("5")},
        {QStringLiteral("javaVersion"), QJsonObject{{QStringLiteral("majorVersion"), 17}}},
        {QStringLiteral("assetIndex"),
         QJsonObject{
             {QStringLiteral("id"), QStringLiteral("5")},
             {QStringLiteral("url"), QStringLiteral("https://meta.example/5.json")},
             {QStringLiteral("sha1"), QStringLiteral("assetindex")},
             {QStringLiteral("size"), 1000},
             {QStringLiteral("totalSize"), 5000},
         }},
        {QStringLiteral("downloads"),
         QJsonObject{{QStringLiteral("client"),
                      download(QStringLiteral("client.jar"),
                               QStringLiteral("https://meta.example/client.jar"),
                               QStringLiteral("client"), 500)}}},
        {QStringLiteral("arguments"),
         QJsonObject{{QStringLiteral("jvm"), jvm}, {QStringLiteral("game"), game}}},
        {QStringLiteral("libraries"), libraries},
        {QStringLiteral("logging"),
         QJsonObject{{QStringLiteral("client"),
                      QJsonObject{
                          {QStringLiteral("argument"),
                           QStringLiteral("-Dlog4j.configurationFile=${path}")},
                          {QStringLiteral("file"),
                           QJsonObject{
                               {QStringLiteral("id"), QStringLiteral("client-1.12.xml")},
                               {QStringLiteral("url"), QStringLiteral("https://meta.example/log.xml")},
                               {QStringLiteral("sha1"), QStringLiteral("log")},
                               {QStringLiteral("size"), 12},
                           }},
                      }}}},
    };
}

QByteArray makeStoredZip(const QVector<QPair<QByteArray, QByteArray>> &entries)
{
    QByteArray zip;
    QVector<quint32> localOffsets;
    QVector<uLong> checksums;

    auto appendU16 = [&zip](quint16 value) {
        char buffer[2];
        qToLittleEndian(value, buffer);
        zip.append(buffer, 2);
    };
    auto appendU32 = [&zip](quint32 value) {
        char buffer[4];
        qToLittleEndian(value, buffer);
        zip.append(buffer, 4);
    };

    for (const auto &[name, content] : entries) {
        const uLong crc = crc32(0L, reinterpret_cast<const Bytef *>(content.constData()),
                                static_cast<uInt>(content.size()));
        checksums.append(crc);
        localOffsets.append(static_cast<quint32>(zip.size()));

        appendU32(0x04034b50);
        appendU16(20);
        appendU16(0x0800);
        appendU16(0);
        appendU16(0);
        appendU16(0);
        appendU32(crc);
        appendU32(static_cast<quint32>(content.size()));
        appendU32(static_cast<quint32>(content.size()));
        appendU16(static_cast<quint16>(name.size()));
        appendU16(0);
        zip.append(name);
        zip.append(content);
    }

    const quint32 centralOffset = static_cast<quint32>(zip.size());
    for (int i = 0; i < entries.size(); ++i) {
        const auto &[name, content] = entries.at(i);
        appendU32(0x02014b50);
        appendU16(20);
        appendU16(20);
        appendU16(0x0800);
        appendU16(0);
        appendU16(0);
        appendU16(0);
        appendU32(checksums.at(i));
        appendU32(static_cast<quint32>(content.size()));
        appendU32(static_cast<quint32>(content.size()));
        appendU16(static_cast<quint16>(name.size()));
        appendU16(0);
        appendU16(0);
        appendU16(0);
        appendU16(0);
        appendU32(0);
        appendU32(localOffsets.at(i));
        zip.append(name);
    }

    const quint32 centralSize = static_cast<quint32>(zip.size()) - centralOffset;
    appendU32(0x06054b50);
    appendU16(0);
    appendU16(0);
    appendU16(static_cast<quint16>(entries.size()));
    appendU16(static_cast<quint16>(entries.size()));
    appendU32(centralSize);
    appendU32(centralOffset);
    appendU16(0);
    return zip;
}

AuthResult testAuth()
{
    AuthResult auth;
    auth.refreshToken = QStringLiteral("refresh-token");
    auth.minecraftAccessToken = QStringLiteral("secret-minecraft-token");
    auth.minecraftExpiresAt = QDateTime::currentDateTime().addSecs(3600);
    auth.playerName = QStringLiteral("TestPlayer");
    auth.playerUuid = QStringLiteral("00000000-0000-0000-0000-000000000001");
    auth.xuid = QStringLiteral("123456");
    auth.clientId = QStringLiteral("test-client");
    auth.ownsMinecraft = true;
    return auth;
}

// Minimal HTTP server used to exercise DownloadManager retry, cancel and
// SHA-1 validation paths without touching the network.
class TestHttpServer : public QObject
{
public:
    enum class Mode { Normal, FailFirst, StallAfterHeader };

    explicit TestHttpServer(QObject *parent = nullptr)
        : QObject(parent)
    {
        connect(&m_server, &QTcpServer::newConnection, this, [this] {
            while (m_server.hasPendingConnections())
                handleConnection(m_server.nextPendingConnection());
        });
    }

    bool listen()
    {
        return m_server.listen(QHostAddress::LocalHost, 0);
    }

    QUrl url(const QString &path = QStringLiteral("/file.bin")) const
    {
        return QUrl(QStringLiteral("http://127.0.0.1:%1%2")
                        .arg(m_server.serverPort())
                        .arg(path));
    }

    Mode mode = Mode::Normal;
    QByteArray body;
    int requestCount = 0;

private:
    void handleConnection(QTcpSocket *socket)
    {
        ++requestCount;
        connect(socket, &QTcpSocket::readyRead, this, [this, socket] { respond(socket); });
        connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
    }

    void respond(QTcpSocket *socket)
    {
        if (!socket->canReadLine())
            return;
        // Drain the request head; we only care about the status we return.
        while (socket->canReadLine()) {
            const QByteArray line = socket->readLine();
            if (line == "\r\n" || line == "\n")
                break;
        }

        if (mode == Mode::FailFirst && requestCount == 1) {
            socket->write("HTTP/1.1 500 Internal Server Error\r\n"
                          "Content-Length: 0\r\n"
                          "Connection: close\r\n\r\n");
            socket->disconnectFromHost();
            return;
        }

        if (mode == Mode::StallAfterHeader) {
            socket->write("HTTP/1.1 200 OK\r\n"
                          "Content-Length: 1048576\r\n"
                          "Connection: keep-alive\r\n\r\n");
            socket->write(QByteArray(1024, 'x'));
            socket->flush();
            // Keep streaming so the client stays busy with a partially
            // written file until it aborts the request.
            m_stalled.append(QPointer<QTcpSocket>(socket));
            if (!m_chunkerActive) {
                m_chunkerActive = true;
                m_chunker.setInterval(60);
                connect(&m_chunker, &QTimer::timeout, this, [this] {
                    const auto sockets = m_stalled;
                    for (const QPointer<QTcpSocket> &s : sockets) {
                        if (!s || s->state() != QAbstractSocket::ConnectedState) {
                            m_stalled.removeAll(s);
                            continue;
                        }
                        s->write(QByteArray(4096, 'x'));
                        s->flush();
                    }
                });
                m_chunker.start();
            }
            return; // intentionally stall to keep the reply active
        }

        const QByteArray payload = body;
        socket->write("HTTP/1.1 200 OK\r\n"
                      "Content-Length: " + QByteArray::number(payload.size()) + "\r\n"
                      "Connection: close\r\n\r\n");
        socket->write(payload);
        socket->disconnectFromHost();
    }

    QTcpServer m_server;
    QTimer m_chunker;
    bool m_chunkerActive = false;
    QList<QPointer<QTcpSocket>> m_stalled;
};

Platform linuxPlatform()
{
    Platform platform;
    platform.osName = QStringLiteral("linux");
    platform.osArch = QStringLiteral("x86_64");
    platform.osVersion = QStringLiteral("6.0");
    platform.features = {
        {QStringLiteral("is_demo_user"), false},
        {QStringLiteral("has_custom_resolution"), false},
    };
    return platform;
}

} // namespace

class TestCore : public QObject
{
    Q_OBJECT

private slots:
    void manifestParsing();
    void ruleEvaluation();
    void versionMetaParsing();
    void clientDownloadWithoutPath();
    void flatNativeLibraries();
    void splitNativeLibraries();
    void launchBuilderModern();
    void launchBuilderLegacy();
    void launchBuilderLoaderInheritsVersionName();
    void launchBuilderRejectsUnresolvedPlaceholder();
    void redaction();
    void javaVersionParsing();
    void javaOutputParsing();
    void iconFallbackSearchPaths();
    void gameLauncherProcess();
    void gameLauncherOrderlySigtermExit();
    void downloadManagerRetriesOnServerError();
    void downloadManagerCancelRemovesPartial();
    void downloadManagerRejectsBadSha1();
    void versionInstallerRepairLocalFilesOnly();
    void zipExtraction();
    void zipRejectsTraversal();
    void zipRejectsWindowsDriveLetter();
    void modrinthSearchParsing();
    void modrinthVersionParsing();
    void modrinthUrlBuilding();
    void loaderProfileParsing();
    void offlineSession();
    void zipReadEntry();
    void zipExtractSubdirectory();
    void modpackIndexParsing();
    void multipleAccounts();
    void settingsAutoMemory();
    void instanceContentManagement();
    void mrpackExportRoundTrip();
    void nativeClassifierArchParameter();
    void legacyAccountStore();
    void versionMetaMerge();
    void loaderVersionDiscovery();
    void versionCatalogAprilFoolsFlag();
    void zipWriterRoundTrip();
    void zipWriterDeepTree();
    void chineseTranslation();
    void sharedGameData();
    void yggdrasilHelpers();
    void accountNamesAndSwitching();
    void thirdPartyAccountCanPlay();
    void thirdPartyLaunchFailureIsReported();
    void yggdrasilTokenExpiry();
    void log4jParsing();
    void gameLogStreamParsing();
    void gameLogStreamParsingUppercase();
    void modIndexHandling();
    void modManagerDiscoversAndImportsLocalMods();
    void byteFormatting();
    void markdownConversions();
    void downloadQueueCancelItemAndResume();
    void crashReportHelpers();
    void worldAndShaderManagement();
    void modEnableDisableAndNotices();
    void settingsDesktopAndUpdates();
    void mirrorMapping();
    void installerLibraryRequests();
    void serverPingAddressAndProtocol();
    void settingsServersAndMigration();
    void instanceTagsAndUniqueNames();
    void downloadManagerPauseAndResume();
    void modpackUpdateBackupAndRollback();
    void modDependencyTreeRows();
    void contentSourcesPersistence();
    void crashDiagnosis();
};

void TestCore::manifestParsing()
{
    const QByteArray json = R"({
        "latest": {"release": "1.21.8", "snapshot": "25w31a"},
        "versions": [
            {"id": "1.21.8", "type": "release", "url": "https://example/1.21.8.json",
             "sha1": "abc", "releaseTime": "2025-07-17T10:00:00+00:00"},
            {"id": "25w31a", "type": "snapshot", "url": "https://example/25w31a.json",
             "sha1": "def", "releaseTime": "2025-07-29T10:00:00+00:00"}
        ]
    })";

    QString error;
    const VersionManifest manifest = VersionManifest::parse(json, &error);
    QVERIFY2(manifest.isValid(), qPrintable(error));
    QCOMPARE(manifest.latestRelease, QStringLiteral("1.21.8"));
    QCOMPARE(manifest.latestSnapshot, QStringLiteral("25w31a"));
    QCOMPARE(manifest.versions.size(), 2);
    QVERIFY(manifest.find(QStringLiteral("25w31a")));
    QCOMPARE(manifest.find(QStringLiteral("missing")), nullptr);
}

void TestCore::ruleEvaluation()
{
    Rule allowLinux;
    allowLinux.action = QStringLiteral("allow");
    allowLinux.osName = QStringLiteral("linux");

    Rule disallowArm;
    disallowArm.action = QStringLiteral("disallow");
    disallowArm.osArch = QStringLiteral("arm64");

    QHash<QString, bool> features;
    QVERIFY(rulesAllow({}, QStringLiteral("linux"), QStringLiteral("x86_64"), features));
    QVERIFY(rulesAllow({allowLinux}, QStringLiteral("linux"), QStringLiteral("x86_64"), features));
    QVERIFY(!rulesAllow({allowLinux}, QStringLiteral("windows"), QStringLiteral("x86_64"), features));
    QVERIFY(!rulesAllow({allowLinux, disallowArm}, QStringLiteral("linux"),
                        QStringLiteral("arm64"), features));

    Rule featureRule;
    featureRule.action = QStringLiteral("allow");
    featureRule.features.insert(QStringLiteral("is_demo_user"), true);
    features.insert(QStringLiteral("is_demo_user"), false);
    QVERIFY(!rulesAllow({featureRule}, QStringLiteral("linux"), QStringLiteral("x86_64"), features));
    features.insert(QStringLiteral("is_demo_user"), true);
    QVERIFY(rulesAllow({featureRule}, QStringLiteral("linux"), QStringLiteral("x86_64"), features));
}

void TestCore::versionMetaParsing()
{
    QString error;
    const VersionMeta meta = VersionMeta::parseObject(makeVersion(QStringLiteral("1.20.1")), &error);
    QVERIFY2(meta.isValid(), qPrintable(error));
    QCOMPARE(meta.id, QStringLiteral("1.20.1"));
    QCOMPARE(meta.mainClass, QStringLiteral("net.minecraft.client.main.Main"));
    QCOMPARE(meta.javaMajorVersion, 17);
    QCOMPARE(meta.assetIndex.id, QStringLiteral("5"));
    QVERIFY(meta.client.isValid());
    QVERIFY(meta.logging.isValid());
    QVERIFY(meta.hasModernArguments());
    QVERIFY(!meta.usesSplitNatives());
    QCOMPARE(meta.nativesRootDir(QStringLiteral("/g/versions")),
             QStringLiteral("/g/versions/1.20.1/natives"));
    QCOMPARE(meta.nativesExtractionDir(QStringLiteral("/g")), meta.nativesRootDir(QStringLiteral("/g")));
}

void TestCore::clientDownloadWithoutPath()
{
    QJsonObject root = makeVersion(QStringLiteral("1.20.1"));
    QJsonObject downloads = root.value(QStringLiteral("downloads")).toObject();
    QJsonObject client = downloads.value(QStringLiteral("client")).toObject();
    client.remove(QStringLiteral("path"));
    downloads.insert(QStringLiteral("client"), client);
    root.insert(QStringLiteral("downloads"), downloads);

    const VersionMeta meta = VersionMeta::parseObject(root, nullptr);
    QVERIFY(meta.isValid());
    QVERIFY(meta.client.isValid());
    QCOMPARE(meta.client.path, QStringLiteral("1.20.1.jar"));
}

void TestCore::flatNativeLibraries()
{
    const VersionMeta meta =
        VersionMeta::parseObject(makeVersion(QStringLiteral("1.20.1")), nullptr);
    const Platform platform = linuxPlatform();
    const auto libraries = meta.allowedLibraries(platform);

    bool foundNative = false;
    bool foundWindows = false;
    for (const Library *library : libraries) {
        if (library->name == QStringLiteral("org.lwjgl:lwjgl:3.3.1:natives-linux"))
            foundNative = true;
        if (library->name == QStringLiteral("org.windows:only:1.0"))
            foundWindows = true;
    }
    QVERIFY(foundNative);
    QVERIFY(!foundWindows);

    const QStringList classpath =
        meta.classpath(QStringLiteral("/g/libraries"), QStringLiteral("/g/versions"), platform);
    QVERIFY(classpath.contains(QStringLiteral("/g/libraries/org/example/example/1.0/example-1.0.jar")));
    QVERIFY(!classpath.contains(QStringLiteral("/g/libraries/org/lwjgl/lwjgl/3.3.1/lwjgl-3.3.1-natives-linux.jar")));
    QVERIFY(classpath.contains(QStringLiteral("/g/versions/1.20.1/1.20.1.jar")));

    const auto natives = meta.nativeLibraries(platform);
    QCOMPARE(natives.size(), 2);
    bool hasModern = false;
    bool hasLegacy = false;
    for (const auto &[name, download] : natives) {
        if (name == QStringLiteral("org.lwjgl:lwjgl:3.3.1:natives-linux")) {
            hasModern = true;
            QCOMPARE(download.path, QStringLiteral("org/lwjgl/lwjgl/3.3.1/lwjgl-3.3.1-natives-linux.jar"));
        }
        if (name == QStringLiteral("org.legacy:lwjgl-platform:2.9.4")) {
            hasLegacy = true;
            QCOMPARE(download.path, QStringLiteral("org/legacy/natives-linux.jar"));
        }
    }
    QVERIFY(hasModern);
    QVERIFY(hasLegacy);
}

void TestCore::splitNativeLibraries()
{
    const VersionMeta meta =
        VersionMeta::parseObject(makeVersion(QStringLiteral("26.3"), true), nullptr);
    QVERIFY(meta.usesSplitNatives());
    QCOMPARE(meta.nativesExtractionDir(QStringLiteral("/g/versions")),
             QStringLiteral("/g/versions/26.3/natives/java"));

    const QStringList classpath =
        meta.classpath(QStringLiteral("/g/libraries"), QStringLiteral("/g/versions"),
                       linuxPlatform());
    QVERIFY(classpath.contains(
        QStringLiteral("/g/libraries/org/lwjgl/lwjgl/3.3.1/lwjgl-3.3.1-natives-linux.jar")));
}

void TestCore::launchBuilderModern()
{
    const VersionMeta meta =
        VersionMeta::parseObject(makeVersion(QStringLiteral("1.20.1")), nullptr);
    LaunchOptions options;
    options.javaPath = QStringLiteral("/usr/bin/java");
    options.gameDir = QStringLiteral("/tmp/veyra-test/game");
    options.assetsDir = QStringLiteral("/tmp/veyra-test/game/assets");
    options.nativesDir = QStringLiteral("/tmp/veyra-test/game/versions/1.20.1/natives");
    options.libraryDir = QStringLiteral("/tmp/veyra-test/game/libraries");
    options.clientJar = QStringLiteral("/tmp/veyra-test/game/versions/1.20.1/1.20.1.jar");
    options.loggingConfigPath = QStringLiteral("/tmp/veyra-test/game/assets/log_configs/client-1.12.xml");
    options.memoryMb = 4096;

    const LaunchPlan plan = LaunchBuilder::build(meta, testAuth(), options, linuxPlatform());
    QVERIFY2(plan.valid, qPrintable(plan.error));
    QCOMPARE(plan.program, QStringLiteral("/usr/bin/java"));
    QVERIFY(plan.arguments.contains(QStringLiteral("-Xmx4096m")));
    QVERIFY(plan.arguments.contains(QStringLiteral("-Dlog4j.configurationFile=/tmp/veyra-test/game/assets/log_configs/client-1.12.xml")));
    QVERIFY(plan.arguments.contains(QStringLiteral("--username")));
    QVERIFY(plan.arguments.contains(QStringLiteral("TestPlayer")));
    QVERIFY(plan.arguments.contains(QStringLiteral("secret-minecraft-token")));
    QVERIFY(plan.arguments.contains(QStringLiteral("00000000000000000000000000000001")));
    QVERIFY(plan.arguments.contains(QStringLiteral("net.minecraft.client.main.Main")));
    QVERIFY(!plan.arguments.contains(QStringLiteral("--demo")));
    QVERIFY(plan.arguments.indexOf(QStringLiteral("net.minecraft.client.main.Main"))
            < plan.arguments.indexOf(QStringLiteral("--username")));

    // Quick Play values reach the command line when they are set.
    options.quickPlaySingleplayer = QStringLiteral("My World");
    options.quickPlayMultiplayer = QStringLiteral("mc.example.com:25565");
    const LaunchPlan quickPlayPlan =
        LaunchBuilder::build(meta, testAuth(), options, linuxPlatform());
    QVERIFY2(quickPlayPlan.valid, qPrintable(quickPlayPlan.error));
    QVERIFY(quickPlayPlan.arguments.contains(QStringLiteral("--quickPlaySingleplayer")));
    QVERIFY(quickPlayPlan.arguments.contains(QStringLiteral("My World")));
    QVERIFY(quickPlayPlan.arguments.contains(QStringLiteral("mc.example.com:25565")));
    QVERIFY(plan.classpathEntries.contains(
        QStringLiteral("/tmp/veyra-test/game/libraries/org/example/example/1.0/example-1.0.jar")));

    for (const QString &argument : plan.arguments)
        QVERIFY2(!argument.contains(QStringLiteral("${")), qPrintable(argument));
    // An empty Quick Play target omits the whole pair instead of passing an
    // empty string to the game.
    QVERIFY(!plan.arguments.contains(QStringLiteral("--quickPlaySingleplayer")));
    QVERIFY(!plan.arguments.contains(QStringLiteral("--quickPlayMultiplayer")));
}

void TestCore::launchBuilderLegacy()
{
    QJsonObject root = makeVersion(QStringLiteral("1.8.9"));
    root.remove(QStringLiteral("arguments"));
    root.insert(QStringLiteral("minecraftArguments"),
                QStringLiteral("--username ${auth_player_name} --session ${auth_session} "
                               "--gameDir ${game_directory} --assetsDir ${assets_root} "
                               "--userProperties ${user_properties} --uuid ${auth_uuid} "
                               "--accessToken ${auth_access_token} --version ${version_name}"));

    const VersionMeta meta = VersionMeta::parseObject(root, nullptr);
    QVERIFY(meta.isValid());
    QVERIFY(!meta.hasModernArguments());

    LaunchOptions options;
    options.javaPath = QStringLiteral("/usr/bin/java");
    options.gameDir = QStringLiteral("/tmp/legacy");
    options.assetsDir = QStringLiteral("/tmp/legacy/assets");
    options.nativesDir = QStringLiteral("/tmp/legacy/natives");
    options.libraryDir = QStringLiteral("/tmp/legacy/libraries");
    options.clientJar = QStringLiteral("/tmp/legacy/versions/1.8.9/1.8.9.jar");

    const LaunchPlan plan = LaunchBuilder::build(meta, testAuth(), options, linuxPlatform());
    QVERIFY2(plan.valid, qPrintable(plan.error));
    QVERIFY(plan.arguments.contains(QStringLiteral("-Djava.library.path=/tmp/legacy/natives")));
    QVERIFY(plan.arguments.contains(QStringLiteral("--session")));
    QVERIFY(plan.arguments.contains(
        QStringLiteral("token:secret-minecraft-token:00000000000000000000000000000001")));
    QVERIFY(plan.arguments.contains(QStringLiteral("{}")));
}

void TestCore::launchBuilderLoaderInheritsVersionName()
{
    // A loader version inherits the client jar of its Minecraft version.
    // BootstrapLauncher turns every classpath jar that its ignore list does
    // not name into a module, so ${version_name} (which the loader version
    // metadata expands into that ignore list) has to match the client jar of
    // the inherited version, not the loader version id.
    const VersionMeta parent =
        VersionMeta::parseObject(makeVersion(QStringLiteral("1.21.1")), nullptr);
    QJsonObject child;
    child.insert(QStringLiteral("id"), QStringLiteral("neoforge-21.1.264"));
    child.insert(QStringLiteral("mainClass"),
                 QStringLiteral("cpw.mods.bootstraplauncher.BootstrapLauncher"));
    child.insert(QStringLiteral("arguments"),
                 QJsonObject{{QStringLiteral("jvm"),
                              QJsonArray{QStringLiteral("-DignoreList=client-extra,${version_name}.jar")}},
                             {QStringLiteral("game"),
                              QJsonArray{QStringLiteral("--version"),
                                         QStringLiteral("${version_name}")}}});
    const VersionMeta merged =
        VersionMeta::merge(parent, VersionMeta::parseObject(child, nullptr));
    QVERIFY(merged.isValid());
    QCOMPARE(merged.clientVersionId, QStringLiteral("1.21.1"));

    LaunchOptions options;
    options.javaPath = QStringLiteral("/usr/bin/java");
    options.gameDir = QStringLiteral("/tmp/game");
    options.assetsDir = QStringLiteral("/tmp/game/assets");
    options.nativesDir = QStringLiteral("/tmp/game/natives");
    options.libraryDir = QStringLiteral("/g/libraries");
    options.versionsDir = QStringLiteral("/g/versions");
    options.clientJar =
        QStringLiteral("/g/versions/1.21.1/1.21.1.jar");

    const LaunchPlan plan = LaunchBuilder::build(merged, testAuth(), options, linuxPlatform());
    QVERIFY2(plan.valid, qPrintable(plan.error));
    // The classpath ends with the inherited client jar under its own name.
    QCOMPARE(plan.classpathEntries.last(), QStringLiteral("/g/versions/1.21.1/1.21.1.jar"));
    // Both the loader ignore list and the game arguments name the inherited
    // version, so the vanilla jar keeps its own module name out of the way.
    QVERIFY(plan.arguments.contains(
        QStringLiteral("-DignoreList=client-extra,1.21.1.jar")));
    const int versionIndex = plan.arguments.indexOf(QStringLiteral("--version"));
    QVERIFY(versionIndex >= 0);
    QCOMPARE(plan.arguments.at(versionIndex + 1), QStringLiteral("1.21.1"));
}

void TestCore::launchBuilderRejectsUnresolvedPlaceholder()
{
    QJsonObject root = makeVersion(QStringLiteral("1.20.1"));
    QJsonObject arguments = root.value(QStringLiteral("arguments")).toObject();
    QJsonArray game = arguments.value(QStringLiteral("game")).toArray();
    game.append(QStringLiteral("--unknown"));
    game.append(QStringLiteral("${not_a_real_placeholder}"));
    arguments.insert(QStringLiteral("game"), game);
    root.insert(QStringLiteral("arguments"), arguments);

    const VersionMeta meta = VersionMeta::parseObject(root, nullptr);
    LaunchOptions options;
    options.javaPath = QStringLiteral("/usr/bin/java");
    options.gameDir = QStringLiteral("/tmp/game");
    options.assetsDir = QStringLiteral("/tmp/game/assets");
    options.nativesDir = QStringLiteral("/tmp/game/natives");
    options.libraryDir = QStringLiteral("/tmp/game/libraries");

    const LaunchPlan plan = LaunchBuilder::build(meta, testAuth(), options, linuxPlatform());
    QVERIFY(!plan.valid);
    QVERIFY(plan.error.contains(QStringLiteral("not_a_real_placeholder")));
}

void TestCore::redaction()
{
    const QStringList arguments = {
        QStringLiteral("java"),
        QStringLiteral("--accessToken"),
        QStringLiteral("super-secret"),
        QStringLiteral("--session"),
        QStringLiteral("token:also-secret:uuid"),
        QStringLiteral("--accessToken=inline-secret"),
        QStringLiteral("--username"),
        QStringLiteral("Player"),
    };
    const QStringList redacted = LaunchBuilder::redact(arguments);
    QVERIFY(!redacted.contains(QStringLiteral("super-secret")));
    QVERIFY(!redacted.contains(QStringLiteral("token:also-secret:uuid")));
    QVERIFY(!redacted.contains(QStringLiteral("--accessToken=inline-secret")));
    QVERIFY(redacted.contains(QStringLiteral("<redacted>")));
    QVERIFY(redacted.contains(QStringLiteral("Player")));
}

void TestCore::javaVersionParsing()
{
    QCOMPARE(JavaDetector::parseMajorVersion(QStringLiteral("1.8.0_402")), 8);
    QCOMPARE(JavaDetector::parseMajorVersion(QStringLiteral("17.0.10")), 17);
    QCOMPARE(JavaDetector::parseMajorVersion(QStringLiteral("21")), 21);
    QCOMPARE(JavaDetector::parseMajorVersion(QStringLiteral("25-ea")), 25);
    QCOMPARE(JavaDetector::parseMajorVersion(QString()), 0);
}

void TestCore::javaOutputParsing()
{
    const QByteArray output = R"(Picked up JAVA_TOOL_OPTIONS: -Dfoo=bar
Property settings:
    java.version = 21.0.12
    java.vendor = Arch Linux
    java.home = /usr/lib/jvm/java-21-openjdk
    os.arch = amd64

openjdk version "21.0.12" 2026-07-21
OpenJDK Runtime Environment (build 21.0.12+7)
)";
    const JavaInfo info = JavaDetector::parseOutput(QStringLiteral("/usr/bin/java"), output, 0);
    QVERIFY(info.valid);
    QCOMPARE(info.majorVersion, 21);
    QCOMPARE(info.version, QStringLiteral("21.0.12"));
    QCOMPARE(info.vendor, QStringLiteral("Arch Linux"));
    QCOMPARE(info.architecture, QStringLiteral("amd64"));

    const JavaInfo failed = JavaDetector::parseOutput(QStringLiteral("/bin/false"), {}, 1);
    QVERIFY(!failed.valid);
}

void TestCore::iconFallbackSearchPaths()
{
    // The embedded Breeze copy serves the icons the desktop theme does not
    // have (every icon on Windows, gaps of the theme such as view-download
    // on Linux). The launcher registers :/icons/breeze as the fallback
    // search path; the resource layout has to stay flat: <name>.svg.
    const QString previousTheme = QIcon::themeName();
    const QStringList previousFallbacks = QIcon::fallbackSearchPaths();

    QIcon::setThemeName(QStringLiteral("veyra-no-such-theme"));
    QIcon::setFallbackSearchPaths({QStringLiteral(":/icons/breeze")});
    const QIcon icon = QIcon::fromTheme(QStringLiteral("view-download"));
    QVERIFY(!icon.isNull());
    QVERIFY(!icon.pixmap(QSize(32, 32)).isNull());

    QIcon::setFallbackSearchPaths(previousFallbacks);
    QIcon::setThemeName(previousTheme);
}

void TestCore::gameLauncherProcess()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    LaunchPlan plan;
    plan.valid = true;
    plan.program = QStringLiteral("/bin/sh");
    plan.arguments = {QStringLiteral("-c"),
                      QStringLiteral("printf 'veyra-process-test\\n'; exit 3")};
    plan.workingDirectory = dir.path();
    plan.nativesExtractionDirectory = dir.path();
    plan.environment = QProcessEnvironment::systemEnvironment();

    GameLauncher launcher;
    QSignalSpy finished(&launcher, &GameLauncher::finished);
    QSignalSpy failed(&launcher, &GameLauncher::startFailed);
    QVERIFY(launcher.launch(plan, dir.filePath(QStringLiteral("launch.log"))));
    QVERIFY2(finished.wait(5000), "The test process did not finish in time.");
    QCOMPARE(launcher.exitCode(), 3);
    // Exit code 3 without any signal is a crash of the game logic, not of
    // the process itself; the launcher keeps it as a crash.
    QCOMPARE(finished.at(0).at(1).toBool(), false);
    QVERIFY(!launcher.isNormalExit());
    QVERIFY(!launcher.isRunning());
    QVERIFY(failed.isEmpty());
    QVERIFY(launcher.logText().contains(QStringLiteral("veyra-process-test")));
    QVERIFY(QFileInfo::exists(dir.filePath(QStringLiteral("launch.log"))));
}

// A game asked to stop through SIGTERM reports 128+15=143 as its exit code
// (the JVM runs its shutdown hooks first). The launcher must treat the stop
// as an orderly exit and not as a crash.
void TestCore::gameLauncherOrderlySigtermExit()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    LaunchPlan plan;
    plan.valid = true;
    plan.program = QStringLiteral("/bin/sh");
    plan.arguments = {QStringLiteral("-c"), QStringLiteral("exit 143")};
    plan.workingDirectory = dir.path();
    plan.nativesExtractionDirectory = dir.path();
    plan.environment = QProcessEnvironment::systemEnvironment();

    GameLauncher launcher;
    QSignalSpy finished(&launcher, &GameLauncher::finished);
    QSignalSpy failed(&launcher, &GameLauncher::startFailed);
    QVERIFY(launcher.launch(plan, dir.filePath(QStringLiteral("launch.log"))));
    QVERIFY2(finished.wait(5000), "The test process did not finish in time.");
    QCOMPARE(finished.at(0).at(0).toInt(), 143);
    // The second argument is the normal-exit flag of the signal.
    QCOMPARE(finished.at(0).at(1).toBool(), true);
    QVERIFY(launcher.isNormalExit());
    QVERIFY(!launcher.stateText().contains(QStringLiteral("Crashed")));
}

void TestCore::downloadManagerRetriesOnServerError()
{
    TestHttpServer server;
    QVERIFY(server.listen());
    server.mode = TestHttpServer::Mode::FailFirst;
    server.body = QByteArrayLiteral("veyra-retry-body");
    const QString sha1 = QString::fromLatin1(
        QCryptographicHash::hash(server.body, QCryptographicHash::Sha1).toHex());

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString destination = dir.filePath(QStringLiteral("file.bin"));

    DownloadManager manager;
    manager.setMaxAttempts(3);
    manager.setConcurrency(1);
    DownloadRequest request;
    request.url = server.url().toString();
    request.destination = destination;
    request.sha1 = sha1;
    request.size = server.body.size();
    manager.enqueue({request});

    QSignalSpy finished(&manager, &DownloadManager::finished);
    QSignalSpy failed(&manager, &DownloadManager::failed);
    manager.start();

    // First attempt returns 500; the manager must retry and succeed on the
    // second attempt after the retry delay.
    QVERIFY2(finished.wait(10000), "The retried download did not finish in time.");
    QVERIFY(failed.isEmpty());
    QCOMPARE(server.requestCount, 2);
    QCOMPARE(manager.completedCount(), 1);

    QFile file(destination);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), server.body);
}

void TestCore::downloadManagerCancelRemovesPartial()
{
    TestHttpServer server;
    QVERIFY(server.listen());
    server.mode = TestHttpServer::Mode::StallAfterHeader;

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString destination = dir.filePath(QStringLiteral("partial.bin"));

    DownloadManager manager;
    manager.setConcurrency(1);
    DownloadRequest request;
    request.url = server.url().toString();
    request.destination = destination;
    request.size = 1048576;
    manager.enqueue({request});

    QSignalSpy canceled(&manager, &DownloadManager::canceled);
    QSignalSpy finished(&manager, &DownloadManager::finished);
    QSignalSpy failed(&manager, &DownloadManager::failed);

    // Cancel as soon as the transfer really delivered bytes, so the request is
    // aborted while a partially written file exists. (Qt creates the working
    // file with O_TMPFILE, so it has no visible directory entry.)
    qint64 received = 0;
    QObject::connect(&manager, &DownloadManager::progress, &manager,
                     [&manager, &received](int, int, qint64 bytesReceived, qint64) {
                         if (bytesReceived > 0) {
                             received = bytesReceived;
                             manager.cancel();
                         }
                     });

    manager.start();

    QTRY_VERIFY_WITH_TIMEOUT(canceled.count() > 0, 15000);
    QVERIFY2(received > 0, "Cancel happened before any byte was received.");
    QVERIFY(finished.isEmpty());
    QVERIFY(failed.isEmpty());
    // A canceled download must not leave a truncated file behind.
    QVERIFY(!QFileInfo::exists(destination));
    const QStringList leftovers = QDir(dir.path()).entryList(QDir::Files | QDir::Hidden);
    QVERIFY2(leftovers.isEmpty(),
             qPrintable(QStringLiteral("Leftover files after cancel: %1")
                            .arg(leftovers.join(QStringLiteral(", ")))));
}

void TestCore::downloadManagerRejectsBadSha1()
{
    TestHttpServer server;
    QVERIFY(server.listen());
    server.mode = TestHttpServer::Mode::Normal;
    server.body = QByteArrayLiteral("corrupted-payload");

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString destination = dir.filePath(QStringLiteral("bad.bin"));

    DownloadManager manager;
    manager.setMaxAttempts(1); // no retries: fail fast
    manager.setConcurrency(1);
    DownloadRequest request;
    request.url = server.url().toString();
    request.destination = destination;
    // Expected SHA-1 does not match what the server actually serves.
    request.sha1 = QStringLiteral("0000000000000000000000000000000000000000");
    request.size = server.body.size();
    manager.enqueue({request});

    QSignalSpy failed(&manager, &DownloadManager::failed);
    QSignalSpy finished(&manager, &DownloadManager::finished);
    manager.start();

    QVERIFY2(failed.wait(10000), "The SHA-1 failure did not complete in time.");
    QVERIFY(finished.isEmpty());
    QVERIFY(manager.completedCount() == 0);
    QVERIFY(!QFileInfo::exists(destination));
}

void TestCore::versionInstallerRepairLocalFilesOnly()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    qputenv("VEYRA_DATA_DIR", dir.path().toUtf8());

    // Empty inputs are ignored: nothing runs, nothing is created.
    VersionInstaller idleInstaller;
    idleInstaller.repair({}, QStringLiteral("repair-test"), VersionMeta{});
    QVERIFY(!idleInstaller.isRunning());

    // An installed version whose files are all there: the repair verifies
    // the client jar and the asset index against their SHA-1 and finishes
    // without touching the network at all.
    const QByteArray indexJson = QByteArrayLiteral("{\"objects\":{}}");
    const QString indexSha = QString::fromLatin1(
        QCryptographicHash::hash(indexJson, QCryptographicHash::Sha1).toHex());
    const QByteArray clientData("minecraft client bytes");
    const QString clientSha = QString::fromLatin1(
        QCryptographicHash::hash(clientData, QCryptographicHash::Sha1).toHex());

    const QString assetsDir = Paths::assetsDir();
    const QString versionsDir = Paths::versionsDir();
    QVERIFY(QDir().mkpath(assetsDir + QStringLiteral("/indexes")));
    QVERIFY(QDir().mkpath(versionsDir + QStringLiteral("/1.0")));
    QFile indexFile(assetsDir + QStringLiteral("/indexes/test.json"));
    QVERIFY(indexFile.open(QIODevice::WriteOnly | QIODevice::Truncate));
    indexFile.write(indexJson);
    indexFile.close();
    QFile clientFile(versionsDir + QStringLiteral("/1.0/1.0.jar"));
    QVERIFY(clientFile.open(QIODevice::WriteOnly | QIODevice::Truncate));
    clientFile.write(clientData);
    clientFile.close();

    QJsonObject object;
    object.insert(QStringLiteral("id"), QStringLiteral("1.0"));
    object.insert(QStringLiteral("type"), QStringLiteral("release"));
    object.insert(QStringLiteral("mainClass"), QStringLiteral("Main"));
    object.insert(QStringLiteral("assetIndex"),
                  QJsonObject{{QStringLiteral("id"), QStringLiteral("test")},
                              {QStringLiteral("url"), QStringLiteral("http://127.0.0.1:1/x")},
                              {QStringLiteral("sha1"), indexSha},
                              {QStringLiteral("size"), static_cast<double>(indexJson.size())}});
    object.insert(QStringLiteral("downloads"),
                  QJsonObject{{QStringLiteral("client"),
                               QJsonObject{{QStringLiteral("url"),
                                            QStringLiteral("http://127.0.0.1:1/nothing")},
                                           {QStringLiteral("sha1"), clientSha},
                                           {QStringLiteral("size"),
                                            static_cast<double>(clientData.size())}}}});
    const VersionMeta meta = VersionMeta::parseObject(object, nullptr);
    QVERIFY(meta.isValid());

    VersionInstaller installer;
    QSignalSpy finishedSpy(&installer, &VersionInstaller::finished);
    QVERIFY(finishedSpy.isValid());
    installer.repair({}, QStringLiteral("repair-test"), meta);
    QVERIFY(installer.isRunning());
    QTRY_COMPARE_WITH_TIMEOUT(finishedSpy.count(), 1, 20000);
    QCOMPARE(finishedSpy.first().first().toString(), QStringLiteral("repair-test"));
    QVERIFY(!installer.isRunning());
    // The natives directory of a version without separate native libraries
    // still exists after the repair, so the launch check passes.
    QVERIFY(QDir(versionsDir + QStringLiteral("/1.0/natives")).exists());
}

void TestCore::zipExtraction()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString archivePath = dir.filePath(QStringLiteral("natives.zip"));
    const QByteArray content = QByteArrayLiteral("native-library-data");
    QFile archive(archivePath);
    QVERIFY(archive.open(QIODevice::WriteOnly));
    archive.write(makeStoredZip({
        {QByteArrayLiteral("linux/"), {}},
        {QByteArrayLiteral("linux/x64/"), {}},
        {QByteArrayLiteral("linux/x64/libtest.so"), content},
        {QByteArrayLiteral("META-INF/MANIFEST.MF"), QByteArrayLiteral("ignored")},
    }));
    archive.close();

    const QString destination = dir.filePath(QStringLiteral("out"));
    QString error;
    QVERIFY2(ZipExtractor::extract(archivePath, destination, &error), qPrintable(error));

    QFile extracted(QDir(destination).filePath(QStringLiteral("linux/x64/libtest.so")));
    QVERIFY(extracted.open(QIODevice::ReadOnly));
    QCOMPARE(extracted.readAll(), content);

    QVERIFY(!QFileInfo::exists(QDir(destination).filePath(QStringLiteral("META-INF/MANIFEST.MF"))));
    QVERIFY(QFileInfo(QDir(destination).filePath(QStringLiteral("linux/x64"))).isDir());
}

void TestCore::zipRejectsTraversal()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString archivePath = dir.filePath(QStringLiteral("evil.zip"));
    QFile archive(archivePath);
    QVERIFY(archive.open(QIODevice::WriteOnly));
    archive.write(makeStoredZip({{QByteArrayLiteral("../escape.txt"), QByteArrayLiteral("bad")}}));
    archive.close();

    const QString destination = dir.filePath(QStringLiteral("out"));
    QString error;
    QVERIFY(!ZipExtractor::extract(archivePath, destination, &error));
    QVERIFY(!QFileInfo::exists(dir.filePath(QStringLiteral("escape.txt"))));
}

void TestCore::zipRejectsWindowsDriveLetter()
{
    // A Windows drive letter makes the cleaned entry path absolute on
    // Windows; such an entry must be rejected like a traversal.
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString archivePath = dir.filePath(QStringLiteral("drive.zip"));
    QFile archive(archivePath);
    QVERIFY(archive.open(QIODevice::WriteOnly));
    archive.write(makeStoredZip({
        {QByteArrayLiteral("C:/evil.dll"), QByteArrayLiteral("bad")},
        {QByteArrayLiteral("z:\\backslash.dll"), QByteArrayLiteral("bad")},
    }));
    archive.close();

    const QString destination = dir.filePath(QStringLiteral("out"));
    QString error;
    QVERIFY(!ZipExtractor::extract(archivePath, destination, &error));
    QVERIFY(!QFileInfo::exists(QStringLiteral("C:/evil.dll")));
    QVERIFY(!QFileInfo::exists(dir.filePath(QStringLiteral("C"))));
}

void TestCore::zipWriterDeepTree()
{
    // The game data of an instance lives in deep trees (world saves for
    // example); every level below the source directory has to be packed.
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString source = dir.filePath(QStringLiteral("instance"));
    QVERIFY(QDir().mkpath(source + QStringLiteral("/saves/world/region")));
    QVERIFY(QDir().mkpath(source + QStringLiteral("/config/some-mod")));
    {
        QFile file(source + QStringLiteral("/saves/world/region/r.0.0.mca"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(QByteArray(4096, 'x'));
    }
    {
        QFile file(source + QStringLiteral("/config/some-mod/deep.toml"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("key=\"value\"\n");
    }

    const QString archive = dir.filePath(QStringLiteral("deep.zip"));
    QString error;
    QVERIFY2(ZipWriter::writeDirectory(archive, source, &error), qPrintable(error));

    const QString target = dir.filePath(QStringLiteral("target"));
    QVERIFY2(ZipExtractor::extract(archive, target, &error), qPrintable(error));
    QCOMPARE(QFileInfo(QDir(target).filePath(QStringLiteral("saves/world/region/r.0.0.mca"))).size(),
             Q_INT64_C(4096));
    QFile deep(QDir(target).filePath(QStringLiteral("config/some-mod/deep.toml")));
    QVERIFY(deep.open(QIODevice::ReadOnly));
    QCOMPARE(deep.readAll(), QByteArrayLiteral("key=\"value\"\n"));
}

QTEST_MAIN(TestCore)

void TestCore::modrinthSearchParsing()
{
    const QByteArray json = R"({
        "hits": [
            {
                "project_id": "AANobbMI",
                "slug": "sodium",
                "title": "Sodium",
                "description": "A rendering engine replacement.",
                "categories": ["fabric", "optimization"],
                "versions": ["1.21.1", "26.3"],
                "follows": 41963,
                "date_created": "2021-01-03T00:53:34.185936+00:00",
                "date_modified": "2026-10-15T17:51:36.063140+00:00",
                "latest_version": "g6ju16VJ",
                "license": "LicenseRef-Polyform",
                "author": "jellysquid3",
                "icon_url": "https://cdn.modrinth.com/data/AANobbMI/icon.webp",
                "downloads": 249863192,
                "project_type": "mod"
            }
        ],
        "offset": 0,
        "limit": 20,
        "total_hits": 1
    })";

    const QJsonDocument document = QJsonDocument::fromJson(json);
    QVERIFY(document.isObject());
    const QVector<ModrinthProject> projects = ModrinthApi::parseSearch(document.object());
    QCOMPARE(projects.size(), 1);
    QCOMPARE(projects.first().id, QStringLiteral("AANobbMI"));
    QCOMPARE(projects.first().slug, QStringLiteral("sodium"));
    QCOMPARE(projects.first().title, QStringLiteral("Sodium"));
    QCOMPARE(projects.first().author, QStringLiteral("jellysquid3"));
    QCOMPARE(projects.first().categories, QStringList({QStringLiteral("fabric"),
                                                      QStringLiteral("optimization")}));
    QCOMPARE(projects.first().downloads, Q_INT64_C(249863192));
    QCOMPARE(projects.first().follows, Q_INT64_C(41963));
    QVERIFY(projects.first().iconUrl.contains(QStringLiteral("cdn.modrinth.com")));
}

void TestCore::modrinthVersionParsing()
{
    const QByteArray json = R"([{
        "id": "g6ju16VJ",
        "project_id": "AANobbMI",
        "name": "Sodium 0.9.3-beta.1 for Fabric 26.3",
        "version_number": "mc26.3-0.9.3-beta.1-fabric",
        "game_versions": ["26.3"],
        "version_type": "release",
        "loaders": ["fabric"],
        "dependencies": [
            {"version_id": "dep1", "project_id": "depProject",
             "file_name": "dep.jar", "dependency_type": "required"},
            {"version_id": "dep2", "project_id": "otherProject",
             "file_name": "other.jar", "dependency_type": "optional"}
        ],
        "date_published": "2026-10-15T17:51:44.107526Z",
        "downloads": 1234,
        "changelog": "notes",
        "files": [
            {
                "hashes": {"sha512": "884a1ef0", "sha1": "1e6aec74"},
                "url": "https://cdn.modrinth.com/data/AANobbMI/sodium.jar",
                "filename": "sodium-fabric-0.9.3-beta.1+mc26.3.jar",
                "primary": true,
                "size": 1912496,
                "file_type": null
            },
            {
                "hashes": {"sha512": "aaaa", "sha1": "bbbb"},
                "url": "https://cdn.modrinth.com/data/AANobbMI/sources.jar",
                "filename": "sources.jar",
                "primary": false,
                "size": 10,
                "file_type": null
            }
        ]
    }])";

    const QJsonDocument document = QJsonDocument::fromJson(json);
    QVERIFY(document.isArray());
    const QVector<ModrinthVersion> versions = ModrinthApi::parseVersions(document.array());
    QCOMPARE(versions.size(), 1);

    const ModrinthVersion version = versions.first();
    QCOMPARE(version.id, QStringLiteral("g6ju16VJ"));
    QCOMPARE(version.projectId, QStringLiteral("AANobbMI"));
    QCOMPARE(version.versionNumber, QStringLiteral("mc26.3-0.9.3-beta.1-fabric"));
    QCOMPARE(version.gameVersions, QStringList({QStringLiteral("26.3")}));
    QCOMPARE(version.loaders, QStringList({QStringLiteral("fabric")}));
    QCOMPARE(version.files.size(), 2);
    QVERIFY(version.isValid());

    QVERIFY(version.primaryFile());
    QCOMPARE(version.primaryFile()->filename,
             QStringLiteral("sodium-fabric-0.9.3-beta.1+mc26.3.jar"));
    QCOMPARE(version.primaryFile()->sha1, QStringLiteral("1e6aec74"));
    QCOMPARE(version.primaryFile()->sha512, QStringLiteral("884a1ef0"));
    QCOMPARE(version.primaryFile()->size, Q_INT64_C(1912496));

    QCOMPARE(version.dependencies.size(), 2);
    QVERIFY(version.dependencies.at(0).isRequired());
    QCOMPARE(version.dependencies.at(0).versionId, QStringLiteral("dep1"));
    QVERIFY(!version.dependencies.at(1).isRequired());
}

void TestCore::modrinthUrlBuilding()
{
    const QUrl search = ModrinthApi::searchUrl(QStringLiteral("sodium"),
                                                QStringLiteral("26.3"),
                                                {QStringLiteral("fabric")}, 25, 0);
    QVERIFY(search.host().contains(QStringLiteral("modrinth.com")));
    const QString query = search.query(QUrl::FullyEncoded);
    QVERIFY(query.contains(QStringLiteral("query=sodium")));
    // The facets have to be a JSON array of arrays.
    QVERIFY(query.contains(QStringLiteral("facets=[[%22versions:26.3%22],[%22categories:fabric%22]]")));
    QVERIFY(query.contains(QStringLiteral("limit=25")));

    // A project type facet keeps mod searches free of modpacks and other
    // content types that share the loader category.
    const QUrl typedSearch = ModrinthApi::searchUrl(QStringLiteral("sodium"),
                                                     QStringLiteral("26.3"),
                                                     {QStringLiteral("fabric")}, 25, 0,
                                                     QStringLiteral("mod"));
    QVERIFY(typedSearch.query(QUrl::FullyEncoded).contains(
        QStringLiteral("facets=[[%22versions:26.3%22],[%22categories:fabric%22],"
                       "[%22project_type:mod%22]]")));

    const QUrl versions = ModrinthApi::versionsUrl(QStringLiteral("AANobbMI"),
                                                    QStringLiteral("26.3"),
                                                    {QStringLiteral("fabric")});
    const QString versionsQuery = versions.query(QUrl::FullyEncoded);
    // The game version filter must be a quoted JSON array, otherwise Modrinth
    // silently ignores it.
    QVERIFY(versionsQuery.contains(QStringLiteral("game_versions=[%2226.3%22]")));
    QVERIFY(versionsQuery.contains(QStringLiteral("loaders=[%22fabric%22]")));
}

void TestCore::loaderProfileParsing()
{
    const QByteArray json = R"({
        "id": "fabric-loader-0.20.1-26.3",
        "inheritsFrom": "26.3",
        "releaseTime": "2026-09-15T11:23:02+00:00",
        "time": "2026-09-15T11:29:26+00:00",
        "type": "fabric",
        "mainClass": "net.fabricmc.loader.impl.launch.knot.KnotClient",
        "arguments": {
            "jvm": ["-DFabricMcEmu= net.minecraft.client.main.Main "],
            "game": []
        },
        "libraries": [
            {"name": "net.fabricmc:fabric-loader:0.20.1",
             "url": "https://maven.fabricmc.net/",
             "sha1": "0123456789abcdef0123456789abcdef01234567"},
            {"name": "org.ow2.asm:asm:9.10.1",
             "url": "https://maven.fabricmc.net/"}
        ]
    })";

    QString error;
    const LoaderProfile profile = LoaderProfile::parse(json, &error);
    QVERIFY2(profile.isValid(), qPrintable(error));
    QCOMPARE(profile.id, QStringLiteral("fabric-loader-0.20.1-26.3"));
    QCOMPARE(profile.inheritsFrom, QStringLiteral("26.3"));
    QCOMPARE(profile.mainClass,
             QStringLiteral("net.fabricmc.loader.impl.launch.knot.KnotClient"));
    QCOMPARE(profile.libraries.size(), 2);
    QCOMPARE(profile.jvmArguments.size(), 1);

    const LoaderLibrary &loader = profile.libraries.at(0);
    QCOMPARE(loader.groupId, QStringLiteral("net.fabricmc"));
    QCOMPARE(loader.artifactId, QStringLiteral("fabric-loader"));
    QCOMPARE(loader.version, QStringLiteral("0.20.1"));
    QCOMPARE(loader.relativePath(),
             QStringLiteral("net/fabricmc/fabric-loader/0.20.1/fabric-loader-0.20.1.jar"));
    QCOMPARE(loader.downloadUrl(),
             QStringLiteral("https://maven.fabricmc.net/net/fabricmc/fabric-loader/0.20.1/"
                            "fabric-loader-0.20.1.jar"));
    QCOMPARE(loader.sha1, QStringLiteral("0123456789abcdef0123456789abcdef01234567"));
}

void TestCore::offlineSession()
{
    // The UUID the vanilla client derives from the player name.
    QCOMPARE(OfflineSession::uuidForName(QStringLiteral("Notch")),
             QStringLiteral("b50ad385-829d-3141-a216-7e7d7539ba7f"));
    QCOMPARE(OfflineSession::uuidForName(QStringLiteral("jeb_")),
             QStringLiteral("a762f560-4fce-3236-812a-b80efff0b62b"));

    QVERIFY(OfflineSession::isValidName(QStringLiteral("Player")));
    QVERIFY(!OfflineSession::isValidName(QString()));
    QVERIFY(!OfflineSession::isValidName(QStringLiteral("   ")));
    QVERIFY(!OfflineSession::isValidName(QStringLiteral("has space")));
    QVERIFY(!OfflineSession::isValidName(QString(17, QLatin1Char('a'))));

    const AuthResult result = OfflineSession::makeResult(QStringLiteral("VeyraPlayer"));
    QVERIFY(result.offline);
    QVERIFY(result.isValid());
    QVERIFY(!result.ownsMinecraft);
    QCOMPARE(result.playerName, QStringLiteral("VeyraPlayer"));
    QCOMPARE(result.playerUuid, QStringLiteral("0cfea050-f090-3e90-bd36-07096f7daf34"));
    QCOMPARE(result.minecraftAccessToken, QStringLiteral("0"));
}


namespace {

// Writes a minimal ZIP archive (stored entries, no compression).
void appendU16(QByteArray *target, quint16 value)
{
    target->append(char(value & 0xFF));
    target->append(char((value >> 8) & 0xFF));
}

void appendU32(QByteArray *target, quint32 value)
{
    target->append(char(value & 0xFF));
    target->append(char((value >> 8) & 0xFF));
    target->append(char((value >> 16) & 0xFF));
    target->append(char((value >> 24) & 0xFF));
}

bool writeTestZip(const QString &path, const QHash<QString, QByteArray> &entries)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;

    QByteArray central;
    quint32 offset = 0;
    for (auto it = entries.constBegin(); it != entries.constEnd(); ++it) {
        const QByteArray name = it.key().toUtf8();
        const QByteArray &data = it.value();

        QByteArray local;
        local.append(QByteArray::fromHex("504b0304"));
        appendU16(&local, 20);          // version needed
        appendU16(&local, 0);           // flags
        appendU16(&local, 0);           // method: stored
        appendU16(&local, 0);           // time
        appendU16(&local, 0);           // date
        appendU32(&local, static_cast<quint32>(
            crc32(0L, reinterpret_cast<const Bytef *>(data.constData()),
                  static_cast<uInt>(data.size()))));
        appendU32(&local, static_cast<quint32>(data.size()));
        appendU32(&local, static_cast<quint32>(data.size()));
        appendU16(&local, static_cast<quint16>(name.size()));
        appendU16(&local, 0);           // extra length
        local.append(name);
        local.append(data);
        file.write(local);

        central.append(QByteArray::fromHex("504b0102"));
        appendU16(&central, 20);        // version made by
        appendU16(&central, 20);        // version needed
        appendU16(&central, 0);         // flags
        appendU16(&central, 0);         // method
        appendU16(&central, 0);         // time
        appendU16(&central, 0);         // date
        appendU32(&central, static_cast<quint32>(
            crc32(0L, reinterpret_cast<const Bytef *>(data.constData()),
                  static_cast<uInt>(data.size()))));
        appendU32(&central, static_cast<quint32>(data.size()));
        appendU32(&central, static_cast<quint32>(data.size()));
        appendU16(&central, static_cast<quint16>(name.size()));
        appendU16(&central, 0);         // extra length
        appendU16(&central, 0);         // comment length
        appendU16(&central, 0);         // disk number
        appendU16(&central, 0);         // internal attributes
        appendU32(&central, 0);         // external attributes
        appendU32(&central, offset);    // local header offset
        central.append(name);

        offset += static_cast<quint32>(local.size());
    }

    QByteArray eocd;
    eocd.append(QByteArray::fromHex("504b0506"));
    appendU16(&eocd, 0);                          // disk number
    appendU16(&eocd, 0);                          // disk with the directory
    appendU16(&eocd, static_cast<quint16>(entries.size()));
    appendU16(&eocd, static_cast<quint16>(entries.size()));
    appendU32(&eocd, static_cast<quint32>(central.size()));
    appendU32(&eocd, offset);
    appendU16(&eocd, 0);                          // comment length

    file.write(central);
    file.write(eocd);
    file.close();
    return true;
}

} // namespace

void TestCore::zipReadEntry()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString archive = dir.filePath(QStringLiteral("test.zip"));

    QHash<QString, QByteArray> entries;
    entries.insert(QStringLiteral("modrinth.index.json"), QByteArrayLiteral("{\"a\":1}"));
    entries.insert(QStringLiteral("overrides/options.txt"), QByteArrayLiteral("fov:90\n"));
    QVERIFY(writeTestZip(archive, entries));

    QByteArray content;
    QString error;
    QVERIFY2(ZipExtractor::readEntry(archive, QStringLiteral("modrinth.index.json"), &content,
                                     &error),
             qPrintable(error));
    QCOMPARE(content, QByteArrayLiteral("{\"a\":1}"));

    QVERIFY(!ZipExtractor::readEntry(archive, QStringLiteral("missing.json"), &content, &error));
    QVERIFY(!error.isEmpty());

    QStringList names;
    QVERIFY(ZipExtractor::listEntries(archive, &names, &error));
    QCOMPARE(names.size(), 2);
    QVERIFY(names.contains(QStringLiteral("overrides/options.txt")));
}

void TestCore::zipExtractSubdirectory()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString archive = dir.filePath(QStringLiteral("test.zip"));
    const QString target = dir.filePath(QStringLiteral("out"));

    QHash<QString, QByteArray> entries;
    entries.insert(QStringLiteral("modrinth.index.json"), QByteArrayLiteral("{}"));
    entries.insert(QStringLiteral("overrides/options.txt"), QByteArrayLiteral("fov:90\n"));
    entries.insert(QStringLiteral("overrides/config/test.cfg"), QByteArrayLiteral("x\n"));
    entries.insert(QStringLiteral("client-overrides/options.txt"), QByteArrayLiteral("fov:70\n"));
    QVERIFY(writeTestZip(archive, entries));

    QString error;
    QVERIFY2(ZipExtractor::extractSubdirectory(archive, QStringLiteral("overrides/"), target,
                                               &error),
             qPrintable(error));
    QVERIFY(QFileInfo::exists(QDir(target).filePath(QStringLiteral("options.txt"))));
    QVERIFY(QFileInfo::exists(QDir(target).filePath(QStringLiteral("config/test.cfg"))));
    // The prefix must be stripped and other directories must be left alone.
    QVERIFY(!QFileInfo::exists(QDir(target).filePath(QStringLiteral("overrides/options.txt"))));
    QVERIFY(!QFileInfo::exists(QDir(target).filePath(QStringLiteral("client-overrides/options.txt"))));
    QVERIFY(!QFileInfo::exists(QDir(target).filePath(QStringLiteral("modrinth.index.json"))));
}

void TestCore::modpackIndexParsing()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString archive = dir.filePath(QStringLiteral("pack.mrpack"));

    const QByteArray index = R"({
        "formatVersion": 1,
        "game": "minecraft",
        "versionId": "1.0.0",
        "name": "Test Pack",
        "summary": "A test pack",
        "files": [
            {"path": "mods/sodium.jar",
             "hashes": {"sha1": "abc", "sha512": "def"},
             "env": {"client": "required", "server": "unsupported"},
             "downloads": ["https://cdn.modrinth.com/data/x/sodium.jar"],
             "fileSize": 42},
            {"path": "config/server.toml",
             "hashes": {"sha1": "111", "sha512": "222"},
             "env": {"client": "unsupported", "server": "required"},
             "downloads": ["https://cdn.modrinth.com/data/x/server.toml"],
             "fileSize": 7}
        ],
        "dependencies": {"minecraft": "26.3", "fabric-loader": "0.20.1"}
    })";

    QHash<QString, QByteArray> entries;
    entries.insert(QStringLiteral("modrinth.index.json"), index);
    entries.insert(QStringLiteral("overrides/options.txt"), QByteArrayLiteral("fov:90\n"));
    entries.insert(QStringLiteral("client-overrides/options.txt"), QByteArrayLiteral("fov:70\n"));
    QVERIFY(writeTestZip(archive, entries));

    ModpackInfo info;
    QString error;
    QVERIFY2(ModpackInstaller::inspect(archive, &info, &error), qPrintable(error));
    QCOMPARE(info.name, QStringLiteral("Test Pack"));
    QCOMPARE(info.minecraftVersion, QStringLiteral("26.3"));
    QCOMPARE(info.loaderType, QStringLiteral("fabric"));
    QCOMPARE(info.loaderVersion, QStringLiteral("0.20.1"));
    QCOMPARE(info.files.size(), 2);
    QVERIFY(info.hasOverrides);
    QVERIFY(info.hasClientOverrides);
    QCOMPARE(info.totalSize(), Q_INT64_C(49));

    // Standard mrpack dependency keys for Forge and NeoForge must trigger
    // their loader installation path instead of silently creating vanilla.
    const auto writeLoaderPack = [&](const QString &fileName, const QByteArray &dependency,
                                     const QString &expectedType, const QString &expectedVersion) {
        QByteArray variantIndex = index;
        variantIndex.replace("\"minecraft\": \"26.3\", \"fabric-loader\": \"0.20.1\"",
                             dependency);
        QHash<QString, QByteArray> loaderEntries;
        loaderEntries.insert(QStringLiteral("modrinth.index.json"), variantIndex);
        const QString path = dir.filePath(fileName);
        if (!writeTestZip(path, loaderEntries))
            return false;
        const bool ok = ModpackInstaller::inspect(path, &info, &error);
        if (!expectedType.isEmpty())
            return ok && info.loaderType == expectedType && info.loaderVersion == expectedVersion;
        return !ok && error.contains(QStringLiteral("unsupported loader"));
    };
    QVERIFY(writeLoaderPack(QStringLiteral("forge.mrpack"),
                            "\"minecraft\": \"1.20.1\", \"forge\": \"47.2.0\"",
                            QStringLiteral("forge"), QStringLiteral("1.20.1-47.2.0")));
    QVERIFY(writeLoaderPack(QStringLiteral("neoforge.mrpack"),
                            "\"minecraft\": \"1.21.1\", \"neoforge\": \"21.1.172\"",
                            QStringLiteral("neoforge"), QStringLiteral("21.1.172")));
    QVERIFY(writeLoaderPack(QStringLiteral("neoforge-legacy.mrpack"),
                            "\"minecraft\": \"1.20.1\", \"neoforge\": \"47.1.106\"",
                            QStringLiteral("neoforge"), QStringLiteral("47.1.106")));
    QVERIFY(writeLoaderPack(QStringLiteral("unsupported.mrpack"),
                            "\"minecraft\": \"1.20.1\", \"unknown-loader\": \"1.0\"",
                            QString(), QString()));
    QVERIFY2(ModpackInstaller::inspect(archive, &info, &error), qPrintable(error));

    // Server only files must not be installed on the client.
    QVERIFY(info.files.at(0).appliesToClient());
    QVERIFY(!info.files.at(1).appliesToClient());

    // The overrides end up in the game directory, the client overrides win.
    const QString gameDir = dir.filePath(QStringLiteral("game"));
    QVERIFY2(ModpackInstaller::applyOverrides(info, gameDir, &error), qPrintable(error));
    QFile options(QDir(gameDir).filePath(QStringLiteral("options.txt")));
    QVERIFY(options.open(QIODevice::ReadOnly));
    QCOMPARE(QString::fromUtf8(options.readAll()), QStringLiteral("fov:70\n"));

    // A file that is not a modpack must be rejected.
    const QString other = dir.filePath(QStringLiteral("other.zip"));
    QHash<QString, QByteArray> otherEntries;
    otherEntries.insert(QStringLiteral("readme.txt"), QByteArrayLiteral("hello"));
    QVERIFY(writeTestZip(other, otherEntries));
    QVERIFY(!ModpackInstaller::inspect(other, &info, &error));
    QVERIFY(!error.isEmpty());
}

void TestCore::settingsAutoMemory()
{
    // In the automatic mode the heap follows the currently available
    // memory: three quarters of it, clamped to 1024..8192 MB.
    QCOMPARE(Settings::autoMemoryMb(Q_INT64_C(32) * 1024 * 1024 * 1024), 8192);
    QCOMPARE(Settings::autoMemoryMb(Q_INT64_C(8) * 1024 * 1024 * 1024), 6144);
    QCOMPARE(Settings::autoMemoryMb(Q_INT64_C(4) * 1024 * 1024 * 1024), 3072);
    QCOMPARE(Settings::autoMemoryMb(Q_INT64_C(2) * 1024 * 1024 * 1024), 1536);
    QCOMPARE(Settings::autoMemoryMb(1536 * 1024 * 1024), 1152);
    QCOMPARE(Settings::autoMemoryMb(1024 * 1024 * 1024), 1024);
    // Without a size nothing sensible can be derived: the fixed default.
    QCOMPARE(Settings::autoMemoryMb(0), 4096);
    QCOMPARE(Settings::autoMemoryMb(-1), 4096);

    // A value the user set in the settings file wins over the derived one;
    // without one the derived value is in the legal range (the exact amount
    // follows the live availability and is not asserted).
    QTemporaryDir settingsDir;
    QVERIFY(settingsDir.isValid());
    qputenv("VEYRA_CONFIG_DIR", settingsDir.path().toUtf8());
    {
        Settings settings;
        const int automatic = settings.memoryMb();
        QVERIFY(automatic >= 1024 && automatic <= 8192);
        settings.setMemoryMb(2048);
        QCOMPARE(settings.memoryMb(), 2048);
    }

    // At launch the heap never exceeds what the machine could currently
    // hand out (with a reserve for the system and the JVM overhead), but
    // a smaller configured value is left alone and an unknown amount of
    // available memory changes nothing.
    QCOMPARE(Settings::clampMemoryToAvailable(8192,
               Q_INT64_C(32) * 1024 * 1024 * 1024), 8192);
    QCOMPARE(Settings::clampMemoryToAvailable(8192,
               Q_INT64_C(4) * 1024 * 1024 * 1024), 3072);
    QCOMPARE(Settings::clampMemoryToAvailable(2048,
               Q_INT64_C(4) * 1024 * 1024 * 1024), 2048);
    QCOMPARE(Settings::clampMemoryToAvailable(8192, 1536 * 1024 * 1024), 1024);
    QCOMPARE(Settings::clampMemoryToAvailable(8192, 0), 8192);
}

void TestCore::nativeClassifierArchParameter()
{
    // Old (pre-1.8) Windows metadata parameterizes the natives classifier
    // by architecture; the launcher resolves ${arch} against the running
    // host so that old versions get their native libraries on Windows.
    const QByteArray json = QByteArrayLiteral(R"({
        "id": "1.7.10",
        "type": "release",
        "mainClass": "Main",
        "libraries": [
            {"name": "tv.twitch:twitch-platform:5.16",
             "rules": [{"action": "allow", "os": {"name": "windows"}}],
             "natives": {"windows": "natives-windows-${arch}"},
             "downloads": {"classifiers": {
                 "natives-windows-32": {"url": "https://example/twitch32.jar"},
                 "natives-windows-64": {"url": "https://example/twitch64.jar"}
             }}}
        ]
    })");
    const QJsonDocument document = QJsonDocument::fromJson(json);
    QString error;
    const VersionMeta meta = VersionMeta::parseObject(document.object(), &error);
    QVERIFY2(meta.isValid(), qPrintable(error));
    QCOMPARE(meta.libraries.size(), 1);

    const Library &library = meta.libraries.first();
    // The test hosts are 64-bit; the 32-bit branch is the same substitution.
    QCOMPARE(library.nativeClassifierFor(QStringLiteral("windows")),
             QStringLiteral("natives-windows-64"));
    QCOMPARE(library.nativeDownloadFor(QStringLiteral("windows")).url,
             QStringLiteral("https://example/twitch64.jar"));
}

void TestCore::instanceContentManagement()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString gameDir = dir.filePath(QStringLiteral("instance"));
    QVERIFY(QDir().mkpath(gameDir + QStringLiteral("/resourcepacks")));
    QVERIFY(QDir().mkpath(gameDir + QStringLiteral("/saves/World One/datapacks")));
    QVERIFY(QDir().mkpath(gameDir + QStringLiteral("/saves/World One/datapacks/disabled")));

    // Packs: a zip with a pack.mcmeta and a plain folder.
    const QByteArray meta = QByteArrayLiteral("{\"pack\":{\"pack_format\":48,"
                                               "\"description\":\"A test pack\"}}");
    {
        QFile file(gameDir + QStringLiteral("/resourcepacks/fancy.zip"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("zip"); // a real zip is not needed for the list itself
    }
    {
        QFile file(gameDir + QStringLiteral("/resourcepacks/Unicode 包/pack.mcmeta"));
        QVERIFY(QDir().mkpath(gameDir + QStringLiteral("/resourcepacks/Unicode 包")));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(meta);
    }
    // A resourcePacks line with a non-ASCII entry, as the game writes it.
    {
        QFile file(gameDir + QStringLiteral("/options.txt"));
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Text));
        file.write("fov:0.9\n");
        file.write("resourcePacks:[\"vanilla\",\"file/\\u65b0\\u5efa.zip\"]\n");
        file.write("musicVolume:0.5\n");
    }

    const QVector<InstanceContent::ResourcePackInfo> packs =
        InstanceContent::resourcePacks(gameDir);
    QCOMPARE(packs.size(), 2);
    const auto packByName = [&packs](const QString &name) {
        return std::find_if(packs.cbegin(), packs.cend(),
                            [&name](const InstanceContent::ResourcePackInfo &info) {
                                return info.file == name;
                            });
    };
    QVERIFY(packByName(QStringLiteral("fancy.zip")) != packs.cend());
    QVERIFY(packByName(QStringLiteral("Unicode 包")) != packs.cend());

    // The escaped entry from the file enables nothing (the packs have other
    // names); enabling writes a correct line and preserves the neighbours.
    QVERIFY(InstanceContent::setResourcePackEnabled(gameDir, QStringLiteral("fancy.zip"), true));
    QVERIFY(InstanceContent::setResourcePackEnabled(gameDir, QStringLiteral("Unicode 包"), true));

    QFile options(gameDir + QStringLiteral("/options.txt"));
    QVERIFY(options.open(QIODevice::ReadOnly));
    const QStringList lines = QString::fromUtf8(options.readAll()).split(QLatin1Char('\n'));
    options.close();
    QVERIFY(lines.contains(QStringLiteral("fov:0.9")));
    QVERIFY(lines.contains(QStringLiteral("musicVolume:0.5")));
    const QString packLine = lines.at(std::distance(lines.cbegin(),
        std::find_if(lines.cbegin(), lines.cend(), [](const QString &line) {
            return line.startsWith(QStringLiteral("resourcePacks:"));
        })));
    QVERIFY(packLine.contains(QStringLiteral("\\u65b0\\u5efa"))); // still escaped for the game
    QVERIFY(packLine.contains(QStringLiteral("file/fancy.zip")));

    // The round trip reads back the same enabled state.
    const QVector<InstanceContent::ResourcePackInfo> reread =
        InstanceContent::resourcePacks(gameDir);
    const auto rereadByName = [&reread](const QString &name) {
        return std::find_if(reread.cbegin(), reread.cend(),
                            [&name](const InstanceContent::ResourcePackInfo &info) {
                                return info.file == name;
                            });
    };
    QVERIFY(rereadByName(QStringLiteral("fancy.zip"))->enabled);
    const auto unicodePack = rereadByName(QStringLiteral("Unicode 包"));
    QVERIFY(unicodePack->enabled);
    QCOMPARE(unicodePack->packFormat, 48);
    QCOMPARE(unicodePack->description, QStringLiteral("A test pack"));

    // Reordering moves within the list; a disabled pack cannot be moved.
    QVERIFY(InstanceContent::moveResourcePack(gameDir, QStringLiteral("fancy.zip"), 1));
    QVERIFY(InstanceContent::moveResourcePack(gameDir, QStringLiteral("fancy.zip"), -1));
    QVERIFY(!InstanceContent::moveResourcePack(gameDir, QStringLiteral("missing.zip"), 1));

    // Disabling takes the pack out of the list again.
    QVERIFY(InstanceContent::setResourcePackEnabled(gameDir, QStringLiteral("fancy.zip"), false));
    {
        QFile file(gameDir + QStringLiteral("/options.txt"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QString content = QString::fromUtf8(file.readAll());
        QVERIFY(content.contains(QStringLiteral("vanilla")));
        QVERIFY(!content.contains(QStringLiteral("file/fancy.zip")));
    }

    // A malformed resourcePacks line is not rewritten (and not destroyed).
    {
        QFile file(gameDir + QStringLiteral("/options.txt"));
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Text));
        file.write("resourcePacks:[broken\n");
    }
    QVERIFY(!InstanceContent::setResourcePackEnabled(gameDir, QStringLiteral("fancy.zip"), true));
    {
        QFile file(gameDir + QStringLiteral("/options.txt"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        QVERIFY(QString::fromUtf8(file.readAll())
                    .contains(QStringLiteral("resourcePacks:[broken")));
    }

    // Worlds and data packs.
    {
        QFile file(gameDir + QStringLiteral("/saves/World One/datapacks/kit.zip"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("zip");
    }
    {
        QFile file(gameDir + QStringLiteral("/saves/World One/datapacks/disabled/old.zip"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("zip");
    }
    QCOMPARE(InstanceContent::worlds(gameDir),
             QStringList{QStringLiteral("World One")});
    const QVector<InstanceContent::DatapackInfo> datapacks =
        InstanceContent::datapacks(gameDir, QStringLiteral("World One"));
    QCOMPARE(datapacks.size(), 2);
    QVERIFY(datapacks.at(0).file == QStringLiteral("kit.zip") && datapacks.at(0).enabled);
    QVERIFY(datapacks.at(1).file == QStringLiteral("disabled/old.zip")
            && !datapacks.at(1).enabled);

    // Import refuses to overwrite and copies into the folder.
    {
        QFile file(gameDir + QStringLiteral("/saves/x"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("zip");
    }
    QVERIFY(InstanceContent::importPack(gameDir, QStringLiteral("datapacks"),
                                        gameDir + QStringLiteral("/saves/x")));
    QVERIFY(!InstanceContent::importPack(gameDir, QStringLiteral("datapacks"),
                                         gameDir + QStringLiteral("/saves/x")));
    QVERIFY(QFileInfo::exists(gameDir + QStringLiteral("/datapacks/x")));

    // Removing a resource pack takes it out of the folder (and list).
    QVERIFY(InstanceContent::removePack(gameDir, QStringLiteral("resourcepacks"),
                                        QStringLiteral("Unicode 包")));
    QVERIFY(!QFileInfo::exists(gameDir + QStringLiteral("/resourcepacks/Unicode 包")));
}

void TestCore::mrpackExportRoundTrip()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString gameDir = dir.filePath(QStringLiteral("instance"));
    QVERIFY(QDir().mkpath(gameDir + QStringLiteral("/mods")));
    QVERIFY(QDir().mkpath(gameDir + QStringLiteral("/config/some-mod")));
    QVERIFY(QDir().mkpath(gameDir + QStringLiteral("/saves/world")));
    {
        QFile file(gameDir + QStringLiteral("/mods/sodium-fabric.jar"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("sodium bytes");
    }
    {
        QFile file(gameDir + QStringLiteral("/mods/unknown-local.jar"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("local bytes");
    }
    {
        QFile file(gameDir + QStringLiteral("/config/some-mod/deep.toml"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("key=\"value\"\n");
    }
    {
        QFile file(gameDir + QStringLiteral("/saves/world/level.dat"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("personal data");
    }

    // One mod resolves on Modrinth (it becomes a download reference), the
    // other travels below overrides/.
    QVector<MrpackExport::FileEntry> entries;
    MrpackExport::FileEntry sodium;
    sodium.path = QStringLiteral("mods/sodium-fabric.jar");
    sodium.url = QStringLiteral("https://cdn.modrinth.com/data/AANobbMI/versions/x/sodium.jar");
    sodium.sha1 = QStringLiteral("aa11");
    sodium.sha512 = QStringLiteral("bb22");
    sodium.size = 12;
    entries.append(sodium);

    const QByteArray index = MrpackExport::buildIndexJson(
        QStringLiteral("Test Pack"), QStringLiteral("1.2.3"), QStringLiteral("26.3"),
        QStringLiteral("fabric"), QStringLiteral("0.20.1"), entries);

    // The index itself is valid json with the documented shape.
    const QJsonObject indexObject = QJsonDocument::fromJson(index).object();
    QCOMPARE(indexObject.value(QStringLiteral("formatVersion")).toInt(), 1);
    QCOMPARE(indexObject.value(QStringLiteral("game")).toString(),
             QStringLiteral("minecraft"));
    const QJsonObject dependencies = indexObject.value(QStringLiteral("dependencies")).toObject();
    QCOMPARE(dependencies.value(QStringLiteral("minecraft")).toString(),
             QStringLiteral("26.3"));
    QCOMPARE(dependencies.value(QStringLiteral("fabric-loader")).toString(),
             QStringLiteral("0.20.1"));
    const QJsonArray files = indexObject.value(QStringLiteral("files")).toArray();
    QCOMPARE(files.size(), 1);
    QCOMPARE(files.at(0).toObject().value(QStringLiteral("downloads")).toArray().at(0).toString(),
             sodium.url);

    const QStringList overrides = MrpackExport::collectOverridePaths(
        gameDir, { QStringLiteral("mods/sodium-fabric.jar") });
    QVERIFY(overrides.contains(QStringLiteral("mods/unknown-local.jar")));
    QVERIFY(overrides.contains(QStringLiteral("config/some-mod/deep.toml")));
    QVERIFY(!overrides.contains(QStringLiteral("saves/world/level.dat")));
    QVERIFY(!overrides.contains(QStringLiteral("mods/sodium-fabric.jar")));

    const QString archive = dir.filePath(QStringLiteral("pack.mrpack"));
    QString error;
    QVERIFY2(MrpackExport::write(archive, index, gameDir, overrides, &error),
             qPrintable(error));

    // The Modrinth importer reads the pack back: the download reference
    // and the overrides both survive.
    ModpackInfo info;
    QVERIFY2(ModpackInstaller::inspect(archive, &info, &error), qPrintable(error));
    QCOMPARE(info.name, QStringLiteral("Test Pack"));
    QCOMPARE(info.minecraftVersion, QStringLiteral("26.3"));
    QCOMPARE(info.loaderType, QStringLiteral("fabric"));
    QCOMPARE(info.loaderVersion, QStringLiteral("0.20.1"));
    QCOMPARE(info.files.size(), 1);
    QCOMPARE(info.files.first().downloads.first(), sodium.url);
    QCOMPARE(info.files.first().sha1, QStringLiteral("aa11"));
    QCOMPARE(info.files.first().sha512, QStringLiteral("bb22"));
    QVERIFY(info.hasOverrides);
    // The override file is in the archive.
    QByteArray content;
    QVERIFY(ZipExtractor::readEntry(archive,
                                    QStringLiteral("overrides/config/some-mod/deep.toml"),
                                    &content, &error));
    QCOMPARE(content, QByteArrayLiteral("key=\"value\"\n"));
    QVERIFY(ZipExtractor::readEntry(archive,
                                    QStringLiteral("overrides/mods/unknown-local.jar"),
                                    &content, &error));
    QCOMPARE(content, QByteArrayLiteral("local bytes"));
    // Personal data never entered the pack.
    QVERIFY(!ZipExtractor::readEntry(archive, QStringLiteral("overrides/saves/world/level.dat"),
                                     &content, &error));
}

void TestCore::multipleAccounts()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    qputenv("VEYRA_CONFIG_DIR", dir.path().toUtf8());

    {
        AccountManager manager;
        QVERIFY(!manager.signedIn());
        QCOMPARE(manager.accountCount(), 0);

        manager.signInOffline(QStringLiteral("PlayerOne"));
        QVERIFY(manager.signedIn());
        QCOMPARE(manager.accountCount(), 1);
        QVERIFY(manager.offlineMode());
        QVERIFY(manager.canPlay());

        manager.signInOffline(QStringLiteral("PlayerTwo"));
        QCOMPARE(manager.accountCount(), 2);
        // The newest account is selected.
        QCOMPARE(manager.playerName(), QStringLiteral("PlayerTwo"));

        const QVariantList accounts = manager.accounts();
        QCOMPARE(accounts.size(), 2);
        QCOMPARE(accounts.at(0).toMap().value(QStringLiteral("name")).toString(),
                 QStringLiteral("PlayerOne"));
        QCOMPARE(accounts.at(1).toMap().value(QStringLiteral("name")).toString(),
                 QStringLiteral("PlayerTwo"));
        QCOMPARE(accounts.at(1).toMap().value(QStringLiteral("selected")).toBool(), true);

        manager.selectAccount(accounts.at(0).toMap().value(QStringLiteral("id")).toString());
        QCOMPARE(manager.playerName(), QStringLiteral("PlayerOne"));

        QVERIFY(manager.removeAccount(accounts.at(0).toMap().value(QStringLiteral("id")).toString()));
        QCOMPARE(manager.accountCount(), 1);
        QCOMPARE(manager.playerName(), QStringLiteral("PlayerTwo"));

        // Invalid names are refused.
        manager.signInOffline(QStringLiteral("bad name"));
        QCOMPARE(manager.accountCount(), 1);
    }

    // A Microsoft account joins the offline ones.
    {
        AccountManager manager;
        const QString path = QDir(dir.path()).filePath(QStringLiteral("accounts.json"));
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QJsonObject root = QJsonDocument::fromJson(file.readAll()).object();
        QJsonArray accounts = root.value(QStringLiteral("accounts")).toArray();
        accounts.append(QJsonObject{
            {QStringLiteral("id"), QStringLiteral("aaaaaaaa-bbbb-cccc-dddd-eeeeeeeeeeee")},
            {QStringLiteral("type"), QStringLiteral("microsoft")},
            {QStringLiteral("name"), QStringLiteral("MicrosoftUser")},
            {QStringLiteral("uuid"), QStringLiteral("aaaaaaaa-bbbb-cccc-dddd-eeeeeeeeeeee")},
            {QStringLiteral("refreshToken"), QStringLiteral("token")},
            {QStringLiteral("ownsMinecraft"), true},
        });
        root.insert(QStringLiteral("accounts"), accounts);
        file.close();

        QFile write(path);
        QVERIFY(write.open(QIODevice::WriteOnly | QIODevice::Truncate));
        write.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
        write.close();
    }

    // Offline and Microsoft accounts live side by side.
    {
        AccountManager manager;
        QCOMPARE(manager.accountCount(), 2);

        // Switch to the Microsoft account.
        QString microsoftId;
        for (const QVariant &value : manager.accounts()) {
            const QVariantMap map = value.toMap();
            if (map.value(QStringLiteral("type")).toString() == QLatin1String("Microsoft"))
                microsoftId = map.value(QStringLiteral("id")).toString();
        }
        QVERIFY(!microsoftId.isEmpty());

        manager.selectAccount(microsoftId);
        QCOMPARE(manager.playerName(), QStringLiteral("MicrosoftUser"));
        QCOMPARE(manager.accountType(), QStringLiteral("Microsoft"));
        QVERIFY(manager.ownsMinecraft());
        QVERIFY(!manager.offlineMode());
        QVERIFY(manager.canPlay());

        // The offline account is still there and can be selected again.
        QString offlineId;
        for (const QVariant &value : manager.accounts()) {
            const QVariantMap map = value.toMap();
            if (map.value(QStringLiteral("offline")).toBool())
                offlineId = map.value(QStringLiteral("id")).toString();
        }
        QVERIFY(!offlineId.isEmpty());
        manager.selectAccount(offlineId);
        QCOMPARE(manager.playerName(), QStringLiteral("PlayerTwo"));
        QVERIFY(manager.offlineMode());
        QCOMPARE(manager.accountType(), QStringLiteral("Offline"));
        // An offline session may start the game, but it owns no content.
        QVERIFY(manager.canPlay());
        QVERIFY(!manager.ownsMinecraft());
    }

    // Everything survives a restart, including the selection.
    {
        AccountManager manager;
        QCOMPARE(manager.accountCount(), 2);
        QCOMPARE(manager.playerName(), QStringLiteral("PlayerTwo"));
        QVERIFY(manager.offlineMode());
    }

    qunsetenv("VEYRA_CONFIG_DIR");
}

void TestCore::legacyAccountStore()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    qputenv("VEYRA_CONFIG_DIR", dir.path().toUtf8());

    // Version 1 of the store held a single account.
    const QString path = QDir(dir.path()).filePath(QStringLiteral("accounts.json"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    file.write(R"({
        "formatVersion": 1,
        "account": {
            "uuid": "11111111-2222-3333-4444-555555555555",
            "name": "LegacyUser",
            "refreshToken": "token",
            "minecraftAccessToken": "access",
            "ownsMinecraft": true
        }
    })");
    file.close();

    {
        AccountManager manager;
        QCOMPARE(manager.accountCount(), 1);
        QCOMPARE(manager.playerName(), QStringLiteral("LegacyUser"));
        QVERIFY(manager.ownsMinecraft());
        QVERIFY(manager.canPlay());
        QVERIFY(!manager.offlineMode());
    }

    // The store is rewritten in the new format.
    QFile rewritten(path);
    QVERIFY(rewritten.open(QIODevice::ReadOnly));
    const QJsonObject root = QJsonDocument::fromJson(rewritten.readAll()).object();
    QCOMPARE(root.value(QStringLiteral("formatVersion")).toInt(), 2);
    QCOMPARE(root.value(QStringLiteral("accounts")).toArray().size(), 1);
    QCOMPARE(root.value(QStringLiteral("selectedId")).toString(),
             QStringLiteral("11111111-2222-3333-4444-555555555555"));

    qunsetenv("VEYRA_CONFIG_DIR");
}


void TestCore::versionMetaMerge()
{
    // The parent is a normal Minecraft version.
    QJsonObject parentObject = makeVersion(QStringLiteral("26.3"));
    parentObject.insert(QStringLiteral("downloads"),
                        QJsonObject{{QStringLiteral("client"),
                                     download(QStringLiteral("26.3.jar"),
                                              QStringLiteral("https://meta.example/26.3.jar"),
                                              QStringLiteral("abc"), 500)}});
    const VersionMeta parent = VersionMeta::parseObject(parentObject, nullptr);
    QVERIFY(parent.isValid());

    // The child is the version of a mod loader.
    const QJsonObject forgeLibrary{
        {QStringLiteral("name"), QStringLiteral("net.minecraftforge:forge:26.3-66.0.0:universal")},
        {QStringLiteral("downloads"),
         QJsonObject{{QStringLiteral("artifact"),
                      download(QStringLiteral("net/minecraftforge/forge/26.3-66.0.13/forge-universal.jar"),
                               QStringLiteral("https://maven.example/forge.jar"),
                               QStringLiteral("def"), 100)}}},
    };
    const QJsonObject childObject{
        {QStringLiteral("id"), QStringLiteral("26.3-forge-66.0.0")},
        {QStringLiteral("inheritsFrom"), QStringLiteral("26.3")},
        {QStringLiteral("type"), QStringLiteral("release")},
        {QStringLiteral("mainClass"), QStringLiteral("net.minecraftforge.bootstrap.ForgeBootstrap")},
        {QStringLiteral("arguments"),
         QJsonObject{{QStringLiteral("game"),
                      QJsonArray{QStringLiteral("--launchTarget"), QStringLiteral("forge_client")}},
                      {QStringLiteral("jvm"),
                       QJsonArray{QStringLiteral("-XX:+UseCompactObjectHeaders")}}}},
        {QStringLiteral("libraries"), QJsonArray{forgeLibrary}},
    };
    const VersionMeta child = VersionMeta::parseObject(childObject, nullptr);
    QVERIFY(child.isValid());

    const VersionMeta merged = VersionMeta::merge(parent, child);
    QCOMPARE(merged.id, QStringLiteral("26.3-forge-66.0.0"));
    // The main class and the id come from the child.
    QCOMPARE(merged.mainClass, QStringLiteral("net.minecraftforge.bootstrap.ForgeBootstrap"));
    // The client, the assets and the Java version come from the parent.
    QCOMPARE(merged.clientVersionId, QStringLiteral("26.3"));
    QCOMPARE(merged.client.path, QStringLiteral("26.3.jar"));
    QCOMPARE(merged.assetIndex.id, QStringLiteral("5"));
    QCOMPARE(merged.javaMajorVersion, 17);
    // Both versions contribute their libraries and arguments.
    QCOMPARE(merged.libraries.size(), parent.libraries.size() + 1);
    QVERIFY(merged.gameArguments.contains(QStringLiteral("--username")));
    QVERIFY(merged.gameArguments.contains(QStringLiteral("--launchTarget")));
    QVERIFY(merged.jvmArguments.contains(QStringLiteral("-XX:+UseCompactObjectHeaders")));

    // The natives and the client jar belong to the inherited version.
    QCOMPARE(merged.nativesRootDir(QStringLiteral("/g/versions")),
             QStringLiteral("/g/versions/26.3/natives"));
    const QStringList classpath =
        merged.classpath(QStringLiteral("/g/libraries"), QStringLiteral("/g/versions"),
                         linuxPlatform());
    QVERIFY(classpath.contains(QStringLiteral("/g/versions/26.3/26.3.jar")));
    QVERIFY(classpath.contains(
        QStringLiteral("/g/libraries/net/minecraftforge/forge/26.3-66.0.13/forge-universal.jar")));
}

void TestCore::versionCatalogAprilFoolsFlag()
{
    // The manifest publishes the April fools versions as ordinary
    // snapshots; the catalog flags them so that the install dialog can
    // offer them as their own category.
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    qputenv("VEYRA_DATA_DIR", dir.path().toUtf8());

    const QByteArray json = QByteArrayLiteral(R"({
        "latest": {"release": "26.3", "snapshot": "26.4-snapshot-5"},
        "versions": [
            {"id": "26.3", "type": "release", "url": "https://example/26.3.json",
             "sha1": "a", "releaseTime": "2026-06-01T10:00:00+00:00"},
            {"id": "26.4-snapshot-5", "type": "snapshot", "url": "https://example/s.json",
             "sha1": "b", "releaseTime": "2026-09-01T10:00:00+00:00"},
            {"id": "24w14potato", "type": "snapshot", "url": "https://example/p.json",
             "sha1": "c", "releaseTime": "2024-04-01T10:00:00+00:00"},
            {"id": "26w14a", "type": "snapshot", "url": "https://example/h.json",
             "sha1": "e", "releaseTime": "2026-04-01T10:00:00+00:00"},
            {"id": "b1.7.3", "type": "old_beta", "url": "https://example/b.json",
             "sha1": "d", "releaseTime": "2011-07-08T10:00:00+00:00"}
        ]
    })");

    QVERIFY(QDir().mkpath(Paths::cacheDir()));
    QFile cache(QDir(Paths::cacheDir()).filePath(QStringLiteral("version_manifest_v2.json")));
    QVERIFY(cache.open(QIODevice::WriteOnly | QIODevice::Truncate));
    cache.write(json);
    cache.close();

    VersionCatalog catalog;
    catalog.loadCached();
    QVERIFY(catalog.hasData());

    const QVariantList versions = catalog.versions();
    QCOMPARE(versions.size(), 5);
    for (const QVariant &value : versions) {
        const QVariantMap item = value.toMap();
        const bool april = item.value(QStringLiteral("isAprilFools")).toBool();
        const QString id = item.value(QStringLiteral("id")).toString();
        QCOMPARE(april, id == QLatin1String("24w14potato")
                            || id == QLatin1String("26w14a"));
    }
}

void TestCore::loaderVersionDiscovery()
{
    // The maven metadata of a mod loader repository.
    const QByteArray xml = R"(<?xml version="1.0" encoding="UTF-8"?>
<metadata>
  <groupId>net.minecraftforge</groupId>
  <artifactId>forge</artifactId>
  <versioning>
    <versions>
      <version>26.3-66.0.11</version>
      <version>26.3-66.0.12</version>
      <version>26.3-66.0.13</version>
      <version>1.21.1-52.1.20</version>
    </versions>
  </versioning>
</metadata>)";

    const QVariantList versions = LoaderManager::parseMavenVersions(xml, QStringLiteral("forge"),
                                                                    QStringLiteral("26.3"));
    QCOMPARE(versions.size(), 3);
    // The newest version comes first.
    QCOMPARE(versions.first().toMap().value(QStringLiteral("version")).toString(),
             QStringLiteral("26.3-66.0.13"));
    QCOMPARE(versions.first().toMap().value(QStringLiteral("minecraftVersion")).toString(),
             QStringLiteral("26.3"));

    // The maven metadata does not guarantee an order; the versions are
    // sorted by themselves.
    const QByteArray shuffled = QByteArrayLiteral(
        "<metadata><versioning><versions>\n"
        "  <version>26.3-66.0.13</version>\n"
        "  <version>26.3-66.0.9</version>\n"
        "  <version>26.3-66.0.100</version>\n"
        "</versions></versioning></metadata>");
    const QVariantList sorted = LoaderManager::parseMavenVersions(
        shuffled, QStringLiteral("forge"), QStringLiteral("26.3"));
    QCOMPARE(sorted.size(), 3);
    QCOMPARE(sorted.at(0).toMap().value(QStringLiteral("version")).toString(),
             QStringLiteral("26.3-66.0.100"));
    QCOMPARE(sorted.at(1).toMap().value(QStringLiteral("version")).toString(),
             QStringLiteral("26.3-66.0.13"));
    QCOMPARE(sorted.at(2).toMap().value(QStringLiteral("version")).toString(),
             QStringLiteral("26.3-66.0.9"));

    // A different Minecraft version has its own list.
    const QVariantList older = LoaderManager::parseMavenVersions(xml, QStringLiteral("forge"),
                                                                  QStringLiteral("1.21.1"));
    QCOMPARE(older.size(), 1);
    QCOMPARE(older.first().toMap().value(QStringLiteral("version")).toString(),
             QStringLiteral("1.21.1-52.1.20"));

    // The NeoForge versions carry the Minecraft version in their name.
    QCOMPARE(LoaderManager::minecraftVersionOfNeoForge(QStringLiteral("21.1.172")),
             QStringLiteral("1.21.1"));
    QCOMPARE(LoaderManager::minecraftVersionOfNeoForge(QStringLiteral("20.2.86")),
             QStringLiteral("1.20.2"));
    // The zero minor is not part of the Minecraft version: NeoForge 20.0.x
    // belongs to Minecraft "1.20", not "1.20.0".
    QCOMPARE(LoaderManager::minecraftVersionOfNeoForge(QStringLiteral("20.0.20")),
             QStringLiteral("1.20"));
    // The newer NeoForge versions contain the whole Minecraft version.
    QCOMPARE(LoaderManager::minecraftVersionOfNeoForge(QStringLiteral("26.3.0.95")),
             QStringLiteral("26.3"));
    QCOMPARE(LoaderManager::minecraftVersionOfNeoForge(QStringLiteral("26.1.2.122")),
             QStringLiteral("26.1"));
    // The qualifiers are not part of the version.
    QCOMPARE(LoaderManager::minecraftVersionOfNeoForge(QStringLiteral("26.1.0.0-alpha.1+snapshot-1")),
             QStringLiteral("26.1"));
    QCOMPARE(LoaderManager::minecraftVersionOfNeoForge(QStringLiteral("21.1.263+build.5")),
             QStringLiteral("1.21.1"));
    // The first NeoForge versions (1.20.1) use the legacy 47.x numbering,
    // both alone and prefixed as they appear in the legacy Maven metadata.
    QCOMPARE(LoaderManager::minecraftVersionOfNeoForge(QStringLiteral("47.1.106")),
             QStringLiteral("1.20.1"));
    QCOMPARE(LoaderManager::minecraftVersionOfNeoForge(QStringLiteral("1.20.1-47.1.106")),
             QStringLiteral("1.20.1"));
    QVERIFY(LoaderManager::minecraftVersionOfNeoForge(QStringLiteral("nonsense")).isEmpty());

    // The NeoForge versions are filtered by the Minecraft version as well.
    const QByteArray neoXml = QByteArrayLiteral(
        "<metadata><versioning><versions>\n"
        "  <version>21.1.264</version>\n"
        "  <version>26.2.0.93</version>\n"
        "  <version>26.3.0.94</version>\n"
        "  <version>26.3.0.95</version>\n"
        "</versions></versioning></metadata>");
    const QVariantList neoVersions = LoaderManager::parseMavenVersions(
        neoXml, QStringLiteral("neoforge"), QStringLiteral("26.3"));
    QCOMPARE(neoVersions.size(), 2);
    QCOMPARE(neoVersions.first().toMap().value(QStringLiteral("version")).toString(),
             QStringLiteral("26.3.0.95"));
    QCOMPARE(neoVersions.first().toMap().value(QStringLiteral("minecraftVersion")).toString(),
             QStringLiteral("26.3"));

    // The installer URLs of the official repositories.
    QCOMPARE(LoaderManager::installerUrl(QStringLiteral("forge"), QStringLiteral("26.3-66.0.13")),
             QStringLiteral("https://maven.minecraftforge.net/net/minecraftforge/forge/"
                            "26.3-66.0.13/forge-26.3-66.0.13-installer.jar"));
    QCOMPARE(LoaderManager::installerUrl(QStringLiteral("neoforge"), QStringLiteral("21.1.172")),
             QStringLiteral("https://maven.neoforged.net/releases/net/neoforged/neoforge/"
                            "21.1.172/neoforge-21.1.172-installer.jar"));
    // NeoForge for 1.20.1 still lives under the legacy net.neoforged:forge
    // artifact with a "1.20.1-47.x" Maven version.
    QCOMPARE(LoaderManager::installerUrl(QStringLiteral("neoforge"), QStringLiteral("47.1.106")),
             QStringLiteral("https://maven.neoforged.net/releases/net/neoforged/forge/"
                            "1.20.1-47.1.106/forge-1.20.1-47.1.106-installer.jar"));
    QCOMPARE(LoaderManager::installerUrl(QStringLiteral("neoforge"),
                                         QStringLiteral("1.20.1-47.1.106")),
             QStringLiteral("https://maven.neoforged.net/releases/net/neoforged/forge/"
                            "1.20.1-47.1.106/forge-1.20.1-47.1.106-installer.jar"));
    QVERIFY(LoaderManager::installerUrl(QStringLiteral("fabric"), QStringLiteral("1.0")).isEmpty());

    // The legacy NeoForge maven metadata uses the "1.20.1-47.x" names. They
    // are listed as the short 47.x version the modpack format and installer
    // helper expect.
    const QByteArray legacyNeoXml = QByteArrayLiteral(
        "<metadata><versioning><versions>\n"
        "  <version>1.20.1-47.1.105</version>\n"
        "  <version>1.20.1-47.1.106</version>\n"
        "  <version>21.1.264</version>\n"
        "</versions></versioning></metadata>");
    const QVariantList legacyNeo = LoaderManager::parseMavenVersions(
        legacyNeoXml, QStringLiteral("neoforge"), QStringLiteral("1.20.1"));
    QCOMPARE(legacyNeo.size(), 2);
    QCOMPARE(legacyNeo.at(0).toMap().value(QStringLiteral("version")).toString(),
             QStringLiteral("47.1.106"));
    QCOMPARE(legacyNeo.at(0).toMap().value(QStringLiteral("minecraftVersion")).toString(),
             QStringLiteral("1.20.1"));
    QCOMPARE(legacyNeo.at(1).toMap().value(QStringLiteral("version")).toString(),
             QStringLiteral("47.1.105"));
}

void TestCore::mirrorMapping()
{
    const QString bmcl = QStringLiteral("https://bmclapi2.bangbang93.com");
    const QString mcim = QStringLiteral("https://mod.mcimirror.top");

    // Mojang services: version manifest, version metadata, assets and
    // libraries are served by BMCLAPI.
    QCOMPARE(Mirrors::mirrorUrls(QStringLiteral(
                 "https://piston-meta.mojang.com/mc/game/version_manifest_v2.json")),
             QStringList{bmcl + QStringLiteral("/mc/game/version_manifest_v2.json")});
    QCOMPARE(Mirrors::mirrorUrls(QStringLiteral(
                 "https://piston-data.mojang.com/v1/objects/cafe/client.jar")),
             QStringList{bmcl + QStringLiteral("/v1/objects/cafe/client.jar")});
    QCOMPARE(Mirrors::mirrorUrls(QStringLiteral(
                 "https://resources.download.minecraft.net/ab/abcdef")),
             QStringList{bmcl + QStringLiteral("/assets/ab/abcdef")});
    QCOMPARE(Mirrors::mirrorUrls(QStringLiteral("https://libraries.minecraft.net/ca/x.jar")),
             QStringList{bmcl + QStringLiteral("/maven/ca/x.jar")});

    // Loader maven repositories and metadata.
    QCOMPARE(Mirrors::mirrorUrls(QStringLiteral(
                 "https://maven.fabricmc.net/net/fabricmc/fabric-loader/0.16.0/x.jar")),
             QStringList{bmcl + QStringLiteral("/maven/net/fabricmc/fabric-loader/0.16.0/x.jar")});
    QCOMPARE(Mirrors::mirrorUrls(QStringLiteral(
                 "https://meta.fabricmc.net/v2/versions/loader/1.21.1")),
             QStringList{bmcl + QStringLiteral("/fabric-meta/v2/versions/loader/1.21.1")});
    QCOMPARE(Mirrors::mirrorUrls(QStringLiteral(
                 "https://maven.minecraftforge.net/net/minecraftforge/forge/1.20.1-47.2.32/"
                 "forge-1.20.1-47.2.32-installer.jar")),
             QStringList{bmcl + QStringLiteral("/maven/net/minecraftforge/forge/1.20.1-47.2.32/"
                                               "forge-1.20.1-47.2.32-installer.jar")});
    QCOMPARE(Mirrors::mirrorUrls(QStringLiteral("https://maven.minecraftforge.net")),
             QStringList{bmcl + QStringLiteral("/maven")});

    // NeoForge maven: BMCLAPI first, then the official ForgeCDN host, both
    // without the /releases segment for BMCLAPI.
    const QString neoInstaller = QStringLiteral(
        "https://maven.neoforged.net/releases/net/neoforged/neoforge/21.1.264/"
        "neoforge-21.1.264-installer.jar");
    QCOMPARE(Mirrors::mirrorUrls(neoInstaller),
             (QStringList{bmcl + QStringLiteral("/maven/net/neoforged/neoforge/21.1.264/"
                                                "neoforge-21.1.264-installer.jar"),
                          QStringLiteral("https://neoforged.forgecdn.net/releases/net/neoforged/"
                                         "neoforge/21.1.264/neoforge-21.1.264-installer.jar")}));
    const QString legacyNeo = QStringLiteral(
        "https://maven.neoforged.net/releases/net/neoforged/forge/1.20.1-47.1.106/"
        "forge-1.20.1-47.1.106-installer.jar");
    const QStringList legacyMirrors = Mirrors::allUrls(legacyNeo);
    QCOMPARE(legacyMirrors.size(), 3);
    QCOMPARE(legacyMirrors.first(), legacyNeo);
    QCOMPARE(legacyMirrors.at(1),
             bmcl + QStringLiteral("/maven/net/neoforged/forge/1.20.1-47.1.106/"
                                   "forge-1.20.1-47.1.106-installer.jar"));
    QVERIFY(legacyMirrors.at(2).startsWith(QStringLiteral("https://neoforged.forgecdn.net/")));

    // Modrinth API and CDN through MCIM.
    QCOMPARE(Mirrors::mirrorUrls(QStringLiteral(
                 "https://api.modrinth.com/v2/project/sodium")),
             QStringList{mcim + QStringLiteral("/modrinth/v2/project/sodium")});
    QCOMPARE(Mirrors::mirrorUrls(QStringLiteral(
                 "https://cdn.modrinth.com/data/AANobbMI/versions/abc/file.jar")),
             QStringList{mcim + QStringLiteral("/data/AANobbMI/versions/abc/file.jar")});

    // CurseForge API and edge CDN through MCIM; mediafilez is explicitly not
    // mirrored by MCIM.
    QCOMPARE(Mirrors::mirrorUrls(QStringLiteral(
                 "https://api.curseforge.com/v1/mods/238222")),
             QStringList{mcim + QStringLiteral("/curseforge/v1/mods/238222")});
    QCOMPARE(Mirrors::mirrorUrls(QStringLiteral(
                 "https://edge.forgecdn.net/files/1234/567/mod.jar")),
             QStringList{mcim + QStringLiteral("/files/1234/567/mod.jar")});
    QVERIFY(Mirrors::mirrorUrls(QStringLiteral(
                "https://mediafilez.forgecdn.net/files/1234/567/image.png")).isEmpty());

    // Services without a mirror and URLs already pointing at a mirror are
    // left alone. The primary URL is always first in allUrls().
    QVERIFY(Mirrors::mirrorUrls(QStringLiteral(
                "https://meta.quiltmc.org/v3/versions/loader/1.21.1")).isEmpty());
    QVERIFY(Mirrors::mirrorUrls(QStringLiteral(
                "https://api.github.com/repos/x/y/releases")).isEmpty());
    QVERIFY(Mirrors::mirrorUrls(bmcl + QStringLiteral("/maven/ca/x.jar")).isEmpty());
    QVERIFY(Mirrors::mirrorUrls(mcim + QStringLiteral("/data/x/y/z.jar")).isEmpty());
    const QStringList untouched = Mirrors::allUrls(QStringLiteral("https://example.com/file"));
    QCOMPARE(untouched, QStringList{QStringLiteral("https://example.com/file")});

    // The Modrinth search URL is mirrored as a whole, including its query.
    const QUrl search = ModrinthApi::searchUrl(QStringLiteral("sodium"),
                                               QStringLiteral("1.21.1"),
                                               {QStringLiteral("fabric")}, 20, 0);
    const QStringList searchUrls = Mirrors::allUrls(search.toString());
    QCOMPARE(searchUrls.size(), 2);
    QVERIFY(searchUrls.at(0).startsWith(QStringLiteral("https://api.modrinth.com/v2/search?")));
    QVERIFY(searchUrls.at(1).startsWith(
        mcim + QStringLiteral("/modrinth/v2/search?")));
}

void TestCore::installerLibraryRequests()
{
    const QByteArray profile = R"json({
        "libraries": [
            {
                "name": "net.neoforged:fancymodloader:4.0.45",
                "downloads": {"artifact": {
                    "path": "net/neoforged/fancymodloader/4.0.45/fancymodloader-4.0.45.jar",
                    "url": "https://maven.neoforged.net/releases/net/neoforged/fancymodloader/4.0.45/fancymodloader-4.0.45.jar",
                    "sha1": "aaaa",
                    "size": 123
                }}
            },
            {
                "name": "commons-io:commons-io:2.15.1",
                "url": "https://repo.maven.apache.org/maven2/",
                "downloads": {"artifact": {
                    "path": "commons-io/commons-io/2.15.1/commons-io-2.15.1.jar",
                    "sha1": "bbbb"
                }}
            },
            {"name": "no:artifact:1.0"}
        ]
    })json";

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QVector<DownloadRequest> requests =
        LoaderManager::installerLibraryRequests(profile, dir.path());
    QCOMPARE(requests.size(), 2);
    QCOMPARE(requests.at(0).url,
             QStringLiteral("https://maven.neoforged.net/releases/net/neoforged/fancymodloader/"
                            "4.0.45/fancymodloader-4.0.45.jar"));
    QCOMPARE(requests.at(0).destination,
             dir.path() + QStringLiteral("/libraries/net/neoforged/fancymodloader/"
                                         "4.0.45/fancymodloader-4.0.45.jar"));
    QCOMPARE(requests.at(0).sha1, QStringLiteral("aaaa"));
    QCOMPARE(requests.at(0).size, 123);
    QCOMPARE(requests.at(1).url,
             QStringLiteral("https://repo.maven.apache.org/maven2/commons-io/commons-io/"
                            "2.15.1/commons-io-2.15.1.jar"));
    QCOMPARE(requests.at(1).sha1, QStringLiteral("bbbb"));
    QCOMPARE(requests.at(1).size, -1);
    // Both libraries have mirror fallbacks available.
    QCOMPARE(Mirrors::mirrorUrls(requests.at(0).url).size(), 2);
    QCOMPARE(Mirrors::mirrorUrls(requests.at(1).url).size(), 1);

    // Paths escaping the libraries directory are rejected.
    const QByteArray traversal = R"json({
        "libraries": [{
            "name": "x:y:1",
            "downloads": {"artifact": {
                "path": "../../outside.jar",
                "url": "https://example.com/outside.jar"
            }}
        }]
    })json";
    QString error;
    QVERIFY(LoaderManager::installerLibraryRequests(traversal, dir.path(), &error).isEmpty());
    QVERIFY(!error.isEmpty());

    // A broken profile is reported instead of silently installing nothing.
    QVERIFY(LoaderManager::installerLibraryRequests(QByteArrayLiteral("not json"),
                                                    dir.path(), &error).isEmpty());
    QVERIFY(!error.isEmpty());
}

void TestCore::zipWriterRoundTrip()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString source = dir.filePath(QStringLiteral("source"));
    QVERIFY(QDir().mkpath(source + QStringLiteral("/mods")));
    {
        QFile file(source + QStringLiteral("/mods/example.jar"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        // Compressible content.
        file.write(QByteArray(8192, 'a'));
    }
    {
        QFile file(source + QStringLiteral("/options.txt"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("fov:90\n");
    }

    const QString archive = dir.filePath(QStringLiteral("out.zip"));
    QString error;
    QVERIFY2(ZipWriter::writeDirectory(archive, source, &error), qPrintable(error));
    QVERIFY(QFileInfo(archive).size() > 0);

    const QString target = dir.filePath(QStringLiteral("target"));
    QVERIFY2(ZipExtractor::extract(archive, target, &error), qPrintable(error));
    QVERIFY(QFileInfo::exists(QDir(target).filePath(QStringLiteral("mods/example.jar"))));
    QCOMPARE(QFileInfo(QDir(target).filePath(QStringLiteral("mods/example.jar"))).size(),
             Q_INT64_C(8192));

    QFile options(QDir(target).filePath(QStringLiteral("options.txt")));
    QVERIFY(options.open(QIODevice::ReadOnly));
    QCOMPARE(QString::fromUtf8(options.readAll()), QStringLiteral("fov:90\n"));
}

void TestCore::chineseTranslation()
{
    // The compiled translation of the launcher (built by the linguist tools).
    QTranslator translator;
    const QStringList candidates{
        QStringLiteral("veyra_zh_CN.qm"),
        QStringLiteral("../veyra_zh_CN.qm"),
        QStringLiteral(VEYRA_BUILD_DIR "/veyra_zh_CN.qm"),
        QStringLiteral("translations/veyra_zh_CN.qm"),
    };
    bool loaded = false;
    for (const QString &candidate : candidates) {
        if (QFileInfo::exists(candidate) && translator.load(candidate)) {
            loaded = true;
            break;
        }
    }
    if (!loaded) {
        QSKIP("The compiled Chinese translation was not found.");
    }

    // A UI string and a core string are both translated.
    QCOMPARE(translator.translate("MainWindow", "Overview"), QStringLiteral("概览"));
    QCOMPARE(translator.translate("AppController", "Minecraft is running."),
             QStringLiteral("Minecraft 正在运行。"));
    QCOMPARE(translator.translate("AccountManager", "Signed out."), QStringLiteral("已退出登录。"));
    // Placeholders are kept.
    QCOMPARE(translator.translate("AppController", "Minecraft %1"),
             QStringLiteral("Minecraft %1"));
}

void TestCore::sharedGameData()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    qputenv("VEYRA_DATA_DIR", dir.path().toUtf8());

    // The instance holds the data of the game only.
    const QString gameDir = Paths::gameDirForName(QStringLiteral("Test Instance"));
    QVERIFY(QDir().mkpath(gameDir + QStringLiteral("/mods")));

    // The shared game data lives in the data directory.
    {
        const QString path = QDir(Paths::assetsDir()).filePath(QStringLiteral("objects/abc"));
        QVERIFY(QDir().mkpath(QFileInfo(path).absolutePath()));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("payload");
    }
    {
        const QString path = QDir(Paths::librariesDir())
                                 .filePath(QStringLiteral("example/example-1.0.jar"));
        QVERIFY(QDir().mkpath(QFileInfo(path).absolutePath()));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("jar");
    }
    {
        const QString path = QDir(Paths::versionsDir()).filePath(QStringLiteral("26.3/26.3.jar"));
        QVERIFY(QDir().mkpath(QFileInfo(path).absolutePath()));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("jar");
    }

    QString error;
    QVERIFY2(Paths::ensureGameDirs(&error), qPrintable(error));

    // The shared game data lives in the data directory.
    QVERIFY(QFileInfo::exists(QDir(Paths::assetsDir()).filePath(QStringLiteral("objects/abc"))));
    QVERIFY(QFileInfo::exists(
        QDir(Paths::librariesDir()).filePath(QStringLiteral("example/example-1.0.jar"))));
    QVERIFY(QFileInfo::exists(
        QDir(Paths::versionsDir()).filePath(QStringLiteral("26.3/26.3.jar"))));

    // The instance directory holds the data of the game only, it does not
    // contain the shared game data and it has no links.
    QVERIFY(QFileInfo(QDir(gameDir).filePath(QStringLiteral("mods"))).isDir());
    for (const QString &name : {QStringLiteral("assets"), QStringLiteral("libraries"),
                                QStringLiteral("versions")}) {
        QVERIFY(!QFileInfo::exists(QDir(gameDir).filePath(name)));
    }

    // An instance lives in the versions folder and is named after the
    // instance.
    const QString instanceGameDir = Paths::gameDirForName(QStringLiteral("Test Instance"));
    QCOMPARE(QDir::cleanPath(instanceGameDir),
             QDir::cleanPath(QDir(Paths::versionsDir()).filePath(QStringLiteral("Test Instance"))));

    qunsetenv("VEYRA_DATA_DIR");
}

void TestCore::yggdrasilHelpers()
{
    // The address of the API is completed the way authlib-injector does it.
    QCOMPARE(YggdrasilAuth::normalizeServerUrl(QStringLiteral("littleskin.cn")),
             QStringLiteral("https://littleskin.cn/api/yggdrasil"));
    QCOMPARE(YggdrasilAuth::normalizeServerUrl(QStringLiteral("https://littleskin.cn/")),
             QStringLiteral("https://littleskin.cn/api/yggdrasil"));
    QCOMPARE(YggdrasilAuth::normalizeServerUrl(
                 QStringLiteral("https://example.com/api/yggdrasil")),
             QStringLiteral("https://example.com/api/yggdrasil"));
    QCOMPARE(YggdrasilAuth::normalizeServerUrl(QStringLiteral("  ")), QString());

    // The textures are passed to the game as --userProperties.
    YggdrasilSession session;
    session.textures = QStringLiteral("dGV4dHVyZXM=");
    QCOMPARE(session.userProperties(),
             QStringLiteral("{\"textures\":\"dGV4dHVyZXM=\"}"));
    session.textures.clear();
    QCOMPARE(session.userProperties(), QStringLiteral("{}"));

    // The claims of an ID token are read without checking the signature.
    const QString payload = QString::fromUtf8(
        QJsonDocument(QJsonObject{
            {QStringLiteral("sub"), QStringLiteral("42")},
            {QStringLiteral("selectedProfile"),
             QJsonObject{{QStringLiteral("id"), QStringLiteral("uuid-1")},
                         {QStringLiteral("name"), QStringLiteral("Player")}}},
        }).toJson(QJsonDocument::Compact));
    const QString token = QStringLiteral("header.") + QString::fromLatin1(
                                              payload.toUtf8().toBase64(QByteArray::Base64UrlEncoding
                                                                               | QByteArray::OmitTrailingEquals))
                          + QStringLiteral(".signature");
    const QJsonObject claims = YggdrasilAuth::decodeIdToken(token);
    QCOMPARE(claims.value(QStringLiteral("selectedProfile")).toObject()
                 .value(QStringLiteral("name")).toString(),
             QStringLiteral("Player"));
    QVERIFY(YggdrasilAuth::decodeIdToken(QStringLiteral("garbage")).isEmpty());
}

void TestCore::accountNamesAndSwitching()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    qputenv("VEYRA_CONFIG_DIR", dir.path().toUtf8());

    {
        AccountManager manager;
        // The same offline name twice is the same account.
        manager.signInOffline(QStringLiteral("Steve"));
        QCOMPARE(manager.accountCount(), 1);
        manager.signInOffline(QStringLiteral("Steve"));
        QCOMPARE(manager.accountCount(), 1);
        QCOMPARE(manager.playerName(), QStringLiteral("Steve"));
        QVERIFY(manager.status().contains(QStringLiteral("Steve")));

        // A Microsoft account with the same name is a different account.
        const QString path = QDir(dir.path()).filePath(QStringLiteral("accounts.json"));
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QJsonObject root = QJsonDocument::fromJson(file.readAll()).object();
        QJsonArray accounts = root.value(QStringLiteral("accounts")).toArray();
        accounts.append(QJsonObject{
            {QStringLiteral("id"), QStringLiteral("11111111-2222-3333-4444-555555555555")},
            {QStringLiteral("type"), QStringLiteral("microsoft")},
            {QStringLiteral("name"), QStringLiteral("Steve")},
            {QStringLiteral("uuid"), QStringLiteral("11111111-2222-3333-4444-555555555555")},
            {QStringLiteral("refreshToken"), QStringLiteral("token")},
            {QStringLiteral("ownsMinecraft"), true},
        });
        root.insert(QStringLiteral("accounts"), accounts);
        file.close();
        QFile write(path);
        QVERIFY(write.open(QIODevice::WriteOnly | QIODevice::Truncate));
        write.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
        write.close();
    }

    {
        AccountManager manager;
        QCOMPARE(manager.accountCount(), 2);
        // The list tells the two accounts apart.
        const QVariantList list = manager.accounts();
        QCOMPARE(list.size(), 2);
        QString firstId;
        for (const QVariant &value : list) {
            const QVariantMap map = value.toMap();
            QVERIFY(!map.value(QStringLiteral("uuidShort")).toString().isEmpty());
            if (map.value(QStringLiteral("name")).toString() == QStringLiteral("Steve")
                && map.value(QStringLiteral("type")).toString() == QStringLiteral("Microsoft"))
                firstId = map.value(QStringLiteral("id")).toString();
        }
        QVERIFY(!firstId.isEmpty());

        // Switching updates the status text.
        manager.selectAccount(firstId);
        QCOMPARE(manager.playerName(), QStringLiteral("Steve"));
        QCOMPARE(manager.accountType(), QStringLiteral("Microsoft"));
        QVERIFY(!manager.offlineMode());
        QVERIFY(manager.status().contains(QStringLiteral("Steve")));

        // Back to the offline account: the status has to change as well.
        QString offlineId;
        for (const QVariant &value : manager.accounts()) {
            const QVariantMap map = value.toMap();
            if (map.value(QStringLiteral("offline")).toBool())
                offlineId = map.value(QStringLiteral("id")).toString();
        }
        QVERIFY(!offlineId.isEmpty());
        manager.selectAccount(offlineId);
        QVERIFY(manager.offlineMode());
        QCOMPARE(manager.accountType(), QStringLiteral("Offline"));
        QVERIFY(manager.status().contains(QStringLiteral("Steve")));
        // The status of an offline account mentions the offline mode.
        QVERIFY(manager.status().contains(QStringLiteral("offline"), Qt::CaseInsensitive));
    }

    qunsetenv("VEYRA_CONFIG_DIR");
}

void TestCore::thirdPartyAccountCanPlay()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    qputenv("VEYRA_CONFIG_DIR", dir.path().toUtf8());

    const QString path = QDir(dir.path()).filePath(QStringLiteral("accounts.json"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    file.write(QJsonDocument(QJsonObject{
        {QStringLiteral("formatVersion"), 2},
        {QStringLiteral("selectedId"),
         QStringLiteral("yggdrasil:https://example.org/api/yggdrasil#uuid-1")},
        {QStringLiteral("accounts"), QJsonArray{QJsonObject{
            {QStringLiteral("id"),
             QStringLiteral("yggdrasil:https://example.org/api/yggdrasil#uuid-1")},
            {QStringLiteral("type"), QStringLiteral("yggdrasil")},
            {QStringLiteral("name"), QStringLiteral("Player")},
            {QStringLiteral("uuid"), QStringLiteral("uuid-1")},
            {QStringLiteral("serverUrl"), QStringLiteral("https://example.org/api/yggdrasil")},
            {QStringLiteral("minecraftAccessToken"), QStringLiteral("token")},
            {QStringLiteral("textures"), QStringLiteral("dGV4dHVyZXM=")},
            // A third party account never owns the Java Edition.
            {QStringLiteral("ownsMinecraft"), false},
        }}},
    }).toJson(QJsonDocument::Indented));
    file.close();

    AccountManager manager;
    QCOMPARE(manager.accountCount(), 1);
    QCOMPARE(manager.playerName(), QStringLiteral("Player"));
    QCOMPARE(manager.accountType(), QStringLiteral("Yggdrasil"));
    // It has a valid session, so the game may be started with it.
    QVERIFY(manager.canPlay());
    QVERIFY(!manager.ownsMinecraft());

    const AuthResult result = manager.storedResult();
    QVERIFY(result.isValid());
    QVERIFY(result.thirdParty);
    QCOMPARE(result.playerName, QStringLiteral("Player"));
    QCOMPARE(result.serverUrl, QStringLiteral("https://example.org/api/yggdrasil"));
    QCOMPARE(result.userProperties, QStringLiteral("{\"textures\":\"dGV4dHVyZXM=\"}"));

    qunsetenv("VEYRA_CONFIG_DIR");
}

void TestCore::thirdPartyLaunchFailureIsReported()
{
    // A failing session renewal must abort the launch instead of hanging.
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    qputenv("VEYRA_CONFIG_DIR", dir.path().toUtf8());

    AccountManager manager;
    QSignalSpy failed(&manager, &AccountManager::launchPreparationFailed);
    QSignalSpy ready(&manager, &AccountManager::credentialsReady);

    // A third party account without a server cannot be renewed.
    const QString path = QDir(dir.path()).filePath(QStringLiteral("accounts.json"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    file.write(QJsonDocument(QJsonObject{
        {QStringLiteral("formatVersion"), 2},
        {QStringLiteral("selectedId"), QStringLiteral("yggdrasil:bad#uuid-1")},
        {QStringLiteral("accounts"), QJsonArray{QJsonObject{
            {QStringLiteral("id"), QStringLiteral("yggdrasil:bad#uuid-1")},
            {QStringLiteral("type"), QStringLiteral("yggdrasil")},
            {QStringLiteral("name"), QStringLiteral("Player")},
            {QStringLiteral("uuid"), QStringLiteral("uuid-1")},
            {QStringLiteral("serverUrl"), QStringLiteral("not a url")},
            {QStringLiteral("minecraftAccessToken"), QStringLiteral("token")},
        }}},
    }).toJson(QJsonDocument::Indented));
    file.close();

    {
        AccountManager other;
        QSignalSpy otherFailed(&other, &AccountManager::launchPreparationFailed);
        QSignalSpy otherReady(&other, &AccountManager::credentialsReady);
        other.prepareLaunch(QString(), QString());
        // The renewal fails, so the launch has to be aborted.
        QTRY_VERIFY_WITH_TIMEOUT(otherFailed.count() > 0 || otherReady.count() > 0, 20000);
        QVERIFY(otherFailed.count() > 0);
        QVERIFY(otherReady.isEmpty());
    }

    qunsetenv("VEYRA_CONFIG_DIR");
}

void TestCore::yggdrasilTokenExpiry()
{
    // The expiry is read out of the JSON web token of the server.
    const qint64 expiry = 1893456000; // 2030-01-01
    QJsonObject claims{
        {QStringLiteral("sub"), QStringLiteral("42")},
        {QStringLiteral("exp"), static_cast<double>(expiry)},
    };
    const QString payload = QString::fromUtf8(
        QJsonDocument(claims).toJson(QJsonDocument::Compact));
    const QString token = QStringLiteral("header.")
        + QString::fromLatin1(payload.toUtf8().toBase64(QByteArray::Base64UrlEncoding
                                                      | QByteArray::OmitTrailingEquals))
        + QStringLiteral(".signature");

    QCOMPARE(YggdrasilSession::expiryOf(token),
             QDateTime::fromSecsSinceEpoch(expiry));

    // A token without an expiry cannot be checked.
    QVERIFY(!YggdrasilSession::expiryOf(QStringLiteral("garbage")).isValid());
    QVERIFY(!YggdrasilSession::expiryOf(QString()).isValid());
}

void TestCore::log4jParsing()
{
    const QByteArray xml = R"(<?xml version="1.0" encoding="UTF-8"?>
<log4j:event logger="net.minecraft.client.main.Main" timestamp="1792557995308" level="INFO" thread="Render thread">
  <log4j:message>Setting user: VeyraPlayer</log4j:message>
</log4j:event>
<log4j:event logger="net.minecraftforge.fml.loading.FMLLoader" timestamp="1792557995400" level="WARN" thread="main">
  <log4j:message>Mod file missing</log4j:message>
</log4j:event>
<log4j:event logger="minecraft" timestamp="1792557995500" level="ERROR" thread="Render thread">
  <log4j:message>Something went wrong</log4j:message>
  <log4j:throwable><![CDATA[java.lang.RuntimeException: boom
	at net.minecraft.client.Minecraft.run(Minecraft.java:1)]]></log4j:throwable>
</log4j:event>
)";

    const QStringList lines = GameLog::lines(xml);
    QCOMPARE(lines.size(), 4);
    QVERIFY(lines.at(0).contains(QStringLiteral("[Render thread/INFO]")));
    QVERIFY(lines.at(0).contains(QStringLiteral("Setting user: VeyraPlayer")));
    QVERIFY(lines.at(0).contains(QStringLiteral("(net.minecraft.client.main.Main)")));
    QVERIFY(lines.at(1).contains(QStringLiteral("/WARN]")));
    QVERIFY(lines.at(1).contains(QStringLiteral("Mod file missing")));
    QVERIFY(lines.at(2).contains(QStringLiteral("/ERROR]")));
    QVERIFY(lines.at(3).contains(QStringLiteral("java.lang.RuntimeException: boom")));

    // The time is the local time of the timestamp.
    const QString expected = QDateTime::fromMSecsSinceEpoch(1792557995308)
                                 .toString(QStringLiteral("HH:mm:ss"));
    QVERIFY(lines.at(0).startsWith(QStringLiteral("[") + expected + QStringLiteral("]")));

    // A file that is not a log4j log stays as it is.
    const QByteArray plain = "plain text log\nsecond line\n";
    QCOMPARE(GameLog::formatLog4j(plain), QString::fromUtf8(plain));
    QVERIFY(GameLog::lines(plain).isEmpty());
    QVERIFY(GameLog::lines(QByteArray()).isEmpty());
}

void TestCore::gameLogStreamParsing()
{
    // The game output arrives in arbitrary chunks; the parser hands out the
    // readable lines of complete log4j events and passes ordinary text
    // through. An event split across two chunks stays buffered until its
    // rest arrives.
    const QByteArray event1 =
        "  <log4j:event logger=\"modlauncher\" timestamp=\"1792557995308\" level=\"INFO\" "
        "thread=\"main\">\n    <log4j:message>ModLauncher running</log4j:message>\n"
        "  </log4j:event>\n";
    const QByteArray event2 =
        "<log4j:event logger=\"loader\" timestamp=\"1792557995400\" level=\"ERROR\" "
        "thread=\"main\">\n    <log4j:message>Resolution failed</log4j:message>\n"
        "  </log4j:event>\n";

    GameLog::LogStreamParser parser;
    // The first chunk holds a plain line and half of the first event.
    QStringList received = parser.feed("Crash incoming\n" + event1.left(event1.size() / 2));
    QCOMPARE(received, QStringList{QStringLiteral("Crash incoming")});
    // The rest of the event plus a plain line and the beginning of a second
    // event that ends in the next chunk.
    received = parser.feed(event1.mid(event1.size() / 2) + "plain tail\n"
                           + event2.left(event2.size() / 2));
    QCOMPARE(received.size(), 2);
    QVERIFY(received.at(0).contains(QStringLiteral("ModLauncher running")));
    QCOMPARE(received.at(1), QStringLiteral("plain tail"));
    // Nothing yet: the second event is incomplete.
    received = parser.feed(event2.mid(event2.size() / 2));
    QCOMPARE(received.size(), 1);
    QVERIFY(received.at(0).contains(QStringLiteral("Resolution failed")));
    // The buffered remainder is empty; closing nothing changes anything.
    QVERIFY(parser.feed(QByteArray()).isEmpty());
}

// The stdout XML of NeoForge capitalizes the tag names; it parses like the
// lowercase variant of the file appender.
void TestCore::gameLogStreamParsingUppercase()
{
    const QByteArray event =
        "<log4j:Event logger=\"cpw.mods.modlauncher.Launcher\" timestamp=\"1792762192555\" "
        "level=\"INFO\" thread=\"main\">\n"
        "    <log4j:Message><![CDATA[ModLauncher running: args forgeclient]]>"
        "</log4j:Message>\n"
        "  </log4j:Event>\n";
    const QByteArray warning =
        "WARN StatusConsoleListener Advanced terminal features are not available\n";

    GameLog::LogStreamParser parser;
    QStringList received = parser.feed(event + warning);
    QCOMPARE(received.size(), 2);
    QVERIFY(received.at(0).contains(QStringLiteral("INFO")));
    QVERIFY(received.at(0).contains(QStringLiteral("ModLauncher running: args forgeclient")));
    QVERIFY(!received.at(0).contains(QStringLiteral("<log4j:")));
    QCOMPARE(received.at(1), QStringLiteral(
        "WARN StatusConsoleListener Advanced terminal features are not available"));

    // A raw file with the uppercase events turns into the same readable lines.
    const QStringList parsed = GameLog::lines(QByteArray(
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n" + event));
    QCOMPARE(parsed.size(), 1);
    QVERIFY(parsed.at(0).contains(QStringLiteral("ModLauncher running")));
}

void TestCore::modIndexHandling()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    qputenv("VEYRA_DATA_DIR", dir.path().toUtf8());

    const QString instanceId = QStringLiteral("mod-test-0001");
    const QString gameDir = Paths::gameDirForName(QStringLiteral("Mod Test"));
    QVERIFY(QDir().mkpath(gameDir + QStringLiteral("/mods")));

    // A mod is installed.
    const QString first = gameDir + QStringLiteral("/mods/example-1.0.jar");
    {
        QFile file(first);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("one");
    }
    ModManager::upsertIndexEntry(instanceId, gameDir, ModManager::modToMap(
        QStringLiteral("example-1.0.jar"), QStringLiteral("Example"), QStringLiteral("P1"),
        QStringLiteral("V1"), QStringLiteral("1.0"), QStringLiteral("aaa"), 3, 100));

    QVariantList mods = ModManager::installedMods(instanceId, gameDir);
    QCOMPARE(mods.size(), 1);
    QCOMPARE(mods.first().toMap().value(QStringLiteral("versionNumber")).toString(),
             QStringLiteral("1.0"));

    // A newer version of the same project replaces the old one, including its
    // file, so that the game does not load two versions.
    const QString second = gameDir + QStringLiteral("/mods/example-2.0.jar");
    {
        QFile file(second);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("two");
    }
    ModManager::upsertIndexEntry(instanceId, gameDir, ModManager::modToMap(
        QStringLiteral("example-2.0.jar"), QStringLiteral("Example"), QStringLiteral("P1"),
        QStringLiteral("V2"), QStringLiteral("2.0"), QStringLiteral("bbb"), 3, 200));

    mods = ModManager::installedMods(instanceId, gameDir);
    QCOMPARE(mods.size(), 1);
    QCOMPARE(mods.first().toMap().value(QStringLiteral("versionNumber")).toString(),
             QStringLiteral("2.0"));
    QVERIFY2(!QFileInfo::exists(first), "the file of the old version was not removed");
    QVERIFY(QFileInfo::exists(second));

    // A mod that was removed by hand is not listed any more.
    QVERIFY(QFile::remove(second));
    QCOMPARE(ModManager::installedMods(instanceId, gameDir).size(), 0);

    qunsetenv("VEYRA_DATA_DIR");
}

void TestCore::modManagerDiscoversAndImportsLocalMods()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    qputenv("VEYRA_DATA_DIR", dir.path().toUtf8());

    const QString instanceId = QStringLiteral("mod-local-import-test");
    const QString gameDir = dir.filePath(QStringLiteral("game"));
    const QString modsDir = QDir(gameDir).filePath(QStringLiteral("mods"));
    QVERIFY(QDir().mkpath(modsDir));

    QFile unmanaged(QDir(modsDir).filePath(QStringLiteral("unmanaged.jar")));
    QVERIFY(unmanaged.open(QIODevice::WriteOnly));
    QCOMPARE(unmanaged.write("jar"), qint64(3));
    unmanaged.close();
    QFile disabled(QDir(modsDir).filePath(QStringLiteral("disabled.jar.disabled")));
    QVERIFY(disabled.open(QIODevice::WriteOnly));
    QCOMPARE(disabled.write("jar"), qint64(3));
    disabled.close();
    QFile ignored(QDir(modsDir).filePath(QStringLiteral("readme.txt")));
    QVERIFY(ignored.open(QIODevice::WriteOnly));
    ignored.close();

    QVariantList mods = ModManager::installedMods(instanceId, gameDir);
    QCOMPARE(mods.size(), 2);
    bool foundDisabled = false;
    for (const QVariant &value : mods) {
        const QVariantMap mod = value.toMap();
        if (mod.value(QStringLiteral("fileName")).toString()
            == QStringLiteral("disabled.jar")) {
            QVERIFY(!mod.value(QStringLiteral("enabled")).toBool());
            foundDisabled = true;
        }
    }
    QVERIFY(foundDisabled);

    const QString sourcePath = dir.filePath(QStringLiteral("imported.jar"));
    QFile source(sourcePath);
    QVERIFY(source.open(QIODevice::WriteOnly));
    QCOMPARE(source.write("import"), qint64(6));
    source.close();

    QString error;
    QVERIFY2(ModManager::importLocalFile(instanceId, gameDir, sourcePath, &error),
             qPrintable(error));
    QVERIFY(QFileInfo::exists(QDir(modsDir).filePath(QStringLiteral("imported.jar"))));
    QCOMPARE(ModManager::installedMods(instanceId, gameDir).size(), 3);

    QVERIFY(!ModManager::importLocalFile(instanceId, gameDir, sourcePath, &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(!ModManager::importLocalFile(
        instanceId, gameDir, QDir(modsDir).filePath(QStringLiteral("readme.txt")), &error));
    QVERIFY(!error.isEmpty());
    QCOMPARE(ModManager::installedMods(instanceId, gameDir).size(), 3);
    QCOMPARE(ModManager::setAllModsEnabled(instanceId, gameDir, false), 2);
    for (const QVariant &value : ModManager::installedMods(instanceId, gameDir))
        QVERIFY(!value.toMap().value(QStringLiteral("enabled")).toBool());

    qunsetenv("VEYRA_DATA_DIR");
}

void TestCore::byteFormatting()
{
    QCOMPARE(Format::bytes(0), QStringLiteral("0.0 KB"));
    QCOMPARE(Format::bytes(512), QStringLiteral("0.5 KB"));
    QCOMPARE(Format::bytes(2048), QStringLiteral("2.0 KB"));
    QCOMPARE(Format::bytes(5 * 1024 * 1024), QStringLiteral("5.0 MB"));
    QCOMPARE(Format::bytes(3LL * 1024 * 1024 * 1024), QStringLiteral("3.0 GB"));
    // A negative size is not known.
    QVERIFY(Format::bytes(-1).isEmpty());

    // The files and the bytes of a download.
    const QString text = Format::download(3, 12, 2048, 1024 * 1024);
    QVERIFY(text.contains(QStringLiteral("3 / 12")));
    QVERIFY(text.contains(QStringLiteral("2.0 KB")));
    QVERIFY(text.contains(QStringLiteral("1.0 MB")));

    // Without a total only the files are shown.
    QCOMPARE(Format::download(2, 5, 0, 0), QStringLiteral("2 / 5"));
}

// The markdown of a Modrinth project page: headings, links and tables. The
// rich text of the text views cannot draw tables, so both conversions turn
// them into readable rows instead.
void TestCore::markdownConversions()
{
    const QString markdown = QStringLiteral(
        "# Top\n"
        "See [the wiki](https://example.com/w).\n"
        "| Mod | Version | Loader |\n"
        "|-----|---------|--------|\n"
        "| Create | 1.2.3 | forge |\n"
        "| Create | 1.2.4 | fabric |");

    const QString html = Format::markdownToHtml(markdown);
    // Headings and links stay intact.
    QVERIFY(html.contains(QStringLiteral("Top")));
    QVERIFY(html.contains(QStringLiteral("href=\"https://example.com/w\"")));
    QVERIFY(html.contains(QStringLiteral("the wiki")));
    // The table is gone, its cells are readable rows with a bold header.
    QVERIFY(!html.contains(QStringLiteral("<table")));
    QVERIFY(html.contains(QStringLiteral("Version")));
    QVERIFY(html.contains(QStringLiteral("Create")) && html.contains("1.2.3")
            && html.contains("forge") && html.contains("fabric"));
    // The content stays within the body without a document wrapper.
    QVERIFY(!html.contains(QStringLiteral("<body")));
    QVERIFY(QRegularExpression("^[^<>]*").match(html.left(1)).hasMatch());

    const QString plain = Format::markdownToPlainText(markdown);
    QVERIFY(plain.contains(QStringLiteral("the wiki")));
    QVERIFY(!plain.contains(QStringLiteral("(")));
    QVERIFY(!plain.contains(QStringLiteral(">")));
    QVERIFY(!plain.contains(QStringLiteral("[[")));
    QVERIFY(plain.contains(QStringLiteral("1.2.3")) && plain.contains("forge"));

    // Empty input stays empty.
    QVERIFY(Format::markdownToHtml(QString()).isEmpty());
    QVERIFY(Format::markdownToPlainText(QString()).isEmpty());

    // A raw HTML table of the project pages becomes readable rows like the
    // markdown tables; the literal tags never show up as text.
    const QString htmlTable = QStringLiteral(
        "<table><tr><th>Mod</th><th>Version</th></tr>"
        "<tr><td>Create</td><td>1.2.3</td></tr></table>");
    const QString tableHtml = Format::markdownToHtml(htmlTable);
    QVERIFY(!tableHtml.contains(QStringLiteral("<table")));
    QVERIFY(!tableHtml.contains(QStringLiteral("<td")));
    QVERIFY(tableHtml.contains(QStringLiteral("<b>Mod</b>")));
    QVERIFY(tableHtml.contains(QStringLiteral("Create · 1.2.3")));

    // Raw HTML of the project pages: whitelisted tags pass, unknown parts
    // become text and embedded frames disappear without swallowing content.
    const QString raw = QStringLiteral(
        "<p>&nbsp;</p>\n"
        "<iframe src=\"https://www.youtube.com/embed/x\" width=\"638\"></iframe>\n"
        "<p>Runs on <a href=\"https://example.com\">Forge</a>.<br>Or <b>not</b>.\n"
        "<blockquote>A quote with a <a href=\"https://e.invalid\">link</a></blockquote>");
    const QString rawHtml = Format::markdownToHtml(raw);
    QVERIFY(!rawHtml.contains(QStringLiteral("iframe"), Qt::CaseInsensitive));
    QVERIFY(!rawHtml.contains(QStringLiteral("youtube")));
    QVERIFY(rawHtml.contains(QStringLiteral("href=\"https://example.com\"")));
    QVERIFY(rawHtml.contains(QStringLiteral("<b>not</b>")));
    QVERIFY(rawHtml.contains(QStringLiteral("<br>")));
    // The escaped text of stray markdown is visible as text, not raw markup.
    QVERIFY(!rawHtml.contains(QStringLiteral("&amp;nbsp;")));
}

#include "tst_core.moc"


void TestCore::downloadQueueCancelItemAndResume()
{
    TestHttpServer server;
    QVERIFY(server.listen());
    server.mode = TestHttpServer::Mode::Normal;
    server.body = QByteArrayLiteral("queued-payload");
    const QString sha1 = QString::fromLatin1(
        QCryptographicHash::hash(server.body, QCryptographicHash::Sha1).toHex());

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QVector<DownloadRequest> requests;
    for (int i = 0; i < 3; ++i) {
        DownloadRequest request;
        request.url = server.url(QStringLiteral("/item%1.bin").arg(i)).toString();
        request.destination = dir.filePath(QStringLiteral("item%1.bin").arg(i));
        request.sha1 = sha1;
        request.size = server.body.size();
        requests.append(request);
    }

    DownloadManager manager;
    manager.setConcurrency(1);
    manager.enqueue(requests);
    // The middle task is canceled before any transfer starts; the other two
    // keep running and finish normally.
    manager.cancelItem(1);

    QSignalSpy finished(&manager, &DownloadManager::finished);
    QSignalSpy failed(&manager, &DownloadManager::failed);
    manager.start();
    QVERIFY2(finished.wait(10000), "The remaining downloads did not finish.");
    QVERIFY(failed.isEmpty());
    QCOMPARE(manager.completedCount(), 2);
    QCOMPARE(manager.canceledCount(), 1);
    QVERIFY(!QFileInfo::exists(dir.filePath(QStringLiteral("item1.bin"))));
    QVERIFY(QFileInfo::exists(dir.filePath(QStringLiteral("item0.bin"))));
    QVERIFY(QFileInfo::exists(dir.filePath(QStringLiteral("item2.bin"))));

    // A stale partial file is replaced when the server answers with 200
    // instead of the requested range (the .veyra-part file never survives as
    // the final destination).
    const QString resumed = dir.filePath(QStringLiteral("resumed.bin"));
    {
        QFile part(resumed + QStringLiteral(".veyra-part"));
        QVERIFY(part.open(QIODevice::WriteOnly));
        part.write(QByteArrayLiteral("old-partial"));
    }
    DownloadRequest request;
    request.url = server.url(QStringLiteral("/resumed.bin")).toString();
    request.destination = resumed;
    request.sha1 = sha1;
    request.size = server.body.size();
    DownloadManager resumeManager;
    resumeManager.setConcurrency(1);
    resumeManager.enqueue({ request });
    QSignalSpy resumeFinished(&resumeManager, &DownloadManager::finished);
    resumeManager.start();
    QVERIFY2(resumeFinished.wait(10000), "The resumed download did not finish.");
    QFile result(resumed);
    QVERIFY(result.open(QIODevice::ReadOnly));
    QCOMPARE(result.readAll(), server.body);
    QVERIFY(!QFileInfo::exists(resumed + QStringLiteral(".veyra-part")));

    // Mirror fallback: the first attempt hits the primary and fails, the
    // retry uses the explicit mirror.
    TestHttpServer mirrorServer;
    QVERIFY(mirrorServer.listen());
    mirrorServer.mode = TestHttpServer::Mode::FailFirst;
    mirrorServer.body = QByteArrayLiteral("mirror-body");
    const QString mirrorSha1 = QString::fromLatin1(
        QCryptographicHash::hash(mirrorServer.body, QCryptographicHash::Sha1).toHex());
    DownloadRequest mirrored;
    mirrored.url = mirrorServer.url(QStringLiteral("/primary.bin")).toString();
    mirrored.mirrors = { mirrorServer.url(QStringLiteral("/mirror.bin")).toString() };
    mirrored.destination = dir.filePath(QStringLiteral("mirror.bin"));
    mirrored.sha1 = mirrorSha1;
    mirrored.size = mirrorServer.body.size();
    DownloadManager mirrorManager;
    mirrorManager.setMaxAttempts(3);
    mirrorManager.setConcurrency(1);
    mirrorManager.enqueue({ mirrored });
    QSignalSpy mirrorFinished(&mirrorManager, &DownloadManager::finished);
    mirrorManager.start();
    QVERIFY2(mirrorFinished.wait(10000), "The mirrored download did not finish.");
    QCOMPARE(mirrorServer.requestCount, 2);
    QVERIFY(QFileInfo::exists(dir.filePath(QStringLiteral("mirror.bin"))));
}

void TestCore::crashReportHelpers()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString gameDir = dir.path();
    QVERIFY(QDir().mkpath(gameDir + QStringLiteral("/logs")));
    QVERIFY(QDir().mkpath(gameDir + QStringLiteral("/crash-reports")));
    {
        QFile log(gameDir + QStringLiteral("/logs/latest.log"));
        QVERIFY(log.open(QIODevice::WriteOnly));
        log.write("[12:00:00] [main/INFO]: Starting Minecraft\n");
    }
    {
        QFile crash(gameDir + QStringLiteral("/crash-reports/crash-2026-12-18_12.00.00-client.txt"));
        QVERIFY(crash.open(QIODevice::WriteOnly));
        crash.write("Minecraft Version: 1.21.4\n"
                    "Description: Unexpected error\n"
                    "java.lang.NullPointerException: test\n"
                    "Caused by: java.lang.IllegalStateException: broken mod\n");
    }

    const QStringList logs = CrashReports::logFiles(gameDir);
    QVERIFY(logs.size() >= 1);
    QVERIFY(logs.first().endsWith(QStringLiteral("latest.log")));

    const QStringList crashes = CrashReports::recentCrashReports(gameDir, 10);
    QVERIFY(crashes.size() >= 1);
    QVERIFY(crashes.first().contains(QStringLiteral("crash-")));
    QVERIFY(CrashReports::displayName(crashes.first()).startsWith(QStringLiteral("crash-reports/")));
    QVERIFY(CrashReports::isCrashLine(QStringLiteral("Caused by: java.lang.Error")));
    QVERIFY(CrashReports::isCrashLine(QStringLiteral("\tat com.example.Foo.bar(Foo.java:1)")));
    QVERIFY(!CrashReports::isCrashLine(QStringLiteral("Starting Minecraft")));

    const QString text = CrashReports::readText(crashes.first());
    const QStringList highlights = CrashReports::crashHighlights(text);
    QVERIFY(highlights.join(QLatin1Char('\n')).contains(QStringLiteral("Caused by:")));
    QVERIFY(highlights.join(QLatin1Char('\n')).contains(QStringLiteral("Unexpected error")));
    QVERIFY(CrashReports::readText(gameDir + QStringLiteral("/missing.txt")).isEmpty());
}

void TestCore::worldAndShaderManagement()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    qputenv("VEYRA_DATA_DIR", dir.filePath(QStringLiteral("data")).toUtf8());
    const QString gameDir = dir.filePath(QStringLiteral("instance"));
    QVERIFY(QDir().mkpath(gameDir + QStringLiteral("/saves/Old World/region")));
    {
        QFile level(gameDir + QStringLiteral("/saves/Old World/level.dat"));
        QVERIFY(level.open(QIODevice::WriteOnly));
        level.write("level");
    }
    {
        QFile region(gameDir + QStringLiteral("/saves/Old World/region/r.0.0.mca"));
        QVERIFY(region.open(QIODevice::WriteOnly));
        region.write("region");
    }

    QCOMPARE(InstanceContent::worlds(gameDir), QStringList{QStringLiteral("Old World")});
    QVERIFY(InstanceContent::renameWorld(gameDir, QStringLiteral("Old World"),
                                         QStringLiteral("New World")));
    QCOMPARE(InstanceContent::worlds(gameDir), QStringList{QStringLiteral("New World")});
    QVERIFY(!InstanceContent::renameWorld(gameDir, QStringLiteral("New World"),
                                          QStringLiteral("../escape")));

    // Data packs: enable state is represented by the disabled/ folder.
    const QString dpDir = gameDir + QStringLiteral("/saves/New World/datapacks");
    QVERIFY(QDir().mkpath(dpDir));
    {
        QFile pack(dpDir + QStringLiteral("/pack.zip"));
        QVERIFY(pack.open(QIODevice::WriteOnly));
        pack.write("data");
    }
    QCOMPARE(InstanceContent::datapacks(gameDir, QStringLiteral("New World")).size(), 1);
    QVERIFY(InstanceContent::setDatapackEnabled(gameDir, QStringLiteral("New World"),
                                                QStringLiteral("pack.zip"), false));
    const auto disabled = InstanceContent::datapacks(gameDir, QStringLiteral("New World"));
    QCOMPARE(disabled.size(), 1);
    QVERIFY(!disabled.first().enabled);
    QVERIFY(disabled.first().file.startsWith(QStringLiteral("disabled/")));
    QVERIFY(InstanceContent::setDatapackEnabled(gameDir, QStringLiteral("New World"),
                                                disabled.first().file, true));
    QVERIFY(InstanceContent::datapacks(gameDir, QStringLiteral("New World")).first().enabled);

    // Backup, delete and restore the world.
    const QString backup = dir.filePath(QStringLiteral("world.zip"));
    QString error;
    QVERIFY2(InstanceContent::backupWorld(gameDir, QStringLiteral("New World"), backup, &error),
             qPrintable(error));
    QVERIFY(QFileInfo::exists(backup));
    QVERIFY(InstanceContent::deleteWorld(gameDir, QStringLiteral("New World")));
    QVERIFY(InstanceContent::worlds(gameDir).isEmpty());
    QString restored;
    QVERIFY2(InstanceContent::restoreWorld(gameDir, backup, &restored, &error),
             qPrintable(error));
    QCOMPARE(restored, QStringLiteral("New World"));
    QVERIFY(QFileInfo::exists(gameDir + QStringLiteral("/saves/New World/level.dat")));

    // Import a world folder.
    const QString source = dir.filePath(QStringLiteral("Imported"));
    QVERIFY(QDir().mkpath(source));
    {
        QFile level(source + QStringLiteral("/level.dat"));
        QVERIFY(level.open(QIODevice::WriteOnly));
        level.write("imported");
    }
    QString imported;
    QVERIFY2(InstanceContent::importWorldFolder(gameDir, source, &imported, &error),
             qPrintable(error));
    QVERIFY(InstanceContent::worlds(gameDir).contains(imported));

    // Shader packs: quick switch and per-pack configuration.
    QVERIFY(QDir().mkpath(gameDir + QStringLiteral("/shaderpacks/One")));
    QVERIFY(QDir().mkpath(gameDir + QStringLiteral("/shaderpacks/Two")));
    QVERIFY(InstanceContent::setShaderPackEnabled(gameDir, QStringLiteral("One"), true));
    auto shaders = InstanceContent::shaderPacks(gameDir);
    for (const auto &info : shaders)
        QCOMPARE(info.enabled, info.file == QStringLiteral("One"));
    QVERIFY(InstanceContent::setShaderPackEnabled(gameDir, QStringLiteral("Two"), true));
    shaders = InstanceContent::shaderPacks(gameDir);
    for (const auto &info : shaders)
        QCOMPARE(info.enabled, info.file == QStringLiteral("Two"));
    QVERIFY(InstanceContent::writeShaderPackConfig(gameDir, QStringLiteral("Two"),
                                                    QStringLiteral("quality=2\n")));
    QCOMPARE(InstanceContent::shaderPackConfig(gameDir, QStringLiteral("Two")),
             QStringLiteral("quality=2\n"));
    QVERIFY(InstanceContent::setShaderPackEnabled(gameDir, QStringLiteral("Two"), false));
    for (const auto &info : InstanceContent::shaderPacks(gameDir))
        QVERIFY(!info.enabled);

    // Resource pack preview extraction from a directory pack.
    QVERIFY(QDir().mkpath(gameDir + QStringLiteral("/resourcepacks/Preview")));
    {
        QFile png(gameDir + QStringLiteral("/resourcepacks/Preview/pack.png"));
        QVERIFY(png.open(QIODevice::WriteOnly));
        png.write("fake-png-bytes");
    }
    const QString preview = InstanceContent::extractPackPreview(
        gameDir, QStringLiteral("resourcepacks"), QStringLiteral("Preview"));
    QVERIFY(!preview.isEmpty());
    QVERIFY(QFileInfo::exists(preview));
    qunsetenv("VEYRA_DATA_DIR");
}

void TestCore::modEnableDisableAndNotices()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    qputenv("VEYRA_DATA_DIR", dir.path().toUtf8());
    const QString instanceId = QStringLiteral("mod-notice-test");
    const QString gameDir = dir.filePath(QStringLiteral("game"));
    QVERIFY(QDir().mkpath(gameDir + QStringLiteral("/mods")));
    for (const QString &file : { QStringLiteral("a.jar"), QStringLiteral("b.jar"),
                                 QStringLiteral("c.jar") }) {
        QFile f(gameDir + QStringLiteral("/mods/") + file);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("jar");
    }

    QVariantMap a = ModManager::modToMap(QStringLiteral("a.jar"), QStringLiteral("Alpha"),
                                         QStringLiteral("proj-a"), QStringLiteral("v-a"),
                                         QStringLiteral("1"), QStringLiteral("sha"), 3, 1);
    a.insert(QStringLiteral("dependencies"),
             QVariantList{QVariantMap{
                 { QStringLiteral("projectId"), QStringLiteral("proj-b") },
                 { QStringLiteral("type"), QStringLiteral("required") } }});
    ModManager::upsertIndexEntry(instanceId, gameDir, a);
    ModManager::upsertIndexEntry(instanceId, gameDir, ModManager::modToMap(
        QStringLiteral("b.jar"), QStringLiteral("Beta"), QStringLiteral("proj-b"),
        QStringLiteral("v-b"), QStringLiteral("1"), QStringLiteral("sha"), 3, 1));
    ModManager::upsertIndexEntry(instanceId, gameDir, ModManager::modToMap(
        QStringLiteral("c.jar"), QStringLiteral("Gamma"), QStringLiteral("proj-c"),
        QStringLiteral("v-c"), QStringLiteral("1"), QStringLiteral("sha"), 3, 1));

    // Disable the required dependency: Alpha now reports a missing dependency.
    QVERIFY(ModManager::setModEnabled(gameDir, QStringLiteral("b.jar"), false));
    QVERIFY(QFileInfo::exists(gameDir + QStringLiteral("/mods/b.jar.disabled")));
    QVariantList mods = ModManager::installedMods(instanceId, gameDir);
    QCOMPARE(mods.size(), 3);
    bool betaDisabled = false;
    for (const QVariant &value : mods) {
        if (value.toMap().value(QStringLiteral("fileName")).toString() == QStringLiteral("b.jar")) {
            QVERIFY(!value.toMap().value(QStringLiteral("enabled")).toBool());
            betaDisabled = true;
        }
    }
    QVERIFY(betaDisabled);
    QVariantList notices = ModManager::modNotices(instanceId, gameDir);
    QCOMPARE(notices.size(), 1);
    QCOMPARE(notices.first().toMap().value(QStringLiteral("kind")).toString(),
             QStringLiteral("missing"));
    QCOMPARE(notices.first().toMap().value(QStringLiteral("projectId")).toString(),
             QStringLiteral("proj-b"));

    QCOMPARE(ModManager::setAllModsEnabled(instanceId, gameDir, true), 1);
    QVERIFY(ModManager::modNotices(instanceId, gameDir).isEmpty());
    QCOMPARE(ModManager::setAllModsEnabled(instanceId, gameDir, false), 3);
    for (const QVariant &value : ModManager::installedMods(instanceId, gameDir))
        QVERIFY(!value.toMap().value(QStringLiteral("enabled")).toBool());
    QCOMPARE(ModManager::setAllModsEnabled(instanceId, gameDir, true), 3);

    // Declared incompatibility between two enabled mods.
    QVariantMap gamma = ModManager::modToMap(
        QStringLiteral("c.jar"), QStringLiteral("Gamma"), QStringLiteral("proj-c"),
        QStringLiteral("v-c"), QStringLiteral("1"), QStringLiteral("sha"), 3, 1);
    gamma.insert(QStringLiteral("dependencies"),
                 QVariantList{QVariantMap{
                     { QStringLiteral("projectId"), QStringLiteral("proj-a") },
                     { QStringLiteral("type"), QStringLiteral("incompatible") } }});
    ModManager::upsertIndexEntry(instanceId, gameDir, gamma);
    notices = ModManager::modNotices(instanceId, gameDir);
    bool conflict = false;
    for (const QVariant &value : notices) {
        if (value.toMap().value(QStringLiteral("kind")).toString() == QStringLiteral("conflict"))
            conflict = true;
    }
    QVERIFY(conflict);
    qunsetenv("VEYRA_DATA_DIR");
}

void TestCore::settingsDesktopAndUpdates()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    qputenv("VEYRA_CONFIG_DIR", dir.path().toUtf8());
    {
        Settings settings;
        settings.setCustomJvmArgs(QStringLiteral("-XX:+UseG1GC"));
        settings.setCustomGameArgs(QStringLiteral("--width 1280"));
        settings.setDownloadConcurrency(99);
        QCOMPARE(settings.downloadConcurrency(), 16);
        settings.setDownloadConcurrency(0);
        QCOMPARE(settings.downloadConcurrency(), 1);
        settings.setDownloadConcurrency(4);
        settings.setMinimizeToTray(true);
        settings.setNotificationsEnabled(true);
        settings.setTaskbarProgress(true);
        settings.setGameWindowOptimizations(false);
        settings.setScheduledModUpdates(true);
        settings.setModUpdateIntervalHours(999);
        QCOMPARE(settings.modUpdateIntervalHours(), 168);
        settings.setModUpdateIntervalHours(6);
        settings.setLastModUpdateCheck(123456);
        QVERIFY(settings.addFavoriteServer(QStringLiteral("play.example.com")));
        QVERIFY(settings.addFavoriteServer(QStringLiteral("mc.example.org")));
        QVERIFY(!settings.addFavoriteServer(QStringLiteral("play.example.com")));
    }
    {
        Settings settings;
        QCOMPARE(settings.customJvmArgs(), QStringLiteral("-XX:+UseG1GC"));
        QCOMPARE(settings.customGameArgs(), QStringLiteral("--width 1280"));
        QCOMPARE(settings.downloadConcurrency(), 4);
        QVERIFY(settings.minimizeToTray());
        QVERIFY(settings.notificationsEnabled());
        QVERIFY(settings.taskbarProgress());
        QVERIFY(!settings.gameWindowOptimizations());
        QVERIFY(settings.scheduledModUpdates());
        QCOMPARE(settings.modUpdateIntervalHours(), 6);
        QCOMPARE(settings.lastModUpdateCheck(), qint64(123456));
        QCOMPARE(settings.favoriteServers().size(), 2);
        QVERIFY(settings.removeFavoriteServer(QStringLiteral("play.example.com")));
        QCOMPARE(settings.favoriteServers(), QStringList{QStringLiteral("mc.example.org")});
    }
    qunsetenv("VEYRA_CONFIG_DIR");
}


void TestCore::serverPingAddressAndProtocol()
{
    QString host;
    quint16 port = 0;
    QVERIFY(ServerPing::parseAddress(QStringLiteral("play.example.com"), &host, &port));
    QCOMPARE(host, QStringLiteral("play.example.com"));
    QCOMPARE(port, quint16(25565));
    QVERIFY(ServerPing::parseAddress(QStringLiteral("minecraft://play.example.com:25570"),
                                     &host, &port));
    QCOMPARE(host, QStringLiteral("play.example.com"));
    QCOMPARE(port, quint16(25570));
    QVERIFY(ServerPing::parseAddress(QStringLiteral("[::1]:25566"), &host, &port));
    QCOMPARE(host, QStringLiteral("::1"));
    QCOMPARE(port, quint16(25566));
    QVERIFY(!ServerPing::parseAddress(QStringLiteral("host:0"), &host, &port));
    QVERIFY(!ServerPing::parseAddress(QStringLiteral("host:abc"), &host, &port));
    QVERIFY(!ServerPing::parseAddress(QStringLiteral("bad address"), &host, &port));
    QVERIFY(!ServerPing::parseAddress(QString(), &host, &port));

    auto varInt = [](int value) {
        QByteArray out;
        quint32 v = static_cast<quint32>(value);
        do {
            quint8 byte = v & 0x7F;
            v >>= 7;
            if (v != 0)
                byte |= 0x80;
            out.append(static_cast<char>(byte));
        } while (v != 0);
        return out;
    };

    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));
    QObject::connect(&server, &QTcpServer::newConnection, &server, [&] {
        while (QTcpSocket *socket = server.nextPendingConnection()) {
            QObject::connect(socket, &QTcpSocket::readyRead, socket, [socket, socketPtr = socket, varInt]() mutable {
                const QByteArray handshake = socketPtr->readAll();
                Q_UNUSED(handshake);
                const QByteArray json = QByteArrayLiteral(
                    "{\"description\":{\"text\":\"\\u00a7aHello \",\"extra\":[{\"text\":\"World\"}]},"
                    "\"players\":{\"max\":20,\"online\":3},"
                    "\"version\":{\"name\":\"1.20.4\",\"protocol\":765}}");
                const QByteArray body = varInt(0) + varInt(json.size()) + json;
                const QByteArray response = varInt(body.size()) + body;
                socketPtr->write(response);
                socketPtr->flush();
                socketPtr->disconnectFromHost();
            });
            QObject::connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        }
    });

    ServerPing ping;
    QSignalSpy finished(&ping, &ServerPing::finished);
    ping.ping(QStringLiteral("127.0.0.1:%1").arg(server.serverPort()));
    QVERIFY2(finished.wait(5000), "The local server ping did not finish.");
    const QVariantMap status = finished.takeFirst().at(1).toMap();
    QVERIFY(status.value(QStringLiteral("online")).toBool());
    QCOMPARE(status.value(QStringLiteral("motd")).toString(), QStringLiteral("Hello World"));
    QCOMPARE(status.value(QStringLiteral("playersOnline")).toInt(), 3);
    QCOMPARE(status.value(QStringLiteral("playersMax")).toInt(), 20);
    QCOMPARE(status.value(QStringLiteral("version")).toString(), QStringLiteral("1.20.4"));
    QVERIFY(status.value(QStringLiteral("latency")).toInt() >= 0);

    // An invalid address finishes immediately with an error status.
    ping.ping(QStringLiteral("not an address"));
    QCOMPARE(finished.count(), 1);
    const QVariantMap bad = finished.takeFirst().at(1).toMap();
    QVERIFY(!bad.value(QStringLiteral("online")).toBool());
    QVERIFY(!bad.value(QStringLiteral("error")).toString().isEmpty());
}

void TestCore::settingsServersAndMigration()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    qputenv("VEYRA_CONFIG_DIR", dir.path().toUtf8());
    {
        Settings settings;
        QVERIFY(settings.addFavoriteServer(QStringLiteral("legacy.example.com")));
        const QVariantList servers = settings.servers();
        QCOMPARE(servers.size(), 1);
        QCOMPARE(servers.first().toMap().value(QStringLiteral("name")).toString(),
                 QStringLiteral("legacy.example.com"));
        QCOMPARE(servers.first().toMap().value(QStringLiteral("address")).toString(),
                 QStringLiteral("legacy.example.com"));
    }
    {
        Settings settings;
        QCOMPARE(settings.servers().size(), 1);
        QVERIFY(settings.addServer(QStringLiteral("My Server"),
                                   QStringLiteral("play.example.com:25565")));
        QCOMPARE(settings.servers().size(), 2);
        // Duplicate addresses are rejected regardless of case.
        QVERIFY(!settings.addServer(QStringLiteral("Duplicate"),
                                    QStringLiteral("PLAY.EXAMPLE.COM:25565")));
        QVERIFY(settings.addFavoriteServer(QStringLiteral("mc.example.org")));
        QCOMPARE(settings.servers().size(), 3);
        QVERIFY(settings.updateServer(2, QStringLiteral("Renamed"),
                                      QStringLiteral("mc.example.net")));
        const QVariantMap updated = settings.servers().at(2).toMap();
        QCOMPARE(updated.value(QStringLiteral("name")).toString(), QStringLiteral("Renamed"));
        QCOMPARE(updated.value(QStringLiteral("address")).toString(),
                 QStringLiteral("mc.example.net"));
        QVERIFY(settings.favoriteServers().contains(QStringLiteral("mc.example.net")));
        QVERIFY(!settings.favoriteServers().contains(QStringLiteral("mc.example.org")));
        QVERIFY(!settings.updateServer(99, QStringLiteral("x"), QStringLiteral("y")));
        QVERIFY(!settings.updateServer(1, QStringLiteral("x"),
                                       QStringLiteral("legacy.example.com")));
        QVERIFY(!settings.addServer(QStringLiteral("Empty"), QString()));
    }
    {
        Settings settings;
        QCOMPARE(settings.servers().size(), 3);
        QVERIFY(settings.removeServer(0));
        QCOMPARE(settings.servers().size(), 2);
        QVERIFY(!settings.favoriteServers().contains(QStringLiteral("legacy.example.com")));
        QVERIFY(!settings.removeServer(5));
    }
    qunsetenv("VEYRA_CONFIG_DIR");
}

void TestCore::instanceTagsAndUniqueNames()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    qputenv("VEYRA_DATA_DIR", dir.path().toUtf8());
    QString error;
    InstanceManager manager;
    const QString first = manager.createInstance(QStringLiteral("inst-tag-1"),
                                                 QStringLiteral("My World"),
                                                 QStringLiteral("1.20.4"),
                                                 QStringLiteral("release"), QString(), &error);
    QVERIFY2(!first.isEmpty(), qPrintable(error));
    const QString second = manager.createInstance(QStringLiteral("inst-tag-2"),
                                                  QStringLiteral("My World"),
                                                  QStringLiteral("1.20.4"),
                                                  QStringLiteral("release"), QString(), &error);
    QVERIFY2(!second.isEmpty(), qPrintable(error));
    QCOMPARE(manager.findById(first).value(QStringLiteral("name")).toString(),
             QStringLiteral("My World"));
    QCOMPARE(manager.findById(second).value(QStringLiteral("name")).toString(),
             QStringLiteral("My World (2)"));
    QVERIFY(manager.findById(first).value(QStringLiteral("gameDir")).toString()
            != manager.findById(second).value(QStringLiteral("gameDir")).toString());

    QVERIFY(manager.setInstanceTags(second, QStringList{
        QStringLiteral("  pvp "), QStringLiteral("modded"), QStringLiteral("modded"),
        QString()}));
    QVariantMap secondMap = manager.findById(second);
    QCOMPARE(secondMap.value(QStringLiteral("tags")).toStringList(),
             QStringList({QStringLiteral("pvp"), QStringLiteral("modded")}));
    QVERIFY(!manager.setInstanceTags(QStringLiteral("missing"), QStringList{QStringLiteral("x")}));

    InstanceManager reloaded;
    QVariantMap reloadedMap = reloaded.findById(second);
    QCOMPARE(reloadedMap.value(QStringLiteral("tags")).toStringList(),
             QStringList({QStringLiteral("pvp"), QStringLiteral("modded")}));
    QCOMPARE(reloaded.uniqueDisplayName(QStringLiteral("my world")),
             QStringLiteral("my world (3)"));
    qunsetenv("VEYRA_DATA_DIR");
}

void TestCore::downloadManagerPauseAndResume()
{
    TestHttpServer server;
    QVERIFY(server.listen());
    server.mode = TestHttpServer::Mode::StallAfterHeader;

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString destination = dir.filePath(QStringLiteral("paused.bin"));
    DownloadRequest request;
    request.url = server.url(QStringLiteral("/paused.bin")).toString();
    request.destination = destination;
    request.size = 1048576;

    DownloadManager manager;
    manager.setConcurrency(1);
    manager.enqueue({ request });
    QSignalSpy paused(&manager, &DownloadManager::paused);
    QSignalSpy canceled(&manager, &DownloadManager::canceled);
    QSignalSpy failed(&manager, &DownloadManager::failed);
    bool pauseRequested = false;
    QObject::connect(&manager, &DownloadManager::progress, &manager,
                     [&manager, &pauseRequested](int, int, qint64 bytesReceived, qint64) {
                         if (bytesReceived > 0 && !pauseRequested) {
                             pauseRequested = true;
                             manager.pause();
                         }
                     });
    manager.start();
    QVERIFY2(paused.wait(10000), "The download did not pause.");
    QVERIFY(canceled.isEmpty());
    QVERIFY(failed.isEmpty());
    QVERIFY(manager.isPaused());
    QVERIFY(!QFileInfo::exists(destination));
    const QString partPath = destination + QStringLiteral(".veyra-part");
    QVERIFY(QFileInfo::exists(partPath));
    QVERIFY(QFileInfo(partPath).size() > 0);

    // A new manager resumes the bytes left by the pause.
    server.mode = TestHttpServer::Mode::Normal;
    server.body = QByteArrayLiteral("resumed-payload");
    const QString sha1 = QString::fromLatin1(
        QCryptographicHash::hash(server.body, QCryptographicHash::Sha1).toHex());
    request.sha1 = sha1;
    request.size = server.body.size();
    DownloadManager resume;
    resume.setConcurrency(1);
    resume.enqueue({ request });
    QSignalSpy finished(&resume, &DownloadManager::finished);
    resume.start();
    QVERIFY2(finished.wait(10000), "The resumed download did not finish.");
    QFile result(destination);
    QVERIFY(result.open(QIODevice::ReadOnly));
    QCOMPARE(result.readAll(), server.body);
    QVERIFY(!QFileInfo::exists(partPath));
    QCOMPARE(resume.etaSeconds(), qint64(0));
    QVERIFY(resume.bytesPerSecond() >= 0);
}

void TestCore::modpackUpdateBackupAndRollback()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    qputenv("VEYRA_DATA_DIR", dir.path().toUtf8());
    TestHttpServer server;
    QVERIFY(server.listen());
    const QString instanceId = QStringLiteral("modpack-update-test");
    const QString gameDir = dir.filePath(QStringLiteral("game"));
    QString error;

    auto makeFile = [&server](const QString &path, const QByteArray &body) {
        ModpackFile file;
        file.path = path;
        file.sha1 = QString::fromLatin1(
            QCryptographicHash::hash(body, QCryptographicHash::Sha1).toHex());
        file.size = body.size();
        file.downloads = { server.url(QStringLiteral("/") + QFileInfo(path).fileName()).toString() };
        file.clientEnvironment = QStringLiteral("required");
        return file;
    };
    auto readFile = [](const QString &path) {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
    };

    const QByteArray v1 = QByteArrayLiteral("v1");
    server.body = v1;
    ModpackInfo info1;
    info1.name = QStringLiteral("Pack");
    info1.versionId = QStringLiteral("v1");
    info1.minecraftVersion = QStringLiteral("1.20.4");
    info1.files = {
        makeFile(QStringLiteral("mods/a.jar"), v1),
        makeFile(QStringLiteral("mods/old.jar"), v1),
        makeFile(QStringLiteral("mods/stale.jar"), v1),
        makeFile(QStringLiteral("saves/keep.txt"), v1),
    };
    ModpackInstaller installer;
    QSignalSpy finished1(&installer, &ModpackInstaller::finished);
    QSignalSpy failed1(&installer, &ModpackInstaller::failed);
    installer.install(info1, instanceId, gameDir, false);
    QVERIFY2(finished1.wait(10000), qPrintable(installer.error()));
    QVERIFY(failed1.isEmpty());
    QCOMPARE(readFile(gameDir + QStringLiteral("/mods/a.jar")), QStringLiteral("v1"));
    QCOMPARE(readFile(gameDir + QStringLiteral("/mods/old.jar")), QStringLiteral("v1"));
    QCOMPARE(readFile(gameDir + QStringLiteral("/mods/stale.jar")), QStringLiteral("v1"));
    QCOMPARE(readFile(gameDir + QStringLiteral("/saves/keep.txt")), QStringLiteral("v1"));
    QCOMPARE(ModpackInstaller::loadManifest(instanceId)
                 .value(QStringLiteral("versionId")).toString(), QStringLiteral("v1"));
    QVERIFY(!ModpackInstaller::hasBackup(instanceId));

    // A failed update restores the files and manifest automatically.
    server.body = QByteArrayLiteral("bad");
    ModpackInfo bad;
    bad.name = info1.name;
    bad.versionId = QStringLiteral("bad");
    bad.minecraftVersion = info1.minecraftVersion;
    ModpackFile badFile = makeFile(QStringLiteral("mods/a.jar"), QByteArrayLiteral("wrong-body"));
    badFile.sha1 = QStringLiteral("0000000000000000000000000000000000000000");
    bad.files = { badFile };
    QSignalSpy failedBad(&installer, &ModpackInstaller::failed);
    installer.install(bad, instanceId, gameDir, true);
    QVERIFY2(failedBad.wait(15000), "The invalid update did not fail in time.");
    QVERIFY(!installer.error().isEmpty());
    QCOMPARE(readFile(gameDir + QStringLiteral("/mods/a.jar")), QStringLiteral("v1"));
    QCOMPARE(ModpackInstaller::loadManifest(instanceId)
                 .value(QStringLiteral("versionId")).toString(), QStringLiteral("v1"));
    QVERIFY(!ModpackInstaller::hasBackup(instanceId));

    // A user change stays when the file disappears from the new pack version;
    // protected paths are kept and untouched stale pack files are removed.
    {
        QFile modified(gameDir + QStringLiteral("/mods/old.jar"));
        QVERIFY(modified.open(QIODevice::WriteOnly | QIODevice::Truncate));
        modified.write("user-change");
    }
    const QByteArray v2 = QByteArrayLiteral("v2");
    server.body = v2;
    ModpackInfo info2;
    info2.name = QStringLiteral("Pack");
    info2.versionId = QStringLiteral("v2");
    info2.minecraftVersion = QStringLiteral("1.20.4");
    info2.files = { makeFile(QStringLiteral("mods/a.jar"), v2) };
    QSignalSpy finished2(&installer, &ModpackInstaller::finished);
    QSignalSpy failed2(&installer, &ModpackInstaller::failed);
    installer.install(info2, instanceId, gameDir, true);
    QVERIFY2(finished2.wait(10000), qPrintable(installer.error()));
    QVERIFY(failed2.isEmpty());
    QCOMPARE(readFile(gameDir + QStringLiteral("/mods/a.jar")), QStringLiteral("v2"));
    QCOMPARE(readFile(gameDir + QStringLiteral("/mods/old.jar")), QStringLiteral("user-change"));
    QVERIFY(!QFileInfo::exists(gameDir + QStringLiteral("/mods/stale.jar")));
    QCOMPARE(readFile(gameDir + QStringLiteral("/saves/keep.txt")), QStringLiteral("v1"));
    QCOMPARE(ModpackInstaller::loadManifest(instanceId)
                 .value(QStringLiteral("versionId")).toString(), QStringLiteral("v2"));
    QVERIFY(ModpackInstaller::hasBackup(instanceId));
    QCOMPARE(ModpackInstaller::staleFilesFor(instanceId, gameDir, info2).size(), 0);

    // Rolling back restores the previous pack version and consumes the backup.
    QVERIFY2(ModpackInstaller::rollbackLatest(instanceId, gameDir, &error), qPrintable(error));
    QCOMPARE(readFile(gameDir + QStringLiteral("/mods/a.jar")), QStringLiteral("v1"));
    QCOMPARE(readFile(gameDir + QStringLiteral("/mods/old.jar")), QStringLiteral("user-change"));
    QCOMPARE(readFile(gameDir + QStringLiteral("/mods/stale.jar")), QStringLiteral("v1"));
    QCOMPARE(readFile(gameDir + QStringLiteral("/saves/keep.txt")), QStringLiteral("v1"));
    QCOMPARE(ModpackInstaller::loadManifest(instanceId)
                 .value(QStringLiteral("versionId")).toString(), QStringLiteral("v1"));
    QVERIFY(!ModpackInstaller::hasBackup(instanceId));
    QVERIFY(!ModpackInstaller::rollbackLatest(instanceId, gameDir, &error));
    qunsetenv("VEYRA_DATA_DIR");
}

void TestCore::modDependencyTreeRows()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    qputenv("VEYRA_DATA_DIR", dir.path().toUtf8());
    const QString instanceId = QStringLiteral("mod-tree-test");
    const QString gameDir = dir.filePath(QStringLiteral("game"));
    QVERIFY(QDir().mkpath(gameDir + QStringLiteral("/mods")));
    auto touch = [&](const QString &name) {
        QFile f(gameDir + QStringLiteral("/mods/") + name);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("jar");
    };
    touch(QStringLiteral("alpha.jar"));
    touch(QStringLiteral("beta.jar"));
    touch(QStringLiteral("optional.jar"));

    QVariantMap alpha = ModManager::modToMap(
        QStringLiteral("alpha.jar"), QStringLiteral("Alpha"), QStringLiteral("proj-a"),
        QStringLiteral("v-a"), QStringLiteral("1"), QStringLiteral("sha"), 3, 1);
    alpha.insert(QStringLiteral("dependencies"), QVariantList{
        QVariantMap{{ QStringLiteral("projectId"), QStringLiteral("proj-b") },
                    { QStringLiteral("type"), QStringLiteral("required") }},
        QVariantMap{{ QStringLiteral("projectId"), QStringLiteral("proj-opt") },
                    { QStringLiteral("type"), QStringLiteral("optional") }},
        QVariantMap{{ QStringLiteral("projectId"), QStringLiteral("proj-missing") },
                    { QStringLiteral("type"), QStringLiteral("required") }},
    });
    QVariantMap beta = ModManager::modToMap(
        QStringLiteral("beta.jar"), QStringLiteral("Beta"), QStringLiteral("proj-b"),
        QStringLiteral("v-b"), QStringLiteral("1"), QStringLiteral("sha"), 3, 1);
    beta.insert(QStringLiteral("dependencies"), QVariantList{
        QVariantMap{{ QStringLiteral("projectId"), QStringLiteral("proj-a") },
                    { QStringLiteral("type"), QStringLiteral("required") }},
    });
    ModManager::upsertIndexEntry(instanceId, gameDir, alpha);
    ModManager::upsertIndexEntry(instanceId, gameDir, beta);
    ModManager::upsertIndexEntry(instanceId, gameDir, ModManager::modToMap(
        QStringLiteral("optional.jar"), QStringLiteral("Opt"), QStringLiteral("proj-opt"),
        QStringLiteral("v-opt"), QStringLiteral("1"), QStringLiteral("sha"), 3, 1));

    const QVariantList tree = ModManager::dependencyTree(instanceId, gameDir);
    auto findRow = [&tree](const QString &projectId, int depth, const QString &relation) {
        for (const QVariant &value : tree) {
            const QVariantMap row = value.toMap();
            if (row.value(QStringLiteral("projectId")).toString() == projectId
                && row.value(QStringLiteral("depth")).toInt() == depth
                && row.value(QStringLiteral("relation")).toString() == relation)
                return row;
        }
        return QVariantMap();
    };
    QVERIFY(!findRow(QStringLiteral("proj-a"), 0, QStringLiteral("root")).isEmpty());
    const QVariantMap betaRow = findRow(QStringLiteral("proj-b"), 1, QStringLiteral("required"));
    QVERIFY(!betaRow.isEmpty());
    QVERIFY(betaRow.value(QStringLiteral("installed")).toBool());
    const QVariantMap optRow = findRow(QStringLiteral("proj-opt"), 1, QStringLiteral("optional"));
    QVERIFY(!optRow.isEmpty());
    QVERIFY(optRow.value(QStringLiteral("installed")).toBool());
    const QVariantMap missing = findRow(QStringLiteral("proj-missing"), 1, QStringLiteral("required"));
    QVERIFY(!missing.isEmpty());
    QVERIFY(missing.value(QStringLiteral("missing")).toBool());
    QVERIFY(!missing.value(QStringLiteral("installed")).toBool());
    qunsetenv("VEYRA_DATA_DIR");
}

void TestCore::contentSourcesPersistence()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString gameDir = dir.path();
    InstanceContent::ContentSource shader;
    shader.kind = QStringLiteral("shader");
    shader.file = QStringLiteral("shaderpacks/complementary.zip");
    shader.projectId = QStringLiteral("proj-s");
    shader.versionId = QStringLiteral("v1");
    shader.versionNumber = QStringLiteral("1.0");
    QVERIFY(InstanceContent::saveContentSource(gameDir, shader));
    InstanceContent::ContentSource datapack;
    datapack.kind = QStringLiteral("datapack");
    datapack.file = QStringLiteral("saves/World/datapacks/pack.zip");
    datapack.projectId = QStringLiteral("proj-d");
    datapack.versionId = QStringLiteral("v2");
    datapack.versionNumber = QStringLiteral("2.0");
    QVERIFY(InstanceContent::saveContentSource(gameDir, datapack));
    QVERIFY(!InstanceContent::saveContentSource(gameDir, InstanceContent::ContentSource{}));

    QVariantList sources = InstanceContent::contentSources(gameDir);
    QCOMPARE(sources.size(), 2);
    QCOMPARE(sources.at(0).toMap().value(QStringLiteral("file")).toString(),
             QStringLiteral("shaderpacks/complementary.zip"));

    // Saving the same kind/file replaces the existing source.
    shader.versionId = QStringLiteral("v3");
    shader.versionNumber = QStringLiteral("1.1");
    QVERIFY(InstanceContent::saveContentSource(gameDir, shader));
    sources = InstanceContent::contentSources(gameDir);
    QCOMPARE(sources.size(), 2);
    for (const QVariant &value : sources) {
        const QVariantMap row = value.toMap();
        if (row.value(QStringLiteral("kind")).toString() == QStringLiteral("shader")) {
            QCOMPARE(row.value(QStringLiteral("versionId")).toString(), QStringLiteral("v3"));
            QCOMPARE(row.value(QStringLiteral("versionNumber")).toString(), QStringLiteral("1.1"));
        }
    }
    QVERIFY(InstanceContent::removeContentSource(gameDir, QStringLiteral("shader"),
                                                 QStringLiteral("shaderpacks/not-there.zip")));
    QVERIFY(InstanceContent::removeContentSource(gameDir, QStringLiteral("shader"),
                                                 QStringLiteral("shaderpacks/complementary.zip")));
    sources = InstanceContent::contentSources(gameDir);
    QCOMPARE(sources.size(), 1);
    QCOMPARE(sources.first().toMap().value(QStringLiteral("projectId")).toString(),
             QStringLiteral("proj-d"));
}

void TestCore::crashDiagnosis()
{
    QVERIFY(CrashReports::diagnose(QString()).isEmpty());
    auto ids = [](const QString &text) {
        QStringList result;
        for (const QVariant &value : CrashReports::diagnose(text))
            result.append(value.toMap().value(QStringLiteral("id")).toString());
        return result;
    };
    const QString oom = QStringLiteral("java.lang.OutOfMemoryError: Java heap space");
    QCOMPARE(ids(oom), QStringList{QStringLiteral("out_of_memory")});
    const QVariantMap oomRow = CrashReports::diagnose(oom).first().toMap();
    QCOMPARE(oomRow.value(QStringLiteral("action")).toString(), QStringLiteral("memory"));
    QCOMPARE(oomRow.value(QStringLiteral("severity")).toString(), QStringLiteral("critical"));
    QVERIFY(!oomRow.value(QStringLiteral("title")).toString().isEmpty());
    QVERIFY(!oomRow.value(QStringLiteral("detail")).toString().isEmpty());

    QCOMPARE(ids(QStringLiteral("UnsupportedClassVersionError: compiled by a more recent version")),
             QStringList{QStringLiteral("java_version")});
    QCOMPARE(CrashReports::diagnose(
                 QStringLiteral("Missing or unsupported mandatory dependencies"))
                 .first().toMap().value(QStringLiteral("action")).toString(),
             QStringLiteral("mods"));
    QCOMPARE(ids(QStringLiteral("Duplicate mods found: foo")),
             QStringList{QStringLiteral("duplicate_mod")});
    QCOMPARE(ids(QStringLiteral("Mixin apply failed for mod")),
             QStringList{QStringLiteral("mixin")});
    const QVariantMap graphics = CrashReports::diagnose(QStringLiteral("GLFW error 65542"))
                                     .first().toMap();
    QCOMPARE(graphics.value(QStringLiteral("action")).toString(), QStringLiteral("shaders"));
    QCOMPARE(graphics.value(QStringLiteral("severity")).toString(), QStringLiteral("warning"));
    QCOMPARE(ids(QStringLiteral("The game crashed")), QStringList{QStringLiteral("unknown_crash")});
    const QStringList both = ids(QStringLiteral("OutOfMemoryError and Mixin apply failed"));
    QVERIFY(both.contains(QStringLiteral("out_of_memory")));
    QVERIFY(both.contains(QStringLiteral("mixin")));
}
