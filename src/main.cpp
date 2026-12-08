#include <QApplication>
#include <QFileInfo>

#include "torrent_client/main_window.h"

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("TorrentClient"));
    QCoreApplication::setApplicationName(QStringLiteral("Torrent"));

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
