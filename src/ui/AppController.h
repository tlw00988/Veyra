#pragma once

#include "core/InstanceManager.h"
#include "core/JavaDetector.h"
#include "core/Settings.h"
#include "core/auth/AccountManager.h"
#include "core/launch/GameLauncher.h"
#include "core/minecraft/VersionCatalog.h"
#include "core/minecraft/VersionInstaller.h"
#include "core/mods/LoaderManager.h"
#include "core/mods/ModManager.h"
#include "core/mods/InstanceTransfer.h"
#include "core/mods/ModpackInstaller.h"
#include "core/modrinth/ModrinthApi.h"

#include <QHash>
#include <optional>
#include <QObject>
#include <QTranslator>
#include <QUrl>
#include <QVariantMap>

class QTimer;
class QNetworkAccessManager;

class AppController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString appVersion READ appVersion CONSTANT)
    Q_PROPERTY(Settings *settings READ settings CONSTANT)
    Q_PROPERTY(InstanceManager *instances READ instances CONSTANT)
    Q_PROPERTY(VersionCatalog *versions READ versions CONSTANT)
    Q_PROPERTY(JavaDetector *java READ java CONSTANT)
    Q_PROPERTY(AccountManager *accounts READ accounts CONSTANT)
    Q_PROPERTY(VersionInstaller *installer READ installer CONSTANT)
    Q_PROPERTY(GameLauncher *game READ game CONSTANT)
    Q_PROPERTY(ModrinthApi *modrinth READ modrinth CONSTANT)
    Q_PROPERTY(ModManager *mods READ mods CONSTANT)
    Q_PROPERTY(LoaderManager *loaders READ loaders CONSTANT)
    Q_PROPERTY(ModpackInstaller *modpacks READ modpacks CONSTANT)
    Q_PROPERTY(InstanceTransfer *transfers READ transfers CONSTANT)

    Q_PROPERTY(QString activeInstanceId READ activeInstanceId NOTIFY activeInstanceChanged)
    Q_PROPERTY(QVariantMap activeInstance READ activeInstance NOTIFY activeInstanceChanged)
    Q_PROPERTY(QString javaSummary READ javaSummary NOTIFY javaStatusChanged)
    Q_PROPERTY(QString javaDetail READ javaDetail NOTIFY javaStatusChanged)
    Q_PROPERTY(bool javaReady READ javaReady NOTIFY javaStatusChanged)
    Q_PROPERTY(QVariantMap activeInstanceJava READ activeInstanceJava
                   NOTIFY activeInstanceJavaChanged)
    Q_PROPERTY(QString installError READ installError NOTIFY installErrorChanged)
    Q_PROPERTY(bool installCanceled READ installCanceled NOTIFY installCanceledChanged)
    Q_PROPERTY(QString launchError READ launchError NOTIFY launchErrorChanged)
    Q_PROPERTY(bool launching READ launching NOTIFY launchingChanged)
    Q_PROPERTY(bool gameRunning READ gameRunning NOTIFY gameRunningChanged)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY statusMessageChanged)
    Q_PROPERTY(QString gameLogText READ gameLogText NOTIFY gameLogTextChanged)
    Q_PROPERTY(QString gameLogLevel READ gameLogLevel WRITE setGameLogLevel
                   NOTIFY gameLogLevelChanged)
    Q_PROPERTY(QVariantList modResults READ modResults NOTIFY modResultsChanged)
    Q_PROPERTY(QVariantList installedMods READ installedMods NOTIFY installedModsChanged)
    Q_PROPERTY(QVariantList loaderVersions READ loaderVersions NOTIFY loaderVersionsChanged)
    Q_PROPERTY(QVariantList installLoaderVersions READ installLoaderVersions
                   NOTIFY installLoaderVersionsChanged)
    Q_PROPERTY(QVariantMap modDetails READ modDetails NOTIFY modDetailsChanged)
    Q_PROPERTY(QVariantList modInstallVersions READ modInstallVersions
                   NOTIFY modInstallVersionsChanged)
    // The rows of the dependency confirmation dialog: the version itself plus
    // every dependency of the selected version.
    Q_PROPERTY(QVariantList installPlan READ installPlan NOTIFY installPlanChanged)
    Q_PROPERTY(QVariantList modUpdates READ modUpdates NOTIFY modUpdatesChanged)
    Q_PROPERTY(QVariantList instanceResourcePacks READ instanceResourcePacks NOTIFY instanceResourcePacksChanged)
    Q_PROPERTY(QStringList instanceWorlds READ instanceWorlds NOTIFY instanceWorldsChanged)
    Q_PROPERTY(QVariantList instanceDatapacks READ instanceDatapacks NOTIFY instanceDatapacksChanged)
    Q_PROPERTY(QVariantList instanceShaderPacks READ instanceShaderPacks NOTIFY instanceShaderPacksChanged)
    Q_PROPERTY(QVariantList shaderResults READ shaderResults NOTIFY shaderResultsChanged)
    Q_PROPERTY(QVariantList recommendedShaders READ recommendedShaders NOTIFY recommendedShadersChanged)
    Q_PROPERTY(QVariantList recommendedMods READ recommendedMods NOTIFY recommendedModsChanged)
    Q_PROPERTY(QVariantList datapackResults READ datapackResults NOTIFY datapackResultsChanged)
    Q_PROPERTY(bool datapackSearchRunning READ datapackSearchRunning NOTIFY datapackResultsChanged)
    Q_PROPERTY(QVariantList recommendedDatapacks READ recommendedDatapacks NOTIFY recommendedDatapacksChanged)
    Q_PROPERTY(bool shaderSearchRunning READ shaderSearchRunning NOTIFY shaderResultsChanged)
    Q_PROPERTY(bool modSearchRunning READ modSearchRunning NOTIFY modSearchRunningChanged)
    Q_PROPERTY(QString modStatus READ modStatus NOTIFY modStatusChanged)
    Q_PROPERTY(QString modError READ modError NOTIFY modStatusChanged)
    Q_PROPERTY(QString uiLanguage READ uiLanguage NOTIFY uiLanguageChanged)
    // The download that is currently running, no matter where it was started.
    Q_PROPERTY(bool downloadActive READ downloadActive NOTIFY downloadChanged)
    Q_PROPERTY(double downloadProgress READ downloadProgress NOTIFY downloadChanged)
    Q_PROPERTY(QString downloadTitle READ downloadTitle NOTIFY downloadChanged)
    Q_PROPERTY(QString downloadDetail READ downloadDetail NOTIFY downloadChanged)
    Q_PROPERTY(bool downloadPaused READ downloadPaused NOTIFY downloadChanged)
    Q_PROPERTY(qint64 downloadSpeed READ downloadSpeed NOTIFY downloadChanged)
    Q_PROPERTY(qint64 downloadEta READ downloadEta NOTIFY downloadChanged)
    // The log of the official loader installer, it explains a failed install.
    Q_PROPERTY(QString loaderInstallerLog READ loaderInstallerLog
                   NOTIFY loaderInstallerLogChanged)
    Q_PROPERTY(bool loaderInstallerLogAvailable READ loaderInstallerLogAvailable
                   NOTIFY loaderInstallerLogChanged)
    // Online modpack browser and modpack update check.
    Q_PROPERTY(QVariantList modpackResults READ modpackResults NOTIFY modpackResultsChanged)
    Q_PROPERTY(bool modpackSearchRunning READ modpackSearchRunning NOTIFY modpackResultsChanged)
    Q_PROPERTY(QVariantList modpackUpdates READ modpackUpdates NOTIFY modpackUpdatesChanged)
    Q_PROPERTY(bool modpackUpdateRunning READ modpackUpdateRunning NOTIFY modpackUpdatesChanged)
    // Mod management notices (missing dependencies / conflicts) and groups.
    Q_PROPERTY(QVariantList modNotices READ modNotices NOTIFY modNoticesChanged)
    Q_PROPERTY(QVariantList modDependencyTree READ modDependencyTree NOTIFY modNoticesChanged)
    // Updates for Modrinth-installed shader/data/resource packs.
    Q_PROPERTY(QVariantList contentUpdates READ contentUpdates NOTIFY contentUpdatesChanged)
    Q_PROPERTY(bool contentUpdateRunning READ contentUpdateRunning NOTIFY contentUpdatesChanged)
    // Server list ping results, keyed by address.
    Q_PROPERTY(QVariantList serverStatuses READ serverStatuses NOTIFY serverStatusesChanged)
    // Log and crash report browser of the active instance.
    Q_PROPERTY(QVariantList logEntries READ logEntries NOTIFY logBrowserChanged)
    Q_PROPERTY(QVariantList crashEntries READ crashEntries NOTIFY logBrowserChanged)
    Q_PROPERTY(QString selectedLogPath READ selectedLogPath NOTIFY selectedLogChanged)
    Q_PROPERTY(QString selectedLogText READ selectedLogText NOTIFY selectedLogChanged)
    Q_PROPERTY(QStringList selectedLogHighlights READ selectedLogHighlights NOTIFY selectedLogChanged)
    Q_PROPERTY(QVariantList selectedLogDiagnosis READ selectedLogDiagnosis NOTIFY selectedLogChanged)
    Q_PROPERTY(bool logUploadRunning READ logUploadRunning NOTIFY logUploadChanged)
    Q_PROPERTY(QString logUploadUrl READ logUploadUrl NOTIFY logUploadChanged)
    Q_PROPERTY(QString logUploadError READ logUploadError NOTIFY logUploadChanged)

