#include "ui/AppController.h"

#include "core/JsonUtil.h"
#include "core/Paths.h"
#include "core/Settings.h"
#include "core/Format.h"
#include "core/InstanceContent.h"
#include "core/mods/MrpackExport.h"
#include "core/minecraft/DownloadManager.h"
#include "core/Proxy.h"
#include "core/launch/GameLog.h"
#include "core/launch/CrashReports.h"
#include "core/minecraft/ServerPing.h"
#include "core/launch/LaunchBuilder.h"
#include "core/minecraft/VersionMeta.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QApplication>
#include <QDesktopServices>
#include <QLocale>
#include <QRegularExpression>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QNetworkProxy>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QSet>
#include <algorithm>
#include <QTimer>
#include <QUuid>
#include <QUrl>


// The GitHub markdown of a project page is turned into text and HTML by
// core/Format (QTextBrowser cannot draw tables, Format keeps them
// readable as plain rows).


namespace {
QVariantList projectsToRows(const QVector<ModrinthProject> &projects)
{
    QVariantList rows;
    for (const ModrinthProject &project : projects) {
        rows.append(QVariantMap {
            { QStringLiteral("id"), project.id },
            { QStringLiteral("title"), project.title },
            { QStringLiteral("description"), project.description },
            { QStringLiteral("author"), project.author },
            { QStringLiteral("iconUrl"), project.iconUrl },
            { QStringLiteral("categories"), project.categories },
            { QStringLiteral("downloads"), project.downloads },
        });
    }
    return rows;
}
} // namespace

