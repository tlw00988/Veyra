#include "ui/Widgets.h"

#include "core/Format.h"
#include "core/Mirrors.h"
#include "ui/Theme.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QComboBox>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QScrollArea>
#include <QEvent>
#include <QHBoxLayout>
#include <QLocale>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPainter>
#include <QProgressBar>
#include <QResizeEvent>
#include <QStyle>
#include <QStyleOption>
#include <QSysInfo>
#include <QUrl>
#include <QVBoxLayout>
#include <QWidget>
#include <QShowEvent>

namespace {

QNetworkAccessManager *sharedNetwork()
{
    static QPointer<QNetworkAccessManager> manager;
    if (!manager)
        manager = new QNetworkAccessManager(qApp);
    return manager;
}

QColor roleColor(const QString &role)
{
    const Theme *theme = Theme::instance();
    if (!theme)
        return QColor(QStringLiteral("#eff0f1"));
    if (role == QLatin1String("muted"))
        return theme->textMuted();
    if (role == QLatin1String("faint"))
        return theme->textFaint();
    if (role == QLatin1String("accent"))
        return theme->accent();
    if (role == QLatin1String("onAccent"))
        return theme->onAccent();
    if (role == QLatin1String("positive"))
        return theme->positive();
    if (role == QLatin1String("warning"))
        return theme->warning();
    if (role == QLatin1String("critical"))
        return theme->critical();
    if (role == QLatin1String("background"))
        return theme->background();
    if (role == QLatin1String("surface"))
        return theme->surface();
    if (role == QLatin1String("surfaceAlt"))
        return theme->surfaceAlt();
    if (role == QLatin1String("border"))
        return theme->border();
    if (role == QLatin1String("selection"))
        return theme->selection();
    return theme->text();
}

QString speedEtaText(qint64 speed, qint64 eta)
{
    QStringList parts;
    if (speed > 0)
        parts.append(QCoreApplication::translate("Widgets", "%1/s").arg(Format::bytes(speed)));
    if (eta >= 0) {
        const qint64 total = qMax<qint64>(0, eta);
        const qint64 hours = total / 3600;
        const qint64 minutes = (total % 3600) / 60;
        const qint64 seconds = total % 60;
        const QString time = hours > 0
            ? QStringLiteral("%1:%2:%3").arg(hours)
                  .arg(minutes, 2, 10, QLatin1Char('0'))
                  .arg(seconds, 2, 10, QLatin1Char('0'))
            : QStringLiteral("%1:%2").arg(minutes, 2, 10, QLatin1Char('0'))
                  .arg(seconds, 2, 10, QLatin1Char('0'));
        parts.append(QCoreApplication::translate("Widgets", "%1 left").arg(time));
    }
    return parts.join(QStringLiteral(" · "));
}

} // namespace

