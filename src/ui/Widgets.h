#pragma once

#include <QColor>
#include <QDialog>
#include <QFrame>
#include <QIcon>
#include <QLabel>
#include <QLayout>
#include <QPixmap>
#include <QPointer>
#include <QPushButton>
#include <QButtonGroup>
#include <QVariantMap>

class QComboBox;
class QScrollArea;
class QVBoxLayout;
class QNetworkReply;
class QProgressBar;
class QVBoxLayout;
class Theme;

namespace UiUtil {

QString compactCount(qint64 value);
QString typeLabel(const QString &type);
QString loaderName(const QString &type);
QString platformName();
QColor colorForRole(const QString &role);
QString roleColorName(const QString &role);
QString alphaColor(const QColor &color, double alpha);
QPixmap tintedPixmap(const QString &name, const QColor &color, int size);
QIcon tintedIcon(const QString &name, const QColor &color, int size);
QString buildStyleSheet(const Theme *theme);
void openUrl(const QString &url);
void clearLayout(QLayout *layout);
QWidget *setupScrollPage(QScrollArea *area, QVBoxLayout **outLayout);

} // namespace UiUtil

// A tiny icon-only widget with a themed, symbolic-first icon.
class IconLabel : public QLabel
{
public:
    explicit IconLabel(const QString &name, int size = 18, const QString &role = QStringLiteral("text"),
                       QWidget *parent = nullptr);
    void setIconName(const QString &name);
    void setSize(int size);
    void setRole(const QString &role);
    void setExplicitColor(const QColor &color);
    QSize sizeHint() const override;

private:
    void updatePixmap();

    QString m_name;
    int m_size = 18;
    QString m_role;
    QColor m_explicit;
};

// A label that elides its text at the end or in the middle.
class ElidedLabel : public QLabel
{
public:
    explicit ElidedLabel(const QString &text = QString(), Qt::TextElideMode mode = Qt::ElideRight,
                         QWidget *parent = nullptr);
    void setFullText(const QString &text);
    QString fullText() const { return m_fullText; }
    void setTone(const QString &role);
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    QString m_fullText;
    Qt::TextElideMode m_mode;
    QString m_tone;
};

class AppCard : public QFrame
{
public:
    explicit AppCard(QWidget *parent = nullptr);
    QVBoxLayout *body() const { return m_layout; }

private:
    QVBoxLayout *m_layout = nullptr;
};

// A card with an optional title/subtitle header and trailing actions.
class SectionCard : public AppCard
{
public:
    explicit SectionCard(const QString &title = QString(), const QString &subtitle = QString(),
                         QWidget *parent = nullptr);
    void setHeader(const QString &title, const QString &subtitle = QString());
    void addHeaderWidget(QWidget *widget, Qt::Alignment alignment = Qt::AlignVCenter);
    QHBoxLayout *headerActions() const { return m_actions; }

private:
    QWidget *m_header = nullptr;
    QLabel *m_title = nullptr;
    QLabel *m_subtitle = nullptr;
    QHBoxLayout *m_actions = nullptr;
};

// A compact segmented tab bar.
class TabBar : public QFrame
{
    Q_OBJECT
public:
    explicit TabBar(QWidget *parent = nullptr);
    int addTab(const QString &text);
    void setTabText(int index, const QString &text);
    int currentIndex() const { return m_current; }
    void setCurrentIndex(int index);

signals:
    void currentChanged(int index);

private:
    QList<QPushButton *> m_buttons;
    QButtonGroup *m_group = nullptr;
    int m_current = -1;
};

class AppButton : public QPushButton
{
    Q_OBJECT
public:
    explicit AppButton(const QString &label, const QString &iconName = QString(),
                       const QString &variant = QStringLiteral("secondary"),
                       QWidget *parent = nullptr);
    void setLabel(const QString &label) { setText(label); }
    void setIconName(const QString &name);
    void setVariant(const QString &variant);
    bool hasIcon() const { return !m_iconName.isEmpty(); }

protected:
    void changeEvent(QEvent *event) override;

private:
    void updateIcon();
    QString m_iconName;
    QString m_variant;
};

class NavButton : public QPushButton
{
public:
    explicit NavButton(const QString &label, const QString &iconName, QWidget *parent = nullptr);
    void setSelected(bool selected);
    bool isSelected() const { return m_selected; }
    void setIconName(const QString &name);

private:
    void updateIcon();
    QString m_iconName;
    bool m_selected = false;
};

class StatusPill : public QFrame
{
public:
    explicit StatusPill(const QString &text = QString(), const QString &tone = QStringLiteral("neutral"),
                        const QString &iconName = QString(), QWidget *parent = nullptr);
    void setPill(const QString &text, const QString &tone, const QString &iconName = QString());

private:
    void applyTheme();

    IconLabel *m_icon = nullptr;
    QLabel *m_label = nullptr;
    QString m_tone;
    QString m_iconName;
};

class MessageBanner : public QFrame
{
    Q_OBJECT
public:
    explicit MessageBanner(const QString &tone = QStringLiteral("critical"), QWidget *parent = nullptr);
    void setMessage(const QString &text, const QString &actionText = QString(),
                    const QString &tone = QString());

signals:
    void actionClicked();

private:
    void applyTheme();

    IconLabel *m_icon = nullptr;
    QLabel *m_label = nullptr;
    AppButton *m_action = nullptr;
    QString m_tone;
};

class SettingRow : public QWidget
{
public:
    explicit SettingRow(const QString &title, const QString &description = QString(),
                        QWidget *parent = nullptr);
    void setTitle(const QString &title);
    void setDescription(const QString &description);
    void addControl(QWidget *control);
    void addControlLayout(QLayout *layout);

private:
    QLabel *m_title = nullptr;
    QLabel *m_description = nullptr;
    QWidget *m_controlHost = nullptr;
    QHBoxLayout *m_controlLayout = nullptr;
};

