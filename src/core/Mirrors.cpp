#include "core/Mirrors.h"

#include <QNetworkReply>
#include <QNetworkRequest>

namespace {

constexpr auto kBmclapi = "https://bmclapi2.bangbang93.com";
constexpr auto kMcim = "https://mod.mcimirror.top";
constexpr auto kForgeCdn = "https://neoforged.forgecdn.net";

QStringList bmclapiMirrors(const QString &url)
{
    const QString root = QString::fromLatin1(kBmclapi);
    struct Rule
    {
        const char *prefix;
        const char *suffix;
    };
    static const Rule rules[] = {
        // Mojang version manifest, version metadata, Java runtime and assets.
        {"https://piston-meta.mojang.com/", "/"},
        {"https://piston-data.mojang.com/", "/"},
        {"https://launchermeta.mojang.com/", "/"},
        {"http://launchermeta.mojang.com/", "/"},
        {"https://launcher.mojang.com/", "/"},
        {"http://launcher.mojang.com/", "/"},
        {"https://resources.download.minecraft.net/", "/assets/"},
        {"http://resources.download.minecraft.net/", "/assets/"},
        // Maven repositories are served below /maven.
        {"https://libraries.minecraft.net/", "/maven/"},
        {"http://libraries.minecraft.net/", "/maven/"},
        {"https://maven.neoforged.net/releases/", "/maven/"},
        {"https://maven.neoforged.net/", "/maven/"},
        {"https://maven.minecraftforge.net/", "/maven/"},
        {"https://files.minecraftforge.net/maven/", "/maven/"},
        {"https://maven.fabricmc.net/", "/maven/"},
        {"https://repo.maven.apache.org/maven2/", "/maven/"},
        {"https://repo1.maven.org/maven2/", "/maven/"},
        // Fabric loader metadata.
        {"https://meta.fabricmc.net/", "/fabric-meta/"},
        {"http://meta.fabricmc.net/", "/fabric-meta/"},
    };
    for (const Rule &rule : rules) {
        const QString prefix = QString::fromLatin1(rule.prefix);
        if (!url.startsWith(prefix))
            continue;
        return {root + QString::fromLatin1(rule.suffix) + url.mid(prefix.size())};
    }

    // Bare repository roots are used as base URLs by the loader managers.
    if (url == QLatin1String("https://maven.neoforged.net/releases"))
        return {root + QStringLiteral("/maven")};
    if (url == QLatin1String("https://maven.minecraftforge.net"))
        return {root + QStringLiteral("/maven")};
    if (url == QLatin1String("https://files.minecraftforge.net/maven"))
        return {root + QStringLiteral("/maven")};
    if (url == QLatin1String("https://maven.neoforged.net")
        || url == QLatin1String("https://maven.neoforged.net/"))
        return {root + QStringLiteral("/maven")};
    return {};
}

QStringList mcimMirrors(const QString &url)
{
    const QString mirror = QString::fromLatin1(kMcim);
    if (url.startsWith(QLatin1String("https://api.modrinth.com/v2"))) {
        return {mirror + QStringLiteral("/modrinth/v2")
                + url.mid(QStringLiteral("https://api.modrinth.com/v2").size())};
    }
    if (url.startsWith(QLatin1String("https://cdn.modrinth.com/"))) {
        return {mirror + QLatin1Char('/')
                + url.mid(QStringLiteral("https://cdn.modrinth.com/").size())};
    }
    if (url.startsWith(QLatin1String("https://api.curseforge.com/v1"))) {
        return {mirror + QStringLiteral("/curseforge/v1")
                + url.mid(QStringLiteral("https://api.curseforge.com/v1").size())};
    }
    if (url.startsWith(QLatin1String("https://edge.forgecdn.net/"))) {
        return {mirror + QLatin1Char('/')
                + url.mid(QStringLiteral("https://edge.forgecdn.net/").size())};
    }
    // The mediafilez CDN is not mirrored by MCIM. Everything else (Modrinth
    // user content, GitHub and the other services) stays official.
    return {};
}

void getAttempt(QNetworkAccessManager *network, QObject *context, const QStringList &urls,
                int index, QNetworkReply **slot,
                const std::function<void(int, const QByteArray &, const QString &)> &handler)
{
    QNetworkRequest request{QUrl(urls.at(index))};
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("VeyraLauncher/%1").arg(QStringLiteral(VEYRA_VERSION)));
    QNetworkReply *reply = network->get(request);
    if (slot)
        *slot = reply;
    QObject::connect(reply, &QNetworkReply::finished, context,
                     [handler, network, context, urls, index, slot, reply] {
        if (slot && *slot == reply)
            *slot = nullptr;
        reply->deleteLater();

        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray payload = reply->readAll();
        const QString networkError = reply->error() == QNetworkReply::NoError
            ? QString()
            : reply->errorString();
        const bool ok = reply->error() == QNetworkReply::NoError
            && status >= 200 && status < 300;
        const bool canceled = reply->error() == QNetworkReply::OperationCanceledError;
        if (!ok && !canceled && index + 1 < urls.size()) {
            getAttempt(network, context, urls, index + 1, slot, handler);
            return;
        }
        handler(status, payload, networkError);
    });
}

} // namespace

namespace Mirrors {

QStringList mirrorUrls(const QString &officialUrl)
{
    QStringList result;
    const auto add = [&result](const QStringList &urls) {
        for (const QString &url : urls) {
            if (!url.isEmpty() && !result.contains(url))
                result.append(url);
        }
    };
    add(bmclapiMirrors(officialUrl));
    add(mcimMirrors(officialUrl));

    // NeoForge also publishes its maven repository on its own CDN; the path
    // below the host stays the same. It is an official fallback after the
    // community mirror.
    const QString neoForgePrefix = QStringLiteral("https://maven.neoforged.net/releases/");
    if (officialUrl.startsWith(neoForgePrefix)) {
        add({QString::fromLatin1(kForgeCdn) + QStringLiteral("/releases/")
             + officialUrl.mid(neoForgePrefix.size())});
    } else if (officialUrl == QLatin1String("https://maven.neoforged.net/releases")) {
        add({QString::fromLatin1(kForgeCdn) + QStringLiteral("/releases")});
    }
    return result;
}

QStringList allUrls(const QString &officialUrl)
{
    QStringList result;
    if (!officialUrl.isEmpty())
        result.append(officialUrl);
    for (const QString &mirror : mirrorUrls(officialUrl)) {
        if (mirror != officialUrl && !result.contains(mirror))
            result.append(mirror);
    }
    return result;
}

void get(QNetworkAccessManager *network, QObject *context, const QUrl &url,
         QNetworkReply **slot,
         const std::function<void(int, const QByteArray &, const QString &)> &handler)
{
    if (!network || !context)
        return;
    const QStringList urls = allUrls(url.toString());
    if (urls.isEmpty())
        return;
    getAttempt(network, context, urls, 0, slot, handler);
}

} // namespace Mirrors
