#pragma once

#include "torrent_client/transfer_engine.h"

#include <QMainWindow>
#include <QHash>
#include <QMap>
#include <QVariantMap>

class QDragEnterEvent;
class QDropEvent;
class QLineEdit;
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

private:
    void addMagnetDialog();
    void addTorrentFile();
    void pauseSelected();
    void removeSelected();
    void showPreferences();
    void showColumnMenu(const QPoint& position);
    void applyPreferences();
    void updateTransfer(const TransferSnapshot& transfer);
    void restoreTransfers();
    void persistTransfers();
    void restoreWindowState();
    void saveWindowState();

    TransferEngine m_engine;
    QTableWidget* m_table = nullptr;
    QLineEdit* m_filter = nullptr;
    QHash<quint64, int> m_rowById;
    QMap<quint64, QVariantMap> m_savedTransfers;
};

}
