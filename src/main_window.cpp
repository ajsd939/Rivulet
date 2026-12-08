#include "torrent_client/main_window.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMimeData>
#include <QProgressBar>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QToolBar>
#include <QUrl>
#include <QVBoxLayout>
#include <QWidget>

namespace torrent_client {
namespace {

constexpr int kColumnCount = 8;

QString bytesText(qint64 bytes)
{
    if (bytes < 0) {
        return QStringLiteral("N/A");
    }
    constexpr qint64 kib = 1024;
    constexpr qint64 mib = kib * 1024;
    constexpr qint64 gib = mib * 1024;
    if (bytes >= gib) {
        return QStringLiteral("%1 GiB").arg(static_cast<double>(bytes) / gib, 0, 'f', 1);
    }
    if (bytes >= mib) {
        return QStringLiteral("%1 MiB").arg(static_cast<double>(bytes) / mib, 0, 'f', 1);
    }
    if (bytes >= kib) {
        return QStringLiteral("%1 KiB").arg(static_cast<double>(bytes) / kib, 0, 'f', 1);
    }
    return QStringLiteral("%1 B").arg(bytes);
}

QString rateText(qint64 bytesPerSecond)
{
    return QStringLiteral("%1/s").arg(bytesText(bytesPerSecond));
}

QString etaText(qint64 seconds)
{
    if (seconds < 0) {
        return QStringLiteral("N/A");
    }
    const qint64 hours = seconds / 3600;
    const qint64 minutes = (seconds % 3600) / 60;
    if (hours > 0) {
        return QStringLiteral("%1h %2m").arg(hours).arg(minutes);
    }
    if (minutes > 0) {
        return QStringLiteral("%1m %2s").arg(minutes).arg(seconds % 60);
    }
    return QStringLiteral("%1s").arg(seconds);
}

QString defaultSavePath()
{
    QSettings settings;
    const QString configured = settings.value(QStringLiteral("downloads/path")).toString();
    if (!configured.isEmpty()) {
        return configured;
    }
    const QString downloads = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    return downloads.isEmpty()
        ? QDir::homePath() + QStringLiteral("/Downloads")
        : downloads;
}

QTableWidgetItem* itemFor(const QString& text, Qt::Alignment alignment = Qt::AlignVCenter)
{
    auto* item = new QTableWidgetItem(text);
    item->setTextAlignment(alignment | Qt::AlignLeft);
    item->setFlags(item->flags() & ~Qt::ItemIsEditable);
    return item;
}

}

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent)
{
    setWindowTitle(QStringLiteral("Torrent"));
    setMinimumSize(760, 460);
    setAcceptDrops(true);

    auto* central = new QWidget(this);
    auto* layout = new QVBoxLayout(central);
    layout->setContentsMargins(24, 20, 24, 14);
    layout->setSpacing(14);

    auto* heading = new QHBoxLayout;
    auto* titleStack = new QVBoxLayout;
    auto* title = new QLabel(QStringLiteral("Torrent"), central);
    title->setObjectName(QStringLiteral("pageTitle"));
    auto* subtitle = new QLabel(QStringLiteral("A quiet place for your downloads"), central);
    subtitle->setObjectName(QStringLiteral("subtleText"));
    titleStack->addWidget(title);
    titleStack->addWidget(subtitle);
    heading->addLayout(titleStack);
    heading->addStretch();

    auto* addMagnet = new QPushButton(QStringLiteral("Add link"), central);
    addMagnet->setObjectName(QStringLiteral("primaryButton"));
    auto* addFile = new QPushButton(QStringLiteral("Open torrent"), central);
    auto* preferences = new QPushButton(QStringLiteral("Preferences"), central);
    heading->addWidget(addMagnet);
    heading->addWidget(addFile);
    heading->addWidget(preferences);
    layout->addLayout(heading);

    auto* toolbar = new QToolBar(QStringLiteral("Transfers"), central);
    toolbar->setMovable(false);
    toolbar->setToolButtonStyle(Qt::ToolButtonTextOnly);
    QAction* pauseAction = toolbar->addAction(QStringLiteral("Pause / resume"));
    QAction* removeAction = toolbar->addAction(QStringLiteral("Remove"));
    m_filter = new QLineEdit(central);
    m_filter->setPlaceholderText(QStringLiteral("Filter transfers"));
    m_filter->setClearButtonEnabled(true);
    m_filter->setMaximumWidth(260);
    toolbar->addSeparator();
    toolbar->addWidget(m_filter);
    layout->addWidget(toolbar);

    m_table = new QTableWidget(0, kColumnCount, central);
    m_table->setHorizontalHeaderLabels({
        QStringLiteral("Name"), QStringLiteral("Status"), QStringLiteral("Progress"),
        QStringLiteral("Size"), QStringLiteral("Down"), QStringLiteral("Up"),
        QStringLiteral("Seeds"), QStringLiteral("ETA")
    });
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setShowGrid(false);
    m_table->verticalHeader()->hide();
    m_table->horizontalHeader()->setStretchLastSection(false);
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionsMovable(true);
    m_table->horizontalHeader()->setContextMenuPolicy(Qt::CustomContextMenu);
    m_table->setAlternatingRowColors(true);
    layout->addWidget(m_table, 1);

    auto* hint = new QLabel(QStringLiteral("Drop a magnet link or .torrent file anywhere in this window"), central);
    hint->setObjectName(QStringLiteral("subtleText"));
    hint->setAlignment(Qt::AlignCenter);
    layout->addWidget(hint);

    setCentralWidget(central);
    statusBar()->showMessage(QStringLiteral("Ready"));

    connect(addMagnet, &QPushButton::clicked, this, &MainWindow::addMagnetDialog);
    connect(addFile, &QPushButton::clicked, this, &MainWindow::addTorrentFile);
    connect(preferences, &QPushButton::clicked, this, &MainWindow::showPreferences);
    connect(pauseAction, &QAction::triggered, this, &MainWindow::pauseSelected);
    connect(removeAction, &QAction::triggered, this, &MainWindow::removeSelected);
    connect(m_filter, &QLineEdit::textChanged, this, [this](const QString& text) {
        const QString needle = text.trimmed();
        for (int row = 0; row < m_table->rowCount(); ++row) {
            const bool matches = m_table->item(row, 0)->text().contains(
                needle, Qt::CaseInsensitive);
            m_table->setRowHidden(row, !matches);
        }
    });
    connect(m_table->horizontalHeader(), &QHeaderView::customContextMenuRequested,
        this, &MainWindow::showColumnMenu);
    connect(&m_engine, &TransferEngine::transferUpdated,
        this, &MainWindow::updateTransfer);
    connect(&m_engine, &TransferEngine::transferAdded, this,
        [this](quint64 id, const QString& input, const QString& savePath, bool isMagnet) {
            m_savedTransfers.insert(id, {
                {QStringLiteral("input"), input},
                {QStringLiteral("savePath"), savePath},
                {QStringLiteral("isMagnet"), isMagnet}
            });
            persistTransfers();
        });
    connect(&m_engine, &TransferEngine::transferRemoved, this, [this](quint64 id) {
        if (m_savedTransfers.remove(id) > 0) {
            persistTransfers();
        }
        const auto rowIt = m_rowById.find(id);
        if (rowIt != m_rowById.end()) {
            const int row = rowIt.value();
            m_rowById.erase(rowIt);
            m_table->removeRow(row);
            for (auto it = m_rowById.begin(); it != m_rowById.end(); ++it) {
                if (it.value() > row) {
                    it.value() -= 1;
                }
            }
        }
    });
    connect(&m_engine, &TransferEngine::errorOccurred, this, [this](const QString& message) {
        statusBar()->showMessage(message, 8000);
    });

    restoreWindowState();
    applyPreferences();
    restoreTransfers();
}

