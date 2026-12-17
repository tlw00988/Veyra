#include "core/Format.h"

#include <QRegularExpression>
#include <QStringList>

namespace {

QStringList splitTableRow(const QString &line)
{
    QString trimmed = line;
    if (trimmed.startsWith(QLatin1Char('|')))
        trimmed.remove(0, 1);
    if (trimmed.endsWith(QLatin1Char('|')))
        trimmed.chop(1);
    QStringList cells;
    for (const QString &cell : trimmed.split(QLatin1Char('|')))
        cells.append(cell.trimmed());
    return cells;
}

// The row of dashes with optional colons between the header and the body.
bool isTableSeparatorRow(const QStringList &cells)
{
    static const QRegularExpression dashes(QStringLiteral("^:?-{2,}:?$"));
    if (cells.isEmpty())
        return false;
    for (const QString &cell : cells) {
        if (!dashes.match(cell).hasMatch() && !cell.isEmpty())
            return false;
    }
    return true;
}

// Markdown tables become rows of cells joined with separators; the rich text
// of the text views cannot draw tables and would drop them completely.
QString tablesToLines(const QString &markdown)
{
    QStringList result;
    const QStringList raw = markdown.split(QLatin1Char('\n'));
    for (int i = 0; i < raw.size(); ++i) {
        const QString trimmed = raw.at(i).trimmed();
        QStringList cells;
        if (trimmed.startsWith(QLatin1Char('|')))
            cells = splitTableRow(trimmed);
        if (cells.size() >= 2 && isTableSeparatorRow(cells))
            continue;
        if (cells.size() >= 2) {
            // A row right above a separator row is the header; the bold font
            // keeps it apart from the data rows.
            if (i + 1 < raw.size()
                && isTableSeparatorRow(splitTableRow(raw.at(i + 1).trimmed()))) {
                result.append(QStringLiteral("**%1**").arg(cells.join("** · **")));
                continue;
            }
            result.append(cells.join(QStringLiteral(" · ")));
            continue;
        }
        result.append(raw.at(i));
    }
    return result.join(QLatin1Char('\n'));
}

// The table cells of a raw HTML table; <th> cells mark their row as the
// header row.
QStringList htmlTableRowCells(const QString &rowInner)
{
    QStringList cells;
    static const QRegularExpression cell(QStringLiteral("<t[hd][^>]*>([\\s\\S]*?)</t[hd]>"));
    static const QRegularExpression anyTag(QStringLiteral("<[^>]*>"));
    const auto cellMatches = cell.globalMatch(rowInner);
    for (const QRegularExpressionMatch &match : cellMatches) {
        QString content = match.captured(1);
        content.remove(anyTag);
        content.replace(QRegularExpression("\\s+"), QStringLiteral(" "));
        cells.append(content.trimmed());
    }
    return cells;
}

// Raw HTML tables of the project pages become readable rows the same way the
// markdown tables do; a grid never survives the rich text of the text views.
QString htmlTablesToLines(const QString &text)
{
    static const QRegularExpression table(QStringLiteral("<table[^>]*>([\\s\\S]*?)</table>"),
        QRegularExpression::DotMatchesEverythingOption
            | QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression row(QStringLiteral("<tr[^>]*>([\\s\\S]*?)</tr>"),
        QRegularExpression::DotMatchesEverythingOption
            | QRegularExpression::CaseInsensitiveOption);

    QString result;
    qsizetype cursor = 0;
    const auto tableMatches = table.globalMatch(text);
    for (const QRegularExpressionMatch &tableMatch : tableMatches) {
        result.append(text.mid(cursor, tableMatch.capturedStart() - cursor));
        QStringList rows;
        for (const QRegularExpressionMatch &rowMatch : row.globalMatch(tableMatch.captured(1))) {
            const QStringList cells = htmlTableRowCells(rowMatch.captured(1));
            if (cells.isEmpty())
                continue;
            if (rowMatch.captured(1).contains(QLatin1String("<th")))
                rows.append(QStringLiteral("**%1**").arg(cells.join("** · **")));
            else
                rows.append(cells.join(QStringLiteral(" · ")));
        }
        result.append(rows.join(QLatin1Char('\n')));
        cursor = tableMatch.capturedEnd();
    }
    result.append(text.mid(cursor));
    return result;
}

// The tags of the rich text subset that the text views draw themselves; the
// markdown of the project pages keeps them, everything else is escaped to
// show up as text instead of disappearing or breaking the layout.
const QRegularExpression &htmlTag()
{
    static const QRegularExpression tag(
        QStringLiteral("</?(?:p|br|a|img|hr|b|strong|em|i|u|s|del|code|span|"
                       "ul|ol|li|blockquote|h[1-6])(?:\\s[^<>]*)?/?>"));
    return tag;
}

// Removes the parts of the remote pages that carry no text: embedded video
// frames of the YouTube kind and comments.
QString dropUnrenderableHtml(const QString &markdown)
{
    QString text = markdown;
    static const QRegularExpression iframe(
        QStringLiteral("<iframe[^>]*>(?:(?!</iframe>).)*\\s*</iframe>|<iframe[^>]*/>"),
        QRegularExpression::DotMatchesEverythingOption);
    text.remove(iframe);
    static const QRegularExpression comment(QStringLiteral("<!--.*?-->"),
        QRegularExpression::DotMatchesEverythingOption);
    text.remove(comment);
    return text;
}

// Everything the conversion needs before the line-level processing: nothing
// that the rich text cannot draw stays in the text that survives.
QString prepareBody(const QString &markdown)
{
    return tablesToLines(htmlTablesToLines(dropUnrenderableHtml(markdown)));
}

// Every text outside the whitelisted tags is escaped; known tags pass as
// they are. The &nbsp; of the project page headings becomes a space.
QString escapeOutsideTags(const QString &text)
{
    QString escaped;
    qsizetype cursor = 0;
    const auto matches = htmlTag().globalMatch(text);
    for (const QRegularExpressionMatch &match : matches) {
        escaped.append(text.mid(cursor, match.capturedStart() - cursor).toHtmlEscaped());
        escaped.append(match.captured());
        cursor = match.capturedEnd();
    }
    escaped.append(text.mid(cursor).toHtmlEscaped());
    escaped.replace(QStringLiteral("&amp;nbsp;"), QStringLiteral(" "));
    // The numeric and named character references of the source text belong
    // to the html layer of the page; they restore into references again so
    // the rich text draws the character instead of the code.
    static const QRegularExpression entity(
        QStringLiteral("&amp;(#(?:[0-9]+|[xX][0-9a-fA-F]+);|[a-zA-Z][a-zA-Z0-9]{1,10};)"));
    escaped.replace(entity, QStringLiteral("&\\1"));
    return escaped;
}

// The inline markdown of a single text segment (already escaped; the tags
// are not part of the segment).
QString inlineHtml(const QString &text)
{
    QString result = text;
    static const QRegularExpression image(
        QStringLiteral("!\\[[^\\]]*\\]\\(([^)\\s]+)[^)]*\\)"));
    result.replace(image, QStringLiteral("<img src=\"\\1\" />"));
    static const QRegularExpression link(QStringLiteral("\\[([^\\]]+)\\]\\(([^)\\s]+)[^)]*\\)"));
    result.replace(link, QStringLiteral("<a href=\"\\2\">\\1</a>"));
    static const QRegularExpression bold(QStringLiteral("\\*\\*([^*]+)\\*\\*"));
    result.replace(bold, QStringLiteral("<b>\\1</b>"));
    static const QRegularExpression code(QStringLiteral("`([^`]+)`"));
    result.replace(code, QStringLiteral("<code>\\1</code>"));
    static const QRegularExpression italic(QStringLiteral("(?<![\\w*])\\*([^*\n]+)\\*(?![\\w*])"));
    result.replace(italic, QStringLiteral("<i>\\1</i>"));
    return result;
}

// Inline conversion with the whitelisted tags of the line left untouched.
QString inlineWithTags(const QString &line)
{
    QString result;
    qsizetype cursor = 0;
    const auto matches = htmlTag().globalMatch(line);
    for (const QRegularExpressionMatch &match : matches) {
        result.append(inlineHtml(line.mid(cursor, match.capturedStart() - cursor)));
        result.append(match.captured());
        cursor = match.capturedEnd();
    }
    result.append(inlineHtml(line.mid(cursor)));
    return result;
}

} // namespace

namespace Format {

QString markdownToPlainText(const QString &markdown)
{
    QString text = prepareBody(markdown);
    // Remove the HTML tags of the readme.
    text.remove(QRegularExpression(QStringLiteral("<[^>]+>")));
    // [label](url) -> label
    QRegularExpression link(QStringLiteral("\\[([^\\]]*)\\]\\([^)]*\\)"));
    text.replace(link, QStringLiteral("\\1"));
    // Images and headings lose their markers.
    text.remove(QRegularExpression(QStringLiteral("!\\[[^]]*\\]\\([^)]*\\)")));
    text.remove(QRegularExpression(QStringLiteral("(?m)^#{1,6}\\s*")));
    text.remove(QLatin1Char('`'));
    text.remove(QRegularExpression(QStringLiteral("\\*\\*")));
    return text.trimmed();
}

namespace {

// The custom conversion of the project markdown into the rich text subset of
// the text views. QTextDocument::setMarkdown mangles the raw HTML of typical
// project pages (it merges or drops whole paragraphs), so the conversion
// stays under our control.
void closeList(QStringList &html, bool &listOpen)
{
    if (listOpen) {
        html.append(QStringLiteral("</ul>"));
        listOpen = false;
    }
}

QString markdownToHtmlBody(const QString &markdown)
{
    static const QRegularExpression heading(QStringLiteral("^(#{1,6})\\s+(.*)$"));
    static const QRegularExpression listRow(QStringLiteral("^(?:[-*+]|\\d+[.)])\\s+(.*)$"));
    static const QRegularExpression taskMarker(QStringLiteral("^\\[[ xX]\\]\\s*"));

    // The body helper receives escaped text whose tables already flattened.
    const QString safe = markdown;
    QStringList html;
    QString paragraph;
    bool listOpen = false;
    bool inCode = false;
    QStringList codeLines;

    const auto flushParagraph = [&] {
        if (paragraph.isEmpty())
            return;
        html.append(QStringLiteral("<p>%1</p>").arg(inlineWithTags(paragraph)));
        paragraph.clear();
    };

    for (const QString &lineRaw : safe.split(QLatin1Char('\n'))) {
        const QString line = lineRaw.trimmed();

        if (inCode) {
            if (line.startsWith(QStringLiteral("```"))) {
                // The rich text subset has no <pre>; a code block becomes quoted
                // code lines instead.
                html.append(QStringLiteral("<code>%1</code>")
                                .arg(inlineWithTags(codeLines.join(QLatin1Char('\n')))));
                codeLines.clear();
                inCode = false;
            } else {
                codeLines.append(lineRaw.trimmed());
            }
            continue;
        }
        if (line.startsWith(QStringLiteral("```"))) {
            flushParagraph();
            closeList(html, listOpen);
            inCode = true;
            continue;
        }
        if (line.isEmpty()) {
            flushParagraph();
            closeList(html, listOpen);
            continue;
        }
        const QRegularExpressionMatch headingMatch = heading.match(line);
        if (headingMatch.hasMatch()) {
            flushParagraph();
            closeList(html, listOpen);
            const int level = headingMatch.captured(1).size();
            html.append(QStringLiteral("<h%1>%2</h%1>")
                            .arg(level)
                            .arg(inlineWithTags(headingMatch.captured(2))));
            // A blank line after a section heading keeps the sections apart:
            // the rich text view has no margins of its own.
            html.append(QStringLiteral("<br>"));
            continue;
        }
        const QRegularExpressionMatch listMatch = listRow.match(line);
        if (listMatch.hasMatch()) {
            flushParagraph();
            if (!listOpen) {
                html.append(QStringLiteral("<ul>"));
                listOpen = true;
            }
            QString item = listMatch.captured(1);
            item.remove(taskMarker);
            html.append(QStringLiteral("<li>%1</li>").arg(inlineWithTags(item)));
            continue;
        }
        closeList(html, listOpen);
        if (!paragraph.isEmpty())
            paragraph.append(QLatin1Char(' '));
        paragraph.append(line);
    }
    if (inCode && !codeLines.isEmpty()) {
        html.append(QStringLiteral("<code>%1</code>")
                        .arg(inlineWithTags(codeLines.join(QLatin1Char('\n')))));
    }
    flushParagraph();
    closeList(html, listOpen);
    return html.join(QLatin1Char('\n'));
}

} // namespace

QString markdownToHtml(const QString &markdown)
{
    // The text leaves the caller escaped outside the whitelisted tags; the
    // body of the document structure is built in the helper above.
    if (markdown.trimmed().isEmpty())
        return {};
    return markdownToHtmlBody(escapeOutsideTags(prepareBody(markdown)));
}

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
