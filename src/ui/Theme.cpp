#include "ui/Theme.h"

#include <QDir>
#include <QEvent>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QFont>
#include <QApplication>
#include <QPalette>
#include <QSettings>
#include <QStandardPaths>
#include <QStyleHints>

Theme *Theme::s_instance = nullptr;

namespace {

QColor colorFromKde(const QSettings &settings, const QString &key)
{
    const QVariant raw = settings.value(key);
    // QSettings parses "R,G,B" as a QStringList, so toString() would be empty.
    const QString value = (raw.typeId() == QMetaType::QStringList
                               ? raw.toStringList().join(QLatin1Char(','))
                               : raw.toString())
                              .trimmed();
    if (value.isEmpty())
        return {};

    const QStringList parts = value.split(QLatin1Char(','), Qt::SkipEmptyParts);
    if (parts.size() < 3)
        return {};

    bool okR = false;
    bool okG = false;
    bool okB = false;
    const int r = parts.at(0).trimmed().toInt(&okR);
    const int g = parts.at(1).trimmed().toInt(&okG);
    const int b = parts.at(2).trimmed().toInt(&okB);
    if (!okR || !okG || !okB)
        return {};
    return QColor(r, g, b);
}

QColor blend(const QColor &first, const QColor &second, int secondPercent)
{
    const int firstPercent = 100 - secondPercent;
    return QColor((first.red() * firstPercent + second.red() * secondPercent) / 100,
                  (first.green() * firstPercent + second.green() * secondPercent) / 100,
                  (first.blue() * firstPercent + second.blue() * secondPercent) / 100,
                  first.alpha());
}

} // namespace

Theme::Theme(QObject *parent)
    : QObject(parent)
{
    s_instance = this;
    if (auto *hints = QGuiApplication::styleHints()) {
        connect(hints, &QStyleHints::colorSchemeChanged, this, [this] { rebuild(); });
    }
    qApp->installEventFilter(this);

    m_configWatcher = new QFileSystemWatcher(this);
    const QString kdeGlobals = QDir(QStandardPaths::writableLocation(
                                        QStandardPaths::GenericConfigLocation))
                                   .filePath(QStringLiteral("kdeglobals"));
    if (QFileInfo::exists(kdeGlobals)) {
        m_configWatcher->addPath(kdeGlobals);
        connect(m_configWatcher, &QFileSystemWatcher::fileChanged, this, [this, kdeGlobals] {
            if (!m_configWatcher->files().contains(kdeGlobals) && QFileInfo::exists(kdeGlobals))
                m_configWatcher->addPath(kdeGlobals);
            rebuild();
        });
    }
    rebuild();
}

bool Theme::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == qApp && event->type() == QEvent::ApplicationPaletteChange)
        rebuild();
    return QObject::eventFilter(watched, event);
}

QString Theme::iconColor() const
{
    return m_text.name(QColor::HexRgb);
}

double Theme::fontSize() const
{
    const double size = QApplication::font().pointSizeF();
    return size > 0 ? size : 10.0;
}

double Theme::fontSizeSmall() const
{
    return qMax(7.5, fontSize() - 1.0);
}

double Theme::fontSizeHeading() const
{
    return fontSize() + 2.0;
}

double Theme::fontSizeTitle() const
{
    return fontSize() + 8.0;
}

void Theme::rebuild()
{
    const QPalette palette = QApplication::palette();
    const QColor window = palette.color(QPalette::Active, QPalette::Window);
    const QColor base = palette.color(QPalette::Active, QPalette::Base);
    const QColor windowText = palette.color(QPalette::Active, QPalette::WindowText);
    const QColor text = palette.color(QPalette::Active, QPalette::Text);
    const bool dark = window.lightness() < 128;
    const auto matchesColorScheme = [dark](const QColor &color) {
        return color.isValid() && ((color.lightness() < 128) == dark);
    };

    QColor accent = palette.color(QPalette::Active, QPalette::Highlight);
    if (!accent.isValid())
        accent = palette.color(QPalette::Active, QPalette::Link);
    if (!accent.isValid())
        accent = windowText;

    QColor alternate = palette.color(QPalette::Active, QPalette::AlternateBase);
    if (!matchesColorScheme(alternate)) {
        alternate = blend(window, base, 50);
    } else if (alternate == base) {
        const QColor midlight = palette.color(QPalette::Active, QPalette::Midlight);
        // Midlight can be dark but still too bright for an alternate surface.
        alternate = matchesColorScheme(midlight) && midlight != base
                        ? midlight
                        : blend(window, base, 50);
    }

    QColor border = palette.color(QPalette::Active, QPalette::Mid);
    if (border == window || !border.isValid())
        border = palette.color(QPalette::Active, QPalette::Midlight);

    QColor muted = palette.color(QPalette::Active, QPalette::PlaceholderText);
    if (!muted.isValid() || muted == windowText)
        muted = blend(windowText, window, 45);

    QColor faint = palette.color(QPalette::Disabled, QPalette::WindowText);
    if (!faint.isValid())
        faint = palette.color(QPalette::Disabled, QPalette::Text);

    // Breeze/KDE expose semantic foreground colors in kdeglobals, while Qt's
    // QPalette has no equivalent roles. Fall back to system link colors when
    // running outside KDE.
    QColor positive = palette.color(QPalette::Active, QPalette::Link);
    QColor warning = palette.color(QPalette::Active, QPalette::LinkVisited);
    QColor critical = windowText;
    bool positiveFound = false;
    bool warningFound = false;
    bool criticalFound = false;

    const QString kdeGlobals =
        QDir(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation))
            .filePath(QStringLiteral("kdeglobals"));
    if (QFileInfo::exists(kdeGlobals)) {
        const QSettings settings(kdeGlobals, QSettings::IniFormat);
        const QStringList groups = {QStringLiteral("Colors:Window"), QStringLiteral("Colors:View")};
        for (const QString &group : groups) {
            if (!positiveFound) {
                const QColor value = colorFromKde(settings, group + QStringLiteral("/ForegroundPositive"));
                if (value.isValid()) {
                    positive = value;
                    positiveFound = true;
                }
            }
            if (!warningFound) {
                const QColor value = colorFromKde(settings, group + QStringLiteral("/ForegroundNeutral"));
                if (value.isValid()) {
                    warning = value;
                    warningFound = true;
                }
            }
            if (!criticalFound) {
                const QColor value = colorFromKde(settings, group + QStringLiteral("/ForegroundNegative"));
                if (value.isValid()) {
                    critical = value;
                    criticalFound = true;
                }
            }
        }
    }

    m_dark = dark;
    if (m_dark) {
        // In a dark palette Base is darker than Window. The page uses the
        // deepest tone and cards are elevated above it.
        m_background = base;
        m_surface = window;
    } else {
        m_background = window;
        m_surface = base;
    }
    m_surfaceAlt = alternate;
    // The sidebar sits between the page and the cards so it reads as its own
    // column instead of merging with either.
    m_sidebar = blend(m_background, m_surface, 45);
    m_text = windowText;
    m_textMuted = muted;
    m_textFaint = faint;
    m_border = border;
    m_hover = palette.color(QPalette::Active, QPalette::Button);
    if (m_hover == window || !matchesColorScheme(m_hover))
        m_hover = alternate;

    m_selection = accent;
    m_selection.setAlpha(m_dark ? 70 : 48);
    m_accent = accent;
    m_onAccent = palette.color(QPalette::Active, QPalette::HighlightedText);
    m_positive = positive;
    m_warning = warning;
    m_critical = critical;

    emit themeChanged();
}
