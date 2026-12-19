#include "core/modrinth/ModrinthApi.h"

#include "core/Mirrors.h"

#include <QJsonDocument>
#include <QJsonParseError>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrlQuery>

namespace {

const QString kApiBase = QStringLiteral("https://api.modrinth.com/v2");

QStringList stringList(const QJsonValue &value)
{
    QStringList result;
    for (const QJsonValue &item : value.toArray())
        result.append(item.toString());
    return result;
}

} // namespace

const ModrinthFile *ModrinthVersion::primaryFile() const
{
    for (const ModrinthFile &file : files) {
        if (file.primary)
            return &file;
    }
    return files.isEmpty() ? nullptr : &files.first();
}

ModrinthApi::ModrinthApi(QObject *parent)
    : QObject(parent)
{
}

ModrinthApi::~ModrinthApi()
{
    abort();
}

void ModrinthApi::project(const QString &projectId)
{
    const QUrl url(kApiBase + QStringLiteral("/project/") + projectId);
    get(url, QStringLiteral("project:%1").arg(projectId),
        [this](int status, const QJsonObject &object, const QJsonArray &,
               const QString &error) {
        if (status < 200 || status >= 300) {
            emit failed(error.isEmpty()
                            ? QStringLiteral("Modrinth returned HTTP %1.").arg(status)
                            : error,
                        QStringLiteral("project"));
            return;
        }
        const QVector<ModrinthProject> projects = parseSearch(
            QJsonObject{{QStringLiteral("hits"), QJsonArray{object}}});
        if (projects.isEmpty()) {
            emit failed(tr("The project could not be read."),
                        QStringLiteral("project"));
            return;
        }
        emit projectFinished(projects.first());
    });
}

QJsonArray ModrinthApi::buildFacets(const QString &gameVersion, const QStringList &loaders,
                                    const QString &projectType)
{
    QJsonArray facets;
    if (!gameVersion.trimmed().isEmpty()) {
        facets.append(QJsonArray{QStringLiteral("versions:%1").arg(gameVersion.trimmed())});
    }
    for (const QString &loader : loaders) {
        const QString trimmed = loader.trimmed();
        if (!trimmed.isEmpty())
            facets.append(QJsonArray{QStringLiteral("categories:%1").arg(trimmed)});
    }
    if (!projectType.trimmed().isEmpty())
        facets.append(QJsonArray{QStringLiteral("project_type:%1").arg(projectType.trimmed())});
    return facets;
}

QUrl ModrinthApi::searchUrl(const QString &query, const QString &gameVersion,
                             const QStringList &loaders, int limit, int offset,
                            const QString &projectType)
{
    QUrl url(kApiBase + QStringLiteral("/search"));
    QUrlQuery query_;
    if (!query.trimmed().isEmpty())
        query_.addQueryItem(QStringLiteral("query"), query.trimmed());
    const QJsonArray facets = buildFacets(gameVersion, loaders, projectType);
    if (!facets.isEmpty()) {
        query_.addQueryItem(QStringLiteral("facets"),
                            QString::fromUtf8(QJsonDocument(facets).toJson(QJsonDocument::Compact)));
    }
    query_.addQueryItem(QStringLiteral("limit"), QString::number(qBound(1, limit, 100)));
    query_.addQueryItem(QStringLiteral("offset"), QString::number(qMax(0, offset)));
    url.setQuery(query_);
    return url;
}

QUrl ModrinthApi::versionsUrl(const QString &projectId, const QString &gameVersion,
                               const QStringList &loaders)
{
    QUrl url(kApiBase + QStringLiteral("/project/") + projectId + QStringLiteral("/version"));
    QUrlQuery query_;
    if (!gameVersion.trimmed().isEmpty()) {
        // Modrinth expects a JSON array of strings.
        query_.addQueryItem(QStringLiteral("game_versions"),
                            QStringLiteral("[\"%1\"]").arg(gameVersion.trimmed()));
    }
    if (!loaders.isEmpty()) {
        QStringList quoted;
        for (const QString &loader : loaders)
            quoted.append(QStringLiteral("\"%1\"").arg(loader));
        query_.addQueryItem(QStringLiteral("loaders"),
                            QStringLiteral("[%1]").arg(quoted.join(QLatin1Char(','))));
    }
    url.setQuery(query_);
    return url;
}