public:
    explicit AppController(QObject *parent = nullptr);

    QString appVersion() const;
    Settings *settings() const { return m_settings; }
    InstanceManager *instances() const { return m_instances; }
    VersionCatalog *versions() const { return m_versions; }
    JavaDetector *java() const { return m_java; }
    AccountManager *accounts() const { return m_accounts; }
    VersionInstaller *installer() const { return m_installer; }
    GameLauncher *game() const { return m_game; }
    ModrinthApi *modrinth() const { return m_modrinth; }
    ModManager *mods() const { return m_mods; }
    LoaderManager *loaders() const { return m_loaders; }
    ModpackInstaller *modpacks() const { return m_modpacks; }
    InstanceTransfer *transfers() const { return m_transfers; }

    QString activeInstanceId() const { return m_activeInstanceId; }
    QVariantMap activeInstance() const { return m_activeInstance; }
    QString javaSummary() const;
    QString javaDetail() const;
    bool javaReady() const;
    QVariantMap activeInstanceJava() const;
    QString installError() const { return m_installError; }
    bool installCanceled() const { return m_installCanceled; }
    QString launchError() const { return m_launchError; }
    bool launching() const { return m_launching; }
    bool gameRunning() const;
    QString statusMessage() const { return m_statusMessage; }
    // The log of the game, parsed out of the log4j XML of the game.
    QString gameLogText() const { return m_gameLogText; }
    QString gameLogLevel() const { return m_gameLogLevel; }
    void setGameLogLevel(const QString &level);
    QVariantList modResults() const { return m_modResults; }
    QVariantList installedMods() const { return m_installedMods; }
    QVariantList loaderVersions() const { return m_loaderVersions; }
    QVariantList installLoaderVersions() const { return m_installLoaderVersions; }
    QVariantMap modDetails() const { return m_modDetails; }
    QVariantList modInstallVersions() const { return m_modInstallVersions; }
    QVariantList installPlan() const { return m_installPlan; }
    QVariantList modUpdates() const { return m_modUpdates; }
    QVariantList instanceResourcePacks() const { return m_instanceResourcePacks; }
    QStringList instanceWorlds() const { return m_instanceWorlds; }
    QVariantList instanceDatapacks() const { return m_instanceDatapacks; }
    QVariantList instanceShaderPacks() const { return m_instanceShaderPacks; }
    QVariantList shaderResults() const { return m_shaderResults; }
    QVariantList recommendedShaders() const { return m_recommendedShaders; }
    QVariantList recommendedMods() const { return m_recommendedMods; }
    QVariantList datapackResults() const { return m_datapackResults; }
    bool datapackSearchRunning() const { return m_datapackSearchRunning; }
    QVariantList recommendedDatapacks() const { return m_recommendedDatapacks; }
    bool shaderSearchRunning() const { return m_shaderSearchRunning; }
    bool modSearchRunning() const { return m_modSearchRunning; }
    QString modStatus() const { return m_modStatus; }
    QString modError() const { return m_modError; }
    QString uiLanguage() const { return m_settings->uiLanguage(); }
    bool downloadActive() const { return m_downloadActive; }
    double downloadProgress() const { return m_downloadProgress; }
    QString downloadTitle() const { return m_downloadTitle; }
    QString downloadDetail() const { return m_downloadDetail; }
    bool downloadPaused() const { return m_downloadPaused; }
    qint64 downloadSpeed() const { return m_downloadSpeed; }
    qint64 downloadEta() const { return m_downloadEta; }
    QString loaderInstallerLog() const { return m_loaderInstallerLog; }
    bool loaderInstallerLogAvailable() const { return m_loaderInstallerLogAvailable; }
    QVariantList modpackResults() const { return m_modpackResults; }
    bool modpackSearchRunning() const { return m_modpackSearchRunning; }
    QVariantList modpackUpdates() const { return m_modpackUpdates; }
    bool modpackUpdateRunning() const { return m_modpackUpdateRunning; }
    QVariantList modNotices() const { return m_modNotices; }
    QVariantList modDependencyTree() const { return m_modDependencyTree; }
    QVariantList contentUpdates() const { return m_contentUpdates; }
    bool contentUpdateRunning() const { return m_contentUpdateRunning; }
    QVariantList serverStatuses() const { return m_serverStatuses; }
    QVariantList logEntries() const { return m_logEntries; }
    QVariantList crashEntries() const { return m_crashEntries; }
    QString selectedLogPath() const { return m_selectedLogPath; }
    QString selectedLogText() const { return m_selectedLogText; }
    QStringList selectedLogHighlights() const { return m_selectedLogHighlights; }
    QVariantList selectedLogDiagnosis() const { return m_selectedLogDiagnosis; }
    bool logUploadRunning() const { return m_logUploadRunning; }
    QString logUploadUrl() const { return m_logUploadUrl; }
    QString logUploadError() const { return m_logUploadError; }

    Q_INVOKABLE void startInstall(const QString &versionId, const QString &instanceName,
                                  const QString &loaderType = QString(),
                                  const QString &loaderVersion = QString());
    Q_INVOKABLE void retryInstall();
    Q_INVOKABLE void cancelInstall();
    Q_INVOKABLE void selectInstance(const QString &id);
    Q_INVOKABLE bool removeInstance(const QString &id);
    Q_INVOKABLE void checkModUpdates();
    Q_INVOKABLE void updateMod(const QString &projectId);
    // Updates every outdated mod of the last check, one after another.
    Q_INVOKABLE void updateAllMods();

    // Resource pack / data pack management of the active instance.
    Q_INVOKABLE void refreshResourcePacks();
    Q_INVOKABLE bool setResourcePackEnabled(const QString &file, bool enabled);
    Q_INVOKABLE bool moveResourcePack(const QString &file, int offset);
    Q_INVOKABLE bool importResourcePack(const QUrl &file);
    Q_INVOKABLE bool removeResourcePack(const QString &file);
    Q_INVOKABLE void refreshDatapacks();
    Q_INVOKABLE void selectDatapackWorld(const QString &world);
    Q_INVOKABLE bool importDatapack(const QUrl &file);
    Q_INVOKABLE bool removeDatapack(const QString &name);
    Q_INVOKABLE void refreshShaderPacks();
    Q_INVOKABLE bool importShaderPack(const QUrl &file);
    Q_INVOKABLE bool removeShaderPack(const QString &file);
    Q_INVOKABLE void searchShaderPacks(const QString &query);
    Q_INVOKABLE void loadRecommendedShaders();
    Q_INVOKABLE void loadRecommendedMods();
    Q_INVOKABLE void searchDatapacks(const QString &query);
    Q_INVOKABLE void installDatapack(const QString &projectId);
    Q_INVOKABLE void loadRecommendedDatapacks();
    // Exports the instance as a Modrinth modpack: the mods with a known
    // Modrinth version become download references (fetched asynchronously),
    // everything else travels below overrides/.
    Q_INVOKABLE void exportMrpack(const QString &instanceId, const QString &name,
                                  const QString &versionId, const QString &archivePath);
    Q_INVOKABLE void installShaderPack(const QString &projectId);
    Q_INVOKABLE void openDatapackFolder();

    QString activeGameDir() const;
    void mergeInstalledModsMeta();
    void finishMrpackExport(const QVector<ModrinthVersion> &versions);
    void startDatapackDownload();
    void cancelDatapackInstall();
    void startShaderDownload();
    void cancelShaderInstall();

    void handleUpdateCheckResponse(const QString &projectId,
                                   const QVector<ModrinthVersion> &versions);
    void finishUpdateCheck();
    Q_INVOKABLE void playInstance(const QString &id);
    // Quick Play: jump straight into a world (the folder name below saves/)
    // or a server address. An empty server address means singleplayer.
    Q_INVOKABLE void playInstanceQuickPlay(const QString &id, const QString &world,
                                           const QString &server);
    Q_INVOKABLE void stopGame();

    Q_INVOKABLE void ensureVersions();
    Q_INVOKABLE void refreshVersions();

    Q_INVOKABLE void detectJava();
    Q_INVOKABLE void setJavaPath(const QString &path);
    Q_INVOKABLE void clearJavaPath();

    Q_INVOKABLE void signInMicrosoft();
    Q_INVOKABLE void signInYggdrasilOauthCode(const QString &clientId,
                                              const QString &clientSecret,
                                              const QString &redirectUri);
    Q_INVOKABLE void cancelMicrosoftSignIn();
    Q_INVOKABLE void signOutMicrosoft();
    Q_INVOKABLE void refreshMicrosoftSession();

    // World management of the active instance.
    Q_INVOKABLE bool renameWorld(const QString &world, const QString &newName);
    Q_INVOKABLE bool deleteWorld(const QString &world);
    Q_INVOKABLE bool backupWorld(const QString &world, const QString &archivePath);
    Q_INVOKABLE bool restoreWorld(const QString &archivePath);
    Q_INVOKABLE bool importWorldFolder(const QString &sourceDir);
    Q_INVOKABLE bool setDatapackEnabled(const QString &file, bool enabled);
    Q_INVOKABLE bool setShaderPackEnabled(const QString &file, bool enabled);
    Q_INVOKABLE QString shaderPackConfig(const QString &file) const;
    Q_INVOKABLE bool saveShaderPackConfig(const QString &file, const QString &content);
    Q_INVOKABLE QString packPreview(const QString &subdir, const QString &file);
    // Log / crash browser.
    Q_INVOKABLE void refreshLogBrowser();
    Q_INVOKABLE void openLogEntry(const QString &path);
    Q_INVOKABLE void uploadSelectedLog();
    // Content pack update checks (Modrinth-installed shader/data/resource packs).
    Q_INVOKABLE void checkContentUpdates();
    Q_INVOKABLE void updateContent(const QString &kind, const QString &file);
    // Mod management: enable/disable, optional dependencies, notices.
    Q_INVOKABLE bool setModEnabled(const QString &fileName, bool enabled);
    Q_INVOKABLE int setAllModsEnabled(bool enabled);
    Q_INVOKABLE bool importModFile(const QUrl &file);
    Q_INVOKABLE void openModFolder();
    Q_INVOKABLE void installModWithOptionals(const QString &projectId,
                                             const QStringList &optionalProjectIds);
    // Installs every missing required dependency reported by modNotices,
    // one after another.
    Q_INVOKABLE void installMissingDependencies();
    // Modrinth modpack browser / installer and updater.
    Q_INVOKABLE void searchModpacks(const QString &query);
    Q_INVOKABLE void installModpackProject(const QString &projectId,
                                           const QString &instanceName = QString());
    Q_INVOKABLE void checkModpackUpdates();
    Q_INVOKABLE void updateModpack(const QString &instanceId);
    // Per-instance launch settings.
    Q_INVOKABLE bool setInstanceLaunchSettings(const QString &id, int memoryMb,
                                               const QString &customJvmArgs,
                                               const QString &customGameArgs);
    // Account favourites and launch validation.
    Q_INVOKABLE bool addFavoriteServer(const QString &server);
    Q_INVOKABLE bool removeFavoriteServer(const QString &server);
    // Server manager.
    Q_INVOKABLE bool addServer(const QString &name, const QString &address);
    Q_INVOKABLE bool updateServer(int index, const QString &name, const QString &address);
    Q_INVOKABLE bool removeServer(int index);
    Q_INVOKABLE void pingServer(const QString &address);
    Q_INVOKABLE void pingAllServers();
    Q_INVOKABLE QString validateAccountForLaunch() const;
    Q_INVOKABLE bool hasModpackUpdate(const QString &instanceId) const;

    Q_INVOKABLE bool renameInstance(const QString &id, const QString &name);
    Q_INVOKABLE void duplicateInstance(const QString &id, const QString &name);
    Q_INVOKABLE void exportInstance(const QString &id, const QString &archivePath);
    Q_INVOKABLE void importInstance(const QString &archivePath, const QString &name);

    Q_INVOKABLE void importModpack(const QString &path, const QString &instanceName = QString());
    // Reads the metadata of a .mrpack for the import preview.
    Q_INVOKABLE QVariantMap inspectModpack(const QString &path) const;
    // Restores the newest update backup of a modpack instance.
    Q_INVOKABLE bool rollbackModpack(const QString &instanceId);
    Q_INVOKABLE bool hasModpackBackup(const QString &instanceId) const;
    Q_INVOKABLE void showModDetails(const QString &projectId);
    Q_INVOKABLE void showModVersions(const QString &projectId);
    // Builds the dependency plan of a version for the confirmation dialog;
    // confirmInstallPlan performs the installation then.
    Q_INVOKABLE void planInstallVersion(const QString &versionId);
    Q_INVOKABLE void confirmInstallPlan(const QStringList &optionalProjectIds = QStringList());
    Q_INVOKABLE void cancelInstallPlan();
    Q_INVOKABLE void installModVersion(const QString &versionId);

    Q_INVOKABLE void searchMods(const QString &query);
    // Puts any text on the clipboard, for example the log of a failed installer.
    Q_INVOKABLE void copyText(const QString &text);
    Q_INVOKABLE void installMod(const QString &projectId);
    Q_INVOKABLE void removeMod(const QString &fileName);
    // Stops a running download.
    Q_INVOKABLE void pauseDownload();
    Q_INVOKABLE void resumeDownload();
    Q_INVOKABLE void cancelModInstall();
    Q_INVOKABLE void cancelLoaderInstall();
    Q_INVOKABLE void cancelModpackImport();
    Q_INVOKABLE void loadLoaderVersions(const QString &type);
    // The loader versions of a Minecraft version that is not installed yet.
    Q_INVOKABLE void loadInstallLoaderVersions(const QString &type, const QString &minecraftVersion);
    Q_INVOKABLE void installLoader(const QString &type, const QString &version);
    Q_INVOKABLE void removeLoader();
    Q_INVOKABLE void refreshInstalledMods();
    Q_INVOKABLE void setUiLanguage(const QString &language);

    Q_INVOKABLE void refreshGameLog();
    Q_INVOKABLE void clearGameLog();
    Q_INVOKABLE void openGameLogFile();
    Q_INVOKABLE void openDataFolder();
    Q_INVOKABLE void openConfigFolder();
    Q_INVOKABLE void openInstanceFolder(const QString &id);
    Q_INVOKABLE void openResourcePackFolder(const QString &id);
    Q_INVOKABLE void openShaderPackFolder(const QString &id);
    Q_INVOKABLE void openGameLog();
    Q_INVOKABLE void openInstanceLogFolder(const QString &id);
    Q_INVOKABLE QString localFile(const QUrl &url) const;

