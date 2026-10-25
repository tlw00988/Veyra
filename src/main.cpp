#include "core/Paths.h"
#include "core/Proxy.h"
#include "core/auth/AccountManager.h"
#include "ui/AppController.h"
#include "ui/IconImageProvider.h"
#include "ui/StartMenuShortcut.h"
#include "ui/Theme.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QImage>
#include <QMetaObject>
#include <QNetworkProxy>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QStandardPaths>
#include <QQuickWindow>
#include <QTimer>

#include <QUrl>

#if defined(Q_OS_WIN)
#include <windows.h>
#endif

namespace {

#if !defined(Q_OS_WIN)
// The desktop entry is needed for the XDG desktop portal (the native file
// dialog) and for the entry in the application menu. It is written into the
// user directory when it is missing. Windows uses a Start Menu shortcut
// instead (see StartMenuShortcut).
void ensureDesktopEntry()
{
    const QString fileName = QStringLiteral("veyra.desktop");
    for (const QString &directory : QStandardPaths::standardLocations(
             QStandardPaths::ApplicationsLocation)) {
        if (QFileInfo::exists(QDir(directory).filePath(fileName)))
            return;
    }

    QFile source(QStringLiteral(":/") + fileName);
    if (!source.open(QIODevice::ReadOnly))
        return;

    QByteArray content = source.readAll();
    // The entry should start the program that is running right now.
    const QString executable = QCoreApplication::applicationFilePath();
    if (!executable.isEmpty()) {
        content.replace("Exec=veyra\n",
                        ("Exec=\"" + executable + "\"\n").toUtf8());
    }

    const QString target = QDir(QStandardPaths::writableLocation(
                                   QStandardPaths::ApplicationsLocation))
                               .filePath(fileName);
    QFile destination(target);
    if (!destination.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return;
    destination.write(content);
    destination.close();
    destination.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup
                               | QFile::ReadOther);
}
#endif // !Q_OS_WIN

} // namespace