MainWindow::~MainWindow()
{
    saveWindowState();
}

void MainWindow::addMagnetDialog()
{
    bool accepted = false;
    const QString uri = QInputDialog::getText(this, QStringLiteral("Add magnet link"),
        QStringLiteral("Magnet URI"), QLineEdit::Normal, QString(), &accepted).trimmed();
    if (!accepted || uri.isEmpty()) {
        return;
    }
    addMagnetUri(uri);
}

void MainWindow::addTorrentFile()
{
    const QString filePath = QFileDialog::getOpenFileName(this, QStringLiteral("Open torrent"),
        QDir::homePath(), QStringLiteral("Torrent files (*.torrent)"));
    if (filePath.isEmpty()) {
        return;
    }
    addTorrentPath(filePath);
}

void MainWindow::addMagnetUri(const QString& uri)
{
    m_engine.addMagnet(uri, defaultSavePath());
}

void MainWindow::addTorrentPath(const QString& filePath)
{
    m_engine.addTorrentFile(filePath, defaultSavePath());
}

void MainWindow::pauseSelected()
{
    const int row = m_table->currentRow();
    if (row < 0) {
        return;
    }
    const quint64 id = m_table->item(row, 0)->data(Qt::UserRole).toULongLong();
    const QString state = m_table->item(row, 1)->text();
    if (state == QStringLiteral("Paused")) {
        m_engine.resume(id);
    } else {
        m_engine.pause(id);
    }
}

