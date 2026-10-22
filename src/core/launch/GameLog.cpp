#include "core/launch/GameLog.h"

#include <QDateTime>
#include <QXmlStreamReader>

namespace {

// The log4j XML of the game uses a prefix without declaring the namespace, so
// the namespace processing has to be switched off.
QString localName(const QString &name)
{
    const int colon = name.indexOf(QLatin1Char(':'));
    return colon < 0 ? name : name.mid(colon + 1);
}

} // namespace

namespace GameLog {

QStringList lines(const QByteArray &content)
{
    QStringList result;
    if (content.isEmpty())
        return result;

    // A log4j log starts with an XML declaration and the log4j:event elements.
    const QByteArray trimmed = content.trimmed();
    if (!trimmed.startsWith("<?xml") && !trimmed.contains("<log4j:event"))
        return result;

    // The log4j XML has several top level elements, which is not valid XML.
    // It is wrapped into a root element so that it can be parsed.
    QByteArray document = content;
    const int declarationEnd = document.indexOf("?>");
    if (declarationEnd >= 0)
        document = document.mid(declarationEnd + 2);
    document.prepend("<root>");
    document.append("</root>");

    QXmlStreamReader reader(document);
    reader.setNamespaceProcessing(false);
    QString logger;
    QString thread;
    QString level;
    QString message;
    QString throwable;
    qint64 timestamp = 0;
    bool inEvent = false;
    bool inMessage = false;
    bool inThrowable = false;

    const auto flush = [&] {
        if (!inEvent)
            return;
        QString time;
        if (timestamp > 0) {
            time = QDateTime::fromMSecsSinceEpoch(timestamp)
                       .toString(QStringLiteral("HH:mm:ss"));
        }
        const QString head = time.isEmpty()
            ? QStringLiteral("[%1]").arg(level.isEmpty() ? QStringLiteral("INFO") : level)
            : QStringLiteral("[%1] [%2/%3]").arg(time, thread.isEmpty() ? QStringLiteral("main")
                                                                        : thread,
                                                 level.isEmpty() ? QStringLiteral("INFO") : level);
        const QString prefix = logger.isEmpty()
            ? head
            : QStringLiteral("%1 (%2)").arg(head, logger);
        const QStringList parts = message.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        if (parts.isEmpty()) {
            result.append(prefix);
        } else {
            result.append(QStringLiteral("%1 %2").arg(prefix, parts.first()));
            for (int i = 1; i < parts.size(); ++i)
                result.append(parts.at(i));
        }
        if (!throwable.isEmpty())
            result.append(throwable);
    };

    while (!reader.atEnd()) {
        reader.readNext();
        if (reader.isStartElement()) {
            const QString name = localName(reader.name().toString());
            if (name == QLatin1String("event")) {
                flush();
                inEvent = true;
                logger = reader.attributes().value(QStringLiteral("logger")).toString();
                thread = reader.attributes().value(QStringLiteral("thread")).toString();
                level = reader.attributes().value(QStringLiteral("level")).toString();
                timestamp = reader.attributes().value(QStringLiteral("timestamp")).toString().toLongLong();
                message.clear();
                throwable.clear();
            } else if (name == QLatin1String("message")) {
                inMessage = true;
            } else if (name == QLatin1String("throwable")) {
                inThrowable = true;
            }
        } else if (reader.isEndElement()) {
            const QString name = localName(reader.name().toString());
            if (name == QLatin1String("message")) {
                inMessage = false;
            } else if (name == QLatin1String("throwable")) {
                inThrowable = false;
            } else if (name == QLatin1String("event")) {
                flush();
                inEvent = false;
            }
        } else if (reader.isCharacters() && !reader.isWhitespace()) {
            if (inMessage)
                message += reader.text();
            else if (inThrowable)
                throwable += reader.text();
        }
    }
    flush();

    return result;
}

QString formatLog4j(const QByteArray &content)
{
    const QStringList parsed = lines(content);
    if (parsed.isEmpty())
        return QString::fromUtf8(content);
    return parsed.join(QLatin1Char('\n'));
}

} // namespace GameLog
