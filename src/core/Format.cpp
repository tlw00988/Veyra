#include "core/Format.h"

#include <QStringList>

namespace Format {

QString bytes(qint64 value)
{
    if (value < 0)
        return {};
    const double kb = double(value) / 1024.0;
    if (kb < 1024.0)
        return QStringLiteral("%1 KB").arg(QString::number(kb, 'f', 1));
    const double mb = kb / 1024.0;
    if (mb < 1024.0)
        return QStringLiteral("%1 MB").arg(QString::number(mb, 'f', 1));
    return QStringLiteral("%1 GB").arg(QString::number(mb / 1024.0, 'f', 1));
}

QString download(int completed, int total, qint64 received, qint64 bytesTotal)
{
    QStringList parts;
    if (total > 0)
        parts.append(QStringLiteral("%1 / %2").arg(completed).arg(total));
    if (bytesTotal > 0) {
        const QString amount = QStringLiteral("%1 / %2")
                                   .arg(bytes(received), bytes(bytesTotal));
        parts.append(amount);
    }
    return parts.join(QStringLiteral(" · "));
}

} // namespace Format
