#pragma once

#include <QColor>
#include <QObject>

class QFileSystemWatcher;

class Theme : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool dark READ isDark NOTIFY themeChanged)
    Q_PROPERTY(QColor background READ background NOTIFY themeChanged)
    Q_PROPERTY(QColor surface READ surface NOTIFY themeChanged)
    Q_PROPERTY(QColor surfaceAlt READ surfaceAlt NOTIFY themeChanged)
    Q_PROPERTY(QColor sidebar READ sidebar NOTIFY themeChanged)
    Q_PROPERTY(QColor text READ text NOTIFY themeChanged)
    Q_PROPERTY(QColor textMuted READ textMuted NOTIFY themeChanged)
    Q_PROPERTY(QColor textFaint READ textFaint NOTIFY themeChanged)
    Q_PROPERTY(QColor border READ border NOTIFY themeChanged)
    Q_PROPERTY(QColor hover READ hover NOTIFY themeChanged)
    Q_PROPERTY(QColor selection READ selection NOTIFY themeChanged)
    Q_PROPERTY(QColor accent READ accent NOTIFY themeChanged)
    Q_PROPERTY(QColor onAccent READ onAccent NOTIFY themeChanged)
    Q_PROPERTY(QColor positive READ positive NOTIFY themeChanged)
    Q_PROPERTY(QColor warning READ warning NOTIFY themeChanged)
    Q_PROPERTY(QColor critical READ critical NOTIFY themeChanged)
    Q_PROPERTY(QString iconColor READ iconColor NOTIFY themeChanged)
    Q_PROPERTY(double fontSize READ fontSize NOTIFY themeChanged)
    Q_PROPERTY(double fontSizeSmall READ fontSizeSmall NOTIFY themeChanged)
    Q_PROPERTY(double fontSizeHeading READ fontSizeHeading NOTIFY themeChanged)
    Q_PROPERTY(double fontSizeTitle READ fontSizeTitle NOTIFY themeChanged)
    Q_PROPERTY(int spaceXs READ spaceXs NOTIFY themeChanged)
    Q_PROPERTY(int spaceS READ spaceS NOTIFY themeChanged)
    Q_PROPERTY(int spaceM READ spaceM NOTIFY themeChanged)
    Q_PROPERTY(int spaceL READ spaceL NOTIFY themeChanged)
    Q_PROPERTY(int spaceXl READ spaceXl NOTIFY themeChanged)
    Q_PROPERTY(int radius READ radius NOTIFY themeChanged)
    Q_PROPERTY(int controlHeight READ controlHeight NOTIFY themeChanged)
    Q_PROPERTY(int sidebarWidth READ sidebarWidth NOTIFY themeChanged)

public:
    explicit Theme(QObject *parent = nullptr);
    static Theme *instance() { return s_instance; }

    bool isDark() const { return m_dark; }
    QColor background() const { return m_background; }
    QColor surface() const { return m_surface; }
    QColor surfaceAlt() const { return m_surfaceAlt; }
    QColor sidebar() const { return m_sidebar; }
    QColor text() const { return m_text; }
    QColor textMuted() const { return m_textMuted; }
    QColor textFaint() const { return m_textFaint; }
    QColor border() const { return m_border; }
    QColor hover() const { return m_hover; }
    QColor selection() const { return m_selection; }
    QColor accent() const { return m_accent; }
    QColor onAccent() const { return m_onAccent; }
    QColor positive() const { return m_positive; }
    QColor warning() const { return m_warning; }
    QColor critical() const { return m_critical; }
    QString iconColor() const;
    double fontSize() const;
    double fontSizeSmall() const;
    double fontSizeHeading() const;
    double fontSizeTitle() const;
    int spaceXs() const { return 4; }
    int spaceS() const { return 8; }
    int spaceM() const { return 12; }
    int spaceL() const { return 18; }
    int spaceXl() const { return 26; }
    int radius() const { return 4; }
    int controlHeight() const { return 32; }
    int sidebarWidth() const { return 216; }

signals:
    void themeChanged();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void rebuild();
    static Theme *s_instance;

    QFileSystemWatcher *m_configWatcher = nullptr;
    bool m_dark = false;
    QColor m_background;
    QColor m_surface;
    QColor m_surfaceAlt;
    QColor m_sidebar;
    QColor m_text;
    QColor m_textMuted;
    QColor m_textFaint;
    QColor m_border;
    QColor m_hover;
    QColor m_selection;
    QColor m_accent;
    QColor m_onAccent;
    QColor m_positive;
    QColor m_warning;
    QColor m_critical;
};