namespace UiUtil {

QString compactCount(qint64 value)
{
    if (value >= 100000000)
        return QString::number(double(value) / 100000000.0, 'f', 1) + QStringLiteral("亿");
    if (value >= 10000)
        return QString::number(double(value) / 10000.0, 'f', 1) + QStringLiteral("万");
    return QLocale().toString(value);
}

QString typeLabel(const QString &type)
{
    if (type.isEmpty())
        return QString();
    if (type == QLatin1String("release"))
        return QCoreApplication::translate("OverviewPage", "Release");
    if (type == QLatin1String("snapshot"))
        return QCoreApplication::translate("OverviewPage", "Snapshot");
    if (type == QLatin1String("old_beta"))
        return QCoreApplication::translate("OverviewPage", "Old Beta");
    if (type == QLatin1String("old_alpha"))
        return QCoreApplication::translate("OverviewPage", "Old Alpha");
    return type;
}

QString loaderName(const QString &type)
{
    if (type.isEmpty())
        return QString();
    QString result = type;
    result[0] = result.at(0).toUpper();
    return result;
}

QString platformName()
{
#if defined(Q_OS_WIN)
    return QStringLiteral("windows");
#elif defined(Q_OS_MACOS)
    return QStringLiteral("osx");
#else
    return QStringLiteral("linux");
#endif
}

QColor colorForRole(const QString &role)
{
    return roleColor(role);
}

QString roleColorName(const QString &role)
{
    return roleColor(role).name(QColor::HexRgb);
}

QString alphaColor(const QColor &color, double alpha)
{
    QColor result = color;
    result.setAlphaF(alpha);
    return result.name(QColor::HexArgb);
}

QPixmap tintedPixmap(const QString &name, const QColor &color, int size)
{
    if (name.isEmpty())
        return QPixmap();
    const QString symbolicName = name.endsWith(QLatin1String("-symbolic"))
                                     ? name
                                     : name + QStringLiteral("-symbolic");
    QIcon icon = QIcon::fromTheme(symbolicName);
    if (icon.isNull())
        icon = QIcon::fromTheme(name);
    if (icon.isNull())
        icon = QIcon::fromTheme(QStringLiteral("application-x-executable"));

    QPixmap pixmap = icon.pixmap(QSize(size, size));
    if (pixmap.isNull())
        return pixmap;
    QImage image = pixmap.toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QPainter painter(&image);
    painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
    painter.fillRect(image.rect(), color);
    painter.end();
    return QPixmap::fromImage(image);
}

QIcon tintedIcon(const QString &name, const QColor &color, int size)
{
    const QPixmap pixmap = tintedPixmap(name, color, size);
    return pixmap.isNull() ? QIcon() : QIcon(pixmap);
}

QString buildStyleSheet(const Theme *theme)
{
    if (!theme)
        return QString();
    const QString background = theme->background().name();
    const QString surface = theme->surface().name();
    const QString surfaceAlt = theme->surfaceAlt().name();
    const QString sidebar = theme->sidebar().name();
    const QString text = theme->text().name();
    const QString textMuted = theme->textMuted().name();
    const QString textFaint = theme->textFaint().name();
    const QString border = theme->border().name();
    const QString hover = theme->hover().name();
    const QString selection = theme->selection().name(QColor::HexArgb);
    const QString accent = theme->accent().name();
    const QString accentHover = theme->accent().darker(118).name();
    const QString onAccent = theme->onAccent().name();
    const QString criticalTint = UiUtil::alphaColor(theme->critical(), 0.16);
    const QString criticalTintStrong = UiUtil::alphaColor(theme->critical(), 0.26);
    const QString scrollHandle =
        QColor((theme->background().red() * 65 + theme->text().red() * 35) / 100,
               (theme->background().green() * 65 + theme->text().green() * 35) / 100,
               (theme->background().blue() * 65 + theme->text().blue() * 35) / 100)
            .name();
    const QString scrollHandleHover =
        QColor((theme->background().red() * 50 + theme->text().red() * 50) / 100,
               (theme->background().green() * 50 + theme->text().green() * 50) / 100,
               (theme->background().blue() * 50 + theme->text().blue() * 50) / 100)
            .name();
    const QString sidebarBorder =
        theme->text().isValid()
            ? QColor((theme->sidebar().red() * 82 + theme->text().red() * 18) / 100,
                     (theme->sidebar().green() * 82 + theme->text().green() * 18) / 100,
                     (theme->sidebar().blue() * 82 + theme->text().blue() * 18) / 100)
                  .name()
            : border;
    const QString positive = theme->positive().name();
    const QString warning = theme->warning().name();
    const QString critical = theme->critical().name();

    QString qss;
    qss += QStringLiteral(
               "QWidget { color: %1; }\n"
               "QMainWindow, QWidget#mainRoot, QWidget#pageRoot { background: %2; }\n"
               "QScrollArea { background: transparent; border: none; }\n"
               "QScrollArea > QWidget > QWidget { background: transparent; }\n"
               "QStackedWidget { background: transparent; }\n"
               "QWidget#pageContent { background: transparent; }\n"
               "QLabel { background: transparent; color: %1; }\n"
               "QLabel[tone=\"muted\"] { color: %3; }\n"
               "QLabel[tone=\"faint\"] { color: %4; }\n"
               "QLabel[tone=\"accent\"] { color: %8; }\n"
               "QLabel[tone=\"positive\"] { color: %9; }\n"
               "QLabel[tone=\"warning\"] { color: %10; }\n"
               "QLabel[tone=\"critical\"] { color: %11; }\n"
               "QFrame#sidebar { background: %5; border: none; border-right: 1px solid %17; }\n"
               "QFrame#appCard { background: %7; border: 1px solid %6; border-radius: 8px; }\n"
               "QFrame#listRow { background: transparent; border: none; border-radius: 6px; }\n"
               "QFrame#listRow[alt=\"true\"] { background: %12; }\n"
               "QFrame#updateRow { background: %13; border: none; border-radius: 4px; }\n"
               "QFrame#taskCard { background: %7; border: 1px solid %6; border-radius: 8px; }\n"
               "QFrame#codeBox { background: %2; border: 1px solid %6; border-radius: 6px; }\n"
               "QFrame#previewBox { background: %2; border: 1px solid %6; border-radius: 6px; }\n"
               "QLineEdit, QAbstractSpinBox, QComboBox, QPlainTextEdit, QTextEdit, QTextBrowser {"
               " background: %2; color: %1; border: 1px solid %6; border-radius: 6px;"
               " padding: 6px 10px; selection-background-color: %8; selection-color: %14; }\n"
               "QLineEdit:focus, QAbstractSpinBox:focus, QComboBox:focus, QPlainTextEdit:focus,"
               " QTextEdit:focus, QTextBrowser:focus { border: 1px solid %8; }\n"
               "QLineEdit:disabled, QAbstractSpinBox:disabled, QComboBox:disabled { color: %4; }\n"
               "QComboBox::drop-down { border: none; width: 20px; }\n"
               "QComboBox QAbstractItemView { background: %7; color: %1; border: 1px solid %6;"
               " selection-background-color: %8; selection-color: %14; outline: none; }\n"
               "QComboBox QAbstractItemView::item { padding: 4px 8px; min-height: 20px; }\n"
               "QPushButton#appButton { background: %12; color: %1; border: 1px solid %6;"
               " border-radius: 6px; padding: 5px 14px; min-height: 22px; min-width: 56px; }\n"
               "QPushButton#appButton:hover { background: %15; }\n"
               "QPushButton#appButton:pressed { background: %2; }\n"
               "QPushButton#appButton[variant=\"primary\"] { background: %8; color: %14;"
               " border: 1px solid %8; font-weight: 600; }\n"
               "QPushButton#appButton[variant=\"primary\"]:hover { background: %16; border-color: %16; }\n"
               "QPushButton#appButton[variant=\"destructive\"] { background: transparent;"
               " color: %11; border: 1px solid transparent; }\n"
               "QPushButton#appButton[variant=\"destructive\"]:hover { background: %20;"
               " border: 1px solid %11; }\n"
               "QPushButton#appButton[variant=\"destructive\"]:pressed { background: %21; }\n"
               "QPushButton#appButton[variant=\"quiet\"] { background: transparent;"
               " border: 1px solid transparent; }\n"
               "QPushButton#appButton[variant=\"quiet\"]:hover { background: %15; }\n"
               "QPushButton#appButton:disabled { color: %4; background: %12; border-color: %6; }\n"
               "QPushButton#appButton[variant=\"quiet\"]:disabled { background: transparent;"
               " border-color: transparent; }\n"
               "QPushButton#appButton[variant=\"primary\"]:disabled { color: %4; background: %12;"
               " border-color: %6; }\n"
               "QPushButton#appButton:focus { border-color: %8; }\n"
               "QPushButton#navButton { background: transparent; color: %1; border: none;"
               " border-left: 3px solid transparent; text-align: left; padding: 7px 10px;"
               " border-radius: 6px; min-height: 20px; }\n"
               "QPushButton#navButton:hover, QPushButton#navButton:focus { background: %15; }\n"
               "QPushButton#navButton[selected=\"true\"],"
               " QPushButton#navButton[selected=\"true\"]:focus { background: %13;"
               " font-weight: 600; border-left: 3px solid %8; }\n"
               "QCheckBox { color: %1; spacing: 6px; background: transparent; }\n"
               "QCheckBox::indicator { width: 16px; height: 16px; border: 1px solid %6;"
               " border-radius: 2px; background: transparent; }\n"
               "QCheckBox::indicator:checked { background: %8; border-color: %8; }\n"
               "QProgressBar { border: 1px solid %6; border-radius: 3px; background: %12;"
               " text-align: center; color: %1; }\n"
               "QProgressBar::chunk { background: %8; border-radius: 2px; }\n"
               "QListWidget { background: transparent; border: none; outline: none; }\n"
               "QListWidget::item { border-radius: 6px; padding: 0px; }\n"
               "QListWidget::item:hover { background: %15; }\n"
               "QListWidget::item:selected { background: %13; }\n"
               "QDialog { background: %7; }\n"
               "QScrollBar:vertical { background: transparent; width: 10px; margin: 0; }\n"
               "QScrollBar::handle:vertical { background: %18; min-height: 32px;"
               " border-radius: 4px; margin: 2px; }\n"
               "QScrollBar::handle:vertical:hover { background: %19; }\n"
               "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {"
               " height: 0; background: transparent; border: none; }\n"
               "QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical {"
               " background: transparent; }\n"
               "QScrollBar:horizontal { background: transparent; height: 10px; margin: 0; }\n"
               "QScrollBar::handle:horizontal { background: %18; min-width: 32px;"
               " border-radius: 4px; margin: 2px; }\n"
               "QScrollBar::handle:horizontal:hover { background: %19; }\n"
               "QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal {"
               " width: 0; background: transparent; border: none; }\n"
               "QScrollBar::add-page:horizontal, QScrollBar::sub-page:horizontal {"
               " background: transparent; }\n"
               "QAbstractScrollArea::corner { background: transparent; }\n"
               "QFrame#tabBar { background: %12; border: 1px solid %6; border-radius: 8px; }\n"
               "QPushButton#tabButton { background: transparent; color: %3; border: none;"
               " border-radius: 6px; padding: 5px 14px; min-height: 20px; }\n"
               "QPushButton#tabButton:hover { color: %1; background: %15; }\n"
               "QPushButton#tabButton:checked { background: %7; color: %1; font-weight: 600;"
               " border: 1px solid %6; }\n"
               "QPushButton#tabButton:focus { color: %1; }\n"
               "QLabel#sidebarSection { color: %4; padding: 10px 8px 2px 8px; }\n"
               "QFrame#sidebarCard { background: %7; border: 1px solid %6; border-radius: 8px; }\n"
               "QPushButton#sidebarItem { background: transparent; border: none; border-radius: 6px;"
               " text-align: left; padding: 0; }\n"
               "QPushButton#sidebarItem:hover { background: %15; }\n"
               "QToolTip { background: %7; color: %1; border: 1px solid %6; }\n")
               .arg(text, background, textMuted, textFaint, sidebar, border, surface, accent,
                    positive, warning, critical, surfaceAlt, selection, onAccent, hover,
                    accentHover, sidebarBorder, scrollHandle, scrollHandleHover,
                    criticalTint, criticalTintStrong);
    return qss;
}

void openUrl(const QString &url)
{
    if (!url.isEmpty())
        QDesktopServices::openUrl(QUrl(url));
}

void clearLayout(QLayout *layout)
{
    if (!layout)
        return;
    while (QLayoutItem *item = layout->takeAt(0)) {
        if (QWidget *widget = item->widget()) {
            widget->setParent(nullptr);
            widget->deleteLater();
        }
        if (QLayout *child = item->layout()) {
            clearLayout(child);
            delete child;
        }
        delete item;
    }
}

QWidget *setupScrollPage(QScrollArea *area, QVBoxLayout **outLayout)
{
    area->setWidgetResizable(true);
    area->setFrameShape(QFrame::NoFrame);
    area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    area->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    auto *root = new QWidget;
    root->setObjectName(QStringLiteral("pageRoot"));
    auto *rootLayout = new QHBoxLayout(root);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);
    auto *content = new QWidget(root);
    content->setObjectName(QStringLiteral("pageContent"));
    content->setMaximumWidth(1160);
    content->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(32, 28, 32, 32);
    layout->setSpacing(20);
    // Give the content a much larger stretch than the side spacers so it fills
    // the viewport up to its maximum width and is then centered.
    rootLayout->addStretch(1);
    rootLayout->addWidget(content, 100);
    rootLayout->addStretch(1);
    if (outLayout)
        *outLayout = layout;
    area->setWidget(root);
    return content;
}

} // namespace UiUtil