signals:
    void activeInstanceChanged();
    void javaStatusChanged();
    void activeInstanceJavaChanged();
    void installErrorChanged();
    void installCanceledChanged();
    void launchErrorChanged();
    void launchingChanged();
    void gameRunningChanged();
    void statusMessageChanged();
    void gameLogTextChanged();
    void gameLogLevelChanged();
    void modResultsChanged();
    void installedModsChanged();
    void loaderVersionsChanged();
    void installLoaderVersionsChanged();
    void modDetailsChanged();
    void modInstallVersionsChanged();
    void installPlanChanged();
    void modUpdatesChanged();
    void instanceResourcePacksChanged();
    void instanceWorldsChanged();
    void instanceDatapacksChanged();
    void instanceShaderPacksChanged();
    void shaderResultsChanged();
    void recommendedShadersChanged();
    void recommendedModsChanged();
    void datapackResultsChanged();
    void recommendedDatapacksChanged();
    void modSearchRunningChanged();
    void modStatusChanged();
    void uiLanguageChanged();
    void downloadChanged();
    void loaderInstallerLogChanged();
    void modpackResultsChanged();
    void modpackUpdatesChanged();
    void modNoticesChanged();
    void contentUpdatesChanged();
    void serverStatusesChanged();
    void logBrowserChanged();
    void selectedLogChanged();
    void logUploadChanged();
    void transferProgressChanged();
    void installCompleted(const QString &instanceId);
    void installStarted();

