#include "core/mods/LoaderProfile.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>

QString LoaderLibrary::relativePath() const
{
    if (!isValid())
        return {};
    QString groupPath = groupId;
    groupPath.replace(QLatin1Char('.'), QLatin1Char('/'));
    return groupPath + QLatin1Char('/') + artifactId + QLatin1Char('/') + version
        + QLatin1Char('/') + artifactId + QLatin1Char('-') + version + QStringLiteral(".jar");
}

QString LoaderLibrary::downloadUrl() const
{
    if (!isValid())
        return {};
    QString base = url;
    if (!base.endsWith(QLatin1Char('/')))
        base += QLatin1Char('/');
    return base + relativePath();
}

LoaderProfile LoaderProfile::parse(const QByteArray &json, QString *error)
{
    QJsonParseError parseError{};
    const QJsonDocument document = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        if (error)
            *error = QStringLiteral("Invalid loader profile: %1").arg(parseError.errorString());
        return {};
    }
    return fromJsonObject(document.object(), error);
}

LoaderProfile LoaderProfile::fromJsonObject(const QJsonObject &object, QString *error)
{
    LoaderProfile profile;
    profile.id = object.value(QStringLiteral("id")).toString();
    profile.inheritsFrom = object.value(QStringLiteral("inheritsFrom")).toString();
    profile.mainClass = object.value(QStringLiteral("mainClass")).toString();
    profile.type = object.value(QStringLiteral("type")).toString();

    const QJsonObject arguments = object.value(QStringLiteral("arguments")).toObject();
    profile.jvmArguments = arguments.value(QStringLiteral("jvm")).toArray();
    profile.gameArguments = arguments.value(QStringLiteral("game")).toArray();

    const QJsonArray libraries = object.value(QStringLiteral("libraries")).toArray();
    for (const QJsonValue &value : libraries) {
        const QJsonObject entry = value.toObject();
        LoaderLibrary library;
        library.name = entry.value(QStringLiteral("name")).toString();
        library.url = entry.value(QStringLiteral("url")).toString();
        library.sha1 = entry.value(QStringLiteral("sha1")).toString();
        library.size = static_cast<qint64>(entry.value(QStringLiteral("size")).toDouble());

        const QStringList parts = library.name.split(QLatin1Char(':'));
        if (parts.size() >= 3) {
            library.groupId = parts.at(0);
            library.artifactId = parts.at(1);
            library.version = parts.at(2);
        }
        if (!library.isValid())
            continue;
        profile.libraries.append(library);
    }

    if (profile.mainClass.isEmpty()) {
        if (error)
            *error = QStringLiteral("The loader profile has no main class.");
        return {};
    }
    return profile;
}