// ---- IconLabel ----

IconLabel::IconLabel(const QString &name, int size, const QString &role, QWidget *parent)
    : QLabel(parent)
    , m_name(name)
    , m_size(size)
    , m_role(role)
{
    setAlignment(Qt::AlignCenter);
    setFixedSize(size, size);
    updatePixmap();
    if (Theme::instance())
        QObject::connect(Theme::instance(), &Theme::themeChanged, this, [this] { updatePixmap(); });
}

void IconLabel::setIconName(const QString &name)
{
    if (m_name == name)
        return;
    m_name = name;
    updatePixmap();
}

void IconLabel::setSize(int size)
{
    m_size = size;
    setFixedSize(size, size);
    updatePixmap();
}

void IconLabel::setRole(const QString &role)
{
    m_explicit = QColor();
    m_role = role;
    updatePixmap();
}

void IconLabel::setExplicitColor(const QColor &color)
{
    m_explicit = color;
    updatePixmap();
}

QSize IconLabel::sizeHint() const
{
    return QSize(m_size, m_size);
}

void IconLabel::updatePixmap()
{
    const QColor color = m_explicit.isValid() ? m_explicit : UiUtil::colorForRole(m_role);
    setPixmap(UiUtil::tintedPixmap(m_name, color, m_size));
}

// ---- ElidedLabel ----

ElidedLabel::ElidedLabel(const QString &text, Qt::TextElideMode mode, QWidget *parent)
    : QLabel(parent)
    , m_fullText(text)
    , m_mode(mode)
    , m_tone(QStringLiteral("text"))
{
    setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    if (Theme::instance())
        QObject::connect(Theme::instance(), &Theme::themeChanged, this, [this] { update(); });
}

void ElidedLabel::setFullText(const QString &text)
{
    if (m_fullText == text)
        return;
    m_fullText = text;
    QLabel::setText(text);
    setToolTip(text);
    updateGeometry();
    update();
}

void ElidedLabel::setTone(const QString &role)
{
    m_tone = role;
    update();
}

QSize ElidedLabel::sizeHint() const
{
    return QSize(40, fontMetrics().height());
}

QSize ElidedLabel::minimumSizeHint() const
{
    return QSize(20, fontMetrics().height());
}

void ElidedLabel::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setPen(UiUtil::colorForRole(m_tone));
    painter.setFont(font());
    const QString shown = fontMetrics().elidedText(m_fullText, m_mode, width());
    painter.drawText(rect(), int(alignment() | Qt::AlignVCenter), shown);
}

void ElidedLabel::resizeEvent(QResizeEvent *event)
{
    QLabel::resizeEvent(event);
    update();
}

// ---- AppCard ----

AppCard::AppCard(QWidget *parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("appCard"));
    m_layout = new QVBoxLayout(this);
    m_layout->setContentsMargins(18, 18, 18, 18);
    m_layout->setSpacing(12);
}

