#include "ui/StartMenuShortcut.h"

#if defined(Q_OS_WIN)

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

#include <windows.h>
#include <objbase.h>
#include <shlguid.h>
#include <shobjidl.h>

namespace {

// QStandardPaths maps ApplicationsLocation to the per-user
// Start Menu\Programs directory on Windows.
QString shortcutPath()
{
    const QString programs =
        QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation);
    if (programs.isEmpty())
        return {};
    return QDir(programs).filePath(QStringLiteral("Veyra Launcher.lnk"));
}

} // namespace

namespace StartMenuShortcut {

void ensure()
{
    // Automated tests and CI start the launcher over and over; they opt out
    // of touching the Start Menu.
    if (qEnvironmentVariableIsSet("VEYRA_NO_START_MENU"))
        return;

    const QString shortcut = shortcutPath();
    const QString executable = QCoreApplication::applicationFilePath();
    if (shortcut.isEmpty() || executable.isEmpty())
        return;

    // QGuiApplication may have initialized COM with another concurrency
    // model; that is fine for creating an in-process shell link, only a
    // hard failure of CoInitializeEx stops the registration.
    const HRESULT initResult = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(initResult) && initResult != RPC_E_CHANGED_MODE)
        return;

    IShellLinkW *link = nullptr;
    IPersistFile *persistFile = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_IShellLinkW, reinterpret_cast<LPVOID *>(&link));
    if (SUCCEEDED(hr))
        hr = link->QueryInterface(IID_IPersistFile,
                                  reinterpret_cast<LPVOID *>(&persistFile));
    if (SUCCEEDED(hr)) {
        const QString nativeShortcut = QDir::toNativeSeparators(shortcut);
        const QString nativeExecutable = QDir::toNativeSeparators(executable);

        bool upToDate = false;
        // A shortcut that already points at this executable stays as it is,
        // so a moved dev build re-registers itself but a normal start does
        // not touch the Start Menu.
        if (QFileInfo::exists(shortcut)
            && SUCCEEDED(persistFile->Load(
                reinterpret_cast<LPCOLESTR>(nativeShortcut.utf16()), STGM_READ))) {
            wchar_t target[MAX_PATH] = {};
            if (SUCCEEDED(link->GetPath(target, MAX_PATH, nullptr, SLGP_UNCPRIORITY))
                && QString::fromWCharArray(target).compare(nativeExecutable,
                                                           Qt::CaseInsensitive)
                       == 0) {
                upToDate = true;
            }
        }

        if (!upToDate) {
            const QString description = QStringLiteral("Veyra Launcher");
            const QString workingDir = QDir::toNativeSeparators(
                QFileInfo(executable).absolutePath());
            link->SetPath(reinterpret_cast<LPCWSTR>(nativeExecutable.utf16()));
            link->SetDescription(
                reinterpret_cast<LPCWSTR>(description.utf16()));
            link->SetWorkingDirectory(
                reinterpret_cast<LPCWSTR>(workingDir.utf16()));
            link->SetIconLocation(
                reinterpret_cast<LPCWSTR>(nativeExecutable.utf16()), 0);
            QDir().mkpath(QFileInfo(shortcut).absolutePath());
            if (SUCCEEDED(persistFile->Save(
                    reinterpret_cast<LPCOLESTR>(nativeShortcut.utf16()), TRUE))) {
                qInfo().noquote() << QStringLiteral("Start Menu shortcut: %1")
                                         .arg(shortcut);
            }
        }
    }

    if (persistFile)
        persistFile->Release();
    if (link)
        link->Release();
    if (SUCCEEDED(initResult))
        CoUninitialize();
}

} // namespace StartMenuShortcut

#else

namespace StartMenuShortcut {

void ensure() {}

} // namespace StartMenuShortcut

#endif