void MainWindow::removeSelected()
{
    const int row = m_table->currentRow();
    if (row >= 0) {
        m_engine.remove(m_table->item(row, 0)->data(Qt::UserRole).toULongLong());
    }
}

void MainWindow::showPreferences()
{
    QSettings settings;
    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("Preferences"));
    auto* form = new QFormLayout(&dialog);

    auto* theme = new QComboBox(&dialog);
    theme->addItem(QStringLiteral("Dark graphite"), QStringLiteral("graphite"));
    theme->addItem(QStringLiteral("Light gray"), QStringLiteral("light"));
    theme->setCurrentIndex(theme->findData(settings.value(
        QStringLiteral("appearance/theme"), QStringLiteral("graphite"))));

    auto* compact = new QCheckBox(QStringLiteral("Use compact rows"), &dialog);
    compact->setChecked(settings.value(QStringLiteral("appearance/compact"), false).toBool());

    auto* savePath = new QLineEdit(defaultSavePath(), &dialog);
    auto* browse = new QPushButton(QStringLiteral("Browse..."), &dialog);
    auto* pathRow = new QHBoxLayout;
    pathRow->addWidget(savePath, 1);
    pathRow->addWidget(browse);

    auto* downloadLimit = new QSpinBox(&dialog);
    downloadLimit->setRange(0, 1000000);
    downloadLimit->setSuffix(QStringLiteral(" KiB/s"));
    downloadLimit->setSpecialValueText(QStringLiteral("Unlimited"));
    downloadLimit->setValue(settings.value(QStringLiteral("limits/download"), 0).toInt());

    auto* uploadLimit = new QSpinBox(&dialog);
    uploadLimit->setRange(0, 1000000);
    uploadLimit->setSuffix(QStringLiteral(" KiB/s"));
    uploadLimit->setSpecialValueText(QStringLiteral("Unlimited"));
    uploadLimit->setValue(settings.value(QStringLiteral("limits/upload"), 0).toInt());

    form->addRow(QStringLiteral("Appearance"), theme);
    form->addRow(QString(), compact);
    form->addRow(QStringLiteral("Download folder"), pathRow);
    form->addRow(QStringLiteral("Download limit"), downloadLimit);
    form->addRow(QStringLiteral("Upload limit"), uploadLimit);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    form->addRow(buttons);
    connect(browse, &QPushButton::clicked, &dialog, [this, savePath] {
        const QString path = QFileDialog::getExistingDirectory(this,
            QStringLiteral("Choose download folder"), savePath->text());
        if (!path.isEmpty()) {
            savePath->setText(path);
        }
    });
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    settings.setValue(QStringLiteral("appearance/theme"), theme->currentData());
    settings.setValue(QStringLiteral("appearance/compact"), compact->isChecked());
    settings.setValue(QStringLiteral("downloads/path"), savePath->text());
    settings.setValue(QStringLiteral("limits/download"), downloadLimit->value());
    settings.setValue(QStringLiteral("limits/upload"), uploadLimit->value());
    applyPreferences();
    m_engine.setDownloadLimit(static_cast<qint64>(downloadLimit->value()) * 1024);
    m_engine.setUploadLimit(static_cast<qint64>(uploadLimit->value()) * 1024);
}