AppController::AppController(QObject *parent)
    : QObject(parent)
    , m_settings(new Settings(this))
    , m_instances(new InstanceManager(this))
    , m_versions(new VersionCatalog(this))
    , m_java(new JavaDetector(this))
    , m_accounts(new AccountManager(this))
    , m_installer(new VersionInstaller(this))
    , m_game(new GameLauncher(this))
    , m_modrinth(new ModrinthApi(this))
    , m_mods(new ModManager(this))
    , m_loaders(new LoaderManager(this))
    , m_modpacks(new ModpackInstaller(this))
    , m_installLoaders(new LoaderManager(this))
    , m_installFlowLoaders(new LoaderManager(this))
    , m_transfers(new InstanceTransfer(this))
{
    cleanupStagingDirectories();

    m_mods->setApi(m_modrinth);
    m_serverPing = new ServerPing(this);
    connect(m_serverPing, &ServerPing::finished, this,
            [this](const QString &address, const QVariantMap &status) {
                bool replaced = false;
                for (QVariant &value : m_serverStatuses) {
                    QVariantMap row = value.toMap();
                    if (row.value(QStringLiteral("address")).toString()
                            .compare(address, Qt::CaseInsensitive) == 0) {
                        row = status;
                        row.insert(QStringLiteral("address"), address);
                        value = row;
                        replaced = true;
                        break;
                    }
                }
                if (!replaced) {
                    QVariantMap row = status;
                    row.insert(QStringLiteral("address"), address);
                    m_serverStatuses.append(row);
                }
                emit serverStatusesChanged();
                m_serverPingActive = false;
                m_serverPingCurrent.clear();
                startNextServerPing();
            });
    m_logUploadNetwork = new QNetworkAccessManager(this);
    DownloadManager::setDefaultConcurrency(m_settings->downloadConcurrency());
    connect(m_settings, &Settings::downloadConcurrencyChanged, this, [this] {
        DownloadManager::setDefaultConcurrency(m_settings->downloadConcurrency());
    });
    m_translator = new QTranslator(this);

    // Every download of the launcher reports its progress here, so that one
    // bar can show all of them.
    connect(m_installer, &VersionInstaller::runningChanged, this, &AppController::updateDownloadState);
    connect(m_installer, &VersionInstaller::progressChanged, this, &AppController::updateDownloadState);
    connect(m_installer, &VersionInstaller::stageChanged, this, &AppController::updateDownloadState);
    connect(m_installer, &VersionInstaller::detailChanged, this, &AppController::updateDownloadState);
    connect(m_mods, &ModManager::busyChanged, this, &AppController::updateDownloadState);
    connect(m_mods, &ModManager::progressChanged, this, &AppController::updateDownloadState);
    connect(m_mods, &ModManager::statusChanged, this, &AppController::updateDownloadState);
    connect(m_loaders, &LoaderManager::busyChanged, this, &AppController::updateDownloadState);
    connect(m_loaders, &LoaderManager::progressChanged, this, &AppController::updateDownloadState);
    connect(m_loaders, &LoaderManager::statusChanged, this, &AppController::updateDownloadState);
    // The loader installation of the new-instance flow reports to the same
    // bar (Forge and NeoForge download an installer and run it).
    connect(m_installFlowLoaders, &LoaderManager::busyChanged, this,
            &AppController::updateDownloadState);
    connect(m_installFlowLoaders, &LoaderManager::progressChanged, this,
            &AppController::updateDownloadState);
    connect(m_installFlowLoaders, &LoaderManager::statusChanged, this,
            &AppController::updateDownloadState);
    connect(m_modpacks, &ModpackInstaller::runningChanged, this, &AppController::updateDownloadState);
    connect(m_modpacks, &ModpackInstaller::progressChanged, this, &AppController::updateDownloadState);
    connect(m_modpacks, &ModpackInstaller::statusChanged, this, &AppController::updateDownloadState);
    connect(m_transfers, &InstanceTransfer::runningChanged, this, &AppController::updateDownloadState);
    connect(m_transfers, &InstanceTransfer::progressChanged, this, &AppController::updateDownloadState);
    connect(m_transfers, &InstanceTransfer::statusChanged, this, &AppController::updateDownloadState);
    connect(m_accounts, &AccountManager::injectorProgressChanged, this,
            &AppController::updateDownloadState);

    connect(m_settings, &Settings::uiLanguageChanged, this, [this] {
        applyUiLanguage();
    });
    connect(m_settings, &Settings::proxyUrlChanged, this, &AppController::applyProxy);
    applyProxy();

    connect(m_modrinth, &ModrinthApi::searchFinished, this,
            [this](const QString &requestTag, const QVector<ModrinthProject> &projects) {
                // Every search names its purpose; concurrent searches (a
                // user typing while the recommendations load) can never
                // eat each other's responses.
                if (requestTag == QLatin1String("datapackRecommendations")) {
                    m_recommendedDatapacksActive = false;
                    m_recommendedDatapacks = projectsToRows(projects);
                    for (const ModrinthProject &project : projects)
                        m_datapackProjectsById.insert(project.id, project);
                    emit recommendedDatapacksChanged();
                    return;
                }
                if (requestTag == QLatin1String("datapackSearch")) {
                    m_datapackSearchActive = false;
                    m_datapackSearchRunning = false;
                    m_datapackResults = projectsToRows(projects);
                    for (const ModrinthProject &project : projects)
                        m_datapackProjectsById.insert(project.id, project);
                    emit datapackResultsChanged();
                    setModStatus(m_datapackResults.isEmpty()
                                     ? tr("No data packs matched the search.")
                                     : tr("%1 data pack(s) found.")
                                           .arg(m_datapackResults.size()));
                    return;
                }
                if (requestTag == QLatin1String("modRecommendations")) {
                    m_recommendedModsActive = false;
                    m_recommendedMods = projectsToRows(projects);
                    emit recommendedModsChanged();
                    return;
                }
                if (requestTag == QLatin1String("shaderRecommendations")) {
                    m_recommendedShadersActive = false;
                    m_recommendedShaders = projectsToRows(projects);
                    for (const ModrinthProject &project : projects)
                        m_shaderProjectsById.insert(project.id, project);
                    emit recommendedShadersChanged();
                    return;
                }
                if (requestTag == QLatin1String("shaderSearch")) {
                    m_shaderSearchActive = false;
                    m_shaderSearchRunning = false;
                    m_shaderResults = projectsToRows(projects);
                    for (const ModrinthProject &project : projects)
                        m_shaderProjectsById.insert(project.id, project);
                    emit shaderResultsChanged();
                    setModStatus(m_shaderResults.isEmpty()
                                     ? tr("No shader packs matched the search.")
                                     : tr("%1 shader pack(s) found.")
                                           .arg(m_shaderResults.size()));
                    return;
                }
                if (requestTag == QLatin1String("modpackSearch")) {
                    m_modpackSearchRunning = false;
                    m_modpackResults = projectsToRows(projects);
                    emit modpackResultsChanged();
                    setModStatus(m_modpackResults.isEmpty()
                                     ? tr("No modpacks matched the search.")
                                     : tr("%1 modpack(s) found.").arg(m_modpackResults.size()));
                    return;
                }
                QVariantList results;
                for (const ModrinthProject &project : projects) {
                    QVariantMap map;
                    map.insert(QStringLiteral("id"), project.id);
                    map.insert(QStringLiteral("slug"), project.slug);
                    map.insert(QStringLiteral("title"), project.title);
                    map.insert(QStringLiteral("description"), project.description);
                    map.insert(QStringLiteral("author"), project.author);
                    map.insert(QStringLiteral("iconUrl"), project.iconUrl);
                    map.insert(QStringLiteral("license"), project.license);
                    map.insert(QStringLiteral("categories"), project.categories);
                    map.insert(QStringLiteral("downloads"), project.downloads);
                    map.insert(QStringLiteral("follows"), project.follows);
                    results.append(map);
                }
                m_modResults = results;
                m_modSearchRunning = false;
                emit modResultsChanged();
                emit modSearchRunningChanged();
                setModStatus(results.isEmpty() ? tr("No projects matched the search.")
                                              : tr("%1 project(s) found.").arg(results.size()));
            });
    // Only the version that the user picked in the project page is installed
    // here; the versions of the dependencies are handled by the mod manager.
    connect(m_modrinth, &ModrinthApi::versionFinished, this,            [this](const ModrinthVersion &version) {
                if (m_planAwaitingVersion && version.id == m_planVersionId) {
                    // The plan of the detail view builds from the version the
                    // user picked; nothing installs until it was confirmed.
                    m_planAwaitingVersion = false;
                    buildInstallPlan(version);
                    return;
                }
                if (m_pendingModVersionId.isEmpty() || version.id != m_pendingModVersionId)
                    return;
                m_pendingModVersionId.clear();
                const QString gameDir = m_activeInstance.value(QStringLiteral("gameDir")).toString();
                if (gameDir.isEmpty()) {
                    setModStatus({}, tr("The instance has no game directory."));
                    return;
                }
                m_mods->install(m_activeInstanceId, gameDir, version,
                                m_activeInstance.value(QStringLiteral("versionId")).toString(),
                                {activeInstanceLoader()});
            });
    // The update check asks with projectVersions(); its answers are routed
    // here (the mod manager consumes the same signal for its dependency
    // resolution — the two never run at the same time).
    connect(m_modrinth, &ModrinthApi::projectVersionsFinished, this,
            [this](const QString &projectId, const QVector<ModrinthVersion> &versions) {
                if (m_contentUpdateRunning && m_contentUpdateProjects.contains(projectId)) {
                    m_contentUpdateProjects.removeAll(projectId);
                    if (!versions.isEmpty()) {
                        const ModrinthVersion newest = versions.first();
                        const ModrinthFile *file = newest.primaryFile();
                        for (const QVariant &value : std::as_const(m_contentSourcesPending)) {
                            const QVariantMap source = value.toMap();
                            if (source.value(QStringLiteral("projectId")).toString() != projectId)
                                continue;
                            if (source.value(QStringLiteral("versionId")).toString() == newest.id)
                                continue;
                            if (!file)
                                continue;
                            const QString kind = source.value(QStringLiteral("kind")).toString();
                            const QString relFile = source.value(QStringLiteral("file")).toString();
                            const QString key = kind + QLatin1Char('|') + relFile;
                            QVariantMap row;
                            row.insert(QStringLiteral("kind"), kind);
                            row.insert(QStringLiteral("file"), relFile);
                            row.insert(QStringLiteral("projectId"), projectId);
                            row.insert(QStringLiteral("name"), newest.name);
                            row.insert(QStringLiteral("from"),
                                       source.value(QStringLiteral("versionNumber")).toString());
                            row.insert(QStringLiteral("versionId"), newest.id);
                            row.insert(QStringLiteral("versionNumber"),
                                       newest.versionNumber);
                            row.insert(QStringLiteral("url"), file->url);
                            row.insert(QStringLiteral("sha1"), file->sha1);
                            row.insert(QStringLiteral("size"), file->size);
                            m_contentUpdateNewest.insert(key, row);
                            m_contentUpdates.append(row);
                        }
                    }
                    if (m_contentUpdateProjects.isEmpty())
                        finishContentUpdateCheck();
                    else
                        emit contentUpdatesChanged();
                    return;
                }
                if (m_modpackUpdateRunning && m_modpackUpdateInstances.contains(projectId)) {
                    if (!versions.isEmpty())
                        m_modpackNewest.insert(projectId, versions.first());
                    m_modpackUpdateInstances.remove(projectId);
                    if (m_modpackUpdateInstances.isEmpty())
                        finishModpackUpdateCheck();
                    return;
                }
                if (m_updateCheckActive && m_updateCheckInstalled.contains(projectId))
                    handleUpdateCheckResponse(projectId, versions);
            });
    connect(m_modrinth, &ModrinthApi::versionsFinished, this,
            [this](const QString &projectId, const QVector<ModrinthVersion> &versions) {
                // Responses of the update check are routed by the project
                // id they were asked for; anything else (a late answer of
                // another feature) falls through to the normal routing.
                if (m_updateCheckActive && m_updateCheckInstalled.contains(projectId)) {
                    handleUpdateCheckResponse(projectId, versions);
                    return;
                }
                // The online modpack install waits for its version list.
                if (!m_modpackInstallProjectId.isEmpty()
                    && projectId == m_modpackInstallProjectId) {
                    if (versions.isEmpty()) {
                        m_modpackInstallProjectId.clear();
                        setModStatus({}, tr("No version of this modpack is available."));
                        return;
                    }
                    m_modpackInstallVersion = versions.first();
                    if (!m_modpackUpdateInstanceId.isEmpty())
                        continueModpackUpdateDownload();
                    else
                        continueModpackDownload();
                    return;
                }
                // The data pack install waits for its version list.
                if (!m_datapackInstallProjectId.isEmpty()
                    && projectId == m_datapackInstallProjectId) {
                    if (versions.isEmpty()) {
                        setModStatus({}, tr("No version of this data pack is compatible "
                                            "with the instance."));
                        cancelDatapackInstall();
                        return;
                    }
                    m_datapackInstallVersion = versions.first();
                    startDatapackDownload();
                    return;
                }
                // The shader pack install waits for its version list.
                if (!m_shaderInstallProjectId.isEmpty()
                    && projectId == m_shaderInstallProjectId) {
                    if (versions.isEmpty()) {
                        setModStatus({}, tr("No version of this shader pack is compatible "
                                            "with the instance."));
                        cancelShaderInstall();
                        return;
                    }
                    m_shaderInstallVersion = versions.first();
                    startShaderDownload();
                    return;
                }
                if (versions.isEmpty()) {
                    m_versionsForDetails = false;
                    m_quickInstallProjectId.clear();
                    setModStatus({}, tr("No compatible version of this project was found."));
                    return;
                }
                if (m_versionsForDetails) {
                    // The user picks a version in the detail view; nothing is
                    // installed until one is chosen there. The list belongs to
                    // the project it was asked for.
                    if (!m_detailsProjectId.isEmpty() && projectId != m_detailsProjectId)
                        return;
                    m_versionsForDetails = false;
                    QVariantList list;
                    for (const ModrinthVersion &version : versions) {
                        list.append(QVariantMap {
                            { QStringLiteral("id"), version.id },
                            { QStringLiteral("versionNumber"), version.versionNumber },
                            { QStringLiteral("loaders"), version.loaders },
                            { QStringLiteral("gameVersions"), version.gameVersions },
                            { QStringLiteral("date"), version.datePublished },
                        });
                    }
                    m_modInstallVersions = list;
                    emit modInstallVersionsChanged();
                    return;
                }
                // The quick install only reacts to the project it was started
                // for; a late response of another project must not install
                // anything. The target is the instance of the request, not
                // whatever is selected when the response arrives.
                if (m_quickInstallProjectId.isEmpty() || projectId != m_quickInstallProjectId)
                    return;
                m_quickInstallProjectId.clear();
                const QString gameDir = m_quickInstallTarget.value(
                    QStringLiteral("gameDir")).toString();
                if (gameDir.isEmpty()) {
                    setModStatus({}, tr("The instance has no game directory."));
                    return;
                }
                const QStringList optional = m_quickInstallTarget.value(
                    QStringLiteral("optional")).toStringList();
                m_quickInstallOptional.clear();
                m_mods->install(m_quickInstallTarget.value(QStringLiteral("instanceId")).toString(),
                                gameDir, versions.first(),
                                m_quickInstallTarget.value(QStringLiteral("versionId")).toString(),
                                {m_quickInstallTarget.value(QStringLiteral("loader")).toString()},
                                optional);
            });
    connect(m_modrinth, &ModrinthApi::versionsBulkFinished, this,
            [this](const QString &requestTag, const QVector<ModrinthVersion> &versions) {
                if (requestTag == QLatin1String("mrpackExport")) {
                    finishMrpackExport(versions);
                    return;
                }
                if (m_planVersionsPending.isEmpty())
                    return;
                for (const ModrinthVersion &version : versions)
                    m_planVersionNumbers.insert(version.id, version.versionNumber);
                m_planVersionsPending.clear();
                if (m_planProjectsPending.isEmpty())
                    finalizeInstallPlan();
            });
    connect(m_modrinth, &ModrinthApi::projectsBulkFinished, this,
            [this](const QString &requestTag, const QVector<ModrinthProject> &projects) {
                if (requestTag == QLatin1String("installedModsMeta")) {
                    for (const ModrinthProject &project : projects)
                        m_modProjectsById.insert(project.id, project);
                    mergeInstalledModsMeta();
                    return;
                }
                // The install plan resolves the dependency titles.
                if (m_planProjectsPending.isEmpty())
                    return;
                for (const ModrinthProject &project : projects)
                    m_planTitles.insert(project.id, project.title);
                m_planProjectsPending.clear();
                if (m_planVersionsPending.isEmpty())
                    finalizeInstallPlan();
            });
    connect(m_modrinth, &ModrinthApi::projectFinished, this,            [this](const ModrinthProject &project) {
                QVariantMap details;
                details.insert(QStringLiteral("id"), project.id);
                details.insert(QStringLiteral("slug"), project.slug);
                details.insert(QStringLiteral("title"), project.title);
                details.insert(QStringLiteral("description"), project.description);
                details.insert(QStringLiteral("body"),
                               Format::markdownToPlainText(project.body));
                details.insert(QStringLiteral("bodyHtml"),
                               Format::markdownToHtml(project.body));
                details.insert(QStringLiteral("author"), project.author);
                details.insert(QStringLiteral("iconUrl"), project.iconUrl);
                details.insert(QStringLiteral("license"), project.license);
                details.insert(QStringLiteral("categories"), project.categories);
                details.insert(QStringLiteral("gameVersions"), project.gameVersions);
                details.insert(QStringLiteral("loaders"), project.loaders);
                details.insert(QStringLiteral("downloads"), project.downloads);
                details.insert(QStringLiteral("follows"), project.follows);
                details.insert(QStringLiteral("issuesUrl"), project.issuesUrl);
                details.insert(QStringLiteral("sourceUrl"), project.sourceUrl);
                details.insert(QStringLiteral("gallery"), project.gallery);
                details.insert(QStringLiteral("team"), project.team);
                m_modDetails = details;
                emit modDetailsChanged();
            });
    connect(m_modrinth, &ModrinthApi::failed, this,
            [this](const QString &error, const QString &request) {
        // One project of the update check that could not be resolved (a
        // removed project answers 404, for example) is skipped; the check
        // continues with the rest.
        if (m_updateCheckActive && request.startsWith(
                QStringLiteral("projectVersions:"))) {
            if (m_updateCheckPending > 0)
                --m_updateCheckPending;
            finishUpdateCheck();
            return;
        }
        // The metadata of the installed mods is passive as well: a failed
        // fetch keeps the plain rows (title and version still show).
        if (request == QLatin1String("installedModsMeta"))
            return;
        // Recommendations are passive; a failed fetch simply leaves the
        // card empty instead of showing an error.
        if (request == QLatin1String("datapackRecommendations")) {
            m_recommendedDatapacksActive = false;
            return;
        }
        if (request == QLatin1String("datapackSearch")) {
            m_datapackSearchActive = false;
            m_datapackSearchRunning = false;
            emit datapackResultsChanged();
            setModStatus({}, error);
            return;
        }
        if (request == QLatin1String("modRecommendations")) {
            m_recommendedModsActive = false;
            return;
        }
        if (request == QLatin1String("shaderRecommendations")) {
            m_recommendedShadersActive = false;
            return;
        }
        if (request == QLatin1String("shaderSearch")) {
            m_shaderSearchActive = false;
            m_shaderSearchRunning = false;
            emit shaderResultsChanged();
            setModStatus({}, error);
            return;
        }
        if (request == QLatin1String("modpackSearch")) {
            m_modpackSearchRunning = false;
            emit modpackResultsChanged();
            setModStatus({}, error);
            return;
        }
        if (request.startsWith(QStringLiteral("versions:"))) {
            const QString projectId = request.mid(QStringLiteral("versions:").size());
            if (projectId == m_modpackInstallProjectId) {
                m_modpackInstallProjectId.clear();
                setModStatus({}, error);
                return;
            }
        }
        if (request.startsWith(QStringLiteral("projectVersions:"))) {
            const QString projectId = request.mid(QStringLiteral("projectVersions:").size());
            if (m_contentUpdateRunning && m_contentUpdateProjects.contains(projectId)) {
                m_contentUpdateProjects.removeAll(projectId);
                if (m_contentUpdateProjects.isEmpty())
                    finishContentUpdateCheck();
                else
                    emit contentUpdatesChanged();
                return;
            }
            if (m_modpackUpdateRunning && m_modpackUpdateInstances.contains(projectId)) {
                m_modpackUpdateInstances.remove(projectId);
                if (m_modpackUpdateInstances.isEmpty())
                    finishModpackUpdateCheck();
                return;
            }
        }
        m_modSearchRunning = false;
        emit modSearchRunningChanged();
        setModStatus({}, error);
        // A failed lookup of the installation plan: the dialog never opens
        // and the user can click the install button again.
        if (m_planAwaitingVersion || !m_planVersionsPending.isEmpty()
            || !m_planProjectsPending.isEmpty()) {
            cancelInstallPlan();
        }
    });

    connect(m_mods, &ModManager::logMessage, this, &AppController::setStatusMessage);
    connect(m_mods, &ModManager::installedChanged, this, [this] {
        refreshModsForActiveInstance();
        updateModNotices();
    });
    connect(m_mods, &ModManager::statusChanged, this, [this] {
        setModStatus(m_mods->status(), m_mods->error());
    });
    connect(m_mods, &ModManager::errorChanged, this, [this] {
        setModStatus(m_mods->status(), m_mods->error());
    });
    connect(m_mods, &ModManager::finished, this, [this](const QString &) {
        refreshModsForActiveInstance();
        setModStatus(tr("Mods installed."));
        // The "update all" run continues with the next outdated mod.
        if (m_updateAllRunning) {
            if (!m_updateQueue.isEmpty()) {
                updateMod(m_updateQueue.takeFirst());
            } else {
                m_updateAllRunning = false;
                setStatusMessage(tr("All mods are up to date."));
                checkModUpdates();
            }
        }
        else if (!m_missingDependencyQueue.isEmpty()
                 && m_missingDependencyInstanceId == m_activeInstanceId
                 && !m_mods->isBusy()) {
            installMod(m_missingDependencyQueue.takeFirst());
        } else if (m_missingDependencyInstanceId == m_activeInstanceId) {
            m_missingDependencyInstanceId.clear();
        }
    });
    connect(m_mods, &ModManager::failed, this, [this](const QString &error) {
        setModStatus({}, error);
        // Do not let a failed dependency of the one-click missing-dependency
        // run leave a stale queue behind.
        m_missingDependencyQueue.clear();
        m_missingDependencyInstanceId.clear();
        // A failed install must not stall the "update all" run either.
        if (m_updateAllRunning) {
            if (!m_updateQueue.isEmpty()) {
                updateMod(m_updateQueue.takeFirst());
            } else {
                m_updateAllRunning = false;
                checkModUpdates();
            }
        }
    });

    connect(m_loaders, &LoaderManager::logMessage, this, &AppController::setStatusMessage);
    connect(m_loaders, &LoaderManager::statusChanged, this, [this] {
        setModStatus(m_loaders->status(), m_loaders->error());
    });
    connect(m_loaders, &LoaderManager::errorChanged, this, [this] {
        setModStatus(m_loaders->status(), m_loaders->error());
    });
    connect(m_loaders, &LoaderManager::installerLogChanged, this,
            &AppController::updateLoaderInstallerLog);
    // The log of an earlier installation is shown as well.
    QTimer::singleShot(0, this, &AppController::updateLoaderInstallerLog);
    connect(m_loaders, &LoaderManager::failed, this, [this] {
        updateLoaderInstallerLog();
    });
    connect(m_loaders, &LoaderManager::versionsReady, this,
            [this](const QString &type, const QVariantList &versions) {
                m_loaderVersions = versions;
                emit loaderVersionsChanged();
                setModStatus(tr("%1 loader versions available.").arg(type));
            });

    // The installation of a new instance uses its own loader manager, so that
    // the requests of the mod page cannot interfere with it.
    connect(m_installFlowLoaders, &LoaderManager::versionsReady, this,
            [this](const QString &type, const QVariantList &versions) {
                m_installLoaderPending = false;
                // A late answer belongs to the install that asked for it; the
                // pending fields may already describe a different install.
                if (m_installFlowRequestId != m_pendingInstallId
                    || type != m_pendingInstallLoader)
                    return;
                if (versions.isEmpty()) {
                    setModStatus({}, tr("No %1 loader version is available for Minecraft %2. "
                                        "Snapshot versions usually have no loader release.")
                                             .arg(type, m_pendingInstallVersion));
                    return;
                }
                // The version that was picked in the dialog wins; without
                // one the newest stable release is used.
                QString chosen = m_pendingInstallLoaderVersion;
                if (chosen.isEmpty()) {
                    chosen = versions.first().toMap().value(QStringLiteral("version")).toString();
                    for (const QVariant &value : versions) {
                        const QVariantMap map = value.toMap();
                        if (map.value(QStringLiteral("stable")).toBool()) {
                            chosen = map.value(QStringLiteral("version")).toString();
                            break;
                        }
                    }
                } else {
                    bool known = false;
                    for (const QVariant &value : versions) {
                        if (value.toMap().value(QStringLiteral("version")).toString() == chosen) {
                            known = true;
                            break;
                        }
                    }
                    if (!known) {
                        setModStatus({}, tr("The loader version %1 is not available for "
                                            "Minecraft %2.")
                                         .arg(chosen, m_pendingInstallVersion));
                        return;
                    }
                }
                setStatusMessage(tr("Installing the %1 loader %2…").arg(type, chosen));
                m_installFlowLoaders->install(type, m_pendingInstallVersion, chosen,
                                              m_pendingInstallId, m_pendingInstallGameDir,
                                              m_pendingInstallJava);
            });

    const auto loaderFinished = [this](LoaderManager *manager, const QString &instanceId) {
        m_instances->setLoader(instanceId, manager->type(), manager->loaderVersion(),
                               manager->launchVersionId());
        updateActiveInstance();
        refreshModsForActiveInstance();
        setModStatus(tr("%1 %2 installed.").arg(manager->type(), manager->loaderVersion()));
    };
    connect(m_loaders, &LoaderManager::finished, this,
            [this, loaderFinished](const QString &instanceId) {
                loaderFinished(m_loaders, instanceId);

        // A modpack import continues once its loader is in place — but only
        // on the instance the import belongs to; the loader manager serves
        // every instance of the mod page.
        if (!m_pendingModpack.isEmpty() && instanceId == m_pendingModpackInstanceId) {
            const ModpackInfo pack = m_pendingModpack;
            const QVariantMap instance = m_instances->findById(instanceId);
            const QString gameDir = instance.value(QStringLiteral("gameDir")).toString();
            if (!gameDir.isEmpty()) {
                m_modpacks->install(pack, instanceId, gameDir);
            } else {
                m_pendingModpack = {};
                m_pendingModpackInstanceId.clear();
            }
        }
    });
    connect(m_installFlowLoaders, &LoaderManager::finished, this,
            [this, loaderFinished](const QString &instanceId) {
                loaderFinished(m_installFlowLoaders, instanceId);
            });
    connect(m_installFlowLoaders, &LoaderManager::failed, this, [this](const QString &error) {
        setModStatus({}, error);
    });
    connect(m_loaders, &LoaderManager::failed, this, [this](const QString &error) {
        // A modpack import cannot continue without its loader.
        m_pendingModpack = {};
        m_pendingModpackInstanceId.clear();
        m_pendingModpackName.clear();
        m_pendingModpackProjectId.clear();
        m_pendingModpackVersionId.clear();
        m_pendingModpackVersionNumber.clear();
        setModStatus({}, error);
    });
    connect(m_modpacks, &ModpackInstaller::logMessage, this, &AppController::setStatusMessage);
    connect(m_modpacks, &ModpackInstaller::statusChanged, this, [this] {
        setModStatus(m_modpacks->status(), m_modpacks->error());
    });
    connect(m_modpacks, &ModpackInstaller::errorChanged, this, [this] {
        setModStatus(m_modpacks->status(), m_modpacks->error());
    });
    connect(m_modpacks, &ModpackInstaller::finished, this, [this](const QString &instanceId) {
        m_pendingModpack = {};
        m_pendingModpackInstanceId.clear();
        if (!m_modpackUpdateInstanceId.isEmpty() && instanceId == m_modpackUpdateInstanceId) {
            m_instances->setModpackInfo(instanceId, m_modpackInstallProjectId,
                                        m_modpackInstallVersionId,
                                        m_modpackInstallVersion.versionNumber,
                                        m_modpackInstallVersion.name);
            m_modpackUpdateInstanceId.clear();
            m_modpackInstallProjectId.clear();
        }
        m_modpackDownloadIsUpdate = false;
        setModStatus(tr("The modpack was imported."));
        updateActiveInstance();
        refreshModsForActiveInstance();
        refreshLogBrowser();
    });
    connect(m_modpacks, &ModpackInstaller::failed, this, [this](const QString &error) {
        // The import is over; a pending pack must not spill into a later
        // loader installation of an unrelated instance.
        m_pendingModpack = {};
        m_pendingModpackInstanceId.clear();
        m_pendingModpackName.clear();
        setModStatus({}, error);
    });

    connect(m_transfers, &InstanceTransfer::logMessage, this, &AppController::setStatusMessage);
    connect(m_transfers, &InstanceTransfer::statusChanged, this,
            &AppController::transferProgressChanged);
    connect(m_transfers, &InstanceTransfer::progressChanged, this,
            &AppController::transferProgressChanged);
    connect(m_transfers, &InstanceTransfer::failed, this, [this](const QString &error) {
        setStatusMessage(error);
        setModStatus({}, error);
    });
    connect(m_transfers, &InstanceTransfer::finished, this, [this](const QString &instanceId) {
        m_instances->reload();
        m_settings->setLastInstanceId(instanceId);
        updateActiveInstance();
        setStatusMessage(tr("The instance is ready."));
        setModStatus(tr("The instance is ready."));
    });

    connect(m_settings, &Settings::lastInstanceIdChanged, this,
            &AppController::updateActiveInstance);
    connect(m_instances, &InstanceManager::countChanged, this, [this] {
        updateActiveInstance();
        updateJavaStatus();
    });
    connect(m_instances, &InstanceManager::instanceRemoved, this,
            [this](const QString &) { updateActiveInstance(); });

    connect(m_settings, &Settings::javaPathChanged, this, [this] {
        m_java->detect(m_settings->javaPath());
        updateJavaStatus();
    });
    connect(m_settings, &Settings::effectiveClientIdChanged, this, [this] {
        m_accounts->setClientIdConfigured(!effectiveClientId().isEmpty());
    });
    m_accounts->setClientIdConfigured(!effectiveClientId().isEmpty());

    connect(m_java, &JavaDetector::installationsChanged, this,
            &AppController::updateJavaStatus);
    connect(m_java, &JavaDetector::detectingChanged, this, &AppController::updateJavaStatus);
    connect(m_java, &JavaDetector::errorChanged, this, &AppController::updateJavaStatus);
    connect(m_java, &JavaDetector::detectionFinished, this, &AppController::updateJavaStatus);

    // The loader versions of the install dialog use a separate loader manager
    // so that they do not interfere with the mod page.
    connect(m_installLoaders, &LoaderManager::versionsReady, this,
            [this](const QString &type, const QVariantList &versions) {
                m_installLoaderVersions = versions;
                emit installLoaderVersionsChanged();
                if (versions.isEmpty()) {
                    setModStatus({}, tr("No %1 loader version is available for this Minecraft "
                                        "version.").arg(type));
                }
            });
    connect(m_installLoaders, &LoaderManager::failed, this, [this](const QString &error) {
        setModStatus({}, error);
    });

    connect(m_installer, &VersionInstaller::finished, this, [this](const QString &instanceId) {
        // A repair finished: retry the launch that triggered it.
        if (!m_repairInstanceId.isEmpty() && instanceId == m_repairInstanceId) {
            const QString id = m_repairInstanceId;
            m_repairInstanceId.clear();
            m_launching = false;
            emit launchingChanged();
            setStatusMessage(tr("The files of Minecraft are complete again."));
            m_game->logSystem(tr("The files of Minecraft are complete again."));
            playInstance(id);
            return;
        }
        if (instanceId != m_pendingInstallId)
            return;
        QString error;
        const QString created = m_instances->createInstance(
            m_pendingInstallId, m_pendingInstallName, m_pendingInstallVersion,
            m_pendingSummary.type, m_pendingInstallGameDir, &error);
        if (created.isEmpty()) {
            setInstallError(error.isEmpty() ? tr("Could not create the instance.") : error);
            return;
        }

        QFile::remove(QDir(Paths::instanceDir(created))
                          .filePath(QStringLiteral(".veyra-installing")));
        m_hasPendingSummary = false;
        m_pendingSummary = {};
        m_settings->setLastInstanceId(created);
        updateActiveInstance();
        setInstallError({});
        if (m_installCanceled) {
            m_installCanceled = false;
            emit installCanceledChanged();
        }
        setStatusMessage(tr("Minecraft %1 is installed.").arg(m_pendingInstallVersion));
        emit installCompleted(created);

        m_pendingInstallJava = javaForInstance(created);

        // Remember where an online modpack came from so updates can be
        // offered later. Local imports keep the pack name and version from
        // their embedded modrinth.index.json, but have no project for updates.
        if (!m_pendingModpackProjectId.isEmpty()) {
            m_instances->setModpackInfo(created, m_pendingModpackProjectId,
                                        m_pendingModpackVersionId,
                                        m_pendingModpackVersionNumber,
                                        m_pendingModpackProjectName);
            m_pendingModpackProjectId.clear();
            m_pendingModpackVersionId.clear();
            m_pendingModpackVersionNumber.clear();
            m_pendingModpackProjectName.clear();
        } else if (!m_pendingModpack.isEmpty()) {
            m_instances->setModpackInfo(created, QString(), m_pendingModpack.versionId,
                                        m_pendingModpack.versionId, m_pendingModpack.name);
        }

        // A modpack import installs its own loader and then its files.
        if (!m_pendingModpack.isEmpty()) {
            const ModpackInfo pack = m_pendingModpack;
            m_pendingModpackInstanceId = created;
            if (!pack.loaderType.isEmpty() && !pack.loaderVersion.isEmpty()) {
                setStatusMessage(tr("Installing the %1 loader…").arg(pack.loaderType));
                m_loaders->install(pack.loaderType, pack.minecraftVersion, pack.loaderVersion,
                                   created, m_pendingInstallGameDir, m_pendingInstallJava);
            } else {
                m_modpacks->install(pack, created, m_pendingInstallGameDir);
            }
            return;
        }

        // Install the requested mod loader into the new instance.
        if (!m_pendingInstallLoader.isEmpty()) {
            setStatusMessage(tr("Installing the %1 loader…").arg(m_pendingInstallLoader));
            m_installLoaderPending = true;
            m_installFlowRequestId = m_pendingInstallId;
            m_installFlowLoaders->loadVersions(m_pendingInstallLoader, m_pendingInstallVersion);
        }
    });
    connect(m_installer, &VersionInstaller::failed, this, [this](const QString &error) {
        if (!m_repairInstanceId.isEmpty()) {
            m_repairInstanceId.clear();
            failLaunch(tr("The repair of the instance failed: %1").arg(error));
            return;
        }
        // The Minecraft version of a modpack could not be installed; the
        // import is over.
        m_pendingModpack = {};
        m_pendingModpackInstanceId.clear();
        m_pendingModpackName.clear();
        setInstallError(error);
        setStatusMessage(tr("Installation failed."));
    });
    connect(m_installer, &VersionInstaller::canceled, this, [this] {
        if (!m_repairInstanceId.isEmpty()) {
            m_repairInstanceId.clear();
            failLaunch(tr("The repair of the instance was canceled."));
            return;
        }
        m_pendingModpack = {};
        m_pendingModpackInstanceId.clear();
        m_pendingModpackName.clear();
        m_installCanceled = true;
        emit installCanceledChanged();
        setStatusMessage(tr("Installation canceled. Partial files are kept for retrying."));
    });
    connect(m_installer, &VersionInstaller::logMessage, this, [this](const QString &message) {
        // During a repair the installer progress belongs into the launch log;
        // the messages never contain session data.
        if (!m_repairInstanceId.isEmpty())
            m_game->logSystem(message);
    });

    connect(m_accounts, &AccountManager::credentialsReady, this,
            [this](const AuthResult &result) { continueLaunch(result); });
    connect(m_accounts, &AccountManager::launchPreparationFailed, this,
            [this](const QString &error) { failLaunch(error); });
    connect(m_accounts, &AccountManager::accountChanged, this, [this] {
        emit statusMessageChanged();
    });
    // While a launch is being prepared the status of the account (token
    // renewal for example) is the interesting part.
    connect(m_accounts, &AccountManager::statusChanged, this, [this] {
        const QString status = m_accounts->status();
        if (m_launching && !status.isEmpty())
            setStatusMessage(status);
    });

    // The log of the game is refreshed while it runs.
    m_logTimer = new QTimer(this);
    m_logTimer->setInterval(1500);
    connect(m_logTimer, &QTimer::timeout, this, &AppController::updateGameLog);

    // Periodically check for mod updates when the option is enabled.
    m_modUpdateTimer = new QTimer(this);
    m_modUpdateTimer->setInterval(60 * 1000);
    connect(m_modUpdateTimer, &QTimer::timeout, this, [this] {
        if (!m_settings->scheduledModUpdates() || m_activeInstanceId.isEmpty()
            || m_updateCheckActive || m_mods->isBusy()) {
            return;
        }
        const qint64 intervalMs = qint64(qMax(1, m_settings->modUpdateIntervalHours()))
                                  * 3600 * 1000;
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        const qint64 last = m_settings->lastModUpdateCheck();
        if (last > 0 && now - last < intervalMs)
            return;
        m_settings->setLastModUpdateCheck(now);
        checkModUpdates();
    });
    m_modUpdateTimer->start();

    connect(m_game, &GameLauncher::runningChanged, this, [this] {
        emit gameRunningChanged();
        if (m_game->isRunning()) {
            m_launching = false;
            emit launchingChanged();
            m_logTimer->start();
            // The instance of this run is remembered separately: the pending
            // id is cleared the moment the game starts, but "which instance
            // is running" has to stay known until it exits.
            m_runningInstanceId = m_pendingLaunchId;
            if (!m_pendingLaunchId.isEmpty()) {
                m_instances->markPlayed(m_pendingLaunchId);
                updateActiveInstance();
                setStatusMessage(tr("Minecraft is running."));
                m_pendingLaunchId.clear();
            }
        } else {
            m_runningInstanceId.clear();
        }
    });
    connect(m_game, &GameLauncher::startFailed, this, [this](const QString &error) {
        failLaunch(error);
    });
    connect(m_game, &GameLauncher::finished, this,
            [this](int exitCode, bool normalExit) {
                // The timer only follows a running game; the last part of
                // the log is read directly from the closed files.
                m_logTimer->stop();
                updateGameLog();
                m_pendingLaunchId.clear();
                m_runningInstanceId.clear();
                m_launching = false;
                emit launchingChanged();
                if (!normalExit) {
                    setLaunchError(tr("Minecraft exited with code %1. See the launch log for details.")
                                       .arg(exitCode));
                    setStatusMessage(tr("Minecraft exited with an error."));
                } else {
                    setLaunchError({});
                    setStatusMessage(tr("Minecraft exited."));
                }
            });
    connect(m_game, &GameLauncher::stateTextChanged, this, [this] {
        if (!m_game->isRunning())
            emit statusMessageChanged();
    });

    updateActiveInstance();
    updateJavaStatus();
    m_versions->ensureLoaded();
    QTimer::singleShot(0, this, [this] { m_java->detect(m_settings->javaPath()); });
}

