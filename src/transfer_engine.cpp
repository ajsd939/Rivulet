#include "torrent_client/transfer_engine.h"

#include <QMetaObject>
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QTimer>

#include <libtorrent/alert.hpp>
#include <libtorrent/alert_types.hpp>
#include <libtorrent/add_torrent_params.hpp>
#include <libtorrent/load_torrent.hpp>
#include <libtorrent/magnet_uri.hpp>
#include <libtorrent/session.hpp>
#include <libtorrent/settings_pack.hpp>
#include <libtorrent/torrent_handle.hpp>
#include <libtorrent/torrent_flags.hpp>
#include <libtorrent/torrent_status.hpp>

#include <algorithm>
#include <cstdint>
#include <limits>
#include <map>
#include <memory>
#include <exception>
#include <string>
#include <utility>
#include <vector>

namespace torrent_client {
namespace {

QString hashKey(const lt::info_hash_t& hashes)
{
    const std::string hash = hashes.get_best().to_string();
    return QString::fromLatin1(hash.data(), static_cast<qsizetype>(hash.size()));
}

QString stateName(lt::torrent_status::state_t state)
{
    switch (state) {
    case lt::torrent_status::checking_files:
    case lt::torrent_status::checking_resume_data:
        return QStringLiteral("Checking");
    case lt::torrent_status::downloading_metadata:
        return QStringLiteral("Fetching metadata");
    case lt::torrent_status::downloading:
        return QStringLiteral("Downloading");
    case lt::torrent_status::finished:
        return QStringLiteral("Finished");
    case lt::torrent_status::seeding:
        return QStringLiteral("Seeding");
    }
    return QStringLiteral("Queued");
}

class EngineWorker final : public QObject
{
    Q_OBJECT

public:
    explicit EngineWorker(QObject* parent = nullptr)
        : QObject(parent)
    {
    }

public slots:
    void initialize()
    {
        lt::settings_pack settings;
        settings.set_bool(lt::settings_pack::enable_dht, true);
        settings.set_bool(lt::settings_pack::enable_lsd, true);
        settings.set_bool(lt::settings_pack::enable_upnp, true);
        settings.set_bool(lt::settings_pack::enable_natpmp, true);
        const auto alertMask = lt::alert_category::error
            | lt::alert_category::status
            | lt::alert_category::storage;
        settings.set_int(lt::settings_pack::alert_mask,
            static_cast<int>(static_cast<std::uint32_t>(alertMask)));
        try {
            m_session = std::make_unique<lt::session>(settings);
        } catch (const std::exception& error) {
            emit errorOccurred(QStringLiteral("Could not start BitTorrent session: %1")
                                   .arg(QString::fromLocal8Bit(error.what())));
            return;
        }

        m_timer = new QTimer(this);
        m_timer->setInterval(250);
        connect(m_timer, &QTimer::timeout, this, &EngineWorker::refresh);
        m_timer->start();
    }

    void addMagnet(const QString& uri, const QString& savePath)
    {
        lt::error_code error;
        lt::add_torrent_params params = lt::parse_magnet_uri(uri.toStdString(), error);
        if (error) {
            emit errorOccurred(QStringLiteral("Invalid magnet link: %1")
                                   .arg(QString::fromStdString(error.message())));
            return;
        }

        params.save_path = savePath.toStdString();
        queueTorrent(std::move(params), QStringLiteral("Fetching metadata"), uri, savePath, true);
    }

    void addTorrentFile(const QString& filePath, const QString& savePath)
    {
        lt::error_code error;
        lt::add_torrent_params params = lt::load_torrent_file(
            filePath.toStdString(), error, lt::load_torrent_limits{});
        if (error) {
            emit errorOccurred(QStringLiteral("Could not read torrent file: %1")
                                   .arg(QString::fromStdString(error.message())));
            return;
        }

        params.save_path = savePath.toStdString();
        queueTorrent(std::move(params), QFileInfo(filePath).completeBaseName(),
            filePath, savePath, false);
    }

    void pause(quint64 id)
    {
        const auto it = m_transfers.find(id);
        if (it != m_transfers.end() && it->second.handle.is_valid()) {
            it->second.handle.pause();
        }
    }

    void resume(quint64 id)
    {
        const auto it = m_transfers.find(id);
        if (it != m_transfers.end() && it->second.handle.is_valid()) {
            it->second.handle.resume();
        }
    }