void MainWindow::showColumnMenu(const QPoint& position)
{
    QMenu menu(this);
    const QStringList labels = {
        QStringLiteral("Name"), QStringLiteral("Status"), QStringLiteral("Progress"),
        QStringLiteral("Size"), QStringLiteral("Down"), QStringLiteral("Up"),
        QStringLiteral("Seeds"), QStringLiteral("ETA")
    };
    for (int column = 0; column < kColumnCount; ++column) {
        auto* action = menu.addAction(labels.at(column));
        action->setCheckable(true);
        action->setChecked(!m_table->isColumnHidden(column));
        action->setEnabled(column != 0);
        connect(action, &QAction::toggled, this, [this, column](bool visible) {
            m_table->setColumnHidden(column, !visible);
        });
    }
    menu.exec(m_table->horizontalHeader()->mapToGlobal(position));
}

void MainWindow::applyPreferences()
{
    QSettings settings;
    const bool light = settings.value(QStringLiteral("appearance/theme"),
                            QStringLiteral("graphite")).toString() == QStringLiteral("light");
    const bool compact = settings.value(QStringLiteral("appearance/compact"), false).toBool();

    if (light) {
        setStyleSheet(QStringLiteral(
            "QMainWindow, QDialog, QWidget { background: #e7e8eb; color: #24262a; }"
            "QTableWidget { background: #f0f1f3; alternate-background-color: #e9eaed; "
            "selection-background-color: #d3d9e3; border: 1px solid #d2d4d8; }"
            "QHeaderView::section { background: #e1e2e5; color: #555a62; border: none; "
            "padding: 8px; border-bottom: 1px solid #cdd0d5; }"
            "QPushButton, QToolBar { background: #e1e2e5; border: 1px solid #cdd0d5; "
            "border-radius: 6px; padding: 7px 12px; }"
            "QPushButton:hover { background: #d9dce1; }"
            "QPushButton#primaryButton { background: #394d66; color: white; border: none; }"
            "QLineEdit, QComboBox, QSpinBox { background: #f6f7f8; border: 1px solid #cdd0d5; "
            "border-radius: 5px; padding: 6px; }"
            "QProgressBar { background: #d8dbe0; border: none; border-radius: 3px; "
            "text-align: center; }"
            "QProgressBar::chunk { background: #647d9e; border-radius: 3px; }"
            "QLabel#pageTitle { font-size: 22px; font-weight: 600; }"
            "QLabel#subtleText { color: #777d87; }"));
    } else {
        setStyleSheet(QStringLiteral(
            "QMainWindow, QDialog, QWidget { background: #202124; color: #e6e8eb; }"
            "QTableWidget { background: #25272a; alternate-background-color: #292b2e; "
            "selection-background-color: #3a414c; border: 1px solid #383a3f; }"
            "QHeaderView::section { background: #292b2e; color: #aeb3bc; border: none; "
            "padding: 8px; border-bottom: 1px solid #383a3f; }"
            "QPushButton, QToolBar { background: #2b2d31; border: 1px solid #3c3e43; "
            "border-radius: 6px; padding: 7px 12px; }"
            "QPushButton:hover { background: #34373c; }"
            "QPushButton#primaryButton { background: #667d9a; color: #101317; border: none; }"
            "QLineEdit, QComboBox, QSpinBox { background: #292b2e; border: 1px solid #3c3e43; "
            "border-radius: 5px; padding: 6px; }"
            "QProgressBar { background: #34363a; border: none; border-radius: 3px; "
            "text-align: center; }"
            "QProgressBar::chunk { background: #8299b5; border-radius: 3px; }"
            "QLabel#pageTitle { font-size: 22px; font-weight: 600; }"
            "QLabel#subtleText { color: #969ba4; }"));
    }
    m_table->verticalHeader()->setDefaultSectionSize(compact ? 28 : 38);
    m_table->horizontalHeader()->setDefaultSectionSize(compact ? 74 : 92);

    const qint64 downloadLimit = settings.value(QStringLiteral("limits/download"), 0).toLongLong();
    const qint64 uploadLimit = settings.value(QStringLiteral("limits/upload"), 0).toLongLong();
    m_engine.setDownloadLimit(downloadLimit * 1024);
    m_engine.setUploadLimit(uploadLimit * 1024);
}