int main(int argc, char *argv[])
{
#if defined(Q_OS_WIN)
    // The release build runs as a GUI-subsystem program without a console.
    // When it is started from one (cmd, PowerShell, a terminal), it attaches
    // to it so the log output stays visible.
    if (!GetConsoleWindow() && AttachConsole(ATTACH_PARENT_PROCESS)) {
        freopen("CONOUT$", "w", stdout);
        freopen("CONERR$", "w", stderr);
    }
#endif
    QGuiApplication app(argc, argv);
    // Terminal output gets a stamp: most of the launcher's INFO messages end
    // up without a category, so a plain "[hh:mm:ss] message" reads best.
    qSetMessagePattern(QStringLiteral("[%{time hh:mm:ss}] %{message}"));
    QCoreApplication::setOrganizationName(QStringLiteral("Veyra"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("veyra.local"));
    QCoreApplication::setApplicationName(QStringLiteral("veyra"));
    QCoreApplication::setApplicationVersion(QStringLiteral(VEYRA_VERSION));
    QGuiApplication::setApplicationDisplayName(QStringLiteral("Veyra Launcher"));
    QGuiApplication::setDesktopFileName(QStringLiteral("veyra"));

    // The proxy of the environment (http_proxy / https_proxy / all_proxy) is
    // used for every download of the launcher.
    QNetworkProxy proxy;
    if (Proxy::fromEnvironment(&proxy)) {
        QNetworkProxy::setApplicationProxy(proxy);
        qInfo().noquote() << QStringLiteral("Network proxy from the environment: %1:%2")
                                 .arg(proxy.hostName()).arg(proxy.port());
    }
    // The embedded Breeze copy is the last resort for every icon lookup:
    // the theme of the desktop wins, the embedded icons fill the gaps
    // (all of them, on Windows, where no icon theme exists).
    QIcon::setFallbackSearchPaths({QStringLiteral(":/icons/breeze")});
#if !defined(Q_OS_WIN)
    // Qt's offscreen/minimal platforms often leave the icon theme unset. Use
    // the system icon directories and Breeze as a fallback without overriding
    // KDE's selected theme or accent color.
    QStringList iconPaths = QIcon::themeSearchPaths();
    const QStringList systemIconPaths = {
        QDir::home().filePath(QStringLiteral(".local/share/icons")),
        QStringLiteral("/usr/share/icons"),
        QStringLiteral("/usr/local/share/icons"),
    };
    for (const QString &path : systemIconPaths) {
        if (!iconPaths.contains(path))
            iconPaths.append(path);
    }
    QIcon::setThemeSearchPaths(iconPaths);
#endif
    if (QIcon::themeName().isEmpty())
        QIcon::setThemeName(QStringLiteral("breeze"));
    QGuiApplication::setWindowIcon(QIcon::fromTheme(QStringLiteral("applications-games")));
#if defined(Q_OS_WIN)
    // A Start Menu entry is the Windows equivalent of the XDG desktop entry.
    StartMenuShortcut::ensure();
#else
    ensureDesktopEntry();
#endif

    // The style stays whatever the Qt environment picks (the default style
    // respects the desktop integration of the platform).
    qInfo().noquote() << QStringLiteral("Quick Controls style: %1 (from %2)")
                             .arg(QQuickStyle::name(),
                                  qEnvironmentVariable("QT_QUICK_CONTROLS_STYLE").isEmpty()
                                      ? QStringLiteral("default")
                                      : QStringLiteral("QT_QUICK_CONTROLS_STYLE"));

    const QString dataDir = Paths::ensureDataDirs();
    if (dataDir.isEmpty())
        qWarning("Veyra could not determine a writable data directory.");

    qInfo().noquote() << QStringLiteral("Veyra %1 (Qt %2) starting")
                             .arg(QString::fromUtf8(VEYRA_VERSION),
                                  QString::fromUtf8(qVersion()));
    if (!dataDir.isEmpty())
        qInfo().noquote() << QStringLiteral("Data directory: %1").arg(dataDir);
    qInfo().noquote() << QStringLiteral("Config directory: %1").arg(Paths::configDir());

    AppController controller;
    Theme theme;

    // Development aid: start the LittleSkin authorisation code flow right
    // away (VEYRA_LITTLESKIN_CLIENT_ID, VEYRA_LITTLESKIN_CLIENT_SECRET).
    const QString littleskinClientId = qEnvironmentVariable("VEYRA_LITTLESKIN_CLIENT_ID");
    const QString littleskinClientSecret = qEnvironmentVariable("VEYRA_LITTLESKIN_CLIENT_SECRET");
    if (!littleskinClientId.isEmpty() && !littleskinClientSecret.isEmpty()) {
        QObject::connect(&controller, &AppController::statusMessageChanged, &app, []() {
            qInfo().noquote() << "[status] changed";
        });
        QObject::connect(controller.accounts(), &AccountManager::statusChanged, &app,
                         [&controller] {
                             qInfo().noquote() << "[account]" << controller.accounts()->status();
                         });
        QObject::connect(controller.accounts(), &AccountManager::errorChanged, &app,
                         [&controller] {
                             qInfo().noquote() << "[error]" << controller.accounts()->error();
                         });
        QObject::connect(controller.accounts(), &AccountManager::accountChanged, &app,
                         [&controller] {
                             qInfo().noquote() << "[accounts]"
                                               << controller.accounts()->accountCount()
                                               << controller.accounts()->playerName();
                         });
        QTimer::singleShot(1500, &app, [&controller, littleskinClientId, littleskinClientSecret] {
            controller.signInYggdrasilOauthCode(
                littleskinClientId, littleskinClientSecret,
                controller.settings()->thirdPartyRedirectUri());
        });
    }

    // The translation has to be installed before the engine is created: since
    // Qt 6 the QML engine only registers the translators that are already
    // installed in the application, and it needs them to retranslate the
    // bindings when the language changes.
    controller.applyUiLanguage();

    QQmlApplicationEngine engine;
    engine.addImageProvider(QStringLiteral("breeze"), new IconImageProvider);
    engine.rootContext()->setContextProperty(QStringLiteral("app"), &controller);
    engine.rootContext()->setContextProperty(QStringLiteral("theme"), &theme);

    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed, &app,
        [](const QUrl &url) { qWarning("QML object creation failed: %s", qPrintable(url.toString())); },
        Qt::QueuedConnection);
    QObject::connect(
        &engine, &QQmlApplicationEngine::warnings, &app,
        [](const QList<QQmlError> &warnings) {
            for (const QQmlError &warning : warnings)
                qWarning("QML warning: %s", qPrintable(warning.toString()));
        });

    // Give the controller the engine so that it can retranslate the QML.
    controller.applyUiLanguage(&engine);

    engine.load(QUrl(QStringLiteral("qrc:/Main.qml")));
    if (engine.rootObjects().isEmpty()) {
        qWarning("Veyra could not create its main window.");
        return 1;
    }

    // Development aid for smoke tests and screenshots in headless environments.
    const QString screenshotPath = qEnvironmentVariable("VEYRA_SCREENSHOT");
    if (!screenshotPath.isEmpty()) {
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
        const QString size = qEnvironmentVariable("VEYRA_SCREENSHOT_SIZE");
        if (window && !size.isEmpty()) {
            const QStringList parts = size.split(QLatin1Char('x'));
            if (parts.size() == 2)
                window->resize(parts.at(0).toInt(), parts.at(1).toInt());
        }
        // Optionally open a dialog before the screenshot is taken.
        const QString dialog = qEnvironmentVariable("VEYRA_SCREENSHOT_DIALOG");
        if (!dialog.isEmpty() && window) {
            QTimer::singleShot(300, &app, [window, dialog] {
                QMetaObject::invokeMethod(window, "openDialog", Q_ARG(QVariant, dialog));
            });
        }

        // Optionally switch to a page before the screenshot is taken.
        const QString page = qEnvironmentVariable("VEYRA_SCREENSHOT_PAGE");
        if (!page.isEmpty() && window) {
            QTimer::singleShot(300, &app, [window, page] {
                QMetaObject::invokeMethod(window, "navigate", Q_ARG(QVariant, page));
            });
        }

        // Optionally switch the interface language before the screenshot.
        const QString language = qEnvironmentVariable("VEYRA_SCREENSHOT_LANGUAGE");
        if (!language.isEmpty()) {
            QTimer::singleShot(300, &app, [&controller, language] {
                controller.setUiLanguage(language);
            });
        }

        // Optionally open the install dialog with a loader type.
        const QString installLoader = qEnvironmentVariable("VEYRA_SCREENSHOT_INSTALL_LOADER");
        if (!installLoader.isEmpty() && window) {
            QTimer::singleShot(300, &app, [window, installLoader] {
                QMetaObject::invokeMethod(window, "openInstallDialogWith",
                                          Q_ARG(QVariant, installLoader));
            });
        }

        // Optionally open the details of a Modrinth project.
        const QString project = qEnvironmentVariable("VEYRA_SCREENSHOT_PROJECT");
        if (!project.isEmpty()) {
            QTimer::singleShot(300, &app, [&controller, project] {
                controller.showModDetails(project);
            });
        }

        // Optionally build an installation plan: the versions of the project
        // are fetched first, the plan uses the newest one of them.
        const QString plan = qEnvironmentVariable("VEYRA_SCREENSHOT_PLAN");
        if (!plan.isEmpty() && window) {
            QTimer::singleShot(300, &app, [&controller, plan] {
                controller.showModVersions(plan);
            });
            // A disconnect by hand: the property also changes while the list
            // is still empty, a single shot connection would die too early.
            QMetaObject::Connection planConnection = QObject::connect(
                &controller, &AppController::modInstallVersionsChanged, &app,
                [&controller, planConnection]() mutable {
                    const QVariantList versions = controller.modInstallVersions();
                    if (versions.isEmpty())
                        return;
                    QObject::disconnect(planConnection);
                    controller.planInstallVersion(
                        versions.first().toMap().value(QStringLiteral("id")).toString());
                });
        }

        // Optionally export an instance as a Modrinth modpack before the
        // screenshot is taken ("instanceId:archivePath").
        const QString exportMrpack = qEnvironmentVariable("VEYRA_EXPORT_MRPACK");
        if (!exportMrpack.isEmpty() && exportMrpack.contains(QLatin1Char(':'))) {
            const QStringList parts = exportMrpack.split(QLatin1Char(':'));
            QTimer::singleShot(800, &app, [&controller, parts] {
                controller.exportMrpack(parts.first(), QStringLiteral("E2E Pack"),
                                        QStringLiteral("1.0.0"), parts.last());
            });
        }

        // Optionally run the shader pack search before the screenshot is taken.
        const QString shaderSearch = qEnvironmentVariable("VEYRA_SCREENSHOT_SHADER_SEARCH");
        if (!shaderSearch.isEmpty()) {
            QTimer::singleShot(300, &app, [&controller, shaderSearch] {
                controller.searchShaderPacks(shaderSearch);
            });
        }

        // Optionally run the mod update check before the screenshot is taken.
        if (qEnvironmentVariableIsSet("VEYRA_SCREENSHOT_CHECK_UPDATES")) {
            QTimer::singleShot(300, &app, [&controller] { controller.checkModUpdates(); });
        }

        // Optionally run a Modrinth search before the screenshot is taken.
        const QString search = qEnvironmentVariable("VEYRA_SCREENSHOT_SEARCH");
        if (!search.isEmpty()) {
            QTimer::singleShot(300, &app, [&controller, search] {
                controller.searchMods(search);
            });
        }

        // Optionally install a Modrinth project, the screenshot then catches
        // the running download.
        const QString install = qEnvironmentVariable("VEYRA_SCREENSHOT_INSTALL");
        if (!install.isEmpty()) {
            QTimer::singleShot(300, &app, [&controller, install] {
                controller.installMod(install);
            });
        }

        // Optionally install a mod loader ("fabric:0.20.1").
        const QString loader = qEnvironmentVariable("VEYRA_SCREENSHOT_LOADER");
        if (!loader.isEmpty()) {
            const QStringList parts = loader.split(QLatin1Char(':'));
            QTimer::singleShot(300, &app, [&controller, parts] {
                controller.installLoader(parts.value(0),
                                         parts.size() > 1 ? parts.value(1) : QString());
            });
        }

        // Optionally install a vanilla version under a fixed instance name,
        // for smoke tests of the whole download pipeline. The install waits
        // for the version list because it is downloaded asynchronously.
        const QString installVersion = qEnvironmentVariable("VEYRA_INSTALL_VERSION");        if (!installVersion.isEmpty()) {
            auto *poll = new QTimer(&app);
            poll->setInterval(500);
            int tries = 0;
            QObject::connect(poll, &QTimer::timeout, &app,
                             [&controller, installVersion, poll, tries]() mutable {
                const bool known = controller.versions()->find(installVersion) != nullptr;
                if (!known && ++tries <= 120)
                    return; // keep waiting for the version list
                poll->stop();
                poll->deleteLater();
                if (known)
                    controller.startInstall(installVersion, installVersion);
            });
            poll->start();
        }

        // Optionally start an instance, for smoke tests of the pre-launch
        // checks (for example the automatic repair of missing files).
        const QString playId = qEnvironmentVariable("VEYRA_PLAY_INSTANCE");
        if (!playId.isEmpty()) {
            QTimer::singleShot(800, &app, [&controller, playId] {
                controller.playInstance(playId);
            });
        }

        // The delay lets the screenshot catch a running download.
        const QString delayText = qEnvironmentVariable("VEYRA_SCREENSHOT_DELAY_MS");
        const int delay = delayText.isEmpty() ? 6000 : delayText.toInt();
        QTimer::singleShot(delay, &app, [&app, window, screenshotPath] {
            if (window) {
                const QImage image = window->grabWindow();
                if (!image.save(screenshotPath))
                    qWarning("Could not save screenshot to %s", qPrintable(screenshotPath));
            }
            app.quit();
        });
    }

    return app.exec();
}