private:
    void updateActiveInstance();
    void updateJavaStatus();
    QString findJavaForMajor(int requiredMajor, QString *error) const;
    bool loadMetaForInstance(const QVariantMap &instance, VersionMeta *meta,
                             QString *error) const;
    void beginRepair(const QString &id, const VersionSummary &summary, const VersionMeta &meta);
    void continueLaunch(const AuthResult &result);
    void continuePlayInstance();
    void failLaunch(const QString &error);
    void setInstallError(const QString &error);
    void setLaunchError(const QString &error);
    void setStatusMessage(const QString &message);
    void cleanupStagingDirectories();
    void refreshModsForActiveInstance();
    void beginModpackImport(const ModpackInfo &info, const QString &instanceName);
    void continueModpackImport();
    QString activeInstanceLoader() const;
    void setModStatus(const QString &status, const QString &error = QString());
    void updateGameLog();
    // Collects the progress of all downloads into one place.
    void updateDownloadState();
    // Reads the log of the official loader installer.
    void updateLoaderInstallerLog();
    // Uses the proxy of the settings for every download.
    void applyProxy();
    void continueModpackDownload();
    void continueModpackUpdateDownload();
    void finishModpackUpdateCheck();
    void updateModNotices();
    void updateContentUpdateState();
    void startNextServerPing();
    void finishContentUpdateCheck();
