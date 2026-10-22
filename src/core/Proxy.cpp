#include "core/Proxy.h"

#include <QStringList>
#include <QUrl>

namespace {

// The proxy of the environment, the first one that is set wins.
QString proxyUrl()
{
    const QStringList names{QStringLiteral("https_proxy"), QStringLiteral("http_proxy"),
                            QStringLiteral("all_proxy")};
    for (const QString &name : names) {
        const QByteArray key = name.toUtf8();
        const QString value = qEnvironmentVariable(key.constData());
        if (!value.isEmpty())
            return value;
    }
    return {};
}

} // namespace

namespace Proxy {

bool fromEnvironment(QNetworkProxy *proxy)
{
    if (!proxy)
        return false;
    const QString url = proxyUrl();
    if (url.isEmpty())
        return false;

    const QUrl parsed(url);
    if (parsed.host().isEmpty())
        return false;

    QNetworkProxy::ProxyType type = QNetworkProxy::HttpProxy;
    if (parsed.scheme().startsWith(QLatin1String("socks")))
        type = QNetworkProxy::Socks5Proxy;
    proxy->setType(type);
    proxy->setHostName(parsed.host());
    proxy->setPort(parsed.port(type == QNetworkProxy::Socks5Proxy ? 1080 : 8080));
    return true;
}

QStringList javaArguments()
{
    QStringList arguments;
    const QString url = proxyUrl();
    if (url.isEmpty())
        return arguments;

    const QUrl parsed(url);
    if (parsed.host().isEmpty())
        return arguments;

    const int port = parsed.port(8080);
    arguments << QStringLiteral("-Dhttp.proxyHost=%1").arg(parsed.host())
              << QStringLiteral("-Dhttp.proxyPort=%2").arg(port)
              << QStringLiteral("-Dhttps.proxyHost=%1").arg(parsed.host())
              << QStringLiteral("-Dhttps.proxyPort=%2").arg(port);

    // The hosts that are not reached through the proxy.
    const QByteArray noProxyKey = "no_proxy";
    const QString noProxy = qEnvironmentVariable(noProxyKey.constData());
    if (!noProxy.isEmpty()) {
        QStringList hosts;
        for (const QString &host : noProxy.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
            const QString trimmed = host.trimmed();
            if (!trimmed.isEmpty())
                hosts.append(trimmed);
        }
        if (!hosts.isEmpty())
            arguments << QStringLiteral("-Dhttp.nonProxyHosts=%1").arg(hosts.join(QLatin1Char('|')));
    }
    return arguments;
}

} // namespace Proxy