QString AppController::appVersion() const
{
    return QStringLiteral(VEYRA_VERSION);
}

QString AppController::javaSummary() const
{
    const QVariantList installations = m_java->installations();
    const QString selectedPath = m_settings->javaPath();

    if (!selectedPath.isEmpty()) {
        for (const QVariant &value : installations) {
            const QVariantMap map = value.toMap();
            if (QFileInfo(map.value(QStringLiteral("path")).toString()).absoluteFilePath()
                != QFileInfo(selectedPath).absoluteFilePath()) {
                continue;
            }
            if (map.value(QStringLiteral("valid")).toBool())
                return tr("%1 (selected)").arg(map.value(QStringLiteral("label")).toString());
            return tr("Selected Java is unusable");
        }
        return m_java->isDetecting() ? tr("Checking selected Java…")
                                     : tr("Selected Java was not detected");
    }

    for (const QVariant &value : installations) {
        const QVariantMap map = value.toMap();
        if (map.value(QStringLiteral("valid")).toBool())
            return tr("%1 · Automatic").arg(map.value(QStringLiteral("label")).toString());
    }

    if (m_java->isDetecting())
        return tr("Detecting Java…");
    if (!m_java->error().isEmpty())
        return tr("No usable Java found");
    return tr("No Java detected");
}

QString AppController::javaDetail() const
{
    if (m_java->isDetecting())
        return tr("Scanning PATH, JAVA_HOME and system Java installations…");

    int valid = 0;
    int invalid = 0;
    for (const QVariant &value : m_java->installations()) {
        if (value.toMap().value(QStringLiteral("valid")).toBool())
            ++valid;
        else
            ++invalid;
    }
    if (valid == 0 && invalid == 0)
        return m_java->error().isEmpty() ? tr("No Java installations found.") : m_java->error();

    if (invalid > 0)
        return tr("%1 usable and %2 unusable Java installation(s).").arg(valid).arg(invalid);
    return tr("%1 Java installation(s) detected.").arg(valid);
}

bool AppController::javaReady() const
{
    if (!m_settings->javaPath().isEmpty()) {
        for (const QVariant &value : m_java->installations()) {
            const QVariantMap map = value.toMap();
            if (QFileInfo(map.value(QStringLiteral("path")).toString()).absoluteFilePath()
                == QFileInfo(m_settings->javaPath()).absoluteFilePath()) {
                return map.value(QStringLiteral("valid")).toBool();
            }
        }
        return false;
    }

    for (const QVariant &value : m_java->installations()) {
        if (value.toMap().value(QStringLiteral("valid")).toBool())
            return true;
    }
    return false;
}

QVariantMap AppController::activeInstanceJava() const
{
    if (m_activeInstance.isEmpty()) {
        return {
            {QStringLiteral("summary"), javaSummary()},
            {QStringLiteral("detail"), javaDetail()},
            {QStringLiteral("ready"), javaReady()},
            {QStringLiteral("requiredMajor"), 0},
            {QStringLiteral("path"), QString()},
        };
    }

    VersionMeta meta;
    QString error;
    if (!loadMetaForInstance(m_activeInstance, &meta, &error)) {
        return {
            {QStringLiteral("summary"), tr("Java requirement unavailable")},
            {QStringLiteral("detail"), error},
            {QStringLiteral("ready"), false},
            {QStringLiteral("requiredMajor"), 0},
            {QStringLiteral("path"), QString()},
        };
    }

    const int required = meta.javaMajorVersion > 0 ? meta.javaMajorVersion : 8;
    const QString path = findJavaForMajor(required, &error);
    if (path.isEmpty()) {
        return {
            {QStringLiteral("summary"), tr("Java %1 required").arg(required)},
            {QStringLiteral("detail"), error},
            {QStringLiteral("ready"), false},
            {QStringLiteral("requiredMajor"), required},
            {QStringLiteral("path"), QString()},
        };
    }

    QString label;
    for (const JavaInfo &info : m_java->detected()) {
        if (info.valid && QFileInfo(info.path).absoluteFilePath()
                              == QFileInfo(path).absoluteFilePath()) {
            label = info.label();
            break;
        }
    }
    if (label.isEmpty())
        label = tr("Java %1").arg(required);

    return {
        {QStringLiteral("summary"), label},
        {QStringLiteral("detail"),
         tr("Minecraft %1 requires Java %2 or newer.").arg(meta.id).arg(required)},
        {QStringLiteral("ready"), true},
        {QStringLiteral("requiredMajor"), required},
        {QStringLiteral("path"), path},
    };
}

bool AppController::gameRunning() const
{
    return m_game->isRunning();
}

void AppController::updateActiveInstance()
{
    QString id = m_settings->lastInstanceId();
    QVariantMap instance = m_instances->findById(id);

    if (instance.isEmpty() && m_instances->count() > 0) {
        id = m_instances->ids().value(0);
        instance = m_instances->findById(id);
        if (!instance.isEmpty())
            m_settings->setLastInstanceId(id);
    }

    if (id == m_activeInstanceId && instance == m_activeInstance)
        return;
    m_activeInstanceId = id;
    m_activeInstance = instance;
    // The loader manager needs the game directory to find the installer log.
    m_loaders->setGameDir(instance.value(QStringLiteral("gameDir")).toString());
    emit activeInstanceChanged();
    emit activeInstanceJavaChanged();
    refreshModsForActiveInstance();
    // The log of the last run is shown right away.
    updateGameLog();
    refreshLogBrowser();
}

void AppController::selectInstance(const QString &id)
{
    if (m_instances->findById(id).isEmpty())
        return;
    m_settings->setLastInstanceId(id);
    updateActiveInstance();
}

void AppController::updateJavaStatus()
{
    emit javaStatusChanged();
    emit activeInstanceJavaChanged();
}

void AppController::startInstall(const QString &versionId, const QString &instanceName,
                                 const QString &loaderType, const QString &loaderVersion)
{
    if (m_installer->isRunning())
        return;

    m_versions->ensureLoaded();
    const VersionSummary *summary = m_versions->find(versionId);
    if (!summary) {
        setInstallError(tr("The version list is not ready or version %1 is unknown. "
                           "Refresh the version list and try again.")
                            .arg(versionId));
        return;
    }

    const QString name = instanceName.trimmed().isEmpty()
        ? tr("Minecraft %1").arg(versionId)
        : instanceName.trimmed();
    const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const QString gameDir = Paths::gameDirForName(Paths::uniqueGameDirName(name));

    m_pendingInstallId = id;
    m_pendingInstallName = name;
    m_pendingInstallVersion = summary->id;
    m_pendingInstallGameDir = gameDir;
    m_pendingInstallLoader = loaderType.trimmed().toLower();
    m_pendingInstallLoaderVersion = loaderVersion.trimmed();
    m_pendingSummary = *summary;
    m_hasPendingSummary = true;

    setInstallError({});
    if (m_installCanceled) {
        m_installCanceled = false;
        emit installCanceledChanged();
    }
    setStatusMessage(tr("Installing Minecraft %1…").arg(summary->id));
    emit installStarted();
    m_installer->install(*summary, id);
}

void AppController::retryInstall()
{
    if (m_installer->isRunning() || !m_hasPendingSummary)
        return;

    setInstallError({});
    if (m_installCanceled) {
        m_installCanceled = false;
        emit installCanceledChanged();
    }
    setStatusMessage(tr("Retrying Minecraft %1 installation…").arg(m_pendingInstallVersion));
    emit installStarted();
    m_installer->install(m_pendingSummary, m_pendingInstallId);
}

void AppController::cancelInstall()
{
    if (m_installer->isRunning())
        m_installer->cancel();
}

bool AppController::removeInstance(const QString &id)
{
    if (m_game->isRunning() && m_runningInstanceId == id) {
        setStatusMessage(tr("Stop Minecraft before removing this instance."));
        return false;
    }
    if (m_pendingInstallId == id && m_installer->isRunning()) {
        setStatusMessage(tr("Cancel the installation before removing this instance."));
        return false;
    }

    const QString gameDir =
        m_instances->findById(id).value(QStringLiteral("gameDir")).toString();
    if (!m_instances->removeInstance(id, true)) {
        setStatusMessage(m_instances->lastError());
        return false;
    }

    // The game directory of the instance goes with it (worlds, mods, logs).
    // It is only ever deleted inside the launcher's own versions directory.
    if (!gameDir.isEmpty()) {
        const QString versionsRoot = QDir(Paths::versionsDir()).absolutePath();
        const QString absoluteGameDir = QDir(gameDir).absolutePath();
        if (absoluteGameDir.startsWith(versionsRoot + QDir::separator())
            && absoluteGameDir != versionsRoot) {
            QDir(absoluteGameDir).removeRecursively();
        }
    }

    if (m_settings->lastInstanceId() == id)
        m_settings->setLastInstanceId({});
    updateActiveInstance();
    setStatusMessage(tr("Instance removed."));
    return true;
}

void AppController::ensureVersions()
{
    m_versions->ensureLoaded();
}

void AppController::refreshVersions()
{
    m_versions->refresh();
}

void AppController::detectJava()
{
    m_java->detect(m_settings->javaPath());
}

void AppController::setJavaPath(const QString &path)
{
    m_settings->setJavaPath(path);
}

void AppController::clearJavaPath()
{
    m_settings->setJavaPath({});
}

QString AppController::effectiveClientId() const
{
    return m_settings->effectiveClientId();
}

void AppController::signInMicrosoft()
{
    m_accounts->signIn(effectiveClientId(), m_settings->tenant());
}

void AppController::cancelMicrosoftSignIn()
{
    m_accounts->cancelSignIn();
}

void AppController::signInYggdrasilOauthCode(const QString &clientId,
                                              const QString &clientSecret,
                                              const QString &redirectUri)
{
    m_accounts->signInYggdrasilOauthCode(clientId, clientSecret, redirectUri);
}

void AppController::signOutMicrosoft()
{
    m_accounts->signOut();
}

void AppController::refreshMicrosoftSession()
{
    m_accounts->refreshAccount(effectiveClientId(), m_settings->tenant());
}

QString AppController::findJavaForMajor(int requiredMajor, QString *error) const
{
    const QVector<JavaInfo> &detected = m_java->detected();
    const QString selectedPath = m_settings->javaPath();

    if (!selectedPath.isEmpty()) {
        for (const JavaInfo &info : detected) {
            if (QFileInfo(info.path).absoluteFilePath()
                != QFileInfo(selectedPath).absoluteFilePath()) {
                continue;
            }
            if (!info.valid) {
                *error = tr("The selected Java installation is not usable: %1")
                             .arg(info.error);
                return {};
            }
            if (info.majorVersion < requiredMajor) {
                *error = tr("This Minecraft version requires Java %1 or newer, but the selected "
                            "installation is Java %2.")
                             .arg(requiredMajor)
                             .arg(info.majorVersion);
                return {};
            }
            return info.path;
        }
        *error = m_java->isDetecting()
            ? tr("Java is still being detected. Try again in a moment.")
            : tr("The selected Java executable was not detected: %1").arg(selectedPath);
        return {};
    }

    const JavaInfo *exact = nullptr;
    const JavaInfo *newer = nullptr;
    for (const JavaInfo &info : detected) {
        if (!info.valid)
            continue;
        if (info.majorVersion == requiredMajor) {
            exact = &info;
            break;
        }
        if (info.majorVersion > requiredMajor
            && (!newer || info.majorVersion < newer->majorVersion)) {
            newer = &info;
        }
    }
    if (exact)
        return exact->path;
    if (newer)
        return newer->path;

    QStringList available;
    for (const JavaInfo &info : detected) {
        if (info.valid)
            available.append(QString::number(info.majorVersion));
    }
    if (m_java->isDetecting())
        *error = tr("Java is still being detected. Try again in a moment.");
    else if (available.isEmpty())
        *error = tr("No usable Java installation was found. This Minecraft version requires Java %1.")
                     .arg(requiredMajor);
    else
        *error = tr("This Minecraft version requires Java %1, but only Java %2 was found.")
                     .arg(requiredMajor)
                     .arg(available.join(QStringLiteral(", ")));
    return {};
}

bool AppController::loadMetaForInstance(const QVariantMap &instance, VersionMeta *meta,
                                        QString *error) const
{
    const QString gameDir = instance.value(QStringLiteral("gameDir")).toString();
    const QString versionId = instance.value(QStringLiteral("versionId")).toString();
    if (gameDir.isEmpty() || versionId.isEmpty()) {
        *error = tr("The instance metadata is incomplete.");
        return false;
    }

    const QString path = QDir(Paths::versionsDir()).filePath(versionId + QLatin1Char('/')
                                                             + versionId
                                                             + QStringLiteral(".json"));
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        *error = tr("The version metadata is missing: %1. Reinstall the instance.").arg(path);
        return false;
    }

    QString parseError;
    *meta = VersionMeta::parse(file.readAll(), &parseError);
    if (!meta->isValid()) {
        *error = tr("The version metadata could not be parsed: %1").arg(parseError);
        return false;
    }

    // A mod loader version (Forge, NeoForge) has its own version JSON that
    // inherits the Minecraft version.
    const QString launchVersionId = instance.value(QStringLiteral("launchVersionId")).toString();
    if (launchVersionId.isEmpty() || launchVersionId == versionId)
        return true;

    const QString launchPath = QDir(Paths::versionsDir())
                                   .filePath(launchVersionId + QLatin1Char('/')
                                             + launchVersionId + QStringLiteral(".json"));
    QFile launchFile(launchPath);
    if (!launchFile.open(QIODevice::ReadOnly)) {
        *error = tr("The version metadata of the mod loader is missing: %1. Reinstall the "
                    "loader.").arg(launchPath);
        return false;
    }
    const VersionMeta loaderMeta = VersionMeta::parse(launchFile.readAll(), &parseError);
    if (!loaderMeta.isValid()) {
        *error = tr("The version metadata of the mod loader could not be parsed: %1")
                     .arg(parseError);
        return false;
    }
    *meta = VersionMeta::merge(*meta, loaderMeta);
    return true;
}

void AppController::playInstance(const QString &id)
{
    playInstanceQuickPlay(id, QString(), QString());
}

void AppController::playInstanceQuickPlay(const QString &id, const QString &world,
                                          const QString &server)
{
    if (m_game->isRunning()) {
        setLaunchError(tr("Minecraft is already running."));
        return;
    }
    if (m_launching)
        return;

    const QVariantMap instance = m_instances->findById(id);
    if (instance.isEmpty()) {
        setLaunchError(tr("The selected instance does not exist."));
        return;
    }
    m_quickPlaySingleplayer = world.trimmed();
    m_quickPlayMultiplayer = server.trimmed();
    selectInstance(id);
    setLaunchError({});
    // A new run shows its own log again, even after a manual clear.
    m_gameLogClearLauncher.remove(id);
    m_gameLogClearLatest.remove(id);

    // The launch log records the whole pre-launch stage (checks, repairs,
    // session) and not only the game process itself.
    const QString launchLog = QDir(instance.value(QStringLiteral("gameDir")).toString())
                                  .filePath(QStringLiteral("logs/veyra-launch.log"));
    m_game->openLogFile(launchLog);
    const QString loaderType = instance.value(QStringLiteral("loaderType")).toString();
    const QString versionLabel = instance.value(QStringLiteral("versionId")).toString()
        + (loaderType.isEmpty() ? QString() : QStringLiteral(" (%1)").arg(loaderType));
    m_game->logSystem(tr("Launching instance %1 (Minecraft %2).")
                          .arg(instance.value(QStringLiteral("name")).toString(), versionLabel));

    VersionMeta meta;
    QString error;
    if (!loadMetaForInstance(instance, &meta, &error)) {
        // A missing or corrupted version JSON of a vanilla instance is not
        // the end: it is fetched again from the manifest. The JSON of a mod
        // loader belongs to the loader manager and keeps its own message.
        const VersionSummary *summary =
            m_versions->find(instance.value(QStringLiteral("versionId")).toString());
        if (instance.value(QStringLiteral("launchVersionId")).toString().isEmpty() && summary)
            beginRepair(id, *summary, meta);
        else
            setLaunchError(error);
        return;
    }

    const QString gameDir = instance.value(QStringLiteral("gameDir")).toString();
    // A mod loader version uses the client jar of the Minecraft version it
    // inherits.
    const QString clientVersionId = meta.clientVersionId.isEmpty() ? meta.id
                                                                   : meta.clientVersionId;
    const QString clientJar = QDir(Paths::versionsDir())
                                   .filePath(clientVersionId + QLatin1Char('/')
                                             + clientVersionId + QStringLiteral(".jar"));
    const QString assetIndexFile = QDir(Paths::assetsDir()).filePath(
        QStringLiteral("indexes/") + meta.assetIndex.id + QStringLiteral(".json"));
    // The natives are extracted from the library archives while installing;
    // they are re-extracted when they are gone. Everything that is missing
    // is checked against its SHA-1 and fetched again before the game starts.
    // The natives live next to the client jar under the shared versions
    // directory, exactly like the installer and the launcher place them.
    if (!QFileInfo::exists(clientJar) || !QFileInfo(Paths::assetsDir()).isDir()
        || !QFileInfo::exists(assetIndexFile)
        || !QFileInfo(meta.nativesExtractionDir(Paths::versionsDir())).isDir()) {
        beginRepair(id, {}, meta);
        return;
    }

    const int requiredJava = meta.javaMajorVersion > 0 ? meta.javaMajorVersion : 8;
    if (m_java->detected().isEmpty()) {
        // The runtime list is not ready yet; continue when the detection ends.
        m_pendingLaunchId = id;
        connect(m_java, &JavaDetector::detectionFinished, this,
                &AppController::continuePlayInstance, Qt::UniqueConnection);
        if (!m_java->isDetecting())
            m_java->detect(m_settings->javaPath());
        setStatusMessage(tr("Looking for a Java runtime…"));
        return;
    }
    const QString javaPath = findJavaForMajor(requiredJava, &error);
    if (javaPath.isEmpty()) {
        setLaunchError(error);
        return;
    }

    const QString accountError = m_accounts->launchValidationError();
    if (!accountError.isEmpty()) {
        setLaunchError(accountError);
        return;
    }
    if (!m_accounts->signedIn()) {
        setLaunchError(tr("Sign in before launching Minecraft."));
        return;
    }
    if (!m_accounts->canPlay()) {
        setLaunchError(tr("Minecraft: Java Edition ownership has not been verified for this account."));
        return;
    }
    // Remember which instance the session is prepared for; the account
    // validation above already happened before any token work starts.

    m_pendingLaunchId = id;
    m_launching = true;
    emit launchingChanged();
    setStatusMessage(tr("Preparing the account session…"));
    m_accounts->prepareLaunch(effectiveClientId(), m_settings->tenant());
}

// Something of an installed instance (the client jar, shared assets,
// libraries or the extracted natives) is missing or broken. The repair
// verifies every file against its SHA-1 and re-downloads only what is
// really gone, then the launch is retried automatically.
void AppController::beginRepair(const QString &id, const VersionSummary &summary,
                                const VersionMeta &meta)
{
    if (m_installer->isRunning()) {
        setLaunchError(tr("Another installation is running. Try again when it finishes."));
        return;
    }
    const QString name = meta.id.isEmpty() ? summary.id : meta.id;
    m_repairInstanceId = id;
    m_installer->repair(summary, id, meta);
    m_launching = true;
    emit launchingChanged();
    m_game->logSystem(tr("Missing files detected. They are verified and fetched again…"));
    setStatusMessage(tr("Missing files of Minecraft %1 are being fetched again…").arg(name));
}

