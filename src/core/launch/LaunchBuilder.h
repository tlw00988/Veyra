#pragma once

#include "core/auth/MicrosoftAuth.h"
#include "core/minecraft/VersionMeta.h"
#include "core/mods/LoaderProfile.h"

#include <QProcessEnvironment>
#include <QStringList>

struct LaunchOptions
{
    QString javaPath;
    // The directory of the instance: the mods, the worlds and the
    // configuration of the game.
    QString gameDir;
    // The shared game data. The assets, the libraries and the version jars
    // are the same for every instance and are passed with the launch
    // arguments, so an instance does not contain them.
    QString assetsDir;
    QString libraryDir;
    QString versionsDir;
    QString nativesDir;
    QString clientJar;
    QString loggingConfigPath;
    QString launcherName = QStringLiteral("Veyra");
    QString launcherVersion = QStringLiteral(VEYRA_VERSION);
    int memoryMb = 4096;

    // Optional mod loader overlay (Fabric / Quilt). When it is set, the
    // loader libraries are appended to the classpath, the loader main class is
    // used and the loader arguments are added to the command line.
    LoaderProfile loader;
    bool hasLoader = false;

    // Quick Play (1.20+): jump straight into a world (the folder name below
    // saves/), a server address or a realm instead of the title screen.
    // Empty on a normal launch; metadata that does not know the placeholders
    // simply ignores them.
    QString quickPlayPath;
    QString quickPlaySingleplayer;
    QString quickPlayMultiplayer;
    QString quickPlayRealms;

    // Extra arguments entered by the user (global + per-instance). They are
    // appended after the metadata/loader arguments and support the same
    // ${...} placeholders as the version metadata.
    QStringList extraJvmArguments;
    QStringList extraGameArguments;
    // Desktop launch optimisations: background process group and no console
    // window on Windows.
    bool desktopOptimizations = false;
};

struct LaunchPlan
{
    bool valid = false;
    QString error;
    QString program;
    QStringList arguments;
    QString workingDirectory;
    QProcessEnvironment environment;
    QStringList classpathEntries;
    QString nativesDirectory;
    QString nativesExtractionDirectory;
    QString clientJar;
    QStringList warnings;
    bool desktopOptimizations = false;

    QStringList redactedArguments() const;
    QString redactedCommand() const;
};

class LaunchBuilder
{
public:
    static LaunchPlan build(const VersionMeta &meta, const AuthResult &auth,
                            const LaunchOptions &options,
                            const Platform &platform = Platform::current());

    static QString expandPlaceholders(const QString &input,
                                      const QHash<QString, QString> &values);
    static QStringList expandArguments(const QJsonArray &arguments, const Platform &platform,
                                       const QHash<QString, QString> &values);
    static QStringList expandLegacyArguments(const QString &arguments,
                                             const QHash<QString, QString> &values);
    static QStringList redact(const QStringList &arguments);
};
