#include <QApplication>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QIcon>

#include "torrent_client/main_window.h"

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <string>

namespace {

LONG setRegistryString(const QString& subkey, const wchar_t* valueName, const QString& value)
{
    const std::wstring nativeSubkey = subkey.toStdWString();
    HKEY key = nullptr;
    LONG status = RegCreateKeyExW(HKEY_CURRENT_USER, nativeSubkey.c_str(), 0, nullptr,
        REG_OPTION_NON_VOLATILE, KEY_SET_VALUE, nullptr, &key, nullptr);
    if (status != ERROR_SUCCESS) {
        return status;
    }

    const std::wstring nativeValue = value.toStdWString();
    const DWORD byteCount = static_cast<DWORD>((nativeValue.size() + 1) * sizeof(wchar_t));
    status = RegSetValueExW(key, valueName, 0, REG_SZ,
        reinterpret_cast<const BYTE*>(nativeValue.c_str()), byteCount);
    RegCloseKey(key);
    return status;
}

bool registerMagnetProtocolHandler(QString* error)
{
    const QString executable = QDir::toNativeSeparators(QCoreApplication::applicationFilePath());
    const QString progId = QStringLiteral("TorrentClient.magnet");
    const QString command = QStringLiteral("\"") + executable + QStringLiteral("\" \"%1\"");
    const QString icon = QStringLiteral("\"") + executable + QStringLiteral("\",0");
    const struct RegistryValue
    {
        QString key;
        const wchar_t* name;
        QString value;
    } values[] = {
        {QStringLiteral("Software\\Classes\\") + progId, nullptr,
            QStringLiteral("URL:Magnet Protocol")},
        {QStringLiteral("Software\\Classes\\") + progId, L"URL Protocol", QString()},
        {QStringLiteral("Software\\Classes\\") + progId + QStringLiteral("\\DefaultIcon"),
            nullptr, icon},
        {QStringLiteral("Software\\Classes\\") + progId
                + QStringLiteral("\\shell\\open\\command"),
            nullptr, command},
        {QStringLiteral("Software\\TorrentClient\\Capabilities"), L"ApplicationName",
            QStringLiteral("Rivulet")},
        {QStringLiteral("Software\\TorrentClient\\Capabilities"), L"ApplicationDescription",
            QStringLiteral("Rivulet BitTorrent client for magnet links")},
        {QStringLiteral("Software\\TorrentClient\\Capabilities\\UrlAssociations"), L"magnet",
            progId},
        {QStringLiteral("Software\\RegisteredApplications"), L"Rivulet",
            QStringLiteral("Software\\TorrentClient\\Capabilities")}
    };

    for (const auto& value : values) {
        const LONG status = setRegistryString(value.key, value.name, value.value);
        if (status != ERROR_SUCCESS) {
            if (error) {
                *error = QStringLiteral("Could not register the magnet link handler "
                                        "(Windows error %1).").arg(status);
            }
            return false;
        }
    }

    HKEY registeredApplications = nullptr;
    const LONG openStatus = RegOpenKeyExW(HKEY_CURRENT_USER,
        L"Software\\RegisteredApplications", 0, KEY_QUERY_VALUE | KEY_SET_VALUE,
        &registeredApplications);
    if (openStatus == ERROR_SUCCESS) {
        wchar_t oldCapabilities[256] = {};
        DWORD valueSize = sizeof(oldCapabilities);
        DWORD valueType = 0;
        const LONG queryStatus = RegQueryValueExW(registeredApplications, L"Torrent", nullptr,
            &valueType, reinterpret_cast<BYTE*>(oldCapabilities), &valueSize);
        if (queryStatus == ERROR_SUCCESS && valueType == REG_SZ
            && QString::fromWCharArray(oldCapabilities)
                == QStringLiteral("Software\\TorrentClient\\Capabilities")) {
            RegDeleteValueW(registeredApplications, L"Torrent");
        }
        RegCloseKey(registeredApplications);
    }
    return true;
}

}
#endif

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);
    QCoreApplication::addLibraryPath(QCoreApplication::applicationDirPath());
    QCoreApplication::setOrganizationName(QStringLiteral("TorrentClient"));
    // Keep the existing settings location so upgrades retain the transfer queue and preferences.
    QCoreApplication::setApplicationName(QStringLiteral("Torrent"));
    QGuiApplication::setApplicationDisplayName(QStringLiteral("Rivulet"));
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/icons/rivulet.ico")));

#ifdef Q_OS_WIN
    QString registrationError;
    if (!registerMagnetProtocolHandler(&registrationError)) {
        qWarning().noquote() << registrationError;
    }
#endif

    torrent_client::MainWindow window;
    const QStringList arguments = app.arguments().mid(1);
    for (const QString& argument : arguments) {
        if (argument.startsWith(QStringLiteral("magnet:?"))) {
            window.addMagnetUri(argument);
        } else if (QFileInfo(argument).suffix().compare(
                       QStringLiteral("torrent"), Qt::CaseInsensitive) == 0) {
            window.addTorrentPath(argument);
        }
    }
    window.show();
    return app.exec();
}
