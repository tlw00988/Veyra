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

namespace {

// The launch log stores the readable lines of every complete log4j event.
// The tag case differs: the game's own file appender writes log4j:event
// while the stdout XML uses log4j:Event.
constexpr char kEventEndUppercase[] = "</log4j:Event>";
constexpr char kEventEndLowercase[] = "</log4j:event>";
constexpr char kXmlProlog[] = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n";

// The end of the event element that starts at or after from; -1 when the
// event is not complete yet.
int eventEndIndex(const QByteArray &buffer, int from)
{
    const int upper = buffer.indexOf(kEventEndUppercase, from);
    const int lower = buffer.indexOf(kEventEndLowercase, from);
    if (upper < 0)
        return lower < 0 ? -1 : lower;
    return lower < 0 ? upper : qMin(upper, lower);
}

QStringList xmlEventLines(const QByteArray &block)
{
    const QStringList parsed = lines(kXmlProlog + block);
    // An unknown block is kept so that no output is silently lost.
    return parsed.isEmpty() ? QStringList{QString::fromLocal8Bit(block)} : parsed;
}

QStringList plainTextLines(const QByteArray &bytes)
{
    const QString text = QString::fromLocal8Bit(bytes);
    QStringList result;
    for (const QString &line : QString(text).remove(QLatin1Char('\r')).split(QLatin1Char('\n'))) {
        if (!line.trimmed().isEmpty())
            result.append(line);
    }
    return result;
}

} // namespace

QStringList LogStreamParser::feed(const QByteArray &chunk)
{
    QStringList result;
    m_buffer += chunk;
    for (int from = 0;;) {
        const int start = m_buffer.indexOf("<log4j:", from);
        if (start < 0) {
            result.append(plainTextLines(m_buffer.mid(from)));
            m_buffer.clear();
            return result;
        }
        // Whatever is in front of the XML block is ordinary output.
        result.append(plainTextLines(m_buffer.mid(from, start - from)));
        const int end = eventEndIndex(m_buffer, start);
        if (end < 0) {
            m_buffer.remove(0, start);
            return result;
        }
        const int tagLength = m_buffer.mid(end).indexOf('>') + 1;
        const int blockEnd = tagLength > 0 ? end + tagLength : m_buffer.size();
        result.append(xmlEventLines(m_buffer.mid(start, blockEnd - start)));
        from = blockEnd;
    }
}

QStringList lines(const QByteArray &content)
{
    QStringList result;
    if (content.isEmpty())
        return result;

    // The stdout XML of the game capitalizes the tag names (log4j:Event)
    // while the file appender of the game and older logs write lowercase
    // ones; matching happens case-insensitively.
    const QByteArray trimmed = content.trimmed();
    const QString trimmedText = QString::fromUtf8(trimmed);
    if (!trimmedText.startsWith(u"<?xml")
        && !trimmedText.contains(QStringLiteral("<log4j:event"), Qt::CaseInsensitive))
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
        // The tag names differ between the stdout and the file variants;
        // the case is irrelevant for the parse result.
        const QString name = localName(reader.name().toString()).toLower();
        if (reader.isStartElement()) {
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
