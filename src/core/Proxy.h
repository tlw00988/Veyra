#pragma once

#include <QNetworkProxy>
#include <QStringList>

namespace Proxy {

// Reads the proxy from the environment (http_proxy, https_proxy, all_proxy).
// The environment variables are not read by Qt or by Java, the launcher
// passes them on explicitly.
bool fromEnvironment(QNetworkProxy *proxy);

// The proxy of a URL such as "http://127.0.0.1:7890".
bool fromUrl(const QString &url, QNetworkProxy *proxy);

// The arguments that tell a Java program about the proxy of the environment.
QStringList javaArguments();

// The arguments that tell a Java program about a proxy.
QStringList javaArguments(const QString &url, const QString &noProxy = QString());

} // namespace Proxy