// ---- SectionCard ----

SectionCard::SectionCard(const QString &title, const QString &subtitle, QWidget *parent)
    : AppCard(parent)
{
    body()->setSpacing(12);
    m_header = new QWidget(this);
    auto *layout = new QHBoxLayout(m_header);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);
    auto *textColumn = new QVBoxLayout;
    textColumn->setSpacing(2);
    m_title = makeHeadingLabel(QString(), m_header, 3.0);
    m_subtitle = makeLabel(QString(), QStringLiteral("muted"), QString(), -1.0, true, m_header);
    textColumn->addWidget(m_title);
    textColumn->addWidget(m_subtitle);
    layout->addLayout(textColumn, 1);
    m_actions = new QHBoxLayout;
    m_actions->setSpacing(8);
    layout->addLayout(m_actions, 0);
    body()->addWidget(m_header);
    setHeader(title, subtitle);
}

void SectionCard::setHeader(const QString &title, const QString &subtitle)
{
    m_title->setText(title);
    m_title->setVisible(!title.isEmpty());
    m_subtitle->setText(subtitle);
    m_subtitle->setVisible(!subtitle.isEmpty());
    m_header->setVisible(!title.isEmpty() || !subtitle.isEmpty() || m_actions->count() > 0);
}

void SectionCard::addHeaderWidget(QWidget *widget, Qt::Alignment alignment)
{
    m_actions->addWidget(widget, 0, alignment);
    m_header->setVisible(true);
}

// ---- TabBar ----

TabBar::TabBar(QWidget *parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("tabBar"));
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(3, 3, 3, 3);
    layout->setSpacing(2);
    m_group = new QButtonGroup(this);
    m_group->setExclusive(true);
    QObject::connect(m_group, &QButtonGroup::idClicked, this, [this](int index) {
        if (m_current == index)
            return;
        setCurrentIndex(index);
        emit currentChanged(index);
    });
    setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
}

int TabBar::addTab(const QString &text)
{
    auto *button = new QPushButton(text, this);
    button->setObjectName(QStringLiteral("tabButton"));
    button->setCheckable(true);
    button->setCursor(Qt::PointingHandCursor);
    button->setFocusPolicy(Qt::StrongFocus);
    const int index = m_buttons.size();
    m_buttons.append(button);
    m_group->addButton(button, index);
    static_cast<QHBoxLayout *>(layout())->addWidget(button);
    if (m_current < 0)
        setCurrentIndex(0);
    return index;
}

void TabBar::setTabText(int index, const QString &text)
{
    if (QPushButton *button = m_buttons.value(index))
        button->setText(text);
}

void TabBar::setCurrentIndex(int index)
{
    if (index < 0 || index >= m_buttons.size())
        return;
    m_current = index;
    for (int i = 0; i < m_buttons.size(); ++i)
        m_buttons.at(i)->setChecked(i == index);
}

// ---- AppButton ----

AppButton::AppButton(const QString &label, const QString &iconName, const QString &variant,
                     QWidget *parent)
    : QPushButton(label, parent)
    , m_iconName(iconName)
    , m_variant(variant)
{
    setObjectName(QStringLiteral("appButton"));
    setProperty("variant", m_variant);
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::StrongFocus);
    setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed);
    updateIcon();
    if (Theme::instance())
        QObject::connect(Theme::instance(), &Theme::themeChanged, this, [this] { updateIcon(); });
}

void AppButton::setIconName(const QString &name)
{
    m_iconName = name;
    updateIcon();
}

void AppButton::setVariant(const QString &variant)
{
    m_variant = variant;
    setProperty("variant", m_variant);
    repolish(this);
    updateIcon();
}

void AppButton::changeEvent(QEvent *event)
{
    QPushButton::changeEvent(event);
    if (event->type() == QEvent::EnabledChange)
        updateIcon();
}

void AppButton::updateIcon()
{
    if (m_iconName.isEmpty()) {
        setIcon(QIcon());
        return;
    }
    QString role;
    if (!isEnabled())
        role = QStringLiteral("faint");
    else if (m_variant == QLatin1String("primary"))
        role = QStringLiteral("onAccent");
    else if (m_variant == QLatin1String("destructive"))
        role = QStringLiteral("critical");
    else
        role = QStringLiteral("text");
    setIcon(UiUtil::tintedIcon(m_iconName, UiUtil::colorForRole(role), 16));
    setIconSize(QSize(16, 16));
}

// ---- NavButton ----

NavButton::NavButton(const QString &label, const QString &iconName, QWidget *parent)
    : QPushButton(label, parent)
    , m_iconName(iconName)
{
    setObjectName(QStringLiteral("navButton"));
    setProperty("selected", false);
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::StrongFocus);
    setIconSize(QSize(18, 18));
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setMinimumHeight(36);
    updateIcon();
    if (Theme::instance())
        QObject::connect(Theme::instance(), &Theme::themeChanged, this, [this] { updateIcon(); });
}

void NavButton::setSelected(bool selected)
{
    if (m_selected == selected)
        return;
    m_selected = selected;
    setProperty("selected", selected);
    repolish(this);
    updateIcon();
}

void NavButton::setIconName(const QString &name)
{
    m_iconName = name;
    updateIcon();
}

void NavButton::updateIcon()
{
    const QColor color = UiUtil::colorForRole(m_selected ? QStringLiteral("accent")
                                                         : QStringLiteral("muted"));
    setIcon(UiUtil::tintedIcon(m_iconName, color, 18));
}

// ---- StatusPill ----

StatusPill::StatusPill(const QString &text, const QString &tone, const QString &iconName,
                       QWidget *parent)
    : QFrame(parent)
    , m_tone(tone)
    , m_iconName(iconName)
{
    setObjectName(QStringLiteral("statusPill"));
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(7, 2, 7, 2);
    layout->setSpacing(4);
    m_icon = new IconLabel(iconName, 12, QStringLiteral("muted"), this);
    m_icon->setVisible(!iconName.isEmpty());
    m_label = new QLabel(text, this);
    layout->addWidget(m_icon);
    layout->addWidget(m_label);
    setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    applyTheme();
    if (Theme::instance())
        QObject::connect(Theme::instance(), &Theme::themeChanged, this, [this] { applyTheme(); });
}

void StatusPill::setPill(const QString &text, const QString &tone, const QString &iconName)
{
    m_tone = tone;
    m_iconName = iconName;
    m_label->setText(text);
    m_icon->setIconName(iconName);
    m_icon->setVisible(!iconName.isEmpty());
    applyTheme();
}