QUrl ModrinthApi::versionUrl(const QString &versionId)
{
    return QUrl(kApiBase + QStringLiteral("/version/") + versionId);
}

void ModrinthApi::search(const QString &query, const QString &gameVersion,
                         const QStringList &loaders, int limit, int offset,
                         const QString &projectType, const QString &orderBy,
                         const QString &requestTag)
{
    const QUrl url = searchUrl(query, gameVersion, loaders, limit, offset, projectType);
    QUrlQuery parameters(url.query(QUrl::FullyEncoded));
    parameters.addQueryItem(QStringLiteral("order_by"), orderBy);
    QUrl ordered(url);
    ordered.setQuery(parameters);
    get(ordered, requestTag,
        [this, requestTag](int status, const QJsonObject &object, const QJsonArray &,
                           const QString &error) {
        if (status < 200 || status >= 300) {
            emit failed(error.isEmpty()
                            ? QStringLiteral("Modrinth returned HTTP %1.").arg(status)
                            : error,
                        requestTag);
            return;
        }
        emit searchFinished(requestTag, parseSearch(object));
    });
}

void ModrinthApi::versions(const QString &projectId, const QString &gameVersion,
                           const QStringList &loaders)
{
    const QUrl url = versionsUrl(projectId, gameVersion, loaders);
    get(url, QStringLiteral("versions:%1").arg(projectId),
        [this, projectId](int status, const QJsonObject &, const QJsonArray &array,
                          const QString &error) {
        if (status < 200 || status >= 300) {
            emit failed(error.isEmpty()
                            ? QStringLiteral("Modrinth returned HTTP %1.").arg(status)
                            : error,
                        QStringLiteral("versions:%1").arg(projectId));
            return;
        }
        emit versionsFinished(projectId, parseVersions(array));
    });
}

// A dedicated fetch for the dependency resolution of the mod manager: its
// result carries its own signal so that the controller never confuses the
// versions of a dependency with a requested installation.
void ModrinthApi::projectVersions(const QString &projectId, const QString &gameVersion,
                                  const QStringList &loaders)
{
    const QUrl url = versionsUrl(projectId, gameVersion, loaders);
    get(url, QStringLiteral("projectVersions:%1").arg(projectId),
        [this, projectId](int status, const QJsonObject &, const QJsonArray &array,
                          const QString &error) {
        if (status < 200 || status >= 300) {
            emit failed(error.isEmpty()
                            ? QStringLiteral("Modrinth returned HTTP %1.").arg(status)
                            : error,
                        QStringLiteral("projectVersions:%1").arg(projectId));
            return;
        }
        emit projectVersionsFinished(projectId, parseVersions(array));
    });
}

// A list of versions by their ids; the pinned dependencies of the
// installation plan resolve into exact version numbers this way.
void ModrinthApi::versionsBulk(const QStringList &versionIds, const QString &requestTag)
{
    if (versionIds.isEmpty())
        return;
    QStringList quoted;
    for (const QString &versionId : versionIds)
        quoted.append(QStringLiteral("\"%1\"").arg(versionId));
    const QUrl url(kApiBase + QStringLiteral("/versions?ids=[%1]")
                       .arg(quoted.join(QLatin1Char(','))));
    get(url, requestTag,
        [this, requestTag](int status, const QJsonObject &, const QJsonArray &array,
                           const QString &error) {
        if (status < 200 || status >= 300) {
            emit failed(error.isEmpty()
                            ? QStringLiteral("Modrinth returned HTTP %1.").arg(status)
                            : error,
                        QStringLiteral("versionsBulk"));
            return;
        }
        emit versionsBulkFinished(requestTag, parseVersions(array));
    });
}

