#pragma once

#include "core/modrinth/ModrinthTypes.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>
#include <QSet>
#include <QUrl>

class QNetworkReply;

// Client for the public Modrinth API v2 (https://docs.modrinth.com/api).
// No API key is required.
class ModrinthApi : public QObject
{
    Q_OBJECT

public:
    explicit ModrinthApi(QObject *parent = nullptr);
    ~ModrinthApi() override;

    // Searches projects. An empty query lists all projects; gameVersion and
    // loaders restrict the result (both may be empty).
    void search(const QString &query, const QString &gameVersion,
                const QStringList &loaders, int limit = 25, int offset = 0,
                const QString &projectType = QString(),
                // "relevance", "downloads", "follows", "newest", "updated".
                const QString &orderBy = QStringLiteral("relevance"),
                // Distinguishes the responses of concurrent searches (the
                // mod search, the shader search, the recommendations).
                const QString &requestTag = QStringLiteral("search"));

    // Lists the published versions of a project for a game version / loader.
    void versions(const QString &projectId, const QString &gameVersion,
                  const QStringList &loaders);

    // The version list of a dependency project; the mod manager resolves a
    // project-level dependency into the newest compatible version.
    void projectVersions(const QString &projectId, const QString &gameVersion,
                         const QStringList &loaders);

    // Fetches several versions at once for the installation plan of the
    // detail view (the pinned dependencies of a version).
    void versionsBulk(const QStringList &versionIds,
                      const QString &requestTag = QStringLiteral("versionsBulk"));

    // Fetches several project summaries at once for the installation plan.
    void projectsBulk(const QStringList &projectIds,
                      // Distinguishes concurrent bulk queries (the install
                      // plan, the metadata of the installed mods).
                      const QString &requestTag = QStringLiteral("projectsBulk"));

    // Fetches a single version (used to resolve dependencies).
    void version(const QString &versionId);

    // Fetches the details of a project.
    void project(const QString &projectId);

    static QUrl searchUrl(const QString &query, const QString &gameVersion,
                          const QStringList &loaders, int limit, int offset,
                          const QString &projectType = QString());
    static QUrl versionsUrl(const QString &projectId, const QString &gameVersion,
                            const QStringList &loaders);
    static QUrl versionUrl(const QString &versionId);
    static QJsonArray buildFacets(const QString &gameVersion, const QStringList &loaders,
                                  const QString &projectType = QString());
    static QVector<ModrinthProject> parseSearch(const QJsonObject &object);
    static QVector<ModrinthVersion> parseVersions(const QJsonArray &array);
    static ModrinthVersion parseVersion(const QJsonObject &object);

signals:
    void searchFinished(const QString &requestTag,
                        const QVector<ModrinthProject> &projects);
    void versionsFinished(const QString &projectId, const QVector<ModrinthVersion> &versions);
    void projectVersionsFinished(const QString &projectId, const QVector<ModrinthVersion> &versions);
    void versionFinished(const ModrinthVersion &version);
    void versionsBulkFinished(const QString &requestTag,
                              const QVector<ModrinthVersion> &versions);
    void projectsBulkFinished(const QString &requestTag,
                              const QVector<ModrinthProject> &projects);
    void projectFinished(const ModrinthProject &project);
    // The request names the failed operation ("search", "version:<id>",
    // "projectVersions:<id>", …) so that concurrent consumers can tell their
    // own failures from the failures of somebody else's request.
    void failed(const QString &error, const QString &request);

private:
    using ResponseHandler =
        std::function<void(int, const QJsonObject &, const QJsonArray &, const QString &)>;
    void get(const QUrl &url, const QString &requestId, const ResponseHandler &handler);
    void getAttempt(const QStringList &urls, int index, const QString &requestId,
                    const ResponseHandler &handler);
    void abort();

    QNetworkAccessManager m_network;
    // Several requests may be in flight at the same time (for example when
    // the dependencies of a mod are resolved in parallel).
    QSet<QNetworkReply *> m_replies;
};
