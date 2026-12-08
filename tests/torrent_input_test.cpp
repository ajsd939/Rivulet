#include <QAction>
#include <QColor>
#include <QFile>
#include <QHeaderView>
#include <QImage>
#include <QListWidget>
#include <QMenu>
#include <QSettings>
#include <QTabWidget>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QtTest>

#include "torrent_client/main_window.h"

#include <cstddef>
#include <cstdint>

#include <libtorrent/load_torrent.hpp>
#include <libtorrent/magnet_uri.hpp>

class TorrentInputTest final : public QObject
{
    Q_OBJECT

private slots:
    void parsesMagnetUri()
    {
        const QString uri = QStringLiteral(
            "magnet:?xt=urn:btih:0123456789012345678901234567890123456789&dn=sample");
        lt::error_code error;
        const lt::add_torrent_params params = lt::parse_magnet_uri(uri.toStdString(), error);

        QVERIFY(!error);
        QCOMPARE(params.info_hashes.get_best().to_string().size(), std::size_t(20));
    }

    void rejectsMalformedMagnetUri()
    {
        lt::error_code error;
        lt::parse_magnet_uri("https://example.test/not-a-magnet", error);
        QVERIFY(bool(error));
    }

    void parsesTorrentFile()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.filePath(QStringLiteral("sample.torrent"));

        QByteArray metainfo("d4:infod6:lengthi1e4:name4:test12:piece lengthi16384e6:pieces20:");
        metainfo.append(QByteArray(20, 'x'));
        metainfo.append("ee");
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(metainfo), qint64(metainfo.size()));
        file.close();

        lt::error_code error;
        const lt::add_torrent_params params = lt::load_torrent_file(
            path.toStdString(), error, lt::load_torrent_limits{});
        QVERIFY(!error);
        QVERIFY(params.ti);
        QCOMPARE(QString::fromStdString(params.ti->name()), QStringLiteral("test"));
        QCOMPARE(params.ti->total_size(), std::int64_t(1));
    }

    void rejectsMalformedTorrentFile()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.filePath(QStringLiteral("broken.torrent"));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write("not metainfo"), qint64(12));
        file.close();

        lt::error_code error;
        lt::load_torrent_file(path.toStdString(), error, lt::load_torrent_limits{});
        QVERIFY(bool(error));
    }

    void mainWindowAppliesAppearancePreferences()
    {
        QCoreApplication::setOrganizationName(QStringLiteral("TorrentClientTests"));
        QCoreApplication::setApplicationName(QStringLiteral("TorrentClientTests"));
        QSettings settings;
        settings.remove(QStringLiteral("appearance/theme"));
        settings.remove(QStringLiteral("appearance/compact"));
        settings.remove(QStringLiteral("queue/items"));

        {
            torrent_client::MainWindow window;
            const auto* table = window.findChild<QTableWidget*>();
            QVERIFY(table);
            QCOMPARE(table->columnCount(), 11);
            QVERIFY(table->horizontalHeader()->sectionsMovable());
            QCOMPARE(table->verticalHeader()->defaultSectionSize(), 32);
            QVERIFY(window.findChild<QListWidget*>(QStringLiteral("transferCategories")));
            QCOMPARE(window.findChild<QListWidget*>()->count(), 7);
            QCOMPARE(window.findChild<QTabWidget*>()->count(), 1);
            QVERIFY(window.styleSheet().contains(QStringLiteral("border-radius: 0px")));
            QVERIFY(window.styleSheet().contains(QStringLiteral("#202124")));
        }

        settings.setValue(QStringLiteral("appearance/theme"), QStringLiteral("light"));
        settings.setValue(QStringLiteral("appearance/compact"), true);
        {
            torrent_client::MainWindow window;
            const auto* table = window.findChild<QTableWidget*>();
            QVERIFY(table);
            QCOMPARE(table->verticalHeader()->defaultSectionSize(), 24);
            QVERIFY(window.styleSheet().contains(QStringLiteral("#e7e8eb")));
        }
        settings.remove(QStringLiteral("appearance/theme"));
        settings.remove(QStringLiteral("appearance/compact"));
        settings.clear();
    }

    void selectionHighlightsWholeTorrentRow()
    {
        QCoreApplication::setOrganizationName(QStringLiteral("TorrentClientTests"));
        QCoreApplication::setApplicationName(QStringLiteral("TorrentClientTests"));
        QSettings().clear();

        torrent_client::MainWindow window;
        auto* table = window.findChild<QTableWidget*>(QStringLiteral("transferTable"));
        QVERIFY(table);
        table->insertRow(0);
        for (int column = 0; column < table->columnCount(); ++column) {
            table->setItem(0, column, new QTableWidgetItem(QStringLiteral("sample")));
        }

        window.show();
        QCoreApplication::processEvents();
        table->selectRow(0);
        QCoreApplication::processEvents();

        const QColor selectionFill = table->property("selectionFill").value<QColor>();
        QVERIFY(selectionFill.isValid());
        const QRect rowRect = table->visualItemRect(table->item(0, 0));
        const QImage rendered = table->viewport()->grab().toImage();
        QCOMPARE(rendered.pixelColor(rendered.width() - 8, rowRect.center().y()), selectionFill);
        QVERIFY(rendered.pixelColor(0, rowRect.top() + 2) != selectionFill);
    }

    void transferContextMenuOffersStopSeeding()
    {
        QCoreApplication::setOrganizationName(QStringLiteral("TorrentClientTests"));
        QCoreApplication::setApplicationName(QStringLiteral("TorrentClientTests"));
        QSettings().clear();

        torrent_client::MainWindow window;
        auto* table = window.findChild<QTableWidget*>(QStringLiteral("transferTable"));
        QVERIFY(table);
        table->insertRow(0);
        auto* nameItem = new QTableWidgetItem(QStringLiteral("sample"));
        nameItem->setData(Qt::UserRole, QVariant::fromValue<quint64>(42));
        table->setItem(0, 0, nameItem);

        window.show();
        table->doItemsLayout();
        const QPoint contextPosition = table->visualItemRect(nameItem).center();
        bool menuFound = false;
        bool stopSeedingFound = false;
        bool stopSeedingEnabled = true;
        bool removeFound = false;
        QVERIFY(QMetaObject::invokeMethod(table, "customContextMenuRequested",
            Qt::DirectConnection, Q_ARG(QPoint, contextPosition)));
        auto* menu = window.findChild<QMenu*>(QStringLiteral("transferContextMenu"));
        if (menu) {
            menuFound = true;
            const auto* stopSeeding = menu->findChild<QAction*>(
                QStringLiteral("stopSeedingAction"));
            stopSeedingFound = stopSeeding != nullptr;
            stopSeedingEnabled = stopSeeding && stopSeeding->isEnabled();
            removeFound = menu->findChild<QAction*>(
                QStringLiteral("removeTorrentAction")) != nullptr;
            menu->close();
        }
        QVERIFY(menuFound);
        QVERIFY(stopSeedingFound);
        QVERIFY(!stopSeedingEnabled);
        QVERIFY(removeFound);
    }
};

QTEST_MAIN(TorrentInputTest)
#include "torrent_input_test.moc"