public:
    // Loads the translation of the current language and installs it in the
    // application.
    void applyUiLanguage();
private:
    QString javaForInstance(const QString &instanceId) const;
    QString effectiveClientId() const;

    Settings *m_settings = nullptr;
    InstanceManager *m_instances = nullptr;
    VersionCatalog *m_versions = nullptr;
    JavaDetector *m_java = nullptr;
    AccountManager *m_accounts = nullptr;
    VersionInstaller *m_installer = nullptr;
    GameLauncher *m_game = nullptr;
    ModrinthApi *m_modrinth = nullptr;
    ModManager *m_mods = nullptr;
    LoaderManager *m_loaders = nullptr;
    ModpackInstaller *m_modpacks = nullptr;
    QTranslator *m_translator = nullptr;
    QTimer *m_logTimer = nullptr;
    QTimer *m_modUpdateTimer = nullptr;
    InstanceTransfer *m_transfers = nullptr;

    void buildInstallPlan(const ModrinthVersion &version);
    void finalizeInstallPlan();

    QVariantList m_modResults;
    QString m_pendingModVersionId;
    QVariantList m_installedMods;
    QVariantList m_loaderVersions;
    QVariantList m_installLoaderVersions;
    LoaderManager *m_installLoaders = nullptr;
    // The loader manager of the installation of a new instance.
    LoaderManager *m_installFlowLoaders = nullptr;
    QVariantMap m_modDetails;
    // The versions of a project for the detail view; the user picks one of
    // them instead of getting the newest automatically.
    QVariantList m_modInstallVersions;
    // For the list of the detail view instead of an automatic installation.
    bool m_versionsForDetails = false;
    // The project a version list was asked for; a late response of another
    // project must not install anything or fill the detail view.
    QString m_detailsProjectId;
    QString m_quickInstallProjectId;
    QVariantMap m_quickInstallTarget;
    // The dependency plan of an installation: the version that the user
    // picked plus the names of its dependencies. The unfinished lookups stay
    // in the pending lists until their answers arrive.
    QVariantList m_installPlan;
    // The result of "check for updates": one row per installed mod whose
    // newest Modrinth version differs from the installed one.
    QVariantList m_modUpdates;
    QHash<QString, QVariantMap> m_updateCheckInstalled;
    QHash<QString, ModrinthVersion> m_updateCheckNewest;
    int m_updateCheckPending = 0;
    bool m_updateCheckActive = false;
    // The resource packs and the data packs of the active instance.
    QVariantList m_instanceResourcePacks;
    QStringList m_instanceWorlds;
    QString m_datapackWorld;
    QVariantList m_instanceDatapacks;
    QVariantList m_instanceShaderPacks;
    QVariantList m_shaderResults;
    QVariantList m_recommendedShaders;
    QVariantList m_recommendedMods;
    bool m_recommendedModsActive = false;
    // The data pack page on Modrinth (categories:datapack).
    QVariantList m_datapackResults;
    bool m_datapackSearchActive = false;
    bool m_datapackSearchRunning = false;
    QVariantList m_recommendedDatapacks;
    bool m_recommendedDatapacksActive = false;
    QHash<QString, ModrinthProject> m_datapackProjectsById;
    QString m_datapackInstallProjectId;
    QString m_datapackInstallWorld;
    QString m_datapackInstallGameDir;
    ModrinthVersion m_datapackInstallVersion;
    DownloadManager *m_datapackDownloads = nullptr;
    // Projects seen this session (search + recommendations), by id: the
    // install button resolves the project it belongs to here.
    QHash<QString, ModrinthProject> m_shaderProjectsById;
    // Modrinth metadata of installed mods, by project id (session cache).
    QHash<QString, ModrinthProject> m_modProjectsById;
    // The queue of the "update all" run; ModManager installs one mod at a
    // time, the next one starts when the previous finished.
    QStringList m_updateQueue;
    bool m_updateAllRunning = false;

    // The .mrpack export that waits for its version metadata.
    struct MrpackExportState
    {
        QString instanceId;
        QString name;
        QString versionId;
        QString archivePath;
        QString gameDir;
        QString loaderType;
        QString loaderVersion;
        QVariantList mods;
        int pendingBulkIds = 0;
    };
    std::optional<MrpackExportState> m_mrpackExport;
    bool m_recommendedShadersActive = false;
    bool m_shaderSearchActive = false;
    bool m_shaderSearchRunning = false;
    // The shader pack install that is waiting for / downloading its file.
    QString m_shaderInstallProjectId;
    QString m_shaderInstallInstanceId;
    QString m_shaderInstallGameDir;
    ModrinthVersion m_shaderInstallVersion;
    DownloadManager *m_shaderDownloads = nullptr;
    ModrinthVersion m_planVersion;
    QString m_planVersionId;
    bool m_planAwaitingVersion = false;
    QStringList m_planVersionsPending;
    QStringList m_planProjectsPending;
    QHash<QString, QString> m_planTitles;
    QHash<QString, QString> m_planVersionNumbers;
    bool m_modSearchRunning = false;
    QString m_modStatus;
    QString m_modError;

    bool m_loaderInstallerLogAvailable = false;
    QString m_loaderInstallerLog;
    bool m_downloadActive = false;
    double m_downloadProgress = 0.0;
    QString m_downloadTitle;
    QString m_downloadDetail;
    bool m_downloadPaused = false;
    qint64 m_downloadSpeed = 0;
    qint64 m_downloadEta = -1;

    QString m_activeInstanceId;
    QVariantMap m_activeInstance;
    QString m_installError;
    bool m_installCanceled = false;
    QString m_launchError;
    QString m_statusMessage;
    QString m_gameLogText;
    QString m_gameLogLevel = QStringLiteral("ALL");
    QVariantList m_modpackResults;
    bool m_modpackSearchRunning = false;
    QVariantList m_modpackUpdates;
    bool m_modpackUpdateRunning = false;
    QHash<QString, QHash<QString, QVariantMap>> m_modpackUpdateInstances; // projectId -> instanceId -> row
    QHash<QString, ModrinthVersion> m_modpackNewest;
    QVariantList m_modpackCollectedRows;
    QString m_modpackInstallProjectId;
    QString m_modpackInstallName;
    ModrinthVersion m_modpackInstallVersion;
    QString m_modpackInstallVersionId;
    DownloadManager *m_modpackDownload = nullptr;
    bool m_modpackDownloadIsUpdate = false;
    QString m_modpackUpdateInstanceId;
    QString m_pendingModpackProjectId;
    QString m_pendingModpackVersionId;
    QString m_pendingModpackVersionNumber;
    QString m_pendingModpackProjectName;
    QVariantList m_modNotices;
    QVariantList m_modDependencyTree;
    QStringList m_missingDependencyQueue;
    QString m_missingDependencyInstanceId;
    QVariantList m_contentUpdates;
    bool m_contentUpdateRunning = false;
    QHash<QString, QVariantMap> m_contentSourcesPending; // projectId -> pending row
    QStringList m_contentUpdateProjects;
    QHash<QString, QVariantMap> m_contentUpdateNewest; // key kind|file -> row
    DownloadManager *m_contentUpdateDownload = nullptr;
    QVariantList m_serverStatuses;
    class ServerPing *m_serverPing = nullptr;
    QStringList m_serverPingQueue;
    bool m_serverPingActive = false;
    QString m_serverPingCurrent;
    QVariantList m_logEntries;
    QVariantList m_crashEntries;
    QString m_selectedLogPath;
    QString m_selectedLogText;
    QStringList m_selectedLogHighlights;
    QVariantList m_selectedLogDiagnosis;
    bool m_logUploadRunning = false;
    QString m_logUploadUrl;
    QString m_logUploadError;
    QNetworkAccessManager *m_logUploadNetwork = nullptr;
    QStringList m_quickInstallOptional;
    // After a manual clear, the view shows only the log lines that are
    // written afterwards: the positions of each source at clear time.
    QHash<QString, qint64> m_gameLogClearLauncher;  // per instance id
    QHash<QString, qint64> m_gameLogClearLatest;
    bool m_launching = false;

    QString m_pendingInstallId;
    QString m_pendingInstallName;
    QString m_pendingInstallVersion;
    QString m_pendingInstallGameDir;
    QString m_pendingInstallLoader;
    QString m_pendingInstallLoaderVersion;
    QString m_pendingInstallJava;
    ModpackInfo m_pendingModpack;
    QString m_pendingModpackInstanceId;
    QString m_pendingModpackName;
    VersionSummary m_pendingSummary;
    bool m_hasPendingSummary = false;
    bool m_installLoaderPending = false;
    // The install whose loader version list was requested; a late answer
    // must not act on the fields of a newer install.
    QString m_installFlowRequestId;

    QString m_pendingLaunchId;
    // Quick Play targets of the launch that is being prepared; consumed
    // (and cleared) when the launch options are built.
    QString m_quickPlaySingleplayer;
    QString m_quickPlayMultiplayer;
    // The instance whose game process is running; it is known until the game
    // exits, long after the pending launch id is cleared.
    QString m_runningInstanceId;
    // An instance that is being repaired before (re)launching it.
    QString m_repairInstanceId;
};
