#pragma once

#include <QString>
#include <QStringList>
#include <QVariantList>

// Access to the logs and crash reports that the game writes below an
// instance directory. Everything is read-only and works on plain files.
namespace CrashReports {

// All log files below logs/ (latest.log, debug.log, veyra-launch.log, …),
// newest first. Paths are absolute.
QStringList logFiles(const QString &gameDir);

// Crash reports below crash-reports/ and the two log files the game labels
// as crashes (fml-client-latest.log, etc.), newest first.
QStringList recentCrashReports(const QString &gameDir, int limit = 10);

QString readText(const QString &path, int maxBytes = 4 * 1024 * 1024);

// True when a line looks like the beginning of a crash (exception, fatal
// error, crash report header).
bool isCrashLine(const QString &line);

// Extracts the most useful hints from a crash report: the exception / error
// lines and the suspect mod or class mentioned in the "Description" or the
// stack trace.
QStringList crashHighlights(const QString &text);

// Human readable label for a log or crash file path.
QString displayName(const QString &path);

// Common crash causes recognised from the report/log text. Each row has the
// keys "id", "title", "detail", "action" ("memory", "java", "mods",
// "shaders", "backup", "filesystem" or empty) and "severity" ("critical" or
// "warning"). Ordered from the most to the least specific match.
QVariantList diagnose(const QString &text);

} // namespace CrashReports
