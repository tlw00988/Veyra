#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

// The game writes its log with log4j in the XML format. The launcher shows it
// as readable lines instead of the raw XML.
namespace GameLog {

// Formats the content of a log4j XML log. Content that is not log4j XML is
// returned unchanged.
QString formatLog4j(const QByteArray &content);

// The lines of a log4j XML log, one entry per event.
QStringList lines(const QByteArray &content);

// Parses the streamed output of the game process. The chunks arrive when
// they arrive: complete log4j events are handed out as readable lines,
// everything else (crash reports for example) passes through untouched.
// Incomplete events are buffered until their rest arrives.
class LogStreamParser
{
public:
    QStringList feed(const QByteArray &chunk);

private:
    // The remainder of a not yet complete log4j event.
    QByteArray m_buffer;
};

} // namespace GameLog
