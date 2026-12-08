#include <QAction>
#include <QAbstractButton>
#include <QColor>
#include <QFile>
#include <QHeaderView>
#include <QIcon>
#include <QImage>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QTabWidget>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTimer>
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
    void mainWindowUsesRivuletBranding()
    {
        QCoreApplication::setOrganizationName(QStringLiteral("TorrentClientTests"));
        QCoreApplication::setApplicationName(QStringLiteral("TorrentClientTests"));
        QFile iconFile(QStringLiteral(":/icons/rivulet.ico"));
        QVERIFY(iconFile.exists());
        const QIcon icon(QStringLiteral(":/icons/rivulet.ico"));
        QVERIFY(!icon.isNull());
        const QImage iconImage = icon.pixmap(QSize(256, 256)).toImage();
        QCOMPARE(iconImage.pixelColor(0, 0).alpha(), 0);
        const QColor arrowPixel = iconImage.pixelColor(128, 80);
        QVERIFY(arrowPixel.red() > 240);
        QVERIFY(arrowPixel.green() > 240);
        QVERIFY(arrowPixel.blue() > 240);

        torrent_client::MainWindow window;

        QCOMPARE(window.windowTitle(), QStringLiteral("Rivulet"));
        QVERIFY(!window.windowIcon().isNull());
    }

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

    void transferContextMenuMatchesTransferState()
    {
        QCoreApplication::setOrganizationName(QStringLiteral("TorrentClientTests"));
        QCoreApplication::setApplicationName(QStringLiteral("TorrentClientTests"));
        QSettings().clear();

        torrent_client::MainWindow window;
        auto* table = window.findChild<QTableWidget*>(QStringLiteral("transferTable"));
        QVERIFY(table);
        window.show();
        const auto hasStateSpecificStopAction =
            [&](const QString& state, const QString& expected, const QString& absent) {
                torrent_client::TransferSnapshot transfer;
                transfer.id = 42;
                transfer.name = QStringLiteral("sample");
                transfer.state = state;
                transfer.totalBytes = 100;
                transfer.progressPercent = state == QStringLiteral("Seeding") ? 100 : 50;
                if (!QMetaObject::invokeMethod(&window, "updateTransfer", Qt::DirectConnection,
                        Q_ARG(torrent_client::TransferSnapshot, transfer))) {
                    return false;
                }

                table->doItemsLayout();
                const auto* item = table->item(0, 0);
                const QPoint contextPosition = table->visualItemRect(item).center();
                if (!QMetaObject::invokeMethod(table, "customContextMenuRequested",
                        Qt::DirectConnection, Q_ARG(QPoint, contextPosition))) {
                    return false;
                }

                auto* menu = window.findChild<QMenu*>(
                    QStringLiteral("transferContextMenu"));
                if (!menu) {
                    return false;
                }
                const auto* stopAction = menu->findChild<QAction*>(expected);
                const bool matches = stopAction && stopAction->isEnabled()
                    && !menu->findChild<QAction*>(absent)
                    && menu->findChild<QAction*>(
                        QStringLiteral("removeTorrentAction"));
                menu->setAttribute(Qt::WA_DeleteOnClose, false);
                menu->close();
                delete menu;
                return matches;
            };

        QVERIFY(hasStateSpecificStopAction(QStringLiteral("Downloading"),
            QStringLiteral("stopDownloadAction"), QStringLiteral("stopSeedingAction")));
        QVERIFY(hasStateSpecificStopAction(QStringLiteral("Seeding"),
            QStringLiteral("stopSeedingAction"), QStringLiteral("stopDownloadAction")));
    }

    void removeConfirmationOffersKeepDeleteAndCancel()
    {
        QCoreApplication::setOrganizationName(QStringLiteral("TorrentClientTests"));
        QCoreApplication::setApplicationName(QStringLiteral("TorrentClientTests"));
        QSettings().clear();

        torrent_client::MainWindow window;
        bool dialogShown = false;
        bool keepChoiceFound = false;
        bool deleteChoiceFound = false;
        bool cancelIsDefaultAndEscape = false;
        QTimer::singleShot(0, &window, [&] {
            auto* dialog = window.findChild<QMessageBox*>(
                QStringLiteral("removeTorrentConfirmation"));
            if (dialog) {
                dialogShown = true;
                for (auto* button : dialog->buttons()) {
                    keepChoiceFound |= button->text() == QStringLiteral("Remove torrent only");
                    deleteChoiceFound |= button->text()
                        == QStringLiteral("Remove torrent and delete downloaded files");
                }
                auto* cancel = dialog->button(QMessageBox::Cancel);
                cancelIsDefaultAndEscape = cancel
                    && static_cast<QAbstractButton*>(dialog->defaultButton()) == cancel
                    && dialog->escapeButton() == cancel;
                if (cancel) {
                    cancel->click();
                } else {
                    dialog->reject();
                }
            } else if (auto* modal = QApplication::activeModalWidget()) {
                modal->close();
            }
        });

        QVERIFY(QMetaObject::invokeMethod(&window, "confirmRemove", Qt::DirectConnection,
            Q_ARG(quint64, quint64(42))));
        QVERIFY(dialogShown);
        QVERIFY(keepChoiceFound);
        QVERIFY(deleteChoiceFound);
        QVERIFY(cancelIsDefaultAndEscape);
    }
};

QTEST_MAIN(TorrentInputTest)
#include "torrent_input_test.moc"
