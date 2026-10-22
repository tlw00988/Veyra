#pragma once

#include <QJsonArray>
#include <QString>
#include <QVector>

// A library of a mod loader profile (Fabric / Quilt). The coordinates follow
// the Maven layout, which is also the layout used by the vanilla "libraries"
// directory.
struct LoaderLibrary
{
    QString groupId;
    QString artifactId;
    QString version;
    QString name;
    QString url;   // maven base url, e.g. https://maven.fabricmc.net/
    QString sha1;  // hex, optional
    qint64 size = 0;

    bool isValid() const { return !groupId.isEmpty() && !artifactId.isEmpty() && !url.isEmpty(); }

    // "net/fabricmc/fabric-loader/0.18.4/fabric-loader-0.18.4.jar"
    QString relativePath() const;
    QString downloadUrl() const;
};

// The launch profile of a mod loader, as published by the loader metadata
// service (meta.fabricmc.net / meta.quiltmc.org).
struct LoaderProfile
{
    QString id;
    QString inheritsFrom;
    QString mainClass;
    QString type;
    QJsonArray jvmArguments;
    QJsonArray gameArguments;
    QVector<LoaderLibrary> libraries;

    bool isValid() const { return !mainClass.isEmpty() && !libraries.isEmpty(); }

    static LoaderProfile parse(const QByteArray &json, QString *error = nullptr);
    static LoaderProfile fromJsonObject(const QJsonObject &object, QString *error = nullptr);
};