void StatusPill::applyTheme()
{
    const Theme *theme = Theme::instance();
    if (!theme)
        return;
    QColor accent;
    if (m_tone == QLatin1String("positive"))
        accent = theme->positive();
    else if (m_tone == QLatin1String("warning"))
        accent = theme->warning();
    else if (m_tone == QLatin1String("critical"))
        accent = theme->critical();
    else
        accent = theme->textMuted();

    if (m_tone == QLatin1String("neutral")) {
        setStyleSheet(QStringLiteral("QFrame#statusPill { background: %1; border: 1px solid %2;"
                                     " border-radius: 9px; }")
                          .arg(theme->surfaceAlt().name(), theme->border().name()));
    } else {
        setStyleSheet(QStringLiteral("QFrame#statusPill { background: %1; border: 1px solid %2;"
                                     " border-radius: 9px; }")
                          .arg(UiUtil::alphaColor(accent, theme->isDark() ? 0.16 : 0.09),
                               UiUtil::alphaColor(accent, 0.35)));
    }
    const QColor labelColor = m_tone == QLatin1String("neutral") ? theme->textMuted() : accent;
    m_label->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(labelColor.name()));
    QFont font = m_label->font();
    font.setPointSizeF(qMax(7.5, QApplication::font().pointSizeF() - 1.0));
    m_label->setFont(font);
    m_icon->setExplicitColor(labelColor);
    adjustSize();
}

// ---- MessageBanner ----

MessageBanner::MessageBanner(const QString &tone, QWidget *parent)
    : QFrame(parent)
    , m_tone(tone)
{
    setObjectName(QStringLiteral("messageBanner"));
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(12, 9, 12, 9);
    layout->setSpacing(8);
    m_icon = new IconLabel(QStringLiteral("dialog-error"), 18, QStringLiteral("critical"), this);
    m_icon->setAlignment(Qt::AlignTop | Qt::AlignHCenter);
    m_label = new QLabel(this);
    m_label->setWordWrap(true);
    m_label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_label->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    m_action = new AppButton(QString(), QString(), QStringLiteral("quiet"), this);
    m_action->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    layout->addWidget(m_icon, 0, Qt::AlignTop);
    layout->addWidget(m_label, 1);
    layout->addWidget(m_action, 0, Qt::AlignTop);
    QObject::connect(m_action, &QPushButton::clicked, this, &MessageBanner::actionClicked);
    m_action->hide();
    setVisible(false);
    applyTheme();
    if (Theme::instance())
        QObject::connect(Theme::instance(), &Theme::themeChanged, this, [this] { applyTheme(); });
}

void MessageBanner::setMessage(const QString &text, const QString &actionText, const QString &tone)
{
    if (!tone.isEmpty())
        m_tone = tone;
    m_label->setText(text);
    m_action->setText(actionText);
    m_action->setVisible(!actionText.isEmpty());
    setVisible(!text.isEmpty());
    applyTheme();
}

void MessageBanner::applyTheme()
{
    const Theme *theme = Theme::instance();
    if (!theme)
        return;
    QColor accent;
    QString iconName;
    if (m_tone == QLatin1String("positive")) {
        accent = theme->positive();
        iconName = QStringLiteral("dialog-ok-apply");
    } else if (m_tone == QLatin1String("warning")) {
        accent = theme->warning();
        iconName = QStringLiteral("dialog-warning");
    } else if (m_tone == QLatin1String("info")) {
        accent = theme->accent();
        iconName = QStringLiteral("dialog-information");
    } else {
        accent = theme->critical();
        iconName = QStringLiteral("dialog-error");
    }
    setStyleSheet(QStringLiteral("QFrame#messageBanner { background: %1; border: 1px solid %2;"
                                 " border-radius: 4px; }")
                      .arg(UiUtil::alphaColor(accent, theme->isDark() ? 0.16 : 0.09),
                           UiUtil::alphaColor(accent, 0.45)));
    m_icon->setIconName(iconName);
    m_icon->setExplicitColor(accent);
    m_label->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(theme->text().name()));
    QFont font = m_label->font();
    font.setPointSizeF(qMax(8.0, QApplication::font().pointSizeF()));
    m_label->setFont(font);
}

// ---- SettingRow ----

SettingRow::SettingRow(const QString &title, const QString &description, QWidget *parent)
    : QWidget(parent)
{
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(18);
    auto *textColumn = new QVBoxLayout;
    textColumn->setSpacing(2);
    m_title = makeLabel(title, QStringLiteral("text"), QString(), 0.0, true);
    m_description = makeLabel(description, QStringLiteral("muted"), QString(), -1.0, true);
    textColumn->addWidget(m_title);
    textColumn->addWidget(m_description);
    layout->addLayout(textColumn, 1);

    m_controlHost = new QWidget(this);
    m_controlLayout = new QHBoxLayout(m_controlHost);
    m_controlLayout->setContentsMargins(0, 0, 0, 0);
    m_controlLayout->setSpacing(8);
    layout->addWidget(m_controlHost, 0, Qt::AlignVCenter);
}

void SettingRow::setTitle(const QString &title)
{
    m_title->setText(title);
}

void SettingRow::setDescription(const QString &description)
{
    m_description->setText(description);
    m_description->setVisible(!description.isEmpty());
}

void SettingRow::addControl(QWidget *control)
{
    m_controlLayout->addWidget(control, 0, Qt::AlignVCenter);
}

void SettingRow::addControlLayout(QLayout *layout)
{
    m_controlLayout->addLayout(layout);
}

// ---- PageHeader ----

PageHeader::PageHeader(const QString &title, const QString &subtitle, QWidget *parent)
    : QWidget(parent)
{
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(18);
    auto *textColumn = new QVBoxLayout;
    textColumn->setSpacing(2);
    m_title = new QLabel(title, this);
    QFont titleFont = m_title->font();
    titleFont.setPointSizeF(qMax(10.0, QApplication::font().pointSizeF() + 8.0));
    titleFont.setWeight(QFont::DemiBold);
    m_title->setFont(titleFont);
    m_subtitle = makeLabel(subtitle, QStringLiteral("muted"), QString(), 0.0, true);
    textColumn->addWidget(m_title);
    textColumn->addWidget(m_subtitle);
    layout->addLayout(textColumn, 1);
    m_actions = new QHBoxLayout;
    m_actions->setSpacing(8);
    layout->addLayout(m_actions, 0);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Minimum);
}

