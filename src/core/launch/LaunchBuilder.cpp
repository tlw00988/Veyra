#include "core/launch/LaunchBuilder.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonObject>
#include <QProcess>

#include <utility>

namespace {

void appendExpanded(QStringList *target, const QString &value,
                    const QHash<QString, QString> &values)
{
    target->append(LaunchBuilder::expandPlaceholders(value, values));
}

void appendArgumentEntry(const QJsonValue &entry, const Platform &platform,
                         const QHash<QString, QString> &values, QStringList *target)
{
    if (entry.isString()) {
        appendExpanded(target, entry.toString(), values);
        return;
    }
    if (!entry.isObject())
        return;

    const QJsonObject object = entry.toObject();
    const QVector<Rule> rules = parseRules(object.value(QStringLiteral("rules")).toArray());
    if (!rulesAllow(rules, platform.osName, platform.osArch, platform.features,
                    platform.osVersion)) {
        return;
    }

    const QJsonValue value = object.value(QStringLiteral("value"));
    if (value.isString()) {
        appendExpanded(target, value.toString(), values);
    } else if (value.isArray()) {
        for (const QJsonValue &item : value.toArray()) {
            if (item.isString())
                appendExpanded(target, item.toString(), values);
        }
    }
}

QString firstUnresolvedPlaceholder(const QStringList &arguments)
{
    for (const QString &argument : arguments) {
        const int start = argument.indexOf(QLatin1String("${"));
        if (start < 0)
            continue;
        const int end = argument.indexOf(QLatin1Char('}'), start + 2);
        if (end > start)
            return argument.mid(start + 2, end - start - 2);
    }
    return {};
}

} // namespace

QString LaunchBuilder::expandPlaceholders(const QString &input,
                                          const QHash<QString, QString> &values)
{
    QString result;
    result.reserve(input.size());
    int cursor = 0;
    while (cursor < input.size()) {
        const int start = input.indexOf(QLatin1String("${"), cursor);
        if (start < 0) {
            result.append(input.mid(cursor));
            break;
        }
        result.append(input.mid(cursor, start - cursor));
        const int end = input.indexOf(QLatin1Char('}'), start + 2);
        if (end < 0) {
            result.append(input.mid(start));
            break;
        }
        const QString key = input.mid(start + 2, end - start - 2);
        if (values.contains(key))
            result.append(values.value(key));
        else
            result.append(input.mid(start, end - start + 1));
        cursor = end + 1;
    }
    return result;
}

QStringList LaunchBuilder::expandArguments(const QJsonArray &arguments, const Platform &platform,
                                           const QHash<QString, QString> &values)
{
    QStringList result;
    for (const QJsonValue &entry : arguments)
        appendArgumentEntry(entry, platform, values, &result);
    return result;
}

QStringList LaunchBuilder::expandLegacyArguments(const QString &arguments,
                                                 const QHash<QString, QString> &values)
{
    QStringList result;
    const QStringList parts = QProcess::splitCommand(arguments);
    for (const QString &part : parts)
        appendExpanded(&result, part, values);
    return result;
}