void AppController::continueLaunch(const AuthResult &result)
{
    if (m_pendingLaunchId.isEmpty()) {
        failLaunch(tr("The launch was canceled."));
        return;
    }

    const QVariantMap instance = m_instances->findById(m_pendingLaunchId);
    if (instance.isEmpty()) {
        failLaunch(tr("The instance disappeared before launch."));
        return;
    }

    VersionMeta meta;
    QString error;
    if (!loadMetaForInstance(instance, &meta, &error)) {
        failLaunch(error);
        return;
    }

    const QString gameDir = instance.value(QStringLiteral("gameDir")).toString();
    const int requiredJava = meta.javaMajorVersion > 0 ? meta.javaMajorVersion : 8;
    const QString javaPath = findJavaForMajor(requiredJava, &error);
    if (javaPath.isEmpty()) {
        failLaunch(error);
        return;
    }
    m_game->logSystem(tr("Using Java: %1").arg(javaPath));
    m_game->logSystem(tr("Preparing the session of %1.").arg(result.playerName));

    LaunchOptions options;
    options.javaPath = javaPath;
    // The instance directory holds the data of the game itself.
    options.gameDir = gameDir;
    // The assets, the libraries and the version jars are shared and are
    // passed to the game with the launch arguments.
    options.assetsDir = Paths::assetsDir();
    options.libraryDir = Paths::librariesDir();
    options.versionsDir = Paths::versionsDir();
    options.nativesDir = meta.nativesRootDir(Paths::versionsDir());
    // A mod loader version uses the client jar of the Minecraft version it
    // inherits.
    const QString clientVersionId = meta.clientVersionId.isEmpty() ? meta.id
                                                                   : meta.clientVersionId;
    options.clientJar = QDir(Paths::versionsDir())
                            .filePath(clientVersionId + QLatin1Char('/')
                                      + clientVersionId + QStringLiteral(".jar"));
    // Per-instance memory overrides the global default. Big modpacks want
    // more than the old fixed default; on the other hand the heap can never
    // exceed what the machine could currently hand out.
    const int instanceMemory = instance.value(QStringLiteral("memoryMb")).toInt();
    const int configuredMemoryMb = instanceMemory > 0 ? instanceMemory : m_settings->memoryMb();
    options.memoryMb = Settings::clampMemoryToAvailable(configuredMemoryMb,
                                                        Settings::availableRamBytes());
    // Global extra arguments are inherited by every instance; per-instance
    // arguments are appended afterwards so they can override them.
    auto splitArgs = [](const QString &text) {
        QStringList result;
        QString current;
        QChar quote;
        bool escaped = false;
        auto flush = [&] {
            if (!current.isEmpty()) {
                result.append(current);
                current.clear();
            }
        };
        for (const QChar c : text) {
            if (escaped) {
                current.append(c);
                escaped = false;
            } else if (c == QLatin1Char('\\')) {
                escaped = true;
            } else if (!quote.isNull()) {
                if (c == quote)
                    quote = QChar();
                else
                    current.append(c);
            } else if (c == QLatin1Char('"') || c == QLatin1Char('\'')) {
                quote = c;
            } else if (c.isSpace()) {
                flush();
            } else {
                current.append(c);
            }
        }
        flush();
        return result;
    };
    options.extraJvmArguments = splitArgs(m_settings->customJvmArgs());
    options.extraGameArguments = splitArgs(m_settings->customGameArgs());
    options.extraJvmArguments += splitArgs(instance.value(QStringLiteral("customJvmArgs")).toString());
    options.extraGameArguments += splitArgs(instance.value(QStringLiteral("customGameArgs")).toString());
    options.desktopOptimizations = m_settings->gameWindowOptimizations();
    // Quick Play: the placeholders stay empty on a normal launch; metadata
    // of versions that do not know them simply ignores the values.
    options.quickPlaySingleplayer = m_quickPlaySingleplayer;
    options.quickPlayMultiplayer = m_quickPlayMultiplayer;
    m_quickPlaySingleplayer.clear();
    m_quickPlayMultiplayer.clear();
    if (options.memoryMb < configuredMemoryMb) {
        m_game->logSystem(tr("Only %1 MB of memory is available; the heap size was reduced "
                             "from %2 MB to %3 MB.")
                              .arg(options.memoryMb)
                              .arg(configuredMemoryMb)
                              .arg(options.memoryMb));
    }
    if (meta.logging.isValid()) {
        options.loggingConfigPath =
            QDir(Paths::assetsDir()).filePath(QStringLiteral("log_configs/")
                                              + QFileInfo(meta.logging.file.id).fileName());
        if (!QFileInfo::exists(options.loggingConfigPath))
            options.loggingConfigPath.clear();
    }

    // A mod loader (Fabric / Quilt) replaces the main class and adds its own
    // libraries and arguments. Forge and NeoForge use their own version JSON
    // instead, which was merged into the metadata above.
    const QString loaderType = instance.value(QStringLiteral("loaderType")).toString();
    if (loaderType == QLatin1String("fabric") || loaderType == QLatin1String("quilt")) {
        const LoaderProfile loaderProfile = LoaderManager::loadProfile(m_pendingLaunchId);
        if (loaderProfile.isValid()) {
            options.loader = loaderProfile;
            options.hasLoader = true;
        }
    }

    const LaunchPlan plan = LaunchBuilder::build(meta, result, options);
    if (!plan.valid) {
        failLaunch(plan.error);
        return;
    }

    setStatusMessage(tr("Starting Minecraft %1…").arg(meta.id));
    const QString logPath = QDir(gameDir).filePath(QStringLiteral("logs/veyra-launch.log"));
    if (!m_game->launch(plan, logPath)) {
        failLaunch(m_game->lastError());
        return;
    }
    // The process starts asynchronously; runningChanged/startFailed follow.
}

void AppController::failLaunch(const QString &error)
{
    m_game->logSystem(tr("Launch failed: %1").arg(error));
    setLaunchError(error);
    setStatusMessage(error);
    m_launching = false;
    m_pendingLaunchId.clear();
    emit launchingChanged();
}

void AppController::continuePlayInstance()
{
    const QString id = m_pendingLaunchId;
    m_pendingLaunchId.clear();
    disconnect(m_java, &JavaDetector::detectionFinished, this, &AppController::continuePlayInstance);
    if (id.isEmpty())
        return;
    // Re-enter with the pending Quick Play targets: clearing them here
    // would silently turn a "jump into a world" launch into a normal one.
    playInstanceQuickPlay(id, m_quickPlaySingleplayer, m_quickPlayMultiplayer);
}

void AppController::stopGame()
{
    if (!m_game->isRunning())
        return;
    m_game->stop();
    setStatusMessage(tr("Stopping Minecraft…"));
}

bool AppController::renameInstance(const QString &id, const QString &name)
{
    if (!m_instances->renameInstance(id, name)) {
        setModStatus({}, m_instances->lastError());
        return false;
    }
    updateActiveInstance();
    setModStatus(tr("The instance was renamed."));
    return true;
}

void AppController::duplicateInstance(const QString &id, const QString &name)
{
    if (m_instances->findById(id).isEmpty()) {
        setModStatus({}, tr("The instance does not exist."));
        return;
    }
    if (m_transfers->isRunning()) {
        setModStatus({}, tr("Another instance operation is already running."));
        return;
    }
    m_transfers->duplicateInstance(id, name);
}

void AppController::exportInstance(const QString &id, const QString &archivePath)
{
    if (m_instances->findById(id).isEmpty()) {
        setModStatus({}, tr("The instance does not exist."));
        return;
    }
    if (m_transfers->isRunning()) {
        setModStatus({}, tr("Another instance operation is already running."));
        return;
    }
    m_transfers->exportInstance(id, archivePath);
}

void AppController::importInstance(const QString &archivePath, const QString &name)
{
    if (m_transfers->isRunning()) {
        setModStatus({}, tr("Another instance operation is already running."));
        return;
    }
    m_transfers->importInstance(archivePath, name);
}

QVariantMap AppController::inspectModpack(const QString &path) const
{
    QVariantMap result;
    result.insert(QStringLiteral("valid"), false);
    if (path.trimmed().isEmpty()) {
        result.insert(QStringLiteral("error"), tr("Choose a .mrpack file first."));
        return result;
    }
    ModpackInfo info;
    QString error;
    if (!ModpackInstaller::inspect(path.trimmed(), &info, &error)) {
        result.insert(QStringLiteral("error"), error);
        return result;
    }
    result.insert(QStringLiteral("valid"), true);
    result.insert(QStringLiteral("name"), info.name);
    result.insert(QStringLiteral("summary"), info.summary);
    result.insert(QStringLiteral("versionId"), info.versionId);
    result.insert(QStringLiteral("minecraftVersion"), info.minecraftVersion);
    result.insert(QStringLiteral("loaderType"), info.loaderType);
    result.insert(QStringLiteral("loaderVersion"), info.loaderVersion);
    result.insert(QStringLiteral("fileCount"), info.clientFileCount());
    result.insert(QStringLiteral("modCount"), info.modCount());
    result.insert(QStringLiteral("totalSize"), info.totalSize());
    result.insert(QStringLiteral("overrideCount"), info.overrideFiles.size());
    return result;
}

bool AppController::rollbackModpack(const QString &instanceId)
{
    if (instanceId.isEmpty() || m_modpacks->isRunning())
        return false;
    const QVariantMap instance = m_instances->findById(instanceId);
    const QString gameDir = instance.value(QStringLiteral("gameDir")).toString();
    if (gameDir.isEmpty())
        return false;
    QString error;
    const bool ok = ModpackInstaller::rollbackLatest(instanceId, gameDir, &error);
    if (!ok)
        setModStatus({}, error);
    else
        setModStatus(tr("The previous modpack version was restored."));
    updateActiveInstance();
    refreshModsForActiveInstance();
    return ok;
}

bool AppController::hasModpackBackup(const QString &instanceId) const
{
    return ModpackInstaller::hasBackup(instanceId);
}

void AppController::importModpack(const QString &path, const QString &instanceName)
{
    if (m_installer->isRunning() || m_modpacks->isRunning()) {
        setModStatus({}, tr("Another installation is already running."));
        return;
    }

    ModpackInfo info;
    QString error;
    if (!ModpackInstaller::inspect(path, &info, &error)) {
        setModStatus({}, error.isEmpty() ? tr("The modpack could not be read.") : error);
        return;
    }

    m_versions->ensureLoaded();
    if (!m_versions->find(info.minecraftVersion)) {
        if (m_versions->isLoading()) {
            // The manifest is still on its way; continue as soon as it is there.
            m_pendingModpack = info;
            m_pendingModpackName = instanceName;
            connect(m_versions, &VersionCatalog::versionsChanged, this,
                    &AppController::continueModpackImport, Qt::UniqueConnection);
            setModStatus(tr("Waiting for the version list…"));
            return;
        }
        setModStatus({}, tr("The modpack needs Minecraft %1, which is not in the version list. "
                            "Refresh the version list and try again.")
                             .arg(info.minecraftVersion));
        return;
    }

    beginModpackImport(info, instanceName);
}

void AppController::continueModpackImport()
{
    // The continuation fires once; a later refresh of the version list must
    // not restart an import (or start a leftover one).
    disconnect(m_versions, &VersionCatalog::versionsChanged, this,
               &AppController::continueModpackImport);
    if (m_pendingModpack.isEmpty())
        return;
    const ModpackInfo info = m_pendingModpack;
    const QString name = m_pendingModpackName;
    m_pendingModpackName.clear();

    if (!m_versions->find(info.minecraftVersion)) {
        setModStatus({}, tr("The modpack needs Minecraft %1, which is not in the version list.")
                             .arg(info.minecraftVersion));
        m_pendingModpack = {};
        return;
    }
    beginModpackImport(info, name);
}

void AppController::beginModpackImport(const ModpackInfo &info, const QString &instanceName)
{
    if (m_installer->isRunning()) {
        // The version install of the pack would be dropped silently; the
        // import has to wait instead of leaving a pending modpack behind.
        setModStatus({}, tr("Another installation is running. Wait for it to finish before "
                            "importing a modpack."));
        return;
    }
    const QString name = instanceName.trimmed().isEmpty() ? info.name : instanceName.trimmed();
    m_pendingModpack = info;
    setModStatus(tr("Importing %1…").arg(info.name));
    setStatusMessage(tr("Importing the modpack %1…").arg(info.name));
    startInstall(info.minecraftVersion, name);
}

QString AppController::activeInstanceLoader() const
{
    const QVariantMap instance = m_activeInstance;
    return instance.value(QStringLiteral("loaderType")).toString();
}

void AppController::setModStatus(const QString &status, const QString &error)
{
    if (m_modStatus != status) {
        m_modStatus = status;
        emit modStatusChanged();
    }
    if (m_modError != error) {
        m_modError = error;
        emit modStatusChanged();
    }
}

void AppController::refreshModsForActiveInstance()
{
    QVariantList mods;
    if (!m_activeInstanceId.isEmpty())
        mods = m_mods->installedMods(m_activeInstanceId,
                                     m_activeInstance.value(QStringLiteral("gameDir")).toString());
    if (m_installedMods == mods)
        return;
    m_installedMods = mods;
    updateModNotices();
    emit installedModsChanged();

    // The rows from the index carry the file facts only; the Modrinth
    // metadata (icon, description, author) is merged from the session
    // cache and fetched for the projects that are not in it yet.
    QStringList missing;
    for (const QVariant &value : std::as_const(m_installedMods)) {
        const QString projectId = value.toMap().value(QStringLiteral("projectId")).toString();
        if (projectId.isEmpty() || m_modProjectsById.contains(projectId)
            || missing.contains(projectId))
            continue;
        missing.append(projectId);
    }
    if (!missing.isEmpty())
        m_modrinth->projectsBulk(missing, QStringLiteral("installedModsMeta"));
}

// Merges the cached Modrinth metadata into the installed rows and shows
// the enriched list. Rows without a project (a modpack import) or without
// a reachable project keep their plain form.
void AppController::mergeInstalledModsMeta()
{
    for (QVariant &value : m_installedMods) {
        QVariantMap row = value.toMap();
        const auto it = m_modProjectsById.constFind(
            row.value(QStringLiteral("projectId")).toString());
        if (it == m_modProjectsById.constEnd())
            continue;
        // The project title is the real display name: the title stored by
        // the install is the Modrinth version name, which repeats the
        // version the small line under it already shows.
        row.insert(QStringLiteral("title"), it.value().title);
        row.insert(QStringLiteral("iconUrl"), it.value().iconUrl);
        row.insert(QStringLiteral("description"), it.value().description);
        row.insert(QStringLiteral("author"), it.value().author);
        row.insert(QStringLiteral("categories"), it.value().categories);
        value = row;
    }
    emit installedModsChanged();
}

void AppController::setUiLanguage(const QString &language)
{
    m_settings->setUiLanguage(language);
    applyUiLanguage();
    emit uiLanguageChanged();
}

void AppController::applyUiLanguage()
{
    if (m_translator) {
        (void)m_translator->load(QString());
        QCoreApplication::removeTranslator(m_translator);
    }

    QString language = m_settings->uiLanguage();
    if (language.isEmpty() || language == QLatin1String("auto")) {
        language = QLocale::system().name();
        if (language.startsWith(QLatin1String("zh")))
            language = QStringLiteral("zh_CN");
    }

    bool loaded = false;
    if (language != QLatin1String("en")) {
        loaded = m_translator->load(QStringLiteral(":/i18n/veyra_") + language);
        if (!loaded) {
            const QString shortName = language.section(QLatin1Char('_'), 0, 0);
            if (shortName != language)
                loaded = m_translator->load(QStringLiteral(":/i18n/veyra_") + shortName);
        }
    }

    if (loaded)
        QCoreApplication::installTranslator(m_translator);
    m_accounts->refreshTexts();
    emit uiLanguageChanged();
}

void AppController::refreshInstalledMods()
{
    refreshModsForActiveInstance();
}

void AppController::copyText(const QString &text)
{
    if (text.isEmpty())
        return;
    QApplication::clipboard()->setText(text);
    setModStatus(tr("Copied to the clipboard."));
}

void AppController::showModDetails(const QString &projectId)
{
    if (projectId.isEmpty())
        return;
    setModStatus(tr("Loading the project details…"));
    m_modrinth->project(projectId);
    // The detail view offers the versions for the active instance.
    showModVersions(projectId);
}

// Fetches the versions of a project only for the selection of the detail
// view; the automatic install of the newest version never fires.
void AppController::showModVersions(const QString &projectId)
{
    if (m_activeInstanceId.isEmpty()) {
        setModStatus({}, tr("Select an instance before installing mods."));
        return;
    }
    const QString loader = activeInstanceLoader();
    if (loader.isEmpty()) {
        setModStatus({}, tr("Install a Fabric or Quilt loader for this instance first."));
        return;
    }
    m_modInstallVersions.clear();
    emit modInstallVersionsChanged();
    m_versionsForDetails = true;
    m_quickInstallProjectId.clear();
    m_detailsProjectId = projectId;
    const QString gameVersion = m_activeInstance.value(QStringLiteral("versionId")).toString();
    m_modrinth->versions(projectId, gameVersion, {loader});
}

// Starts the dependency plan of an install: the chosen version is fetched
// and the titles of its dependencies resolve into the confirmation dialog.
void AppController::planInstallVersion(const QString &versionId)
{
    if (versionId.isEmpty() || m_activeInstanceId.isEmpty()) {
        setModStatus({}, tr("Select an instance before installing mods."));
        return;
    }
    m_planVersion = {};
    m_planVersionId = versionId;
    m_installPlan.clear();
    m_planTitles.clear();
    m_planVersionNumbers.clear();
    m_planVersionsPending.clear();
    m_planProjectsPending.clear();
    m_planAwaitingVersion = true;
    emit installPlanChanged();
    m_modrinth->version(versionId);
}

// Asks Modrinth for the newest compatible version of every installed mod
// and collects the ones whose newest version differs from the installed one.
void AppController::checkModUpdates()
{
    if (m_activeInstanceId.isEmpty()) {
        setModStatus({}, tr("Select an instance before checking for updates."));
        return;
    }
    if (m_updateCheckActive)
        return;

    m_modUpdates.clear();
    emit modUpdatesChanged();
    m_updateCheckInstalled.clear();
    m_updateCheckNewest.clear();

    const QString gameVersion = m_activeInstance.value(QStringLiteral("versionId")).toString();
    const QString loader = activeInstanceLoader();
    for (const QVariant &value : m_installedMods) {
        const QVariantMap mod = value.toMap();
        const QString projectId = mod.value(QStringLiteral("projectId")).toString();
        if (projectId.isEmpty())
            continue; // installed from a modpack: no Modrinth project to ask
        m_updateCheckInstalled.insert(projectId, mod);
    }

    m_updateCheckPending = m_updateCheckInstalled.size();
    if (m_updateCheckPending == 0) {
        setModStatus(tr("Every installed mod is up to date."));
        emit modUpdatesChanged();
        return;
    }
    m_updateCheckActive = true;
    setModStatus(tr("Checking %1 mod(s) for updates…").arg(m_updateCheckPending));
    for (const QString &projectId : m_updateCheckInstalled.keys())
        m_modrinth->projectVersions(projectId, gameVersion, {loader});
}

void AppController::handleUpdateCheckResponse(const QString &projectId,
                                              const QVector<ModrinthVersion> &versions)
{
    if (m_updateCheckPending > 0)
        --m_updateCheckPending;
    if (!versions.isEmpty())
        m_updateCheckNewest.insert(projectId, versions.first());
    finishUpdateCheck();
}

void AppController::finishUpdateCheck()
{
    if (m_updateCheckPending > 0)
        return;
    m_updateCheckActive = false;

    m_modUpdates.clear();
    for (auto it = m_updateCheckNewest.constBegin(); it != m_updateCheckNewest.constEnd(); ++it) {
        const ModrinthVersion &newest = it.value();
        const QVariantMap installed = m_updateCheckInstalled.value(it.key());
        if (newest.id == installed.value(QStringLiteral("versionId")).toString())
            continue;
        m_modUpdates.append(QVariantMap {
            { QStringLiteral("projectId"), it.key() },
            { QStringLiteral("fileName"), installed.value(QStringLiteral("fileName")) },
            { QStringLiteral("title"), installed.value(QStringLiteral("title")) },
            { QStringLiteral("from"), installed.value(QStringLiteral("versionNumber")) },
            { QStringLiteral("to"), newest.versionNumber },
        });
    }
    emit modUpdatesChanged();
    setModStatus(m_modUpdates.isEmpty() ? tr("Every installed mod is up to date.")
                                        : tr("%1 update(s) available.").arg(m_modUpdates.size()));
}

// Updates every outdated mod of the last check, one after another: the
// mod manager installs one mod at a time, the finished signal of each
// install starts the next one.
void AppController::updateAllMods()
{
    if (m_updateAllRunning || m_mods->isBusy())
        return;
    m_updateQueue.clear();
    for (const QVariant &value : std::as_const(m_modUpdates))
        m_updateQueue.append(value.toMap().value(QStringLiteral("projectId")).toString());
    if (m_updateQueue.isEmpty())
        return;
    m_updateAllRunning = true;
    setStatusMessage(tr("Updating %1 mod(s)…").arg(m_updateQueue.size()));
    updateMod(m_updateQueue.takeFirst());
}

// Installs the newest version found by the update check; ModManager already
// replaces the files and the index entry of the same project.
void AppController::updateMod(const QString &projectId)
{
    if (!m_updateCheckNewest.contains(projectId))
        return;
    if (m_mods->isBusy()) {
        setModStatus({}, tr("Another mod operation is already running."));
        return;
    }
    const QString gameDir = m_activeInstance.value(QStringLiteral("gameDir")).toString();
    if (gameDir.isEmpty()) {
        setModStatus({}, tr("The instance has no game directory."));
        return;
    }
    const QString gameDirSafe = gameDir;
    m_mods->install(m_activeInstanceId, gameDirSafe, m_updateCheckNewest.value(projectId),
                    m_activeInstance.value(QStringLiteral("versionId")).toString(),
                    {activeInstanceLoader()});
    // The row is dropped as soon as the install starts; a failed install
    // leaves the user with the check button.
    for (int i = m_modUpdates.size() - 1; i >= 0; --i) {
        if (m_modUpdates.at(i).toMap().value(QStringLiteral("projectId")) == projectId) {
            m_modUpdates.removeAt(i);
            emit modUpdatesChanged();
        }
    }
}