void PageHeader::setHeader(const QString &title, const QString &subtitle)
{
    m_title->setText(title);
    m_subtitle->setText(subtitle);
    m_subtitle->setVisible(!subtitle.isEmpty());
}

void PageHeader::addAction(QWidget *action)
{
    m_actions->addWidget(action, 0, Qt::AlignVCenter);
}

// ---- EmptyState ----

EmptyState::EmptyState(const QString &iconName, QWidget *parent)
    : QWidget(parent)
{
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(18, 26, 18, 26);
    outer->setAlignment(Qt::AlignHCenter);
    auto *column = new QVBoxLayout;
    column->setSpacing(12);
    m_icon = new IconLabel(iconName, 34, QStringLiteral("faint"), this);
    m_icon->setAlignment(Qt::AlignCenter);
    m_title = makeLabel(QString(), QStringLiteral("text"), QString(), 2.0, true);
    m_title->setAlignment(Qt::AlignHCenter);
    m_title->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    m_title->setFont([&] {
        QFont f = m_title->font();
        f.setWeight(QFont::DemiBold);
        return f;
    }());
    m_description = makeLabel(QString(), QStringLiteral("muted"), QString(), 0.0, true);
    m_description->setAlignment(Qt::AlignHCenter);
    m_description->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    m_buttons = new QHBoxLayout;
    m_buttons->setSpacing(8);
    m_action = new AppButton(QString(), QString(), QStringLiteral("primary"), this);
    m_secondary = new AppButton(QString(), QString(), QStringLiteral("secondary"), this);
    m_buttons->addWidget(m_action);
    m_buttons->addWidget(m_secondary);
    m_buttons->setAlignment(Qt::AlignHCenter);
    column->addWidget(m_icon, 0, Qt::AlignHCenter);
    column->addWidget(m_title);
    column->addWidget(m_description);
    column->addSpacing(8);
    column->addLayout(m_buttons);
    outer->addLayout(column);
    QObject::connect(m_action, &QPushButton::clicked, this, &EmptyState::actionClicked);
    QObject::connect(m_secondary, &QPushButton::clicked, this, &EmptyState::secondaryClicked);
}

void EmptyState::setContent(const QString &iconName, const QString &title, const QString &description,
                            const QString &actionText, const QString &secondaryText,
                            bool actionEnabled)
{
    m_icon->setIconName(iconName);
    m_title->setText(title);
    m_title->setVisible(!title.isEmpty());
    m_description->setText(description);
    m_description->setVisible(!description.isEmpty());
    m_action->setText(actionText);
    m_action->setVisible(!actionText.isEmpty());
    m_action->setEnabled(actionEnabled);
    m_secondary->setText(secondaryText);
    m_secondary->setVisible(!secondaryText.isEmpty());
    setVisible(!title.isEmpty() || !description.isEmpty() || !actionText.isEmpty());
}

void EmptyState::setActionEnabled(bool enabled)
{
    m_action->setEnabled(enabled);
}

// ---- ActivityBar ----

ActivityBar::ActivityBar(QWidget *parent)
    : QFrame(parent)
{
    setFixedHeight(58);
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(18, 8, 18, 8);
    layout->setSpacing(12);
    layout->addWidget(new IconLabel(QStringLiteral("view-download"), 20, QStringLiteral("accent"), this));
    auto *textColumn = new QVBoxLayout;
    textColumn->setSpacing(2);
    m_title = makeLabel(QString(), QStringLiteral("text"));
    m_detail = new ElidedLabel(QString(), Qt::ElideRight, this);
    m_detail->setTone(QStringLiteral("muted"));
    QFont small = m_detail->font();
    small.setPointSizeF(qMax(7.5, QApplication::font().pointSizeF() - 1.0));
    m_detail->setFont(small);
    textColumn->addWidget(m_title);
    textColumn->addWidget(m_detail);
    layout->addLayout(textColumn, 1);
    m_progress = new QProgressBar(this);
    m_progress->setFixedWidth(240);
    m_progress->setTextVisible(false);
    m_progress->setFixedHeight(10);
    layout->addWidget(m_progress);
    m_percent = makeLabel(QString(), QStringLiteral("muted"));
    m_percent->setFixedWidth(46);
    m_percent->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    layout->addWidget(m_percent);
    m_pause = new AppButton(QString(), QString(), QStringLiteral("secondary"), this);
    m_pause->setVisible(false);
    layout->addWidget(m_pause);
    QObject::connect(m_pause, &QPushButton::clicked, this, &ActivityBar::pauseClicked);
    applyTheme();
    if (Theme::instance())
        QObject::connect(Theme::instance(), &Theme::themeChanged, this, [this] { applyTheme(); });
}

void ActivityBar::setState(const QString &title, const QString &detail, double fraction,
                           bool paused, qint64 speed, qint64 eta, bool pausable)
{
    m_title->setText(title);
    const QString extra = speedEtaText(speed, eta);
    const QString shownDetail = extra.isEmpty() ? detail
        : (detail.isEmpty() ? extra : detail + QStringLiteral(" · ") + extra);
    m_detail->setFullText(shownDetail);
    m_detail->setVisible(!shownDetail.isEmpty());
    m_pause->setVisible(pausable);
    m_pause->setText(paused ? tr("Resume") : tr("Pause"));
    m_title->setText(paused && !title.isEmpty() ? tr("%1 (paused)").arg(title) : title);
    if (fraction < 0) {
        m_progress->setRange(0, 0);
        m_percent->setText(QString());
    } else {
        m_progress->setRange(0, 1000);
        m_progress->setValue(int(qBound(0.0, fraction, 1.0) * 1000));
        m_percent->setText(QString::number(qRound(fraction * 100)) + QStringLiteral("%"));
    }
}

void ActivityBar::applyTheme()
{
    const Theme *theme = Theme::instance();
    if (!theme)
        return;
    setStyleSheet(QStringLiteral("QFrame { background: %1; border: none; border-top: 1px solid %2; }")
                      .arg(theme->surface().name(), theme->border().name()));
}

// ---- DownloadProgress ----