LaunchPlan LaunchBuilder::build(const VersionMeta &meta, const AuthResult &auth,
                                const LaunchOptions &options, const Platform &platform)
{
    LaunchPlan plan;
    plan.workingDirectory = options.gameDir;
    plan.nativesDirectory = options.nativesDir;
    plan.nativesExtractionDirectory = meta.nativesExtractionDir(options.versionsDir);
    plan.clientJar = options.clientJar;

    if (!meta.isValid()) {
        plan.error = QStringLiteral("The Minecraft version metadata is invalid.");
        return plan;
    }
    if (options.javaPath.trimmed().isEmpty()) {
        plan.error = QStringLiteral("No Java executable has been selected.");
        return plan;
    }
    if (!auth.isValid()) {
        // A local session is valid without a verified entitlement, an online
        // session needs a verified Minecraft: Java Edition token.
        plan.error = auth.offline
            ? QStringLiteral("The offline session is incomplete.")
            : QStringLiteral("A verified Minecraft: Java Edition session is required.");
        return plan;
    }
    if (options.gameDir.isEmpty()) {
        plan.error = QStringLiteral("The instance game directory is missing.");
        return plan;
    }
    if (meta.mainClass.isEmpty()) {
        plan.error = QStringLiteral("The version metadata has no main class.");
        return plan;
    }

    const QStringList classpath = meta.classpath(options.libraryDir, options.versionsDir,
                                                 platform);
    if (classpath.isEmpty()) {
        plan.error = QStringLiteral("The classpath for this Minecraft version is empty.");
        return plan;
    }

    QStringList effectiveClasspath = classpath;
    if (options.hasLoader && options.loader.isValid()) {
        // The loader libraries live in the same Maven layout as the vanilla
        // libraries and are appended after them.
        const QDir librariesDir(options.libraryDir);
        for (const LoaderLibrary &library : options.loader.libraries) {
            effectiveClasspath.append(librariesDir.filePath(library.relativePath()));
        }
    }

    const QString uuid = QString(auth.playerUuid).remove(QLatin1Char('-'));
    const QString assetsIndex =
        !meta.assets.isEmpty() ? meta.assets : meta.assetIndex.id;
    const int memoryMb = qBound(512, options.memoryMb, 65536);

    QHash<QString, QString> values;
    values.insert(QStringLiteral("auth_player_name"), auth.playerName);
    // The version name is the version that owns the client jar so that the
    // ignore lists of the mod loaders (BootstrapLauncher for example) name
    // exactly the jar file that ends the classpath; a loader version
    // inherits the jar of its Minecraft version.
    values.insert(QStringLiteral("version_name"),
                  meta.clientVersionId.isEmpty() ? meta.id : meta.clientVersionId);
    values.insert(QStringLiteral("game_directory"), options.gameDir);
    values.insert(QStringLiteral("assets_root"), options.assetsDir);
    values.insert(QStringLiteral("game_assets"), options.assetsDir);
    values.insert(QStringLiteral("assets_index_name"), assetsIndex);
    values.insert(QStringLiteral("auth_uuid"), uuid);
    values.insert(QStringLiteral("auth_access_token"), auth.minecraftAccessToken);
    values.insert(QStringLiteral("clientid"), auth.clientId);
    values.insert(QStringLiteral("auth_xuid"), auth.xuid);
    // The old session service distinguishes the account types; the launcher
    // picks the same values the official clients use.
    values.insert(QStringLiteral("user_type"),
                  auth.offline      ? QStringLiteral("legacy")
                  : auth.thirdParty ? QStringLiteral("mojang")
                                    : QStringLiteral("msa"));
    values.insert(QStringLiteral("version_type"), meta.type);
    values.insert(QStringLiteral("natives_directory"), options.nativesDir);
    values.insert(QStringLiteral("launcher_name"), options.launcherName);
    values.insert(QStringLiteral("launcher_version"), options.launcherVersion);
    values.insert(QStringLiteral("classpath"), effectiveClasspath.join(QDir::listSeparator()));
    values.insert(QStringLiteral("classpath_separator"), QString(QDir::listSeparator()));
    values.insert(QStringLiteral("library_directory"), options.libraryDir);
    values.insert(QStringLiteral("user_properties"),
                  auth.userProperties.isEmpty() ? QStringLiteral("{}") : auth.userProperties);
    values.insert(QStringLiteral("profile_name"), auth.playerName);
    values.insert(QStringLiteral("auth_session"),
                  QStringLiteral("token:") + auth.minecraftAccessToken + QLatin1Char(':') + uuid);
    values.insert(QStringLiteral("resolution_width"), QStringLiteral("854"));
    values.insert(QStringLiteral("resolution_height"), QStringLiteral("480"));
    values.insert(QStringLiteral("quickPlayPath"), options.quickPlayPath);
    values.insert(QStringLiteral("quickPlaySingleplayer"), options.quickPlaySingleplayer);
    values.insert(QStringLiteral("quickPlayMultiplayer"), options.quickPlayMultiplayer);
    values.insert(QStringLiteral("quickPlayRealms"), options.quickPlayRealms);

    QStringList jvmArguments;
    if (!auth.injectorPath.isEmpty()) {
        // The authlib-injector redirects the session server of the game to the
        // Yggdrasil server.
        const QString argument =
            QStringLiteral("-javaagent:%1=%2").arg(auth.injectorPath, auth.serverUrl);
        if (!auth.serverUrl.isEmpty())
            jvmArguments.append(argument);
    }
    jvmArguments.append(QStringLiteral("-Xmx%1m").arg(memoryMb));
    jvmArguments.append(QStringLiteral("-Dminecraft.client.jar=%1").arg(options.clientJar));

    if (meta.hasModernArguments()) {
        jvmArguments.append(expandArguments(meta.jvmArguments, platform, values));
    }

    if (options.hasLoader && options.loader.isValid()
        && !options.loader.jvmArguments.isEmpty()) {
        jvmArguments.append(expandArguments(options.loader.jvmArguments, platform, values));
    }

    const bool hasClasspathArgument =
        jvmArguments.contains(QLatin1String("-cp"))
        || jvmArguments.contains(QLatin1String("-classpath"));
    if (!hasClasspathArgument) {
        jvmArguments.append(QStringLiteral("-Djava.library.path=%1").arg(options.nativesDir));
        jvmArguments.append(QStringLiteral("-cp"));
        jvmArguments.append(effectiveClasspath.join(QDir::listSeparator()));
    }
    if (meta.hasModernArguments()) {
        bool hasLauncherBrand = false;
        for (const QString &argument : std::as_const(jvmArguments)) {
            if (argument.startsWith(QLatin1String("-Dminecraft.launcher.brand=")))
                hasLauncherBrand = true;
        }
        if (!hasLauncherBrand) {
            jvmArguments.append(QStringLiteral("-Dminecraft.launcher.brand=%1")
                                    .arg(options.launcherName));
            jvmArguments.append(QStringLiteral("-Dminecraft.launcher.version=%1")
                                    .arg(options.launcherVersion));
        }
    }

    if (meta.logging.isValid() && !options.loggingConfigPath.isEmpty()
        && !meta.logging.argument.isEmpty()) {
        jvmArguments.append(expandPlaceholders(meta.logging.argument,
                                               {{QStringLiteral("path"),
                                                 options.loggingConfigPath}}));
    }
    for (const QString &argument : options.extraJvmArguments)
        appendExpanded(&jvmArguments, argument, values);

    QStringList gameArguments;
    if (meta.hasModernArguments()) {
        gameArguments = expandArguments(meta.gameArguments, platform, values);
    } else if (!meta.legacyMinecraftArguments.isEmpty()) {
        gameArguments = expandLegacyArguments(meta.legacyMinecraftArguments, values);
    } else {
        plan.error = QStringLiteral("The version metadata contains no game arguments.");
        return plan;
    }

    if (options.hasLoader && options.loader.isValid()
        && !options.loader.gameArguments.isEmpty()) {
        gameArguments.append(expandArguments(options.loader.gameArguments, platform, values));
    }
    for (const QString &argument : options.extraGameArguments)
        appendExpanded(&gameArguments, argument, values);

    // An empty Quick Play target omits the whole "--quickPlayX <value>" pair
    // instead of handing an empty string to the game; versions whose
    // metadata does not know the placeholders never see them at all.
    for (int i = gameArguments.size() - 2; i >= 0; --i) {
        if (!gameArguments.at(i).startsWith(QLatin1String("--quickPlay")))
            continue;
        if (i + 1 < gameArguments.size() && gameArguments.at(i + 1).isEmpty())
            gameArguments.remove(i, 2);
    }

    const QString unresolved = firstUnresolvedPlaceholder(jvmArguments + gameArguments);
    if (!unresolved.isEmpty()) {
        plan.error =
            QStringLiteral("The version uses an unsupported launch placeholder: ${%1}")
                .arg(unresolved);
        return plan;
    }
    if (gameArguments.isEmpty()) {
        plan.error = QStringLiteral("The evaluated game argument list is empty.");
        return plan;
    }

    plan.arguments = jvmArguments;
    plan.arguments.append(options.hasLoader && options.loader.isValid()
                              ? options.loader.mainClass
                              : meta.mainClass);
    plan.arguments.append(gameArguments);
    plan.program = options.javaPath;
    plan.classpathEntries = effectiveClasspath;
    plan.environment = QProcessEnvironment::systemEnvironment();
    plan.desktopOptimizations = options.desktopOptimizations;
    plan.valid = true;
    return plan;
}

QStringList LaunchBuilder::redact(const QStringList &arguments)
{
    QStringList result;
    result.reserve(arguments.size());
    bool redactNext = false;
    for (const QString &argument : arguments) {
        if (redactNext) {
            result.append(QStringLiteral("<redacted>"));
            redactNext = false;
            continue;
        }
        if (argument == QLatin1String("--accessToken")
            || argument == QLatin1String("--session")) {
            result.append(argument);
            redactNext = true;
            continue;
        }
        if (argument.startsWith(QLatin1String("--accessToken="))) {
            result.append(QStringLiteral("--accessToken=<redacted>"));
            continue;
        }
        result.append(argument);
    }
    return result;
}

QStringList LaunchPlan::redactedArguments() const
{
    return LaunchBuilder::redact(arguments);
}

QString LaunchPlan::redactedCommand() const
{
    const QStringList args = redactedArguments();
    QString command = program;
    for (const QString &argument : args) {
        command += QLatin1Char(' ');
        if (argument.contains(QLatin1Char(' ')))
            command += QLatin1Char('"') + argument + QLatin1Char('"');
        else
            command += argument;
    }
    return command;
}