    void remove(quint64 id, bool deleteFiles)
    {
        const auto it = m_transfers.find(id);
        if (it == m_transfers.end()) {
            return;
        }
        if (it->second.handle.is_valid()) {
            const lt::remove_flags_t flags = deleteFiles
                ? lt::session_handle::delete_files : lt::remove_flags_t{};
            m_session->remove_torrent(it->second.handle, flags);
        }
        m_hashToId.remove(it->second.hash);
        m_transfers.erase(it);
        emit transferRemoved(id);
    }

    void setDownloadLimit(qint64 bytesPerSecond)
    {
        if (m_session) {
            lt::settings_pack settings;
            settings.set_int(lt::settings_pack::download_rate_limit,
                static_cast<int>(std::clamp<qint64>(
                    bytesPerSecond, 0, std::numeric_limits<int>::max())));
            m_session->apply_settings(settings);
        }
    }

    void setUploadLimit(qint64 bytesPerSecond)
    {
        if (m_session) {
            lt::settings_pack settings;
            settings.set_int(lt::settings_pack::upload_rate_limit,
                static_cast<int>(std::clamp<qint64>(
                    bytesPerSecond, 0, std::numeric_limits<int>::max())));
            m_session->apply_settings(settings);
        }
    }

    void shutdown()
    {
        if (m_timer) {
            m_timer->stop();
        }
        m_transfers.clear();
        m_hashToId.clear();
        m_session.reset();
    }

signals:
    void transferAdded(quint64 id, const QString& input, const QString& savePath, bool isMagnet);
    void transferUpdated(const torrent_client::TransferSnapshot& transfer);
    void transferRemoved(quint64 id);
    void errorOccurred(const QString& message);

private:
    struct TransferEntry
    {
        QString hash;
        QString source;
        QString savePath;
        lt::torrent_handle handle;
    };

    void queueTorrent(lt::add_torrent_params params, const QString& source,
        const QString& input, const QString& savePath, bool isMagnet)
    {
        if (!m_session) {
            emit errorOccurred(QStringLiteral("BitTorrent session is not available."));
            return;
        }
        if (!QDir().mkpath(QString::fromStdString(params.save_path))) {
            emit errorOccurred(QStringLiteral("Could not create download folder."));
            return;
        }
        const QString hash = hashKey(params.info_hashes);
        if (m_hashToId.contains(hash)) {
            emit errorOccurred(QStringLiteral("This torrent is already in the list."));
            return;
        }

        const quint64 id = ++m_nextId;
        m_hashToId.insert(hash, id);
        m_transfers.emplace(id, TransferEntry{hash, source, savePath, {}});
        emit transferAdded(id, input, savePath, isMagnet);
        m_session->async_add_torrent(std::move(params));
    }

    void refresh()
    {
        if (!m_session) {
            return;
        }
        std::vector<lt::alert*> alerts;
        m_session->pop_alerts(&alerts);
        for (const lt::alert* alert : alerts) {
            if (const auto* added = lt::alert_cast<lt::add_torrent_alert>(alert)) {
                const auto it = m_hashToId.constFind(hashKey(added->params.info_hashes));
                if (it == m_hashToId.cend()) {
                    continue;
                }
                const quint64 id = it.value();
                if (added->error) {
                    emit errorOccurred(QStringLiteral("Could not add torrent: %1")
                                           .arg(QString::fromStdString(added->error.message())));
                    m_transfers.erase(id);
                    m_hashToId.remove(it.key());
                    emit transferRemoved(id);
                    continue;
                }
                const auto transfer = m_transfers.find(id);
                if (transfer != m_transfers.end()) {
                    transfer->second.handle = added->handle;
                }
            }
        }

        for (const auto& [id, entry] : m_transfers) {
            if (!entry.handle.is_valid()) {
                TransferSnapshot pending;
                pending.id = id;
                pending.name = entry.source;
                pending.state = QStringLiteral("Fetching metadata");
                pending.savePath = entry.savePath;
                emit transferUpdated(pending);
                continue;
            }

            const lt::torrent_status status = entry.handle.status();
            TransferSnapshot snapshot;
            snapshot.id = id;
            snapshot.name = QString::fromStdString(status.name);
            if (snapshot.name.isEmpty()) {
                snapshot.name = entry.source;
            }
            snapshot.paused = static_cast<bool>(status.flags & lt::torrent_flags::paused);
            snapshot.state = snapshot.paused ? QStringLiteral("Paused") : stateName(status.state);
            snapshot.totalBytes = status.total_wanted;
            snapshot.downloadedBytes = status.total_wanted_done;
            snapshot.uploadedBytes = status.all_time_upload;
            snapshot.downloadBytesPerSecond = status.download_rate;
            snapshot.uploadBytesPerSecond = status.upload_rate;
            snapshot.shareRatio = status.all_time_download > 0
                ? static_cast<double>(status.all_time_upload) / status.all_time_download
                : -1.0;
            snapshot.progressPercent = static_cast<int>(status.progress * 100.0f);
            snapshot.seeds = status.num_seeds;
            snapshot.peers = status.num_peers;
            snapshot.savePath = QString::fromStdString(status.save_path);
            if (snapshot.downloadBytesPerSecond > 0 && snapshot.totalBytes > snapshot.downloadedBytes) {
                snapshot.etaSeconds = (snapshot.totalBytes - snapshot.downloadedBytes)
                    / snapshot.downloadBytesPerSecond;
            }
            emit transferUpdated(snapshot);
        }
    }