DownloadProgress::DownloadProgress(QWidget *parent)
    : AppCard(parent)
{
    auto *header = new QHBoxLayout;
    header->setSpacing(8);
    m_icon = new IconLabel(QStringLiteral("view-download"), 18, QStringLiteral("accent"), this);
    m_title = new ElidedLabel(QString(), Qt::ElideRight, this);
    QFont titleFont = m_title->font();
    titleFont.setPointSizeF(qMax(8.0, QApplication::font().pointSizeF()));
    m_title->setFont(titleFont);
    m_percent = makeLabel(QString(), QStringLiteral("muted"));
    QFont small = m_percent->font();
    small.setPointSizeF(qMax(7.5, QApplication::font().pointSizeF() - 1.0));
    m_percent->setFont(small);
    m_pause = new AppButton(QString(), QString(), QStringLiteral("secondary"), this);
    m_pause->setVisible(false);
    m_cancel = new AppButton(QString(), QString(), QStringLiteral("quiet"), this);
    header->addWidget(m_icon);
    header->addWidget(m_title, 1);
    header->addWidget(m_percent);
    header->addWidget(m_pause);
    header->addWidget(m_cancel);
    body()->addLayout(header);
    m_progress = new QProgressBar(this);
    m_progress->setTextVisible(false);
    m_progress->setFixedHeight(10);
    body()->addWidget(m_progress);
    m_detail = makeLabel(QString(), QStringLiteral("muted"), QString(), -1.0, true);
    body()->addWidget(m_detail);
    QObject::connect(m_cancel, &QPushButton::clicked, this, &DownloadProgress::cancelClicked);
    QObject::connect(m_pause, &QPushButton::clicked, this, &DownloadProgress::pauseClicked);
    setVisible(false);
}

void DownloadProgress::setProgress(bool busy, const QString &title, const QString &detail,
                                   double fraction, const QString &cancelText, bool paused,
                                   qint64 speed, qint64 eta, bool pausable)
{
    setVisible(busy);
    if (!busy)
        return;
    m_title->setFullText(paused && !title.isEmpty() ? tr("%1 (paused)").arg(title) : title);
    const QString extra = speedEtaText(speed, eta);
    const QString shownDetail = extra.isEmpty()
        ? detail
        : (detail.isEmpty() ? extra : detail + QStringLiteral(" · ") + extra);
    m_detail->setText(shownDetail);
    m_detail->setVisible(!shownDetail.isEmpty());
    m_pause->setVisible(pausable);
    m_pause->setText(paused ? tr("Resume") : tr("Pause"));
    m_cancel->setText(cancelText);
    m_cancel->setVisible(!cancelText.isEmpty());
    if (fraction < 0) {
        m_progress->setRange(0, 0);
        m_percent->setText(QString());
        m_percent->setVisible(false);
    } else {
        m_progress->setRange(0, 1000);
        m_progress->setValue(int(qBound(0.0, fraction, 1.0) * 1000));
        m_percent->setText(QString::number(qRound(fraction * 100)) + QStringLiteral("%"));
        m_percent->setVisible(true);
    }
}

// ---- ProjectIcon ----

ProjectIcon::ProjectIcon(const QString &fallbackIcon, const QString &fallbackRole, int size,
                         QWidget *parent)
    : QWidget(parent)
    , m_size(size)
{
    setFixedSize(size, size);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    m_fallback = new IconLabel(fallbackIcon, qMax(16, size - 8), fallbackRole, this);
    m_fallback->setAlignment(Qt::AlignCenter);
    m_image = new QLabel(this);
    m_image->setAlignment(Qt::AlignCenter);
    m_image->setFixedSize(size, size);
    m_image->setVisible(false);
    layout->addWidget(m_fallback);
    layout->addWidget(m_image);
}

void ProjectIcon::setIconUrl(const QString &url)
{
    if (url == m_url)
        return;
    m_url = url;
    if (url.isEmpty()) {
        m_reply = nullptr;
        m_image->clear();
        m_image->setVisible(false);
        setFallbackVisible(true);
        return;
    }
    setFallbackVisible(false);
    loadUrl(url);
}

void ProjectIcon::setSize(int size)
{
    m_size = size;
    setFixedSize(size, size);
    m_image->setFixedSize(size, size);
    m_fallback->setSize(qMax(16, size - 8));
}

void ProjectIcon::setFallbackVisible(bool visible)
{
    m_fallback->setVisible(visible);
}

void ProjectIcon::loadUrl(const QString &url)
{
    m_reply = nullptr;
    QNetworkRequest request{QUrl(url)};
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    QNetworkReply *reply = sharedNetwork()->get(request);
    m_reply = reply;
    QObject::connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    QObject::connect(reply, &QNetworkReply::finished, this, [this, reply, url] {
        if (m_reply != reply)
            return;
        m_reply = nullptr;
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray data = reply->error() == QNetworkReply::NoError
                && status >= 200 && status < 300
            ? reply->readAll()
            : QByteArray();
        QPixmap pixmap;
        if (!data.isEmpty())
            pixmap.loadFromData(data);
        if (pixmap.isNull()) {
            // Community mirrors can serve an icon when the official CDN is
            // unreachable.
            const QStringList mirrors = Mirrors::mirrorUrls(url);
            if (!mirrors.isEmpty()) {
                loadUrl(mirrors.first());
                return;
            }
            m_image->setVisible(false);
            setFallbackVisible(true);
            return;
        }
        const QSize target(m_size, m_size);
        const QPixmap scaled = pixmap.scaled(target, Qt::KeepAspectRatioByExpanding,
                                             Qt::SmoothTransformation);
        const QRect crop((scaled.width() - m_size) / 2, (scaled.height() - m_size) / 2,
                         m_size, m_size);
        m_image->setPixmap(scaled.copy(crop));
        m_image->setVisible(true);
        setFallbackVisible(false);
    });
}

// ---- RemoteImage ----

RemoteImage::RemoteImage(int width, int height, QWidget *parent)
    : QLabel(parent)
    , m_size(width, height)
{
    setFixedSize(width, height);
    setAlignment(Qt::AlignCenter);
    setStyleSheet(QStringLiteral("QLabel { background: transparent; border: 1px solid transparent; }"));
}

void RemoteImage::setImageUrl(const QString &url)
{
    if (url == m_url)
        return;
    m_url = url;
    m_reply = nullptr;
    clear();
    if (url.isEmpty())
        return;
    loadUrl(url);
}

