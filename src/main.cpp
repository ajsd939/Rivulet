#include <QApplication>
#include <QDebug>
#include <QDir>
#include <QFileInfo>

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
            QStringLiteral("Torrent")},
        {QStringLiteral("Software\\TorrentClient\\Capabilities"), L"ApplicationDescription",
            QStringLiteral("BitTorrent client for magnet links")},
        {QStringLiteral("Software\\TorrentClient\\Capabilities\\UrlAssociations"), L"magnet",
            progId},
        {QStringLiteral("Software\\RegisteredApplications"), L"Torrent",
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
    return true;
}

}
#endif

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("TorrentClient"));
    QCoreApplication::setApplicationName(QStringLiteral("Torrent"));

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