// A list of project summaries (title etc.) by their ids; the installation
// plan names the dependencies of a version this way.
void ModrinthApi::projectsBulk(const QStringList &projectIds, const QString &requestTag)
{
    if (projectIds.isEmpty())
        return;
    QStringList quoted;
    for (const QString &projectId : projectIds)
        quoted.append(QStringLiteral("\"%1\"").arg(projectId));
    const QUrl url(kApiBase + QStringLiteral("/projects?ids=[%1]")
                       .arg(quoted.join(QLatin1Char(','))));
    get(url, requestTag,
        [this, requestTag](int status, const QJsonObject &, const QJsonArray &array,
                           const QString &error) {
        if (status < 200 || status >= 300) {
            emit failed(error.isEmpty()
                            ? QStringLiteral("Modrinth returned HTTP %1.").arg(status)
                            : error,
                        QStringLiteral("projectsBulk"));
            return;
        }
        QVector<ModrinthProject> projects;
        projects.reserve(array.size());
        for (const QJsonValue &value : array) {
            const QVector<ModrinthProject> parsed = parseSearch(
                QJsonObject{{QStringLiteral("hits"), QJsonArray{value.toObject()}}});
            if (!parsed.isEmpty())
                projects.append(parsed.first());
        }
        emit projectsBulkFinished(requestTag, projects);
    });
}

void ModrinthApi::version(const QString &versionId)
{
    const QUrl url = versionUrl(versionId);
    get(url, QStringLiteral("version:%1").arg(versionId),
        [this, versionId](int status, const QJsonObject &object, const QJsonArray &,
               const QString &error) {
        if (status < 200 || status >= 300) {
            emit failed(error.isEmpty()
                            ? QStringLiteral("Modrinth returned HTTP %1.").arg(status)
                            : error,
                        QStringLiteral("version:%1").arg(versionId));
            return;
        }
        emit versionFinished(parseVersion(object));
    });
}

QVector<ModrinthProject> ModrinthApi::parseSearch(const QJsonObject &object)
{
    QVector<ModrinthProject> projects;
    const QJsonArray hits = object.value(QStringLiteral("hits")).toArray();
    projects.reserve(hits.size());
    for (const QJsonValue &value : hits) {
        const QJsonObject hit = value.toObject();
        ModrinthProject project;
        project.id = hit.value(QStringLiteral("project_id")).toString();
        // The project endpoint uses "id" instead of "project_id".
        if (project.id.isEmpty())
            project.id = hit.value(QStringLiteral("id")).toString();
        project.slug = hit.value(QStringLiteral("slug")).toString();
        project.title = hit.value(QStringLiteral("title")).toString();
        project.description = hit.value(QStringLiteral("description")).toString();
        project.author = hit.value(QStringLiteral("author")).toString();
        project.iconUrl = hit.value(QStringLiteral("icon_url")).toString();
        project.projectType = hit.value(QStringLiteral("project_type")).toString();
        project.license = hit.value(QStringLiteral("license")).toString();
        project.latestVersion = hit.value(QStringLiteral("latest_version")).toString();
        project.body = hit.value(QStringLiteral("body")).toString();
        project.issuesUrl = hit.value(QStringLiteral("issues_url")).toString();
        project.sourceUrl = hit.value(QStringLiteral("source_url")).toString();
        project.wikiUrl = hit.value(QStringLiteral("wiki_url")).toString();
        project.gallery = stringList(hit.value(QStringLiteral("gallery")));
        for (const QJsonValue &value : hit.value(QStringLiteral("team")).toArray()) {
            const QString name = value.toObject().value(QStringLiteral("name")).toString();
            if (!name.isEmpty())
                project.team.append(name);
        }
        project.categories = stringList(hit.value(QStringLiteral("categories")));
        project.versions = stringList(hit.value(QStringLiteral("versions")));
        project.downloads = static_cast<qint64>(hit.value(QStringLiteral("downloads")).toDouble());
        project.follows = static_cast<qint64>(hit.value(QStringLiteral("follows")).toDouble());
        if (project.id.isEmpty())
            continue;
        projects.append(project);
    }
    return projects;
}