void RemoteImage::loadUrl(const QString &url)
{
    m_reply = nullptr;
    QNetworkRequest request{QUrl(url)};
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    QNetworkReply *reply = sharedNetwork()->get(request);
    m_reply = reply;
    QObject::connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    QObject::connect(reply, &QNetworkReply::finished, this, [this, reply, url] {
        if (m_reply != reply)
            return;
        m_reply = nullptr;
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        QPixmap pixmap;
        if (reply->error() == QNetworkReply::NoError && status >= 200 && status < 300)
            pixmap.loadFromData(reply->readAll());
        if (pixmap.isNull()) {
            const QStringList mirrors = Mirrors::mirrorUrls(url);
            if (!mirrors.isEmpty()) {
                loadUrl(mirrors.first());
                return;
            }
            return;
        }
        const QPixmap scaled = pixmap.scaled(m_size, Qt::KeepAspectRatio,
                                             Qt::SmoothTransformation);
        setPixmap(scaled);
    });
}

// ---- ListRow ----

ListRow::ListRow(bool alternate, QWidget *parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("listRow"));
    setProperty("alt", alternate);
    m_row = new QHBoxLayout(this);
    m_row->setContentsMargins(12, 12, 12, 12);
    m_row->setSpacing(8);
}

// ---- FlowLayout ----

FlowLayout::FlowLayout(QWidget *parent, int hSpacing, int vSpacing)
    : QLayout(parent)
    , m_hSpace(hSpacing)
    , m_vSpace(vSpacing)
{
    setContentsMargins(0, 0, 0, 0);
}

FlowLayout::~FlowLayout()
{
    while (QLayoutItem *item = takeAt(0))
        delete item;
}

void FlowLayout::addItem(QLayoutItem *item)
{
    m_items.append(item);
}

int FlowLayout::horizontalSpacing() const
{
    return m_hSpace >= 0 ? m_hSpace : 4;
}

int FlowLayout::verticalSpacing() const
{
    return m_vSpace >= 0 ? m_vSpace : 4;
}

Qt::Orientations FlowLayout::expandingDirections() const
{
    return {};
}

bool FlowLayout::hasHeightForWidth() const
{
    return true;
}

int FlowLayout::heightForWidth(int width) const
{
    return doLayout(QRect(0, 0, width, 0), true);
}

int FlowLayout::count() const
{
    return m_items.size();
}

QLayoutItem *FlowLayout::itemAt(int index) const
{
    return m_items.value(index);
}

QSize FlowLayout::minimumSize() const
{
    QSize size;
    for (const QLayoutItem *item : m_items)
        size = size.expandedTo(item->minimumSize());
    const QMargins margins = contentsMargins();
    size += QSize(margins.left() + margins.right(), margins.top() + margins.bottom());
    return size;
}

void FlowLayout::setGeometry(const QRect &rect)
{
    QLayout::setGeometry(rect);
    doLayout(rect, false);
}

QSize FlowLayout::sizeHint() const
{
    return minimumSize();
}

QLayoutItem *FlowLayout::takeAt(int index)
{
    if (index >= 0 && index < m_items.size())
        return m_items.takeAt(index);
    return nullptr;
}

int FlowLayout::doLayout(const QRect &rect, bool testOnly) const
{
    const QMargins margins = contentsMargins();
    const QRect effectiveRect = rect.adjusted(margins.left(), margins.top(),
                                             -margins.right(), -margins.bottom());
    int x = effectiveRect.x();
    int y = effectiveRect.y();
    int lineHeight = 0;
    for (QLayoutItem *item : m_items) {
        const QSize itemSize = item->sizeHint();
        int nextX = x + itemSize.width() + horizontalSpacing();
        if (nextX - horizontalSpacing() > effectiveRect.right() && lineHeight > 0) {
            x = effectiveRect.x();
            y = y + lineHeight + verticalSpacing();
            nextX = x + itemSize.width() + horizontalSpacing();
            lineHeight = 0;
        }
        if (!testOnly)
            item->setGeometry(QRect(QPoint(x, y), itemSize));
        x = nextX;
        lineHeight = qMax(lineHeight, itemSize.height());
    }
    return y + lineHeight - rect.y() + margins.bottom();
}

// ---- helpers ----

QLabel *makeLabel(const QString &text, const QString &tone, const QString &weight,
                  double sizeDelta, bool wrap, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    label->setProperty("tone", tone);
    if (wrap)
        label->setWordWrap(true);
    QFont font = label->font();
    if (sizeDelta != 0.0)
        font.setPointSizeF(qMax(7.5, QApplication::font().pointSizeF() + sizeDelta));
    if (weight == QLatin1String("demi"))
        font.setWeight(QFont::DemiBold);
    else if (weight == QLatin1String("bold"))
        font.setWeight(QFont::Bold);
    if (sizeDelta != 0.0 || !weight.isEmpty())
        label->setFont(font);
    return label;
}

QLabel *makeHeadingLabel(const QString &text, QWidget *parent, double extra)
{
    QLabel *label = makeLabel(text, QStringLiteral("text"), QStringLiteral("demi"), extra, false, parent);
    return label;
}

QLabel *makeMonoLabel(const QString &text, const QString &tone, double sizeDelta, QWidget *parent)
{
    QLabel *label = makeLabel(text, tone, QString(), sizeDelta, false, parent);
    QFont font = label->font();
    font.setFamily(QStringLiteral("monospace"));
    label->setFont(font);
    return label;
}

QFrame *makeDivider(QWidget *parent)
{
    auto *line = new QFrame(parent);
    line->setFrameShape(QFrame::HLine);
    line->setFrameShadow(QFrame::Plain);
    line->setFixedHeight(1);
    if (Theme::instance())
        line->setStyleSheet(QStringLiteral("background: %1; border: none;")
                                .arg(Theme::instance()->border().name()));
    return line;
}

void repolish(QWidget *widget)
{
    if (!widget || !widget->style())
        return;
    widget->style()->unpolish(widget);
    widget->style()->polish(widget);
    widget->update();
}

// ---- AppDialog ----

AppDialog::AppDialog(const QString &title, QWidget *parent)
    : QDialog(parent)
{
    setModal(true);
    setWindowTitle(title);
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(22, 20, 22, 20);
    outer->setSpacing(14);
    m_title = makeHeadingLabel(title, this, 4.0);
    outer->addWidget(m_title);
    m_body = new QVBoxLayout;
    m_body->setSpacing(12);
    outer->addLayout(m_body, 1);
    m_footer = new QHBoxLayout;
    m_footer->setSpacing(8);
    outer->addLayout(m_footer);
}

void AppDialog::setTitle(const QString &title)
{
    m_title->setText(title);
    setWindowTitle(title);
}

void AppDialog::addBodyWidget(QWidget *widget, int stretch)
{
    m_body->addWidget(widget, stretch);
}

void AppDialog::showEvent(QShowEvent *event)
{
    QDialog::showEvent(event);
    adjustSize();
}