// ---- Resource pack / data pack management of the active instance ----

QVariantMap instanceContentToRow(const InstanceContent::ResourcePackInfo &info)
{
    return QVariantMap {
        { QStringLiteral("file"), info.file },
        { QStringLiteral("entry"), info.entry },
        { QStringLiteral("enabled"), info.enabled },
        { QStringLiteral("directory"), info.directory },
        { QStringLiteral("description"), info.description },
        { QStringLiteral("format"), info.packFormat },
    };
}

QString AppController::activeGameDir() const
{
    return m_activeInstance.value(QStringLiteral("gameDir")).toString();
}

// ---- World, datapack and shader management ----

bool AppController::renameWorld(const QString &world, const QString &newName)
{
    if (world.trimmed().isEmpty() || newName.trimmed().isEmpty())
        return false;
    const bool ok = InstanceContent::renameWorld(activeGameDir(), world, newName.trimmed());
    refreshDatapacks();
    if (!ok)
        setModStatus({}, tr("The world could not be renamed."));
    return ok;
}

bool AppController::deleteWorld(const QString &world)
{
    if (world.trimmed().isEmpty())
        return false;
    const bool ok = InstanceContent::deleteWorld(activeGameDir(), world);
    refreshDatapacks();
    if (!ok)
        setModStatus({}, tr("The world could not be deleted."));
    return ok;
}

bool AppController::backupWorld(const QString &world, const QString &archivePath)
{
    if (world.trimmed().isEmpty() || archivePath.trimmed().isEmpty())
        return false;
    QString error;
    const bool ok = InstanceContent::backupWorld(activeGameDir(), world, archivePath, &error);
    if (!ok)
        setModStatus({}, error.isEmpty() ? tr("The world could not be backed up.") : error);
    else
        setModStatus(tr("The world was backed up to %1.").arg(archivePath));
    return ok;
}

bool AppController::restoreWorld(const QString &archivePath)
{
    if (archivePath.trimmed().isEmpty())
        return false;
    QString error;
    QString restored;
    const bool ok = InstanceContent::restoreWorld(activeGameDir(), archivePath, &restored, &error);
    refreshDatapacks();
    if (!ok)
        setModStatus({}, error.isEmpty() ? tr("The world could not be restored.") : error);
    else
        setModStatus(tr("The world %1 was restored.").arg(restored));
    return ok;
}

bool AppController::importWorldFolder(const QString &sourceDir)
{
    if (sourceDir.trimmed().isEmpty())
        return false;
    QString error;
    QString imported;
    const bool ok = InstanceContent::importWorldFolder(activeGameDir(), sourceDir,
                                                       &imported, &error);
    refreshDatapacks();
    if (!ok)
        setModStatus({}, error.isEmpty() ? tr("The world folder could not be imported.") : error);
    else
        setModStatus(tr("The world %1 was imported.").arg(imported));
    return ok;
}

bool AppController::setDatapackEnabled(const QString &file, bool enabled)
{
    const bool ok = InstanceContent::setDatapackEnabled(activeGameDir(), m_datapackWorld,
                                                        file, enabled);
    refreshDatapacks();
    if (!ok)
        setModStatus({}, tr("The data pack state could not be changed."));
    return ok;
}

bool AppController::setShaderPackEnabled(const QString &file, bool enabled)
{
    const bool ok = InstanceContent::setShaderPackEnabled(activeGameDir(), file, enabled);
    refreshShaderPacks();
    if (!ok)
        setModStatus({}, tr("The shader pack state could not be changed."));
    return ok;
}

QString AppController::shaderPackConfig(const QString &file) const
{
    return InstanceContent::shaderPackConfig(activeGameDir(), file);
}

bool AppController::saveShaderPackConfig(const QString &file, const QString &content)
{
    const bool ok = InstanceContent::writeShaderPackConfig(activeGameDir(), file, content);
    refreshShaderPacks();
    if (!ok)
        setModStatus({}, tr("The shader pack configuration could not be saved."));
    return ok;
}

QString AppController::packPreview(const QString &subdir, const QString &file)
{
    return InstanceContent::extractPackPreview(activeGameDir(), subdir, file);
}

// ---- Mod management helpers ----

void AppController::updateModNotices()
{
    QVariantList notices;
    QVariantList tree;
    if (!m_activeInstanceId.isEmpty()) {
        tree = ModManager::dependencyTree(
            m_activeInstanceId, m_activeInstance.value(QStringLiteral("gameDir")).toString());
        const QVariantList raw = ModManager::modNotices(
            m_activeInstanceId, m_activeInstance.value(QStringLiteral("gameDir")).toString());
        for (const QVariant &value : raw) {
            const QVariantMap row = value.toMap();
            const QString kind = row.value(QStringLiteral("kind")).toString();
            const QString title = row.value(QStringLiteral("title")).toString();
            const QString other = row.value(QStringLiteral("other")).toString();
            QString otherTitle = other;
            const auto it = m_modProjectsById.constFind(other);
            if (it != m_modProjectsById.constEnd() && !it.value().title.isEmpty())
                otherTitle = it.value().title;
            if (otherTitle.isEmpty())
                otherTitle = tr("unknown mod");
            QString message;
            if (kind == QLatin1String("missing"))
                message = tr("%1 requires a missing dependency (%2).").arg(title, otherTitle);
            else
                message = tr("%1 is incompatible with %2.").arg(title, otherTitle);
            QVariantMap notice = row;
            notice.insert(QStringLiteral("otherTitle"), otherTitle);
            notice.insert(QStringLiteral("message"), message);
            notices.append(notice);
        }
    }
    if (notices == m_modNotices && tree == m_modDependencyTree)
        return;
    m_modNotices = notices;
    m_modDependencyTree = tree;
    emit modNoticesChanged();
}

void AppController::installMissingDependencies()
{
    if (m_activeInstanceId.isEmpty())
        return;
    if (m_mods->isBusy()) {
        setModStatus({}, tr("Another mod operation is already running."));
        return;
    }
    updateModNotices();
    QStringList queue;
    for (const QVariant &value : std::as_const(m_modNotices)) {
        const QVariantMap notice = value.toMap();
        if (notice.value(QStringLiteral("kind")).toString() != QLatin1String("missing"))
            continue;
        const QString projectId = notice.value(QStringLiteral("projectId")).toString();
        if (!projectId.isEmpty() && !queue.contains(projectId))
            queue.append(projectId);
    }
    if (queue.isEmpty()) {
        setModStatus(tr("No missing dependencies to install."));
        return;
    }
    m_missingDependencyQueue = queue;
    m_missingDependencyInstanceId = m_activeInstanceId;
    const QString first = m_missingDependencyQueue.takeFirst();
    installMod(first);
}

bool AppController::setModEnabled(const QString &fileName, bool enabled)
{
    if (m_activeInstanceId.isEmpty() || fileName.isEmpty())
        return false;
    const bool ok = ModManager::setModEnabled(activeGameDir(), fileName, enabled);
    refreshModsForActiveInstance();
    return ok;
}

int AppController::setAllModsEnabled(bool enabled)
{
    if (m_activeInstanceId.isEmpty())
        return 0;
    const int changed = ModManager::setAllModsEnabled(m_activeInstanceId, activeGameDir(), enabled);
    refreshModsForActiveInstance();
    return changed;
}

bool AppController::importModFile(const QUrl &file)
{
    if (m_activeInstanceId.isEmpty()) {
        setModStatus({}, tr("Select an instance before importing a mod."));
        return false;
    }
    if (m_mods->isBusy()) {
        setModStatus({}, tr("Wait for the current mod operation to finish before importing a file."));
        return false;
    }

    const QString sourcePath = localFile(file);
    QString error;
    if (!ModManager::importLocalFile(m_activeInstanceId, activeGameDir(), sourcePath, &error)) {
        setModStatus({}, error);
        return false;
    }
    refreshModsForActiveInstance();
    setModStatus(tr("Imported %1.").arg(QFileInfo(sourcePath).fileName()));
    return true;
}

void AppController::openModFolder()
{
    const QString gameDir = activeGameDir();
    if (m_activeInstanceId.isEmpty() || gameDir.isEmpty()) {
        setModStatus({}, tr("Select an instance before opening its mod folder."));
        return;
    }
    const QString path = ModManager::modsDirectory(gameDir);
    if (!QDir().mkpath(path) || !QDesktopServices::openUrl(QUrl::fromLocalFile(path)))
        setModStatus({}, tr("Could not open the mod folder."));
}

void AppController::installModWithOptionals(const QString &projectId,
                                            const QStringList &optionalProjectIds)
{
    if (m_activeInstanceId.isEmpty()) {
        setModStatus({}, tr("Select an instance before installing mods."));
        return;
    }
    const QString loader = activeInstanceLoader();
    if (loader.isEmpty()) {
        setModStatus({}, tr("Install a Fabric or Quilt loader for this instance first."));
        return;
    }
    const QString gameVersion = m_activeInstance.value(QStringLiteral("versionId")).toString();
    const QString gameDir = activeGameDir();
    if (gameDir.isEmpty()) {
        setModStatus({}, tr("The instance has no game directory."));
        return;
    }
    setModStatus(tr("Looking up the available versions…"));
    m_versionsForDetails = false;
    m_quickInstallProjectId = projectId;
    m_quickInstallTarget = {
        { QStringLiteral("instanceId"), m_activeInstanceId },
        { QStringLiteral("gameDir"), gameDir },
        { QStringLiteral("versionId"), gameVersion },
        { QStringLiteral("loader"), loader },
        { QStringLiteral("optional"), optionalProjectIds },
    };
    m_modrinth->versions(projectId, gameVersion, {loader});
}

// ---- Modpack browser and updater ----

void AppController::searchModpacks(const QString &query)
{
    m_modpackSearchRunning = true;
    m_modpackResults.clear();
    emit modpackResultsChanged();
    setModStatus(tr("Searching Modrinth for modpacks…"));
    m_modrinth->search(query, {}, {}, 25, 0, QStringLiteral("modpack"),
                       QStringLiteral("relevance"), QStringLiteral("modpackSearch"));
}

void AppController::installModpackProject(const QString &projectId, const QString &instanceName)
{
    if (projectId.isEmpty())
        return;
    if (m_installer->isRunning() || m_modpacks->isRunning() || m_modpackDownload) {
        setModStatus({}, tr("Another installation is already running."));
        return;
    }
    m_modpackInstallProjectId = projectId;
    m_modpackInstallName = instanceName.trimmed();
    setModStatus(tr("Looking up the modpack versions…"));
    m_modrinth->versions(projectId, {}, {});
}

void AppController::continueModpackDownload()
{
    const ModrinthFile *file = m_modpackInstallVersion.primaryFile();
    if (!file || file->url.isEmpty() || file->filename.isEmpty()) {
        m_modpackInstallProjectId.clear();
        setModStatus({}, tr("The modpack has no downloadable file."));
        return;
    }
    if (m_modpackDownload) {
        m_modpackDownload->disconnect(this);
        m_modpackDownload->deleteLater();
    }
    m_modpackDownload = new DownloadManager(this);
    m_modpackDownload->setConcurrency(1);
    connect(m_modpackDownload, &DownloadManager::progress, this,
            &AppController::updateDownloadState);
    connect(m_modpackDownload, &DownloadManager::paused, this,
            &AppController::updateDownloadState);
    connect(m_modpackDownload, &DownloadManager::finished, this,
            &AppController::updateDownloadState);
    connect(m_modpackDownload, &DownloadManager::failed, this,
            &AppController::updateDownloadState);
    connect(m_modpackDownload, &DownloadManager::canceled, this,
            &AppController::updateDownloadState);
    const QString target = QDir(Paths::cacheDir())
                               .filePath(QStringLiteral("modpacks/") + file->filename);
    QDir().mkpath(QFileInfo(target).absolutePath());
    DownloadRequest request;
    request.url = file->url;
    request.destination = target;
    request.sha1 = file->sha1;
    request.size = file->size > 0 ? file->size : -1;
    m_modpackDownloadIsUpdate = false;
    m_modpackInstallVersionId = m_modpackInstallVersion.id;
    connect(m_modpackDownload, &DownloadManager::finished, this, [this, target] {
        const QString projectId = m_modpackInstallProjectId;
        const QString name = m_modpackInstallName;
        const ModrinthVersion version = m_modpackInstallVersion;
        m_modpackInstallProjectId.clear();
        setModStatus(tr("Importing the modpack…"));
        // Remember the online source for update checks.
        m_pendingModpackProjectId = projectId;
        m_pendingModpackVersionId = version.id;
        m_pendingModpackVersionNumber = version.versionNumber;
        m_pendingModpackProjectName = version.name;
        importModpack(target, name);
    });
    connect(m_modpackDownload, &DownloadManager::failed, this, [this](const QString &error) {
        m_modpackInstallProjectId.clear();
        setModStatus({}, error);
    });
    connect(m_modpackDownload, &DownloadManager::progress, this,
            [this](int completed, int total, qint64 received, qint64 bytesTotal) {
                setModStatus(tr("Downloading the modpack… %1")
                                 .arg(Format::download(completed, total, received, bytesTotal)));
            });
    setModStatus(tr("Downloading the modpack…"));
    m_modpackDownload->enqueue({ request });
    m_modpackDownload->start();
}

void AppController::checkModpackUpdates()
{
    if (m_modpackUpdateRunning)
        return;
    m_modpackUpdates.clear();
    emit modpackUpdatesChanged();
    m_modpackNewest.clear();
    m_modpackCollectedRows.clear();
    m_modpackUpdateInstances.clear();
    for (const QString &id : m_instances->ids()) {
        const QVariantMap instance = m_instances->findById(id);
        const QString projectId = instance.value(QStringLiteral("modpackProjectId")).toString();
        if (projectId.isEmpty())
            continue;
        QVariantMap row {
            { QStringLiteral("instanceId"), id },
            { QStringLiteral("instanceName"), instance.value(QStringLiteral("name")) },
            { QStringLiteral("projectId"), projectId },
            { QStringLiteral("versionId"), instance.value(QStringLiteral("modpackVersionId")) },
            { QStringLiteral("from"), instance.value(QStringLiteral("modpackVersionNumber")) },
            { QStringLiteral("name"), instance.value(QStringLiteral("modpackName")) },
        };
        m_modpackUpdateInstances[projectId].insert(id, row);
        m_modpackCollectedRows.append(row);
    }
    if (m_modpackUpdateInstances.isEmpty()) {
        setModStatus(tr("No modpack instances to check."));
        return;
    }
    m_modpackUpdateRunning = true;
    emit modpackUpdatesChanged();
    setModStatus(tr("Checking %1 modpack(s) for updates…").arg(m_modpackUpdateInstances.size()));
    const QStringList projects = m_modpackUpdateInstances.keys();
    for (const QString &projectId : projects)
        m_modrinth->projectVersions(projectId, {}, {});
}

void AppController::finishModpackUpdateCheck()
{
    m_modpackUpdateRunning = false;
    QVariantList updates;
    for (const QVariant &value : std::as_const(m_modpackCollectedRows)) {
        const QVariantMap row = value.toMap();
        const QString projectId = row.value(QStringLiteral("projectId")).toString();
        const auto newest = m_modpackNewest.constFind(projectId);
        if (newest == m_modpackNewest.constEnd())
            continue;
        if (newest->id == row.value(QStringLiteral("versionId")).toString())
            continue;
        QVariantMap update = row;
        update.insert(QStringLiteral("to"), newest->versionNumber);
        update.insert(QStringLiteral("newVersionId"), newest->id);
        update.insert(QStringLiteral("newName"), newest->name);
        update.insert(QStringLiteral("name"), newest->name);
        updates.append(update);
    }
    m_modpackUpdates = updates;
    m_modpackCollectedRows.clear();
    m_modpackUpdateInstances.clear();
    emit modpackUpdatesChanged();
    setModStatus(m_modpackUpdates.isEmpty()
                     ? tr("All modpacks are up to date.")
                     : tr("%1 modpack update(s) available.").arg(m_modpackUpdates.size()));
}

bool AppController::hasModpackUpdate(const QString &instanceId) const
{
    for (const QVariant &value : m_modpackUpdates) {
        if (value.toMap().value(QStringLiteral("instanceId")).toString() == instanceId)
            return true;
    }
    return false;
}

void AppController::updateModpack(const QString &instanceId)
{
    if (m_modpackUpdateRunning || m_modpackDownload || m_modpacks->isRunning()
        || m_installer->isRunning()) {
        setModStatus({}, tr("Another installation is already running."));
        return;
    }
    QVariantMap selected;
    for (const QVariant &value : std::as_const(m_modpackUpdates)) {
        if (value.toMap().value(QStringLiteral("instanceId")).toString() == instanceId) {
            selected = value.toMap();
            break;
        }
    }
    if (selected.isEmpty())
        return;
    const QString projectId = selected.value(QStringLiteral("projectId")).toString();
    m_modpackInstallProjectId = projectId;
    m_modpackUpdateInstanceId = instanceId;
    m_modpackInstallName.clear();
    // Reuse the version list path, then download the newest pack.
    m_modrinth->versions(projectId, {}, {});
}

void AppController::continueModpackUpdateDownload()
{
    const ModrinthFile *file = m_modpackInstallVersion.primaryFile();
    const QString instanceId = m_modpackUpdateInstanceId;
    if (!file || file->url.isEmpty() || file->filename.isEmpty() || instanceId.isEmpty()) {
        m_modpackUpdateInstanceId.clear();
        setModStatus({}, tr("The modpack update has no downloadable file."));
        return;
    }
    if (m_modpackDownload) {
        m_modpackDownload->disconnect(this);
        m_modpackDownload->deleteLater();
    }
    m_modpackDownload = new DownloadManager(this);
    m_modpackDownload->setConcurrency(1);
    connect(m_modpackDownload, &DownloadManager::progress, this,
            &AppController::updateDownloadState);
    connect(m_modpackDownload, &DownloadManager::paused, this,
            &AppController::updateDownloadState);
    connect(m_modpackDownload, &DownloadManager::finished, this,
            &AppController::updateDownloadState);
    connect(m_modpackDownload, &DownloadManager::failed, this,
            &AppController::updateDownloadState);
    connect(m_modpackDownload, &DownloadManager::canceled, this,
            &AppController::updateDownloadState);
    const QString target = QDir(Paths::cacheDir())
                               .filePath(QStringLiteral("modpacks/") + file->filename);
    QDir().mkpath(QFileInfo(target).absolutePath());
    DownloadRequest request;
    request.url = file->url;
    request.destination = target;
    request.sha1 = file->sha1;
    request.size = file->size > 0 ? file->size : -1;
    m_modpackDownloadIsUpdate = true;
    m_modpackInstallVersionId = m_modpackInstallVersion.id;
    connect(m_modpackDownload, &DownloadManager::finished, this, [this, target, instanceId] {
        ModpackInfo info;
        QString error;
        if (!ModpackInstaller::inspect(target, &info, &error)) {
            m_modpackUpdateInstanceId.clear();
            setModStatus({}, error);
            return;
        }
        const QVariantMap instance = m_instances->findById(instanceId);
        const QString gameDir = instance.value(QStringLiteral("gameDir")).toString();
        if (gameDir.isEmpty()) {
            m_modpackUpdateInstanceId.clear();
            setModStatus({}, tr("The instance has no game directory."));
            return;
        }
        m_modpacks->install(info, instanceId, gameDir, true);
    });
    connect(m_modpackDownload, &DownloadManager::failed, this, [this](const QString &error) {
        m_modpackUpdateInstanceId.clear();
        setModStatus({}, error);
    });
    connect(m_modpackDownload, &DownloadManager::progress, this,
            [this](int completed, int total, qint64 received, qint64 bytesTotal) {
                setModStatus(tr("Downloading the modpack update… %1")
                                 .arg(Format::download(completed, total, received, bytesTotal)));
            });
    setModStatus(tr("Downloading the modpack update…"));
    m_modpackDownload->enqueue({ request });
    m_modpackDownload->start();
}