void MainWindow::updateTransfer(const TransferSnapshot& transfer)
{
    int row = m_rowById.value(transfer.id, -1);
    if (row < 0) {
        row = m_table->rowCount();
        m_table->insertRow(row);
        m_rowById.insert(transfer.id, row);
        for (int column = 0; column < kColumnCount; ++column) {
            m_table->setItem(row, column, itemFor(QString()));
        }
        m_table->item(row, 0)->setData(Qt::UserRole, QVariant::fromValue(transfer.id));
        m_table->setCellWidget(row, 2, new QProgressBar(m_table));
    }

    m_table->item(row, 0)->setText(transfer.name);
    m_table->item(row, 1)->setText(transfer.state);
    auto* progress = qobject_cast<QProgressBar*>(m_table->cellWidget(row, 2));
    progress->setRange(0, 100);
    progress->setValue(transfer.progressPercent);
    progress->setFormat(QStringLiteral("%1%").arg(transfer.progressPercent));
    m_table->item(row, 3)->setText(bytesText(transfer.totalBytes));
    m_table->item(row, 4)->setText(rateText(transfer.downloadBytesPerSecond));
    m_table->item(row, 5)->setText(rateText(transfer.uploadBytesPerSecond));
    m_table->item(row, 6)->setText(QStringLiteral("%1 / %2").arg(transfer.seeds).arg(transfer.peers));
    m_table->item(row, 7)->setText(etaText(transfer.etaSeconds));
    m_table->setRowHidden(row, !transfer.name.contains(m_filter->text().trimmed(), Qt::CaseInsensitive));
}

void MainWindow::restoreTransfers()
{
    QSettings settings;
    const QVariantList saved = settings.value(QStringLiteral("queue/items")).toList();
    QVariantList validEntries;
    for (const QVariant& value : saved) {
        const QVariantMap entry = value.toMap();
        const QString input = entry.value(QStringLiteral("input")).toString();
        const QString storedPath = entry.value(QStringLiteral("savePath")).toString();
        const QString savePath = storedPath.isEmpty() ? defaultSavePath() : storedPath;
        const bool isMagnet = entry.value(QStringLiteral("isMagnet")).toBool();
        if (input.isEmpty() || (!isMagnet && !QFileInfo(input).isFile())) {
            statusBar()->showMessage(QStringLiteral("A saved torrent file is missing."), 8000);
            continue;
        }

        validEntries.append(entry);
        if (isMagnet) {
            m_engine.addMagnet(input, savePath);
        } else {
            m_engine.addTorrentFile(input, savePath);
        }
    }

    if (validEntries.size() != saved.size()) {
        settings.setValue(QStringLiteral("queue/items"), validEntries);
    }
}

void MainWindow::persistTransfers()
{
    QVariantList items;
    for (auto it = m_savedTransfers.cbegin(); it != m_savedTransfers.cend(); ++it) {
        items.append(it.value());
    }
    QSettings().setValue(QStringLiteral("queue/items"), items);
}

void MainWindow::restoreWindowState()
{
    QSettings settings;
    restoreGeometry(settings.value(QStringLiteral("window/geometry")).toByteArray());
    const QByteArray headerState = settings.value(QStringLiteral("window/tableHeader")).toByteArray();
    if (!headerState.isEmpty()) {
        m_table->horizontalHeader()->restoreState(headerState);
    }
}

void MainWindow::saveWindowState()
{
    QSettings settings;
    settings.setValue(QStringLiteral("window/geometry"), saveGeometry());
    settings.setValue(QStringLiteral("window/tableHeader"), m_table->horizontalHeader()->saveState());
}

void MainWindow::dragEnterEvent(QDragEnterEvent* event)
{
    if (event->mimeData()->hasUrls() || event->mimeData()->hasText()) {
        event->acceptProposedAction();
    }
}

void MainWindow::dropEvent(QDropEvent* event)
{
    if (event->mimeData()->hasUrls()) {
        for (const QUrl& url : event->mimeData()->urls()) {
            if (url.isLocalFile() && url.toLocalFile().endsWith(
                    QStringLiteral(".torrent"), Qt::CaseInsensitive)) {
                addTorrentPath(url.toLocalFile());
            } else if (url.scheme() == QStringLiteral("magnet")) {
                addMagnetUri(url.toString());
            }
        }
        event->acceptProposedAction();
    } else if (event->mimeData()->hasText()
        && event->mimeData()->text().trimmed().startsWith(QStringLiteral("magnet:?"))) {
        addMagnetUri(event->mimeData()->text().trimmed());
        event->acceptProposedAction();
    }
}

}
