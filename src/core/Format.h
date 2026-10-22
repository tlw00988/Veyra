#pragma once

#include <QString>

namespace Format {

// Formats a byte count in a readable way ("1.2 MB").
QString bytes(qint64 value);

// Formats the progress of a download as "3 / 12 files · 4.2 MB / 18.6 MB".
// Returns an empty string when there is nothing to show.
QString download(int completed, int total, qint64 received, qint64 bytesTotal);

} // namespace Format