void AppController::checkContentUpdates()
{
    if (m_contentUpdateRunning)
        return;
    if (m_activeInstanceId.isEmpty()) {
        setModStatus({}, tr("Select an instance before checking for updates."));
        return;
    }
    const QString gameDir = activeGameDir();
    m_contentUpdates.clear();
    emit contentUpdatesChanged();
    m_contentSourcesPending.clear();
    m_contentUpdateNewest.clear();
    const QVariantList sources = InstanceContent::contentSources(gameDir);
    for (const QVariant &value : sources) {
        const QVariantMap source = value.toMap();
        const QString projectId = source.value(QStringLiteral("projectId")).toString();
        if (projectId.isEmpty())
            continue;
        const QString kind = source.value(QStringLiteral("kind")).toString();
        const QString file = source.value(QStringLiteral("file")).toString();
        const QString key = kind + QLatin1Char('|') + file;
        m_contentSourcesPending.insert(key, source);
    }
    if (m_contentSourcesPending.isEmpty()) {
        setModStatus(tr("No Modrinth-installed content to check."));
        return;
    }
    m_contentUpdateRunning = true;
    emit contentUpdatesChanged();
    setModStatus(tr("Checking %1 content pack(s) for updates…")
                     .arg(m_contentSourcesPending.size()));
    const QString gameVersion = m_activeInstance.value(QStringLiteral("versionId")).toString();
    m_contentUpdateProjects.clear();
    for (const QVariant &value : std::as_const(m_contentSourcesPending)) {
        const QString projectId = value.toMap().value(QStringLiteral("projectId")).toString();
        if (m_contentUpdateProjects.contains(projectId))
            continue;
        m_contentUpdateProjects.append(projectId);
        m_modrinth->projectVersions(projectId, gameVersion, {});
    }
}

void AppController::finishContentUpdateCheck()
{
    // Called once all source queries have answered.
    m_contentUpdateRunning = false;
    emit contentUpdatesChanged();
    setModStatus(m_contentUpdates.isEmpty()
                     ? tr("All content packs are up to date.")
                     : tr("%1 content update(s) available.").arg(m_contentUpdates.size()));
}

void AppController::updateContent(const QString &kind, const QString &file)
{
    const QString key = kind + QLatin1Char('|') + file;
    const QVariantMap row = m_contentUpdateNewest.value(key);
    if (row.isEmpty())
        return;
    const QString gameDir = activeGameDir();
    if (gameDir.isEmpty())
        return;
    if (m_contentUpdateDownload) {
        m_contentUpdateDownload->disconnect(this);
        m_contentUpdateDownload->deleteLater();
    }
    m_contentUpdateDownload = new DownloadManager(this);
    connect(m_contentUpdateDownload, &DownloadManager::progress, this,
            &AppController::updateDownloadState);
    connect(m_contentUpdateDownload, &DownloadManager::paused, this,
            &AppController::updateDownloadState);
    connect(m_contentUpdateDownload, &DownloadManager::finished, this,
            &AppController::updateDownloadState);
    connect(m_contentUpdateDownload, &DownloadManager::failed, this,
            &AppController::updateDownloadState);
    connect(m_contentUpdateDownload, &DownloadManager::canceled, this,
            &AppController::updateDownloadState);
    DownloadRequest request;
    request.url = row.value(QStringLiteral("url")).toString();
    request.destination = QDir(gameDir).filePath(file);
    request.sha1 = row.value(QStringLiteral("sha1")).toString();
    request.size = row.value(QStringLiteral("size")).toLongLong();
    if (request.url.isEmpty() || request.sha1.isEmpty()) {
        setModStatus({}, tr("The content update has no downloadable file."));
        return;
    }
    const QString projectId = row.value(QStringLiteral("projectId")).toString();
    const QString versionId = row.value(QStringLiteral("versionId")).toString();
    const QString versionNumber = row.value(QStringLiteral("versionNumber")).toString();
    connect(m_contentUpdateDownload, &DownloadManager::finished, this,
            [this, kind, file, gameDir, projectId, versionId, versionNumber] {
        InstanceContent::ContentSource source;
        source.kind = kind;
        source.file = file;
        source.projectId = projectId;
        source.versionId = versionId;
        source.versionNumber = versionNumber;
        InstanceContent::saveContentSource(gameDir, source);
        for (int i = m_contentUpdates.size() - 1; i >= 0; --i) {
            const QVariantMap update = m_contentUpdates.at(i).toMap();
            if (update.value(QStringLiteral("kind")).toString() == kind
                && update.value(QStringLiteral("file")).toString() == file)
                m_contentUpdates.removeAt(i);
        }
        m_contentUpdateNewest.remove(kind + QLatin1Char('|') + file);
        emit contentUpdatesChanged();
        if (kind == QLatin1String("shader"))
            refreshShaderPacks();
        else if (kind == QLatin1String("datapack"))
            refreshDatapacks();
        else
            refreshResourcePacks();
        setModStatus(tr("Content pack updated."));
    });
    connect(m_contentUpdateDownload, &DownloadManager::failed, this,
            [this](const QString &error) {
        setModStatus({}, tr("Content update failed: %1").arg(error));
    });
    connect(m_contentUpdateDownload, &DownloadManager::canceled, this, [this] {
        setModStatus({}, tr("Content update canceled."));
    });
    setModStatus(tr("Downloading the content update…"));
    m_contentUpdateDownload->enqueue({ request });
    m_contentUpdateDownload->start();
}

// ---- Per-instance launch settings, account helpers ----

bool AppController::setInstanceLaunchSettings(const QString &id, int memoryMb,
                                              const QString &customJvmArgs,
                                              const QString &customGameArgs)
{
    const bool ok = m_instances->setLaunchSettings(id, memoryMb, customJvmArgs,
                                                   customGameArgs);
    if (id == m_activeInstanceId)
        updateActiveInstance();
    return ok;
}

bool AppController::addFavoriteServer(const QString &server)
{
    return m_settings->addFavoriteServer(server);
}

bool AppController::removeFavoriteServer(const QString &server)
{
    return m_settings->removeFavoriteServer(server);
}

bool AppController::addServer(const QString &name, const QString &address)
{
    return m_settings->addServer(name, address);
}

bool AppController::updateServer(int index, const QString &name, const QString &address)
{
    return m_settings->updateServer(index, name, address);
}

bool AppController::removeServer(int index)
{
    if (index < 0)
        return false;
    const QVariantList servers = m_settings->servers();
    if (index >= servers.size())
        return false;
    const QString address = servers.at(index).toMap().value(QStringLiteral("address")).toString();
    const bool ok = m_settings->removeServer(index);
    if (ok) {
        for (int i = m_serverStatuses.size() - 1; i >= 0; --i) {
            if (m_serverStatuses.at(i).toMap().value(QStringLiteral("address")).toString()
                    .compare(address, Qt::CaseInsensitive) == 0) {
                m_serverStatuses.removeAt(i);
            }
        }
        m_serverPingQueue.removeAll(address);
        emit serverStatusesChanged();
    }
    return ok;
}

void AppController::pingServer(const QString &address)
{
    const QString cleaned = address.trimmed();
    if (cleaned.isEmpty())
        return;
    if (m_serverPingQueue.contains(cleaned))
        return;
    // Remove an old status so the UI shows that a fresh query is in flight.
    for (int i = m_serverStatuses.size() - 1; i >= 0; --i) {
        if (m_serverStatuses.at(i).toMap().value(QStringLiteral("address")).toString()
                .compare(cleaned, Qt::CaseInsensitive) == 0) {
            m_serverStatuses.removeAt(i);
        }
    }
    m_serverPingQueue.removeAll(cleaned);
    m_serverPingQueue.append(cleaned);
    emit serverStatusesChanged();
    startNextServerPing();
}

void AppController::startNextServerPing()
{
    if (!m_serverPing || m_serverPingActive || m_serverPingQueue.isEmpty())
        return;
    const QString next = m_serverPingQueue.takeFirst();
    // Skip entries that disappeared while the queue was waiting.
    if (next.isEmpty())
        return startNextServerPing();
    m_serverPingActive = true;
    m_serverPingCurrent = next;
    m_serverPing->ping(next);
}

void AppController::pingAllServers()
{
    const QVariantList servers = m_settings->servers();
    for (const QVariant &value : servers) {
        const QString address = value.toMap().value(QStringLiteral("address")).toString();
        if (address.isEmpty() || m_serverPingQueue.contains(address)
            || (m_serverPingActive && address.compare(m_serverPingCurrent,
                                                       Qt::CaseInsensitive) == 0))
            continue;
        m_serverPingQueue.append(address);
    }
    emit serverStatusesChanged();
    startNextServerPing();
}

QString AppController::validateAccountForLaunch() const
{
    return m_accounts->launchValidationError();
}

// ---- Log and crash report browser ----

void AppController::refreshLogBrowser()
{
    const QString gameDir = activeGameDir();
    QVariantList logs;
    if (!gameDir.isEmpty()) {
        const QStringList crashes = CrashReports::recentCrashReports(gameDir, 10);
        const QStringList files = CrashReports::logFiles(gameDir);
        for (const QString &path : files) {
            const QFileInfo info(path);
            const bool isCrash = crashes.contains(path)
                || info.fileName().contains(QStringLiteral("crash"), Qt::CaseInsensitive);
            logs.append(QVariantMap {
                { QStringLiteral("path"), path },
                { QStringLiteral("name"), CrashReports::displayName(path) },
                { QStringLiteral("size"), info.size() },
                { QStringLiteral("modified"), info.lastModified().toMSecsSinceEpoch() },
                { QStringLiteral("crash"), isCrash },
            });
        }
    }
    QVariantList reports;
    if (!gameDir.isEmpty()) {
        for (const QString &path : CrashReports::recentCrashReports(gameDir, 10)) {
            const QFileInfo info(path);
            const QString text = CrashReports::readText(path, 512 * 1024);
            reports.append(QVariantMap {
                { QStringLiteral("path"), path },
                { QStringLiteral("name"), CrashReports::displayName(path) },
                { QStringLiteral("size"), info.size() },
                { QStringLiteral("modified"), info.lastModified().toMSecsSinceEpoch() },
                { QStringLiteral("highlights"), CrashReports::crashHighlights(text) },
                { QStringLiteral("diagnosis"), CrashReports::diagnose(text) },
            });
        }
    }
    if (logs == m_logEntries && reports == m_crashEntries)
        return;
    m_logEntries = logs;
    m_crashEntries = reports;
    emit logBrowserChanged();
}

void AppController::openLogEntry(const QString &path)
{
    if (path.isEmpty() || !QFileInfo::exists(path))
        return;
    m_selectedLogPath = path;
    m_selectedLogText = CrashReports::readText(path);
    m_selectedLogHighlights = CrashReports::crashHighlights(m_selectedLogText);
    m_selectedLogDiagnosis = CrashReports::diagnose(m_selectedLogText);
    emit selectedLogChanged();
}

void AppController::uploadSelectedLog()
{
    if (m_logUploadRunning)
        return;
    if (m_selectedLogText.isEmpty()) {
        m_logUploadError = tr("Select a log to upload.");
        m_logUploadUrl.clear();
        emit logUploadChanged();
        return;
    }
    m_logUploadRunning = true;
    m_logUploadError.clear();
    m_logUploadUrl.clear();
    emit logUploadChanged();

    QNetworkRequest request(QUrl(QStringLiteral("https://api.mclo.gs/1/log")));
    request.setHeader(QNetworkRequest::ContentTypeHeader,
                      QStringLiteral("application/x-www-form-urlencoded"));
    const QByteArray body = QByteArrayLiteral("content=")
        + QUrl::toPercentEncoding(m_selectedLogText);
    QNetworkReply *reply = m_logUploadNetwork->post(request, body);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        m_logUploadRunning = false;
        const QByteArray data = reply->readAll();
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError && data.isEmpty()) {
            m_logUploadError = reply->errorString();
            emit logUploadChanged();
            return;
        }
        QJsonParseError parseError{};
        const QJsonDocument document = QJsonDocument::fromJson(data, &parseError);
        const QJsonObject object = document.object();
        if (parseError.error == QJsonParseError::NoError
            && object.value(QStringLiteral("success")).toBool()) {
            m_logUploadUrl = object.value(QStringLiteral("url")).toString();
            if (!m_logUploadUrl.isEmpty())
                QApplication::clipboard()->setText(m_logUploadUrl);
        } else {
            m_logUploadError = object.value(QStringLiteral("error")).toString();
            if (m_logUploadError.isEmpty())
                m_logUploadError = tr("The log could not be uploaded.");
        }
        emit logUploadChanged();
    });
}

void AppController::refreshResourcePacks()
{
    const QString gameDir = activeGameDir();
    m_instanceResourcePacks.clear();
    if (!gameDir.isEmpty()) {
        for (const InstanceContent::ResourcePackInfo &info :
             InstanceContent::resourcePacks(gameDir)) {
            QVariantMap row = instanceContentToRow(info);
            row.insert(QStringLiteral("preview"),
                       InstanceContent::extractPackPreview(
                           gameDir, QStringLiteral("resourcepacks"), info.file));
            m_instanceResourcePacks.append(row);
        }
    }
    emit instanceResourcePacksChanged();
}

bool AppController::setResourcePackEnabled(const QString &file, bool enabled)
{
    const bool ok = InstanceContent::setResourcePackEnabled(activeGameDir(), file, enabled);
    refreshResourcePacks();
    if (!ok)
        setModStatus({}, tr("The change could not be written to options.txt."));
    return ok;
}

bool AppController::moveResourcePack(const QString &file, int offset)
{
    const bool ok = InstanceContent::moveResourcePack(activeGameDir(), file, offset);
    refreshResourcePacks();
    return ok;
}

bool AppController::importResourcePack(const QUrl &file)
{
    const bool ok = InstanceContent::importPack(activeGameDir(), QStringLiteral("resourcepacks"),
                                                localFile(file));
    refreshResourcePacks();
    if (!ok)
        setModStatus({}, tr("The resource pack could not be imported (it may already exist)."));
    return ok;
}

bool AppController::removeResourcePack(const QString &file)
{
    const QString gameDir = activeGameDir();
    const bool ok = InstanceContent::removePack(gameDir, QStringLiteral("resourcepacks"), file);
    if (ok)
        InstanceContent::removeContentSource(gameDir, QStringLiteral("resourcepack"),
                                             QStringLiteral("resourcepacks/") + file);
    refreshResourcePacks();
    return ok;
}

void AppController::refreshDatapacks()
{
    const QString gameDir = activeGameDir();
    m_instanceWorlds = gameDir.isEmpty() ? QStringList() : InstanceContent::worlds(gameDir);
    if (!m_datapackWorld.isEmpty() && !m_instanceWorlds.contains(m_datapackWorld))
        m_datapackWorld.clear();
    if (m_datapackWorld.isEmpty() && !m_instanceWorlds.isEmpty())
        m_datapackWorld = m_instanceWorlds.first();
    m_instanceDatapacks.clear();
    if (!gameDir.isEmpty() && !m_datapackWorld.isEmpty()) {
        for (const InstanceContent::DatapackInfo &info :
             InstanceContent::datapacks(gameDir, m_datapackWorld)) {
            m_instanceDatapacks.append(QVariantMap {
                { QStringLiteral("file"), info.file },
                { QStringLiteral("enabled"), info.enabled },
            });
        }
    }
    emit instanceWorldsChanged();
    emit instanceDatapacksChanged();
}

void AppController::selectDatapackWorld(const QString &world)
{
    m_datapackWorld = world;
    refreshDatapacks();
}

bool AppController::importDatapack(const QUrl &file)
{
    const bool ok = InstanceContent::importPack(activeGameDir(), QStringLiteral("datapacks"),
                                                localFile(file));
    refreshDatapacks();
    if (!ok)
        setModStatus({}, tr("The data pack could not be imported (it may already exist)."));
    return ok;
}

bool AppController::removeDatapack(const QString &name)
{
    const QString gameDir = activeGameDir();
    const bool ok = InstanceContent::removePack(gameDir, QStringLiteral("datapacks"), name);
    if (ok) {
        QString file = name;
        if (file.startsWith(QStringLiteral("disabled/")))
            file = file.mid(QStringLiteral("disabled/").size());
        InstanceContent::removeContentSource(
            gameDir, QStringLiteral("datapack"),
            QStringLiteral("saves/") + m_datapackWorld + QStringLiteral("/datapacks/") + file);
    }
    refreshDatapacks();
    return ok;
}

void AppController::openDatapackFolder()
{
    const QString gameDir = activeGameDir();
    if (gameDir.isEmpty() || m_datapackWorld.isEmpty())
        return;
    const QString path = QDir(gameDir).filePath(QStringLiteral("saves/")
                                                     + m_datapackWorld
                                                     + QStringLiteral("/datapacks"));
    QDir().mkpath(path);
    QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}


void AppController::refreshShaderPacks()
{
    const QString gameDir = activeGameDir();
    m_instanceShaderPacks.clear();
    if (!gameDir.isEmpty()) {
        for (const InstanceContent::ShaderPackInfo &info :
             InstanceContent::shaderPacks(gameDir)) {
            m_instanceShaderPacks.append(QVariantMap {
                { QStringLiteral("file"), info.file },
                { QStringLiteral("description"), info.description },
                { QStringLiteral("format"), info.packFormat },
                { QStringLiteral("enabled"), info.enabled },
                { QStringLiteral("hasConfig"), info.hasConfig },
                { QStringLiteral("preview"), InstanceContent::extractPackPreview(
                      gameDir, QStringLiteral("shaderpacks"), info.file) },
            });
        }
    }
    emit instanceShaderPacksChanged();
}

bool AppController::importShaderPack(const QUrl &file)
{
    const bool ok = InstanceContent::importPack(activeGameDir(), QStringLiteral("shaderpacks"),
                                                localFile(file));
    refreshShaderPacks();
    if (!ok)
        setModStatus({}, tr("The shader pack could not be imported (it may already exist)."));
    return ok;
}

bool AppController::removeShaderPack(const QString &file)
{
    const QString gameDir = activeGameDir();
    const bool ok = InstanceContent::removePack(gameDir, QStringLiteral("shaderpacks"), file);
    if (ok)
        InstanceContent::removeContentSource(gameDir, QStringLiteral("shader"),
                                             QStringLiteral("shaderpacks/") + file);
    refreshShaderPacks();
    return ok;
}

void AppController::searchShaderPacks(const QString &query)
{
    if (m_activeInstanceId.isEmpty()) {
        setModStatus({}, tr("Select an instance before searching for shader packs."));
        return;
    }
    m_shaderResults.clear();
    emit shaderResultsChanged();
    m_shaderSearchActive = true;
    m_shaderSearchRunning = true;
    emit shaderResultsChanged();
    setModStatus(tr("Searching Modrinth for shader packs…"));
    m_modrinth->search(query, m_activeInstance.value(QStringLiteral("versionId")).toString(),
                       {}, 25, 0, QStringLiteral("shader"), QStringLiteral("relevance"),
                       QStringLiteral("shaderSearch"));
}

void AppController::installShaderPack(const QString &projectId)
{
    if (!m_shaderInstallProjectId.isEmpty())
        return; // an install is already on its way
    if (!m_shaderProjectsById.contains(projectId))
        return;
    if (m_mods->isBusy()) {
        setModStatus({}, tr("Another mod operation is already running."));
        return;
    }
    m_shaderInstallProjectId = projectId;
    m_shaderInstallInstanceId = m_activeInstanceId;
    m_shaderInstallGameDir = activeGameDir();
    setModStatus(tr("Looking up the shader pack versions…"));
    m_modrinth->versions(projectId,
                         m_activeInstance.value(QStringLiteral("versionId")).toString(),
                         {});
}

void AppController::startShaderDownload()
{
    const ModrinthFile *file = m_shaderInstallVersion.primaryFile();
    const QString gameDir = m_shaderInstallGameDir;
    if (!file || file->url.isEmpty() || file->filename.isEmpty() || gameDir.isEmpty()) {
        setModStatus({}, tr("The shader pack has no downloadable file."));
        cancelShaderInstall();
        return;
    }

    if (m_shaderDownloads) {
        m_shaderDownloads->disconnect(this);
        m_shaderDownloads->deleteLater();
    }
    m_shaderDownloads = new DownloadManager(this);
    connect(m_shaderDownloads, &DownloadManager::progress, this,
            &AppController::updateDownloadState);
    connect(m_shaderDownloads, &DownloadManager::paused, this,
            &AppController::updateDownloadState);
    connect(m_shaderDownloads, &DownloadManager::finished, this,
            &AppController::updateDownloadState);
    connect(m_shaderDownloads, &DownloadManager::failed, this,
            &AppController::updateDownloadState);
    connect(m_shaderDownloads, &DownloadManager::canceled, this,
            &AppController::updateDownloadState);
    const QString shaderProject = m_shaderInstallProjectId;
    const ModrinthVersion shaderVersion = m_shaderInstallVersion;
    const QString shaderFile = file->filename;
    connect(m_shaderDownloads, &DownloadManager::finished, this,
            [this, gameDir, shaderProject, shaderVersion, shaderFile] {
        InstanceContent::ContentSource source;
        source.kind = QStringLiteral("shader");
        source.file = QStringLiteral("shaderpacks/") + shaderFile;
        source.projectId = shaderProject;
        source.versionId = shaderVersion.id;
        source.versionNumber = shaderVersion.versionNumber;
        InstanceContent::saveContentSource(gameDir, source);
        refreshShaderPacks();
        setModStatus(tr("Shader pack installed."));
        cancelShaderInstall();
    });
    connect(m_shaderDownloads, &DownloadManager::failed, this, [this](const QString &error) {
        setModStatus({}, tr("Shader download failed: %1").arg(error));
        cancelShaderInstall();
    });
    connect(m_shaderDownloads, &DownloadManager::canceled, this, [this] {
        setModStatus({}, tr("Shader download canceled."));
        cancelShaderInstall();
    });
    connect(m_shaderDownloads, &DownloadManager::progress, this,
            [this](int completed, int total, qint64 received, qint64 bytesTotal) {
                setStatusMessage(tr("Downloading the shader pack… %1/%2")
                                     .arg(completed)
                                     .arg(total));
            }, Qt::UniqueConnection);
    setStatusMessage(tr("Downloading the shader pack…"));
    QVector<DownloadRequest> requests;
    DownloadRequest request;
    request.url = file->url;
    request.destination = QDir(m_shaderInstallGameDir).filePath(
        QStringLiteral("shaderpacks/") + file->filename);
    request.sha1 = file->sha1;
    request.size = file->size > 0 ? file->size : -1;
    requests.append(request);
    m_shaderDownloads->enqueue(requests);
    m_shaderDownloads->start();
}

