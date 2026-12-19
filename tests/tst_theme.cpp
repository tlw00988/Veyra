#include "ui/Theme.h"

#include <QApplication>
#include <QPalette>
#include <QtTest>

namespace {

QPalette paletteWith(bool dark, const QColor &alternate, const QColor &midlight,
                     const QColor &button)
{
    QPalette palette;
    palette.setColor(QPalette::Window, dark ? QColor(32, 32, 32) : QColor(242, 242, 242));
    palette.setColor(QPalette::Base, dark ? QColor(24, 24, 24) : QColor(255, 255, 255));
    palette.setColor(QPalette::WindowText, dark ? QColor(245, 245, 245) : QColor(20, 20, 20));
    palette.setColor(QPalette::Text, dark ? QColor(245, 245, 245) : QColor(20, 20, 20));
    palette.setColor(QPalette::AlternateBase, alternate);
    palette.setColor(QPalette::Midlight, midlight);
    palette.setColor(QPalette::Button, button);
    return palette;
}

} // namespace

class ThemeTest : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        m_originalPalette = QApplication::palette();
    }

    void cleanup()
    {
        QApplication::setPalette(m_originalPalette);
    }

    void darkPaletteFallsBackFromLightAlternateColors()
    {
        QApplication::setPalette(paletteWith(true, QColor(Qt::white), QColor(96, 96, 96),
                                             QColor(Qt::white)));

        Theme theme;

        QVERIFY(theme.isDark());
        QCOMPARE(theme.surfaceAlt(), QColor(28, 28, 28));
        QVERIFY(theme.hover().lightness() < 128);
    }

    void lightPaletteFallsBackFromDarkAlternateColors()
    {
        QApplication::setPalette(paletteWith(false, QColor(Qt::black), QColor(Qt::black),
                                             QColor(Qt::black)));

        Theme theme;

        QVERIFY(!theme.isDark());
        QVERIFY(theme.surfaceAlt().lightness() >= 128);
        QVERIFY(theme.hover().lightness() >= 128);
    }

    void preservesCompatiblePaletteColors()
    {
        const QColor alternate(56, 56, 56);
        const QColor button(68, 68, 68);
        QApplication::setPalette(paletteWith(true, alternate, QColor(72, 72, 72), button));

        Theme theme;

        QCOMPARE(theme.surfaceAlt(), alternate);
        QCOMPARE(theme.hover(), button);
    }

private:
    QPalette m_originalPalette;
};

QTEST_MAIN(ThemeTest)
#include "tst_theme.moc"
