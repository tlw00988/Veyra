#pragma once

#include <QByteArray>
#include <QNetworkAccessManager>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QUrl>

#include <functional>

class QNetworkReply;

// Community mirrors of the official download services. Every official URL is
// still tried first; the mirror URLs are only used as fallbacks, so a broken
// or outdated mirror can never replace a working official source.
namespace Mirrors {

// The mirror URLs that serve the same file as the official URL, in the order
// they should be tried. URLs without a known mirror return an empty list,
// and URLs that already point at a mirror are left alone.
QStringList mirrorUrls(const QString &officialUrl);

// The official URL followed by its mirror URLs, without duplicates.
QStringList allUrls(const QString &officialUrl);

// GETs a URL with GET-level fallback to its mirrors. The official URL is
// always tried first; network errors and non-2xx responses rotate to the next
// URL. The handler runs exactly once, with the final response. When slot is
// not null it points at the reply that is currently in flight, so the caller
// can abort it.
void get(QNetworkAccessManager *network, QObject *context, const QUrl &url,
         QNetworkReply **slot,
         const std::function<void(int status, const QByteArray &payload,
                                  const QString &networkError)> &handler);

} // namespace Mirrors