void AppController::cancelShaderInstall()
{
    m_shaderInstallProjectId.clear();
    m_shaderInstallInstanceId.clear();
    m_shaderInstallGameDir.clear();
    m_shaderInstallVersion = {};
}

// The mod recommendations follow the same idea, but for the loader of the
// instance: the most downloaded mods that fit its game version and loader
// — usually exactly what a fresh loader installation still needs.
void AppController::loadRecommendedMods()
{
    if (m_recommendedModsActive || m_activeInstanceId.isEmpty())
        return;
    const QString loader = activeInstanceLoader();
    if (loader.isEmpty())
        return; // mods need a loader; without one there is nothing to recommend
    m_recommendedModsActive = true;
    m_modrinth->search({}, m_activeInstance.value(QStringLiteral("versionId")).toString(),
                       {loader}, 8, 0, QStringLiteral("mod"), QStringLiteral("downloads"),
                       QStringLiteral("modRecommendations"));
}

// The shader recommendations are Modrinth's own popularity ranking: the
// shader projects with the most downloads that support the instance's
// game version — live, without a curated list.
void AppController::loadRecommendedShaders()
{
    if (m_recommendedShadersActive || m_activeInstanceId.isEmpty())
        return;
    m_recommendedShadersActive = true;
    m_modrinth->search({}, m_activeInstance.value(QStringLiteral("versionId")).toString(),
                       {}, 8, 0, QStringLiteral("shader"), QStringLiteral("downloads"),
                       QStringLiteral("shaderRecommendations"));
}

// ---- Data packs on Modrinth (categories:datapack) ----

void AppController::loadRecommendedDatapacks()
{
    if (m_recommendedDatapacksActive || m_activeInstanceId.isEmpty())
        return;
    m_recommendedDatapacksActive = true;
    m_modrinth->search({}, m_activeInstance.value(QStringLiteral("versionId")).toString(),
                       {QStringLiteral("datapack")}, 8, 0, QStringLiteral("datapack"),
                       QStringLiteral("downloads"),
                       QStringLiteral("datapackRecommendations"));
}

void AppController::searchDatapacks(const QString &query)
{
    if (m_activeInstanceId.isEmpty()) {
        setModStatus({}, tr("Select an instance before searching for data packs."));
        return;
    }
    m_datapackResults.clear();
    emit datapackResultsChanged();
    m_datapackSearchActive = true;
    m_datapackSearchRunning = true;
    emit datapackResultsChanged();
    setModStatus(tr("Searching Modrinth for data packs…"));
    m_modrinth->search(query, m_activeInstance.value(QStringLiteral("versionId")).toString(),
                       {QStringLiteral("datapack")}, 25, 0, QStringLiteral("datapack"),
                       QStringLiteral("relevance"), QStringLiteral("datapackSearch"));
}

void AppController::installDatapack(const QString &projectId)
{
    if (!m_datapackInstallProjectId.isEmpty())
        return; // an install is already on its way
    if (!m_datapackProjectsById.contains(projectId))
        return;
    if (m_datapackWorld.isEmpty()) {
        setModStatus({}, tr("Select a world before installing a data pack."));
        return;
    }
    m_datapackInstallProjectId = projectId;
    m_datapackInstallWorld = m_datapackWorld;
    m_datapackInstallGameDir = activeGameDir();
    setModStatus(tr("Looking up the data pack versions…"));
    m_modrinth->versions(projectId,
                         m_activeInstance.value(QStringLiteral("versionId")).toString(),
                         {});
}

void AppController::startDatapackDownload()
{
    const ModrinthFile *file = m_datapackInstallVersion.primaryFile();
    const QString gameDir = m_datapackInstallGameDir;
    if (!file || file->url.isEmpty() || file->filename.isEmpty() || gameDir.isEmpty()) {
        setModStatus({}, tr("The data pack has no downloadable file."));
        cancelDatapackInstall();
        return;
    }

    if (m_datapackDownloads) {
        m_datapackDownloads->disconnect(this);
        m_datapackDownloads->deleteLater();
    }
    m_datapackDownloads = new DownloadManager(this);
    connect(m_datapackDownloads, &DownloadManager::progress, this,
            &AppController::updateDownloadState);
    connect(m_datapackDownloads, &DownloadManager::paused, this,
            &AppController::updateDownloadState);
    connect(m_datapackDownloads, &DownloadManager::finished, this,
            &AppController::updateDownloadState);
    connect(m_datapackDownloads, &DownloadManager::failed, this,
            &AppController::updateDownloadState);
    connect(m_datapackDownloads, &DownloadManager::canceled, this,
            &AppController::updateDownloadState);
    const QString datapackProject = m_datapackInstallProjectId;
    const QString datapackWorld = m_datapackInstallWorld;
    const QString datapackDir = gameDir;
    const ModrinthVersion datapackVersion = m_datapackInstallVersion;
    const QString datapackFile = file->filename;
    connect(m_datapackDownloads, &DownloadManager::finished, this,
            [this, datapackProject, datapackWorld, datapackDir, datapackVersion,
             datapackFile] {
        InstanceContent::ContentSource source;
        source.kind = QStringLiteral("datapack");
        source.file = QStringLiteral("saves/") + datapackWorld
            + QStringLiteral("/datapacks/") + datapackFile;
        source.projectId = datapackProject;
        source.versionId = datapackVersion.id;
        source.versionNumber = datapackVersion.versionNumber;
        InstanceContent::saveContentSource(datapackDir, source);
        refreshDatapacks();
        setModStatus(tr("Data pack installed."));
        cancelDatapackInstall();
    });
    connect(m_datapackDownloads, &DownloadManager::failed, this, [this](const QString &error) {
        setModStatus({}, tr("Data pack download failed: %1").arg(error));
        cancelDatapackInstall();
    });
    connect(m_datapackDownloads, &DownloadManager::canceled, this, [this] {
        setModStatus({}, tr("Data pack download canceled."));
        cancelDatapackInstall();
    });
    setStatusMessage(tr("Downloading the data pack…"));
    QVector<DownloadRequest> requests;
    DownloadRequest request;
    request.url = file->url;
    request.destination = QDir(gameDir).filePath(QStringLiteral("saves/") + m_datapackInstallWorld
                                                      + QStringLiteral("/datapacks/")
                                                      + file->filename);
    request.sha1 = file->sha1;
    request.size = file->size > 0 ? file->size : -1;
    requests.append(request);
    m_datapackDownloads->enqueue(requests);
    m_datapackDownloads->start();
}

void AppController::cancelDatapackInstall()
{
    m_datapackInstallProjectId.clear();
    m_datapackInstallWorld.clear();
    m_datapackInstallGameDir.clear();
    m_datapackInstallVersion = {};
}

void AppController::exportMrpack(const QString &instanceId, const QString &name,
                                 const QString &versionId, const QString &archivePath)
{
    if (m_mrpackExport)
        return; // an export is already waiting for its metadata
    const QVariantMap instance = m_instances->findById(instanceId);
    const QString gameDir = instance.value(QStringLiteral("gameDir")).toString();
    if (instance.isEmpty() || gameDir.isEmpty()) {
        setModStatus({}, tr("The instance does not exist."));
        return;
    }

    MrpackExportState state;
    state.instanceId = instanceId;
    state.name = name.trimmed().isEmpty()
        ? instance.value(QStringLiteral("name")).toString() : name.trimmed();
    state.versionId = versionId.trimmed().isEmpty() ? QStringLiteral("1.0.0")
                                                    : versionId.trimmed();
    state.archivePath = archivePath;
    state.gameDir = gameDir;
    state.loaderType = instance.value(QStringLiteral("loaderType")).toString();
    state.loaderVersion = instance.value(QStringLiteral("loaderVersion")).toString();
    state.mods = m_mods->installedMods(instanceId, gameDir);

    // The mods with a Modrinth version are asked for their download files
    // in one bulk request; the rest waits.
    QStringList versionIds;
    for (const QVariant &value : std::as_const(state.mods)) {
        const QString versionId2 =
            value.toMap().value(QStringLiteral("versionId")).toString();
        if (!versionId2.isEmpty() && !versionIds.contains(versionId2))
            versionIds.append(versionId2);
    }

    if (versionIds.isEmpty()) {
        // Nothing to resolve online: straight to the archive.
        m_mrpackExport = state;
        finishMrpackExport({});
        return;
    }
    state.pendingBulkIds = versionIds.size();
    m_mrpackExport = state;
    setStatusMessage(tr("Reading the mod metadata from Modrinth…"));
    m_modrinth->versionsBulk(versionIds, QStringLiteral("mrpackExport"));
}

void AppController::finishMrpackExport(const QVector<ModrinthVersion> &versions)
{
    if (!m_mrpackExport)
        return;
    const MrpackExportState state = *m_mrpackExport;
    m_mrpackExport.reset();

    // Resolve every installed mod that has a Modrinth version to its
    // download file; a file that cannot be resolved (the version is gone,
    // the file was renamed by hand) travels below overrides/ instead.
    QHash<QString, const ModrinthVersion *> versionById;
    for (const ModrinthVersion &version : versions)
        versionById.insert(version.id, &version);

    QVector<MrpackExport::FileEntry> entries;
    QStringList downloadedModFiles;
    QStringList overrideModFiles;
    for (const QVariant &value : std::as_const(state.mods)) {
        const QVariantMap mod = value.toMap();
        const QString fileName = mod.value(QStringLiteral("fileName")).toString();
        const ModrinthVersion *version =
            versionById.value(mod.value(QStringLiteral("versionId")).toString());
        const ModrinthFile *file = nullptr;
        if (version) {
            for (const ModrinthFile &candidate : version->files) {
                if (candidate.filename == fileName) {
                    file = &candidate;
                    break;
                }
            }
        }
        // The downloaded file must match the recorded hash — a file that
        // was modified by hand cannot be replaced by the CDN copy.
        if (file && (mod.value(QStringLiteral("sha1")).toString().isEmpty()
                     || file->sha1.isEmpty()
                     || mod.value(QStringLiteral("sha1")).toString()
                            == file->sha1)) {
            MrpackExport::FileEntry entry;
            entry.path = QStringLiteral("mods/") + fileName;
            entry.url = file->url;
            entry.sha1 = file->sha1;
            entry.sha512 = file->sha512;
            entry.size = file->size;
            entries.append(entry);
            downloadedModFiles.append(QStringLiteral("mods/") + fileName);
        } else {
            overrideModFiles.append(QStringLiteral("mods/") + fileName);
        }
    }

    const QByteArray indexJson = MrpackExport::buildIndexJson(
        state.name, state.versionId,
        m_instances->findById(state.instanceId)
            .value(QStringLiteral("versionId")).toString(),
        state.loaderType, state.loaderVersion, entries);

    QStringList overrides = MrpackExport::collectOverridePaths(state.gameDir,
                                                               downloadedModFiles);

    QString error;
    if (!MrpackExport::write(state.archivePath, indexJson, state.gameDir, overrides,
                             &error)) {
        setStatusMessage(tr("The modpack could not be exported: %1").arg(error));
        setModStatus({}, error);
        return;
    }
    const int downloaded = entries.size();
    const int packed = overrides.size();
    setStatusMessage(tr("Modpack exported: %1 downloaded on import, %2 packed "
                        "into overrides.")
                         .arg(downloaded)
                         .arg(packed));
    setModStatus(tr("Modpack exported to %1.").arg(state.archivePath));
}

void AppController::confirmInstallPlan(const QStringList &optionalProjectIds)
{
    if (m_planVersion.id.isEmpty())
        return;
    const QString gameDir = m_activeInstance.value(QStringLiteral("gameDir")).toString();
    if (gameDir.isEmpty()) {
        setModStatus({}, tr("The instance has no game directory."));
        return;
    }
    setModStatus(tr("Installing %1…").arg(m_planVersion.name));
    m_mods->install(m_activeInstanceId, gameDir, m_planVersion,
                    m_activeInstance.value(QStringLiteral("versionId")).toString(),
                    {activeInstanceLoader()}, optionalProjectIds);
    m_planVersion = {};
    m_installPlan.clear();
    emit installPlanChanged();
}

void AppController::cancelInstallPlan()
{
    m_planVersion = {};
    m_planAwaitingVersion = false;
    m_planVersionId.clear();
    m_planTitles.clear();
    m_planVersionNumbers.clear();
    m_planVersionsPending.clear();
    m_planProjectsPending.clear();
    m_installPlan.clear();
    emit installPlanChanged();
}

// The version of the plan has arrived; its dependencies trigger the bulk
// lookups of their titles and pinned version numbers.
void AppController::buildInstallPlan(const ModrinthVersion &version)
{
    m_planVersion = version;
    m_planTitles.clear();
    m_planVersionNumbers.clear();
    QStringList versionIds;
    QStringList projectIds;
    for (const ModrinthDependency &dependency : version.dependencies) {
        if (dependency.type != QLatin1String("required")
            && dependency.type != QLatin1String("optional"))
            continue;
        if (!dependency.versionId.isEmpty()
            && !versionIds.contains(dependency.versionId))
            versionIds.append(dependency.versionId);
        if (!dependency.projectId.isEmpty()
            && !projectIds.contains(dependency.projectId))
            projectIds.append(dependency.projectId);
    }
    m_planVersionsPending = versionIds;
    m_planProjectsPending = projectIds;
    if (versionIds.isEmpty() && projectIds.isEmpty()) {
        finalizeInstallPlan();
        return;
    }
    if (!versionIds.isEmpty())
        m_modrinth->versionsBulk(versionIds);
    if (!projectIds.isEmpty())
        m_modrinth->projectsBulk(projectIds);
}

// Assembles the dialog rows once every lookup of the plan has come back.
void AppController::finalizeInstallPlan()
{
    QVariantList plan;
    plan.append(QVariantMap {
        { QStringLiteral("kind"), QStringLiteral("self") },
        { QStringLiteral("versionNumber"), m_planVersion.versionNumber },
        { QStringLiteral("type"), QStringLiteral("self") },
    });
    for (const ModrinthDependency &dependency : m_planVersion.dependencies) {
        if (dependency.type != QLatin1String("required")
            && dependency.type != QLatin1String("optional"))
            continue;
        plan.append(QVariantMap {
            { QStringLiteral("kind"), QStringLiteral("dependency") },
            { QStringLiteral("projectId"), dependency.projectId },
            { QStringLiteral("title"), m_planTitles.value(dependency.projectId) },
            // Without a pinned version the compatible one is picked later.
            { QStringLiteral("versionNumber"),
              dependency.versionId.isEmpty()
                  ? QString()
                  : m_planVersionNumbers.value(dependency.versionId) },
            { QStringLiteral("type"), dependency.type },
        });
    }
    m_installPlan = plan;
    emit installPlanChanged();
}

void AppController::installModVersion(const QString &versionId)
{
    if (versionId.isEmpty())
        return;
    if (m_activeInstanceId.isEmpty()) {
        setModStatus({}, tr("Select an instance before installing mods."));
        return;
    }
    const QString gameDir = m_activeInstance.value(QStringLiteral("gameDir")).toString();
    if (gameDir.isEmpty()) {
        setModStatus({}, tr("The instance has no game directory."));
        return;
    }

    // The version is fetched again so that its dependencies are known.
    m_pendingModVersionId = versionId;
    m_modrinth->version(versionId);
}

void AppController::loadInstallLoaderVersions(const QString &type, const QString &minecraftVersion)
{
    if (type.trimmed().isEmpty() || minecraftVersion.trimmed().isEmpty())
        return;
    m_installLoaderVersions.clear();
    emit installLoaderVersionsChanged();
    m_installLoaders->loadVersions(type.trimmed().toLower(), minecraftVersion.trimmed());
}

void AppController::searchMods(const QString &query)
{
    if (m_activeInstanceId.isEmpty()) {
        setModStatus({}, tr("Select an instance before searching for mods."));
        return;
    }
    const QString loader = activeInstanceLoader();
    if (loader.isEmpty()) {
        setModStatus({}, tr("Install a Fabric or Quilt loader for this instance first."));
        return;
    }

    const QString gameVersion = m_activeInstance.value(QStringLiteral("versionId")).toString();
    m_modSearchRunning = true;
    emit modSearchRunningChanged();
    setModStatus(tr("Searching Modrinth…"));
    // Mod searches must be restricted to mods: without the project type
    // Modrinth also ranks modpacks, shaders and resource packs in the hits.
    m_modrinth->search(query, gameVersion, {loader}, 25, 0, QStringLiteral("mod"),
                      QStringLiteral("relevance"), QStringLiteral("modSearch"));
}

void AppController::installMod(const QString &projectId)
{
    if (m_activeInstanceId.isEmpty()) {
        setModStatus({}, tr("Select an instance before installing mods."));
        return;
    }
    const QString loader = activeInstanceLoader();
    if (loader.isEmpty()) {
        setModStatus({}, tr("Install a Fabric or Quilt loader for this instance first."));
        return;
    }

    const QString gameVersion = m_activeInstance.value(QStringLiteral("versionId")).toString();
    const QString gameDir = m_activeInstance.value(QStringLiteral("gameDir")).toString();
    if (gameDir.isEmpty()) {
        setModStatus({}, tr("The instance has no game directory."));
        return;
    }

    setModStatus(tr("Looking up the available versions…"));
    // The quick install of the newest version ignores whatever the detail
    // view may have requested before.
    m_versionsForDetails = false;
    m_quickInstallProjectId = projectId;
    m_quickInstallTarget = {
        {QStringLiteral("instanceId"), m_activeInstanceId},
        {QStringLiteral("gameDir"), gameDir},
        {QStringLiteral("versionId"), gameVersion},
        {QStringLiteral("loader"), loader},
    };
    m_modrinth->versions(projectId, gameVersion, {loader});
}

void AppController::removeMod(const QString &fileName)
{
    if (m_activeInstanceId.isEmpty())
        return;
    const QString gameDir = m_activeInstance.value(QStringLiteral("gameDir")).toString();
    m_mods->remove(m_activeInstanceId, gameDir, fileName);
    refreshModsForActiveInstance();
}

void AppController::cancelModInstall()
{
    m_mods->cancel();
}

void AppController::cancelLoaderInstall()
{
    m_loaders->cancel();
}

void AppController::cancelModpackImport()
{
    m_modpacks->cancel();
}

void AppController::loadLoaderVersions(const QString &type)
{
    if (m_activeInstanceId.isEmpty()) {
        setModStatus({}, tr("Select an instance before installing a loader."));
        return;
    }
    const QString gameVersion = m_activeInstance.value(QStringLiteral("versionId")).toString();
    if (gameVersion.isEmpty()) {
        setModStatus({}, tr("The instance has no Minecraft version."));
        return;
    }
    setModStatus(tr("Loading %1 versions…").arg(type));
    // The list of the previous type is gone immediately; it must not be
    // installable as the version of the new type while the request is out.
    if (!m_loaderVersions.isEmpty()) {
        m_loaderVersions.clear();
        emit loaderVersionsChanged();
    }
    m_loaders->loadVersions(type, gameVersion);
}

