#include "ui/IconImageProvider.h"

#include <QIcon>
#include <QPainter>
#include <QUrlQuery>

IconImageProvider::IconImageProvider()
    : QQuickImageProvider(QQuickImageProvider::Image)
{
    m_empty = QImage(64, 64, QImage::Format_ARGB32_Premultiplied);
    m_empty.fill(Qt::transparent);
}

QImage IconImageProvider::requestImage(const QString &id, QSize *size,
                                       const QSize &requestedSize)
{
    QString name = id;
    QColor color(QStringLiteral("#eff0f1"));

    const int queryStart = id.indexOf(QLatin1Char('?'));
    if (queryStart >= 0) {
        name = id.left(queryStart);
        const QUrlQuery query(id.mid(queryStart + 1));
        const QString colorValue = query.queryItemValue(QStringLiteral("color"),
                                                        QUrl::FullyDecoded);
        if (!colorValue.isEmpty()) {
            const QColor parsed(colorValue);
            if (parsed.isValid())
                color = parsed;
        }
    }

    QSize target = requestedSize;
    if (!target.isValid() || target.width() <= 0)
        target = QSize(22, 22);
    target = target.boundedTo(QSize(128, 128));

    int dimension = qMax(target.width(), target.height());
    dimension = qBound(16, dimension, 64);

    // Symbolic variants match the current palette and tint cleanly. Fall back
    // to the regular icon for applications that only ship colored artwork.
    const QString symbolicName =
        name.endsWith(QLatin1String("-symbolic")) ? name : name + QStringLiteral("-symbolic");
    QIcon icon = QIcon::fromTheme(symbolicName);
    if (icon.isNull())
        icon = QIcon::fromTheme(name);
    if (icon.isNull())
        icon = QIcon::fromTheme(QStringLiteral("application-x-executable"));

    QPixmap pixmap;
    if (!icon.isNull())
        pixmap = icon.pixmap(QSize(dimension, dimension));
    if (pixmap.isNull()) {
        if (size)
            *size = QSize(0, 0);
        return m_empty;
    }

    QImage image = pixmap.toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QPainter painter(&image);
    painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
    painter.fillRect(image.rect(), color);
    painter.end();

    if (size)
        *size = image.size();
    return image;
}