    std::unique_ptr<lt::session> m_session;
    QTimer* m_timer = nullptr;
    quint64 m_nextId = 0;
    QHash<QString, quint64> m_hashToId;
    std::map<quint64, TransferEntry> m_transfers;
};

}

TransferEngine::TransferEngine(QObject* parent)
    : QObject(parent)
{
    qRegisterMetaType<TransferSnapshot>();
    auto* worker = new EngineWorker;
    m_worker = worker;
    worker->moveToThread(&m_thread);
    connect(&m_thread, &QThread::started, worker, &EngineWorker::initialize);
    connect(&m_thread, &QThread::finished, worker, &QObject::deleteLater);
    connect(worker, &EngineWorker::transferUpdated, this, &TransferEngine::transferUpdated);
    connect(worker, &EngineWorker::transferAdded, this, &TransferEngine::transferAdded);
    connect(worker, &EngineWorker::transferRemoved, this, &TransferEngine::transferRemoved);
    connect(worker, &EngineWorker::errorOccurred, this, &TransferEngine::errorOccurred);
    m_thread.start();
}

TransferEngine::~TransferEngine()
{
    if (m_worker && m_thread.isRunning()) {
        QMetaObject::invokeMethod(m_worker, "shutdown", Qt::BlockingQueuedConnection);
        m_thread.quit();
        m_thread.wait();
    }
}

void TransferEngine::addMagnet(const QString& uri, const QString& savePath)
{
    QMetaObject::invokeMethod(m_worker, "addMagnet", Qt::QueuedConnection,
        Q_ARG(QString, uri), Q_ARG(QString, savePath));
}

void TransferEngine::addTorrentFile(const QString& filePath, const QString& savePath)
{
    QMetaObject::invokeMethod(m_worker, "addTorrentFile", Qt::QueuedConnection,
        Q_ARG(QString, filePath), Q_ARG(QString, savePath));
}

void TransferEngine::pause(quint64 id)
{
    QMetaObject::invokeMethod(m_worker, "pause", Qt::QueuedConnection, Q_ARG(quint64, id));
}

void TransferEngine::resume(quint64 id)
{
    QMetaObject::invokeMethod(m_worker, "resume", Qt::QueuedConnection, Q_ARG(quint64, id));
}

void TransferEngine::remove(quint64 id, bool deleteFiles)
{
    QMetaObject::invokeMethod(m_worker, "remove", Qt::QueuedConnection,
        Q_ARG(quint64, id), Q_ARG(bool, deleteFiles));
}

void TransferEngine::setDownloadLimit(qint64 bytesPerSecond)
{
    QMetaObject::invokeMethod(m_worker, "setDownloadLimit", Qt::QueuedConnection,
        Q_ARG(qint64, bytesPerSecond));
}

void TransferEngine::setUploadLimit(qint64 bytesPerSecond)
{
    QMetaObject::invokeMethod(m_worker, "setUploadLimit", Qt::QueuedConnection,
        Q_ARG(qint64, bytesPerSecond));
}

}

#include "transfer_engine.moc"