void AppController::installLoader(const QString &type, const QString &version)
{
    if (m_activeInstanceId.isEmpty()) {
        setModStatus({}, tr("Select an instance before installing a loader."));
        return;
    }
    const QString gameVersion = m_activeInstance.value(QStringLiteral("versionId")).toString();
    const QString gameDir = m_activeInstance.value(QStringLiteral("gameDir")).toString();
    if (gameVersion.isEmpty() || gameDir.isEmpty()) {
        setModStatus({}, tr("The instance is incomplete."));
        return;
    }
    // The Forge and NeoForge installers need a Java runtime. When the
    // detection is still running the installation waits for it.
    QString javaPath = javaForInstance(m_activeInstanceId);
    if (javaPath.isEmpty() && m_java->isDetecting()
        && (type == QLatin1String("forge") || type == QLatin1String("neoforge"))) {
        setModStatus({}, tr("Waiting for the Java detection…"));
        connect(m_java, &JavaDetector::detectionFinished, this,
                [this, type, version] { installLoader(type, version); },
                Qt::SingleShotConnection);
        return;
    }

    m_loaders->install(type, gameVersion, version, m_activeInstanceId, gameDir, javaPath);
}

// The Java runtime that the loader installer needs.
QString AppController::javaForInstance(const QString &instanceId) const
{
    QString error;
    VersionMeta meta;
    const QVariantMap instance = m_instances->findById(instanceId);
    if (!loadMetaForInstance(instance, &meta, &error))
        return {};
    const int required = meta.javaMajorVersion > 0 ? meta.javaMajorVersion : 8;
    return findJavaForMajor(required, &error);
}

void AppController::removeLoader()
{
    if (m_activeInstanceId.isEmpty())
        return;
    m_loaders->removeLoader(m_activeInstanceId);
    m_instances->setLoader(m_activeInstanceId, QString(), QString());
    updateActiveInstance();
    refreshModsForActiveInstance();
    setModStatus(tr("The loader was removed."));
}

void AppController::applyProxy()
{
    // The proxy of the settings has priority over the environment. Every
    // loader manager passes it on to the Java installer process; the
    // application proxy covers the network requests themselves.
    m_loaders->setProxyUrl(m_settings->proxyUrl());
    m_installLoaders->setProxyUrl(m_settings->proxyUrl());
    m_installFlowLoaders->setProxyUrl(m_settings->proxyUrl());
    if (!m_settings->proxyUrl().trimmed().isEmpty()) {
        QNetworkProxy proxy;
        if (Proxy::fromUrl(m_settings->proxyUrl(), &proxy))
            QNetworkProxy::setApplicationProxy(proxy);
        return;
    }
    // Without a proxy in the settings the environment is used.
    QNetworkProxy proxy;
    if (Proxy::fromEnvironment(&proxy))
        QNetworkProxy::setApplicationProxy(proxy);
}

void AppController::updateLoaderInstallerLog()
{
    const QString log = m_loaders->installerLog();
    const bool available = m_loaders->installerLogAvailable() && !log.isEmpty();
    if (available == m_loaderInstallerLogAvailable && log == m_loaderInstallerLog)
        return;
    m_loaderInstallerLog = log;
    m_loaderInstallerLogAvailable = available;
    emit loaderInstallerLogChanged();
}

void AppController::updateDownloadState()
{
    bool active = false;
    double progress = 0.0;
    bool paused = false;
    qint64 speed = 0;
    qint64 eta = -1;
    QString title;
    QString detail;

    auto captureDownload = [&](auto *manager) {
        paused = manager->isPaused();
        speed = manager->bytesPerSecond();
        eta = manager->etaSeconds();
    };

    // The first running download wins, they never run at the same time.
    if (m_installer->isRunning()) {
        active = true;
        progress = m_installer->progress();
        title = tr("Installing Minecraft");
        detail = m_installer->stage();
        if (!m_installer->detail().isEmpty()) {
            detail = detail.isEmpty() ? m_installer->detail()
                                      : QStringLiteral("%1 · %2").arg(detail, m_installer->detail());
        }
        captureDownload(m_installer);
    } else if (m_mods->isBusy()) {
        active = true;
        progress = m_mods->progress();
        title = tr("Installing mods");
        detail = m_mods->progressText().isEmpty() ? m_mods->status() : m_mods->progressText();
        captureDownload(m_mods);
    } else if (m_loaders->isBusy()) {
        active = true;
        progress = m_loaders->progress();
        title = tr("Installing the %1 loader").arg(m_loaders->type());
        detail = m_loaders->progressText().isEmpty() ? m_loaders->status() : m_loaders->progressText();
        captureDownload(m_loaders);
    } else if (m_installFlowLoaders->isBusy()) {
        active = true;
        progress = m_installFlowLoaders->progress();
        title = tr("Installing the %1 loader").arg(m_installFlowLoaders->type());
        detail = m_installFlowLoaders->progressText().isEmpty()
                     ? m_installFlowLoaders->status()
                     : m_installFlowLoaders->progressText();
        captureDownload(m_installFlowLoaders);
    } else if (m_modpacks->isRunning()) {
        active = true;
        progress = m_modpacks->progress();
        title = tr("Importing the modpack");
        detail = m_modpacks->progressText().isEmpty() ? m_modpacks->status()
                                                      : m_modpacks->progressText();
        captureDownload(m_modpacks);
    } else if (m_modpackDownload && m_modpackDownload->isRunning()) {
        active = true;
        progress = m_modpackDownload->bytesTotal() > 0
            ? double(m_modpackDownload->bytesReceived()) / double(m_modpackDownload->bytesTotal())
            : -1.0;
        title = m_modpackDownloadIsUpdate ? tr("Downloading the modpack update")
                                          : tr("Downloading the modpack");
        detail = Format::download(m_modpackDownload->completedCount(),
                                   m_modpackDownload->totalCount(),
                                   m_modpackDownload->bytesReceived(),
                                   m_modpackDownload->bytesTotal());
        paused = m_modpackDownload->isPaused();
        speed = m_modpackDownload->bytesPerSecond();
        eta = m_modpackDownload->etaSeconds();
    } else if (m_transfers->isRunning()) {
        active = true;
        progress = m_transfers->progress();
        title = m_transfers->status();
        detail = m_transfers->progressText();
    } else if (m_shaderDownloads && m_shaderDownloads->isRunning()) {
        active = true;
        progress = m_shaderDownloads->bytesTotal() > 0
            ? double(m_shaderDownloads->bytesReceived()) / double(m_shaderDownloads->bytesTotal())
            : -1.0;
        title = tr("Downloading the shader pack");
        detail = Format::download(m_shaderDownloads->completedCount(),
                                   m_shaderDownloads->totalCount(),
                                   m_shaderDownloads->bytesReceived(),
                                   m_shaderDownloads->bytesTotal());
        paused = m_shaderDownloads->isPaused();
        speed = m_shaderDownloads->bytesPerSecond();
        eta = m_shaderDownloads->etaSeconds();
    } else if (m_datapackDownloads && m_datapackDownloads->isRunning()) {
        active = true;
        progress = m_datapackDownloads->bytesTotal() > 0
            ? double(m_datapackDownloads->bytesReceived()) / double(m_datapackDownloads->bytesTotal())
            : -1.0;
        title = tr("Downloading the data pack");
        detail = Format::download(m_datapackDownloads->completedCount(),
                                   m_datapackDownloads->totalCount(),
                                   m_datapackDownloads->bytesReceived(),
                                   m_datapackDownloads->bytesTotal());
        paused = m_datapackDownloads->isPaused();
        speed = m_datapackDownloads->bytesPerSecond();
        eta = m_datapackDownloads->etaSeconds();
    } else if (m_contentUpdateDownload && m_contentUpdateDownload->isRunning()) {
        active = true;
        progress = m_contentUpdateDownload->bytesTotal() > 0
            ? double(m_contentUpdateDownload->bytesReceived()) / double(m_contentUpdateDownload->bytesTotal())
            : -1.0;
        title = tr("Downloading the content update");
        detail = Format::download(m_contentUpdateDownload->completedCount(),
                                   m_contentUpdateDownload->totalCount(),
                                   m_contentUpdateDownload->bytesReceived(),
                                   m_contentUpdateDownload->bytesTotal());
        paused = m_contentUpdateDownload->isPaused();
        speed = m_contentUpdateDownload->bytesPerSecond();
        eta = m_contentUpdateDownload->etaSeconds();
    } else if (m_accounts->injectorDownloading()) {
        active = true;
        progress = m_accounts->injectorProgress();
        title = tr("Downloading the authlib-injector");
        detail = Format::download(0, 0, m_accounts->injectorBytesReceived(),
                                   m_accounts->injectorBytesTotal());
    }

    if (active == m_downloadActive && qFuzzyCompare(progress + 1.0, m_downloadProgress + 1.0)
        && title == m_downloadTitle && detail == m_downloadDetail
        && paused == m_downloadPaused && speed == m_downloadSpeed && eta == m_downloadEta) {
        return;
    }

    m_downloadActive = active;
    m_downloadProgress = qBound(-1.0, progress, 1.0);
    m_downloadTitle = title;
    m_downloadDetail = detail;
    m_downloadPaused = paused;
    m_downloadSpeed = speed;
    m_downloadEta = eta;
    emit downloadChanged();
}

void AppController::pauseDownload()
{
    if (m_installer->isRunning())
        m_installer->pause();
    else if (m_mods->isBusy())
        m_mods->pause();
    else if (m_loaders->isBusy())
        m_loaders->pause();
    else if (m_installFlowLoaders->isBusy())
        m_installFlowLoaders->pause();
    else if (m_modpacks->isRunning())
        m_modpacks->pause();
    else if (m_modpackDownload && m_modpackDownload->isRunning())
        m_modpackDownload->pause();
    else if (m_shaderDownloads && m_shaderDownloads->isRunning())
        m_shaderDownloads->pause();
    else if (m_datapackDownloads && m_datapackDownloads->isRunning())
        m_datapackDownloads->pause();
    else if (m_contentUpdateDownload && m_contentUpdateDownload->isRunning())
        m_contentUpdateDownload->pause();
    updateDownloadState();
}

void AppController::resumeDownload()
{
    if (m_installer->isRunning())
        m_installer->resume();
    else if (m_mods->isBusy())
        m_mods->resume();
    else if (m_loaders->isBusy())
        m_loaders->resume();
    else if (m_installFlowLoaders->isBusy())
        m_installFlowLoaders->resume();
    else if (m_modpacks->isRunning())
        m_modpacks->resume();
    else if (m_modpackDownload && m_modpackDownload->isPaused())
        m_modpackDownload->resume();
    else if (m_shaderDownloads && m_shaderDownloads->isPaused())
        m_shaderDownloads->resume();
    else if (m_datapackDownloads && m_datapackDownloads->isPaused())
        m_datapackDownloads->resume();
    else if (m_contentUpdateDownload && m_contentUpdateDownload->isPaused())
        m_contentUpdateDownload->resume();
    updateDownloadState();
}

void AppController::updateGameLog()
{
    const QString instanceId = m_pendingLaunchId.isEmpty() ? m_activeInstanceId : m_pendingLaunchId;
    const QString gameDir = instanceId.isEmpty()
        ? QString() : m_instances->findById(instanceId).value(QStringLiteral("gameDir")).toString();
    if (gameDir.isEmpty()) {
        // Nothing can come from disk; a stale view of another instance would
        // be misleading.
        if (!m_gameLogText.isEmpty()) {
            m_gameLogText.clear();
            emit gameLogTextChanged();
        }
        return;
    }

    // A manual clear hides every line that was written before it: the read
    // starts at the recorded file positions instead of the file starts.
    const qint64 clearLauncher = m_gameLogClearLauncher.value(instanceId, 0);
    const qint64 clearLatest = m_gameLogClearLatest.value(instanceId, 0);

    // The launch log of the launcher holds the pre-launch stages (checks,
    // repairs, session, exit codes); the game log holds the game itself.
    // Both are shown together, the events of the launch log first.
    QStringList parsed;
    QSet<QString> launcherLines;
    QFile launcherFile(QDir(gameDir).filePath(QStringLiteral("logs/veyra-launch.log")));
    if (launcherFile.open(QIODevice::ReadOnly)) {
        const qint64 size = launcherFile.size();
        if (size > clearLauncher) {
            // At most the recent tail is kept; a manual clear may move the start.
            qint64 start = size > 256 * 1024 ? size - 256 * 1024 : 0;
            if (clearLauncher > start)
                start = clearLauncher;
            // The clear position was the end of a complete line; the tail cut
            // is not, so an incomplete line at a tail cut position is dropped.
            const bool cutMidLine = start != clearLauncher && start > 0;
            launcherFile.seek(start);
            const QString text = QString::fromUtf8(launcherFile.readAll());
            const int firstNewline = cutMidLine ? text.indexOf(QLatin1Char('\n')) : -1;
            // Old launch logs hold raw game output with log4j XML; the same
            // parser that feeds the live log turns it into readable lines.
            parsed = GameLog::LogStreamParser().feed(
                (firstNewline >= 0 ? text.mid(firstNewline + 1) : text).toUtf8());
            launcherLines = QSet<QString>(parsed.constBegin(), parsed.constEnd());
        }
    }

    QFile file(QDir(gameDir).filePath(QStringLiteral("logs/latest.log")));
    if (file.open(QIODevice::ReadOnly)) {
        // The game rewrites this file on every launch; a clear position
        // before the rewrite is void.
        qint64 clear = clearLatest;
        if (clear > file.size())
            clear = 0;
        if (clear > 0)
            file.seek(clear);
        const QByteArray content = file.readAll();
        if (!content.isEmpty()) {
            // The game logs its own output into latest.log as well; the
            // identical lines of the two sources are shown only once.
            const QStringList events = GameLog::lines(content);
            if (!events.isEmpty()) {
                for (const QString &line : events) {
                    if (!launcherLines.contains(line))
                        parsed.append(line);
                }
            } else {
                // Not a log4j log: the raw output of the process is shown.
                parsed.append(GameLog::LogStreamParser().feed(content));
            }
        }
    }

    // The level filter hides everything below the selected level. Lines
    // without a level marker (launcher stages, raw output) always stay.
    const QString level = m_gameLogLevel;
    if (level != QLatin1String("ALL")) {
        int rank = 0;
        if (level == QLatin1String("ERROR"))
            rank = 1;
        else if (level == QLatin1String("WARN"))
            rank = 2;
        else if (level == QLatin1String("INFO"))
            rank = 3;
        else if (level == QLatin1String("DEBUG"))
            rank = 4;
        QStringList kept;
        for (const QString &line : std::as_const(parsed)) {
            const int lineRank = line.contains(QLatin1String("/ERROR]")) ? 1
                               : line.contains(QLatin1String("/WARN]"))  ? 2
                               : line.contains(QLatin1String("/INFO]"))  ? 3
                               : line.contains(QLatin1String("/DEBUG]")) ? 4
                                                                  : 0;
            if (lineRank <= rank)
                kept.append(line);
        }
        parsed = kept;
    }

    // An empty result clears the view as well: without this, the lines of
    // the previously selected instance would linger on switching over.
    const QString text = parsed.join(QLatin1Char('\n'));
    if (text == m_gameLogText)
        return;
    m_gameLogText = text;
    emit gameLogTextChanged();
}

void AppController::setGameLogLevel(const QString &level)
{
    const QString cleaned = level.trimmed().toUpper();
    if (cleaned.isEmpty() || cleaned == m_gameLogLevel)
        return;
    m_gameLogLevel = cleaned;
    emit gameLogLevelChanged();
    m_gameLogText.clear();
    emit gameLogTextChanged();
    updateGameLog();
}

void AppController::refreshGameLog()
{
    updateGameLog();
}

// The clear button hides everything that is on disk by now; lines arriving
// afterwards are shown again. The files themselves are not touched.
void AppController::clearGameLog()
{
    const QString instanceId = m_pendingLaunchId.isEmpty() ? m_activeInstanceId : m_pendingLaunchId;
    const QVariantMap instance = m_instances->findById(instanceId);
    if (instance.isEmpty()) {
        m_game->clearLog();
        return;
    }
    QFile launcherFile(QDir(instance.value(QStringLiteral("gameDir")).toString())
                           .filePath(QStringLiteral("logs/veyra-launch.log")));
    QFile latestFile(QDir(instance.value(QStringLiteral("gameDir")).toString())
                         .filePath(QStringLiteral("logs/latest.log")));
    m_gameLogClearLauncher.insert(instanceId, launcherFile.size());
    m_gameLogClearLatest.insert(instanceId, latestFile.size());
    m_gameLogText.clear();
    emit gameLogTextChanged();
    m_game->clearLog();
}

void AppController::openGameLogFile()
{
    const QString instanceId = m_activeInstanceId;
    const QVariantMap instance = m_instances->findById(instanceId);
    if (instance.isEmpty())
        return;
    const QString gameDir = instance.value(QStringLiteral("gameDir")).toString();
    const QString logPath = QDir(gameDir).filePath(QStringLiteral("logs/latest.log"));
    if (!QFileInfo::exists(logPath)) {
        setStatusMessage(tr("The game log does not exist yet."));
        return;
    }
    if (!QDesktopServices::openUrl(QUrl::fromLocalFile(logPath)))
        setStatusMessage(tr("The game log could not be opened."));
}

void AppController::openDataFolder()
{
    if (!QDesktopServices::openUrl(QUrl::fromLocalFile(Paths::dataDir())))
        setStatusMessage(tr("Could not open the data directory."));
}

void AppController::openResourcePackFolder(const QString &id)
{
    const QVariantMap instance = m_instances->findById(id);
    if (instance.isEmpty())
        return;
    const QString gameDir = instance.value(QStringLiteral("gameDir")).toString();
    const QString path = QDir(gameDir).filePath(QStringLiteral("resourcepacks"));
    QDir().mkpath(path);
    if (!QDesktopServices::openUrl(QUrl::fromLocalFile(path)))
        setStatusMessage(tr("Could not open the resource pack directory."));
}

void AppController::openShaderPackFolder(const QString &id)
{
    const QVariantMap instance = m_instances->findById(id);
    if (instance.isEmpty())
        return;
    const QString gameDir = instance.value(QStringLiteral("gameDir")).toString();
    const QString path = QDir(gameDir).filePath(QStringLiteral("shaderpacks"));
    QDir().mkpath(path);
    if (!QDesktopServices::openUrl(QUrl::fromLocalFile(path)))
        setStatusMessage(tr("Could not open the shader pack directory."));
}

void AppController::openConfigFolder()
{
    if (!QDesktopServices::openUrl(QUrl::fromLocalFile(Paths::configDir())))
        setStatusMessage(tr("Could not open the configuration directory."));
}

void AppController::openInstanceFolder(const QString &id)
{
    if (m_instances->findById(id).isEmpty())
        return;
    // The game lives under versions/ together with the other instances;
    // the metadata directory of an instance holds no game data.
    const QString path = Paths::gameDirOfInstance(id);
    if (path.isEmpty() || !QFileInfo(path).isDir()) {
        setStatusMessage(tr("Could not open the instance directory."));
        return;
    }
    if (!QDesktopServices::openUrl(QUrl::fromLocalFile(path)))
        setStatusMessage(tr("Could not open the instance directory."));
}

void AppController::openInstanceLogFolder(const QString &id)
{
    if (m_instances->findById(id).isEmpty())
        return;
    const QString path = QDir(Paths::gameDirOfInstance(id)).filePath(QStringLiteral("logs"));
    QDir().mkpath(path);
    if (!QDesktopServices::openUrl(QUrl::fromLocalFile(path)))
        setStatusMessage(tr("Could not open the log directory."));
}

void AppController::openGameLog()
{
    if (!m_game->logFilePath().isEmpty() && QFileInfo::exists(m_game->logFilePath())) {
        if (QDesktopServices::openUrl(QUrl::fromLocalFile(m_game->logFilePath())))
            return;
    }
    if (!m_activeInstanceId.isEmpty())
        openInstanceLogFolder(m_activeInstanceId);
}

QString AppController::localFile(const QUrl &url) const
{
    return url.toLocalFile();
}

void AppController::setInstallError(const QString &error)
{
    if (error == m_installError)
        return;
    m_installError = error;
    emit installErrorChanged();
}

void AppController::setLaunchError(const QString &error)
{
    if (error == m_launchError)
        return;
    m_launchError = error;
    emit launchErrorChanged();
}

void AppController::setStatusMessage(const QString &message)
{
    if (message == m_statusMessage)
        return;
    m_statusMessage = message;
    emit statusMessageChanged();
}

void AppController::cleanupStagingDirectories()
{
    // The directories of the instances that have no metadata.
    const QDir root(Paths::instancesDir());
    if (root.exists()) {
        const QFileInfoList entries =
            root.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        for (const QFileInfo &entry : entries) {
            QDir dir(entry.absoluteFilePath());
            const bool hasManifest = QFileInfo::exists(dir.filePath(QStringLiteral("instance.json")));
            const bool hasMarker = QFileInfo::exists(dir.filePath(QStringLiteral(".veyra-installing")));
            if (!hasManifest && hasMarker)
                dir.removeRecursively();
        }
    }
}