ModrinthVersion ModrinthApi::parseVersion(const QJsonObject &object)
{
    ModrinthVersion version;
    version.id = object.value(QStringLiteral("id")).toString();
    version.projectId = object.value(QStringLiteral("project_id")).toString();
    version.name = object.value(QStringLiteral("name")).toString();
    version.versionNumber = object.value(QStringLiteral("version_number")).toString();
    version.datePublished = object.value(QStringLiteral("date_published")).toString();
    version.changelog = object.value(QStringLiteral("changelog")).toString();
    version.gameVersions = stringList(object.value(QStringLiteral("game_versions")));
    version.loaders = stringList(object.value(QStringLiteral("loaders")));

    const QJsonArray dependencies = object.value(QStringLiteral("dependencies")).toArray();
    for (const QJsonValue &value : dependencies) {
        const QJsonObject object_ = value.toObject();
        ModrinthDependency dependency;
        dependency.versionId = object_.value(QStringLiteral("version_id")).toString();
        dependency.projectId = object_.value(QStringLiteral("project_id")).toString();
        dependency.type = object_.value(QStringLiteral("dependency_type")).toString();
        version.dependencies.append(dependency);
    }

    const QJsonArray files = object.value(QStringLiteral("files")).toArray();
    for (const QJsonValue &value : files) {
        const QJsonObject object_ = value.toObject();
        ModrinthFile file;
        file.id = object_.value(QStringLiteral("id")).toString();
        file.filename = object_.value(QStringLiteral("filename")).toString();
        file.url = object_.value(QStringLiteral("url")).toString();
        file.primary = object_.value(QStringLiteral("primary")).toBool(false);
        file.size = static_cast<qint64>(object_.value(QStringLiteral("size")).toDouble());
        const QJsonObject hashes = object_.value(QStringLiteral("hashes")).toObject();
        file.sha1 = hashes.value(QStringLiteral("sha1")).toString();
        file.sha512 = hashes.value(QStringLiteral("sha512")).toString();
        if (file.isValid())
            version.files.append(file);
    }
    return version;
}

QVector<ModrinthVersion> ModrinthApi::parseVersions(const QJsonArray &array)
{
    QVector<ModrinthVersion> versions;
    versions.reserve(array.size());
    for (const QJsonValue &value : array) {
        const ModrinthVersion version = parseVersion(value.toObject());
        if (!version.id.isEmpty())
            versions.append(version);
    }
    return versions;
}

void ModrinthApi::abort()
{
    const auto replies = m_replies;
    m_replies.clear();
    for (QNetworkReply *reply : replies) {
        reply->disconnect(this);
        reply->abort();
        reply->deleteLater();
    }
}

void ModrinthApi::get(const QUrl &url, const QString &requestId,
                      const std::function<void(int, const QJsonObject &, const QJsonArray &, const QString &)> &handler)
{
    const QStringList urls = Mirrors::allUrls(url.toString());
    if (urls.isEmpty()) {
        emit failed(tr("Modrinth returned an unexpected response."), requestId);
        return;
    }
    getAttempt(urls, 0, requestId, handler);
}

void ModrinthApi::getAttempt(const QStringList &urls, int index, const QString &requestId,
                             const std::function<void(int, const QJsonObject &, const QJsonArray &, const QString &)> &handler)
{
    QNetworkRequest request{QUrl(urls.at(index))};
    // The registered launcher name and version; MCIM (and Modrinth) identify
    // clients by it.
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("VeyraLauncher/%1").arg(QStringLiteral(VEYRA_VERSION)));
    request.setRawHeader("Accept", "application/json");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);

    QNetworkReply *reply = m_network.get(request);
    m_replies.insert(reply);
    connect(reply, &QNetworkReply::finished, this, [this, reply, urls, index, requestId, handler] {
        m_replies.remove(reply);
        reply->deleteLater();

        const int status =
            reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QString networkError = reply->error() == QNetworkReply::NoError
            ? QString()
            : reply->errorString();
        const bool canceled = reply->error() == QNetworkReply::OperationCanceledError;
        const bool ok = reply->error() == QNetworkReply::NoError
            && status >= 200 && status < 300;
        const QByteArray payload = reply->readAll();

        QJsonParseError parseError{};
        const QJsonDocument document = QJsonDocument::fromJson(payload, &parseError);
        const bool validJson = parseError.error == QJsonParseError::NoError
            && (document.isObject() || document.isArray());

        if ((!ok || !validJson) && !canceled && index + 1 < urls.size()) {
            getAttempt(urls, index + 1, requestId, handler);
            return;
        }

        if (!validJson) {
            emit failed(networkError.isEmpty()
                            ? tr("Modrinth returned an invalid response: %1")
                                  .arg(parseError.errorString())
                            : networkError,
                        requestId);
            return;
        }
        if (document.isObject()) {
            handler(status, document.object(), QJsonArray(), networkError);
            return;
        }
        if (document.isArray()) {
            handler(status, QJsonObject(), document.array(), networkError);
            return;
        }
        emit failed(tr("Modrinth returned an unexpected response."), requestId);
    });
}
