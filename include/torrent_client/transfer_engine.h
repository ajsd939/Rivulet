#pragma once

#include <QObject>
#include <QMetaType>
#include <QString>
#include <QThread>

namespace torrent_client {

struct TransferSnapshot
{
    quint64 id = 0;
    QString name;
    QString state;
    qint64 totalBytes = 0;
    qint64 downloadedBytes = 0;
    qint64 uploadedBytes = 0;
    qint64 downloadBytesPerSecond = 0;
    qint64 uploadBytesPerSecond = 0;
    qint64 etaSeconds = -1;
    double shareRatio = -1.0;
    int progressPercent = 0;
    int seeds = 0;
    int peers = 0;
    bool paused = false;
    QString savePath;
};

class TransferEngine final : public QObject
{
    Q_OBJECT

public:
    explicit TransferEngine(QObject* parent = nullptr);
    ~TransferEngine() override;

    void addMagnet(const QString& uri, const QString& savePath);
    void addTorrentFile(const QString& filePath, const QString& savePath);
    void pause(quint64 id);
    void resume(quint64 id);
    void remove(quint64 id, bool deleteFiles);
    void setDownloadLimit(qint64 bytesPerSecond);
    void setUploadLimit(qint64 bytesPerSecond);

signals:
    void transferAdded(quint64 id, const QString& input, const QString& savePath, bool isMagnet);
    void transferUpdated(const torrent_client::TransferSnapshot& transfer);
    void transferRemoved(quint64 id);
    void errorOccurred(const QString& message);

private:
    QObject* m_worker = nullptr;
    QThread m_thread;
};

}

Q_DECLARE_METATYPE(torrent_client::TransferSnapshot)
