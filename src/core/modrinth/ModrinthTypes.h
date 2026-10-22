#pragma once

#include <QMetaType>
#include <QString>
#include <QStringList>
#include <QVector>

// A single downloadable file of a Modrinth project version.
struct ModrinthFile
{
    QString id;
    QString filename;
    QString url;
    QString sha1;   // hex encoded
    QString sha512; // hex encoded
    qint64 size = 0;
    bool primary = false;

    bool isValid() const { return !url.isEmpty() && !filename.isEmpty(); }
};

// A dependency of a project version ("required", "optional", "embedded" or
// "incompatible").
struct ModrinthDependency
{
    QString projectId;
    QString versionId;
    QString type;

    bool isRequired() const { return type == QLatin1String("required"); }
};

struct ModrinthVersion
{
    QString id;
    QString projectId;
    QString name;
    QString versionNumber;
    QString datePublished;
    QString changelog;
    QStringList gameVersions;
    QStringList loaders;
    QVector<ModrinthDependency> dependencies;
    QVector<ModrinthFile> files;

    const ModrinthFile *primaryFile() const;
    bool isValid() const { return !id.isEmpty() && !files.isEmpty(); }
};

struct ModrinthProject
{
    QString id;
    QString slug;
    QString title;
    QString description;
    QString author;
    QString iconUrl;
    QString projectType;
    QString license;
    QString latestVersion;
    QString body;              // the readme of the project (markdown)
    QString issuesUrl;
    QString sourceUrl;
    QString wikiUrl;
    QStringList gallery;
    QStringList team;
    QStringList categories;
    QStringList versions;
    QStringList loaders;
    QStringList gameVersions;
    qint64 downloads = 0;
    qint64 follows = 0;

    bool isValid() const { return !id.isEmpty(); }
};

Q_DECLARE_METATYPE(ModrinthFile)
Q_DECLARE_METATYPE(ModrinthVersion)
Q_DECLARE_METATYPE(ModrinthProject)
Q_DECLARE_METATYPE(QVector<ModrinthProject>)
Q_DECLARE_METATYPE(QVector<ModrinthVersion>)