class PageHeader : public QWidget
{
public:
    explicit PageHeader(const QString &title, const QString &subtitle, QWidget *parent = nullptr);
    void setHeader(const QString &title, const QString &subtitle);
    void addAction(QWidget *action);

private:
    QLabel *m_title = nullptr;
    QLabel *m_subtitle = nullptr;
    QHBoxLayout *m_actions = nullptr;
};

class EmptyState : public QWidget
{
    Q_OBJECT
public:
    explicit EmptyState(const QString &iconName = QStringLiteral("applications-games"),
                        QWidget *parent = nullptr);
    void setContent(const QString &iconName, const QString &title, const QString &description,
                    const QString &actionText = QString(),
                    const QString &secondaryText = QString(), bool actionEnabled = true);
    void setActionEnabled(bool enabled);

signals:
    void actionClicked();
    void secondaryClicked();

private:
    IconLabel *m_icon = nullptr;
    QLabel *m_title = nullptr;
    QLabel *m_description = nullptr;
    AppButton *m_action = nullptr;
    AppButton *m_secondary = nullptr;
    QHBoxLayout *m_buttons = nullptr;
};

class ActivityBar : public QFrame
{
    Q_OBJECT
public:
    explicit ActivityBar(QWidget *parent = nullptr);
    void setState(const QString &title, const QString &detail, double fraction,
                  bool paused = false, qint64 speed = 0, qint64 eta = -1,
                  bool pausable = false);

signals:
    void pauseClicked();

private:
    void applyTheme();
    QLabel *m_title = nullptr;
    ElidedLabel *m_detail = nullptr;
    QProgressBar *m_progress = nullptr;
    QLabel *m_percent = nullptr;
    AppButton *m_pause = nullptr;
};

class DownloadProgress : public AppCard
{
    Q_OBJECT
public:
    explicit DownloadProgress(QWidget *parent = nullptr);
    void setProgress(bool busy, const QString &title, const QString &detail, double fraction,
                     const QString &cancelText = QString(), bool paused = false,
                     qint64 speed = 0, qint64 eta = -1, bool pausable = false);

signals:
    void cancelClicked();
    void pauseClicked();

private:
    IconLabel *m_icon = nullptr;
    ElidedLabel *m_title = nullptr;
    QLabel *m_percent = nullptr;
    AppButton *m_pause = nullptr;
    AppButton *m_cancel = nullptr;
    QProgressBar *m_progress = nullptr;
    QLabel *m_detail = nullptr;
};

class ProjectIcon : public QWidget
{
public:
    explicit ProjectIcon(const QString &fallbackIcon, const QString &fallbackRole = QStringLiteral("faint"),
                         int size = 40, QWidget *parent = nullptr);
    void setIconUrl(const QString &url);
    void setSize(int size);

private:
    void loadUrl(const QString &url);
    void setFallbackVisible(bool visible);

    QLabel *m_image = nullptr;
    IconLabel *m_fallback = nullptr;
    int m_size = 40;
    QString m_url;
    QPointer<QNetworkReply> m_reply;
};

// A fixed-size image loaded asynchronously from the network.
class RemoteImage : public QLabel
{
public:
    explicit RemoteImage(int width, int height, QWidget *parent = nullptr);
    void setImageUrl(const QString &url);

private:
    void loadUrl(const QString &url);
    QSize m_size;
    QString m_url;
    QPointer<QNetworkReply> m_reply;
};

class ListRow : public QFrame
{
public:
    explicit ListRow(bool alternate, QWidget *parent = nullptr);
    QHBoxLayout *row() const { return m_row; }

private:
    QHBoxLayout *m_row = nullptr;
};

class FlowLayout : public QLayout
{
public:
    explicit FlowLayout(QWidget *parent = nullptr, int hSpacing = 4, int vSpacing = 4);
    ~FlowLayout() override;

    void addItem(QLayoutItem *item) override;
    int horizontalSpacing() const;
    int verticalSpacing() const;
    Qt::Orientations expandingDirections() const override;
    bool hasHeightForWidth() const override;
    int heightForWidth(int width) const override;
    int count() const override;
    QLayoutItem *itemAt(int index) const override;
    QSize minimumSize() const override;
    void setGeometry(const QRect &rect) override;
    QSize sizeHint() const override;
    QLayoutItem *takeAt(int index) override;

private:
    int doLayout(const QRect &rect, bool testOnly) const;
    QList<QLayoutItem *> m_items;
    int m_hSpace;
    int m_vSpace;
};

class AppDialog : public QDialog
{
public:
    explicit AppDialog(const QString &title, QWidget *parent = nullptr);
    void setTitle(const QString &title);
    QVBoxLayout *body() const { return m_body; }
    QHBoxLayout *footer() const { return m_footer; }
    void addBodyWidget(QWidget *widget, int stretch = 0);
    void showEvent(QShowEvent *event) override;

private:
    QLabel *m_title = nullptr;
    QVBoxLayout *m_body = nullptr;
    QHBoxLayout *m_footer = nullptr;
};

QLabel *makeLabel(const QString &text = QString(), const QString &tone = QStringLiteral("text"),
                  const QString &weight = QString(), double sizeDelta = 0.0,
                  bool wrap = false, QWidget *parent = nullptr);
QLabel *makeHeadingLabel(const QString &text, QWidget *parent = nullptr, double extra = 2.0);
QLabel *makeMonoLabel(const QString &text = QString(), const QString &tone = QStringLiteral("muted"),
                      double sizeDelta = -1.0, QWidget *parent = nullptr);
QFrame *makeDivider(QWidget *parent = nullptr);
void repolish(QWidget *widget);

