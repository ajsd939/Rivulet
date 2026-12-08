#pragma once

#include "torrent_client/transfer_engine.h"

#include <QMainWindow>
#include <QHash>
#include <QMap>
#include <QVariantMap>

class QDragEnterEvent;
class QDropEvent;
class QLabel;
class QLineEdit;
class QListWidget;
class QTabWidget;
class QTableWidget;

namespace torrent_client {

class MainWindow final : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

    void addMagnetUri(const QString& uri);
    void addTorrentPath(const QString& filePath);

protected:
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private slots:
    void updateTransfer(const TransferSnapshot& transfer);
    void confirmRemove(quint64 id);

private:
    void addMagnetDialog();
    void addTorrentFile();
    void pauseSelected();
    void removeSelected();
    void showTransferContextMenu(const QPoint& position);
    void showPreferences();
    void showColumnMenu(const QPoint& position);
    void applyPreferences();
    void applyTransferFilter();
    void updateCategoryCounts();
    void updateSelectedDetails();
    void updateAggregateRates();
    void restoreTransfers();
    void persistTransfers();
    void restoreWindowState();
    void saveWindowState();

    TransferEngine m_engine;
    QTableWidget* m_table = nullptr;
    QListWidget* m_categories = nullptr;
    QLineEdit* m_filter = nullptr;
    QHash<QString, QLabel*> m_detailValues;
    QLabel* m_downloadRateLabel = nullptr;
    QLabel* m_uploadRateLabel = nullptr;
    QHash<quint64, int> m_rowById;
    QHash<quint64, TransferSnapshot> m_transferSnapshots;
    QMap<quint64, QVariantMap> m_savedTransfers;
};

}
