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
#include <QFontMetrics>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QColor>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMimeData>
#include <QMessageBox>
#include <QPainter>
#include <QProgressBar>
#include <QPushButton>
#include <QSettings>
#include <QSplitter>
#include <QSpinBox>
#include <QStandardPaths>
#include <QStatusBar>
#include <QStyledItemDelegate>
#include <QTabWidget>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTableView>
#include <QToolBar>
#include <QUrl>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>

namespace torrent_client {
namespace {

constexpr int kColumnCount = 11;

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

bool matchesCategory(const TransferSnapshot& transfer, const QString& category)
{
    const bool completed = transfer.progressPercent >= 100
        || transfer.state == QStringLiteral("Finished")
        || transfer.state == QStringLiteral("Seeding");
    const bool active = transfer.downloadBytesPerSecond > 0
        || transfer.uploadBytesPerSecond > 0;

    if (category == QStringLiteral("downloading")) {
        return transfer.state == QStringLiteral("Downloading")
            || transfer.state == QStringLiteral("Fetching metadata");
    }
    if (category == QStringLiteral("seeding")) {
        return transfer.state == QStringLiteral("Seeding");
    }
    if (category == QStringLiteral("completed")) {
        return completed;
    }
    if (category == QStringLiteral("paused")) {
        return transfer.paused;
    }
    if (category == QStringLiteral("active")) {
        return active;
    }
    if (category == QStringLiteral("inactive")) {
        return !active;
    }
    return true;
}

class TransferSelectionDelegate final : public QStyledItemDelegate
{
public:
    explicit TransferSelectionDelegate(QTableWidget* table)
        : QStyledItemDelegate(table)
        , m_table(table)
    {
    }

    void paint(QPainter* painter, const QStyleOptionViewItem& option,
        const QModelIndex& index) const override
    {
        if (!(option.state & QStyle::State_Selected)) {
            QStyledItemDelegate::paint(painter, option, index);
            return;
        }

        auto* header = m_table->horizontalHeader();
        int firstVisibleVisualIndex = m_table->columnCount();
        for (int column = 0; column < m_table->columnCount(); ++column) {
            if (!m_table->isColumnHidden(column)) {
                firstVisibleVisualIndex = std::min(firstVisibleVisualIndex,
                    header->visualIndex(column));
            }
        }

        painter->save();
        if (header->visualIndex(index.column()) == firstVisibleVisualIndex) {
            painter->setClipRect(m_table->viewport()->rect(), Qt::ReplaceClip);
            painter->setRenderHint(QPainter::Antialiasing);
            painter->setPen(Qt::NoPen);
            painter->setBrush(m_table->property("selectionFill").value<QColor>());
            const QRect rowRect(0, option.rect.top() + 2,
                m_table->viewport()->width(), option.rect.height() - 4);
            painter->drawRoundedRect(rowRect, 6, 6);
        }

        const QString text = index.data(Qt::DisplayRole).toString();
        if (!text.isEmpty()) {
            painter->setClipRect(option.rect, Qt::IntersectClip);
            painter->setFont(option.font);
            painter->setPen(m_table->property("selectionText").value<QColor>());
            const QRect textRect = option.rect.adjusted(6, 0, -6, 0);
            const QString elided = QFontMetrics(option.font).elidedText(
                text, option.textElideMode, textRect.width());
            painter->drawText(textRect, option.displayAlignment, elided);
        }
        painter->restore();
    }

private:
    QTableWidget* m_table;
};

}

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent)
{
    setWindowTitle(QStringLiteral("Rivulet"));
    setWindowIcon(QIcon(QStringLiteral(":/icons/rivulet.ico")));
    setMinimumSize(1000, 640);
    resize(1280, 800);
    setAcceptDrops(true);

    auto* fileMenu = menuBar()->addMenu(QStringLiteral("&File"));
    auto* torrentMenu = menuBar()->addMenu(QStringLiteral("&Rivulet"));
    auto* viewMenu = menuBar()->addMenu(QStringLiteral("&View"));
    auto* toolsMenu = menuBar()->addMenu(QStringLiteral("&Tools"));

    auto* addFileAction = fileMenu->addAction(QStringLiteral("Add torrent file..."));
    auto* addMagnetAction = fileMenu->addAction(QStringLiteral("Add magnet link..."));
    fileMenu->addSeparator();
    auto* exitAction = fileMenu->addAction(QStringLiteral("Exit"));

    auto* pauseAction = torrentMenu->addAction(QStringLiteral("Pause / resume"));
    auto* removeAction = torrentMenu->addAction(QStringLiteral("Remove torrent"));
    auto* columnsAction = viewMenu->addAction(QStringLiteral("Choose columns..."));
    auto* preferencesAction = toolsMenu->addAction(QStringLiteral("Preferences..."));

    connect(addFileAction, &QAction::triggered, this, &MainWindow::addTorrentFile);
    connect(addMagnetAction, &QAction::triggered, this, &MainWindow::addMagnetDialog);
    connect(exitAction, &QAction::triggered, this, &QWidget::close);
    connect(pauseAction, &QAction::triggered, this, &MainWindow::pauseSelected);
    connect(removeAction, &QAction::triggered, this, &MainWindow::removeSelected);
    connect(columnsAction, &QAction::triggered, this, [this] {
        showColumnMenu(QPoint(m_table->horizontalHeader()->width() / 2, 0));
    });
    connect(preferencesAction, &QAction::triggered, this, &MainWindow::showPreferences);

    auto* toolbar = addToolBar(QStringLiteral("Transfers"));
    toolbar->setObjectName(QStringLiteral("transferToolbar"));
    toolbar->setMovable(false);
    toolbar->setToolButtonStyle(Qt::ToolButtonTextOnly);
    toolbar->addAction(addFileAction);
    toolbar->addAction(addMagnetAction);
    toolbar->addSeparator();
    toolbar->addAction(pauseAction);
    toolbar->addAction(removeAction);
    toolbar->addSeparator();
    toolbar->addAction(preferencesAction);
    toolbar->addSeparator();
    toolbar->addWidget(new QLabel(QStringLiteral("Search:"), toolbar));
    m_filter = new QLineEdit(toolbar);
    m_filter->setObjectName(QStringLiteral("transferSearch"));
    m_filter->setPlaceholderText(QStringLiteral("Name"));
    m_filter->setClearButtonEnabled(true);
    m_filter->setMaximumWidth(320);
    toolbar->addWidget(m_filter);

    auto* central = new QWidget(this);
    auto* layout = new QVBoxLayout(central);
    layout->setContentsMargins(8, 8, 8, 4);
    layout->setSpacing(6);

    auto* splitter = new QSplitter(Qt::Horizontal, central);
    splitter->setObjectName(QStringLiteral("mainSplitter"));
    splitter->setChildrenCollapsible(false);

    m_categories = new QListWidget(splitter);
    m_categories->setObjectName(QStringLiteral("transferCategories"));
    m_categories->setMinimumWidth(150);
    m_categories->setMaximumWidth(230);
    const auto addCategory = [this](const QString& label, const QString& key) {
        auto* item = new QListWidgetItem(QStringLiteral("%1 (0)").arg(label), m_categories);
        item->setData(Qt::UserRole, key);
        item->setData(Qt::UserRole + 1, label);
    };
    addCategory(QStringLiteral("All"), QStringLiteral("all"));
    addCategory(QStringLiteral("Downloading"), QStringLiteral("downloading"));
    addCategory(QStringLiteral("Seeding"), QStringLiteral("seeding"));
    addCategory(QStringLiteral("Completed"), QStringLiteral("completed"));
    addCategory(QStringLiteral("Paused"), QStringLiteral("paused"));
    addCategory(QStringLiteral("Active"), QStringLiteral("active"));
    addCategory(QStringLiteral("Inactive"), QStringLiteral("inactive"));
    m_categories->setCurrentRow(0);

    auto* transferPanel = new QWidget(splitter);
    auto* transferLayout = new QVBoxLayout(transferPanel);
    transferLayout->setContentsMargins(0, 0, 0, 0);
    transferLayout->setSpacing(6);

    auto* transferSplitter = new QSplitter(Qt::Vertical, transferPanel);
    transferSplitter->setObjectName(QStringLiteral("transferDetailsSplitter"));
    transferSplitter->setChildrenCollapsible(false);

    m_table = new QTableWidget(0, kColumnCount, transferSplitter);
    m_table->setObjectName(QStringLiteral("transferTable"));
    m_table->setHorizontalHeaderLabels({
        QStringLiteral("Name"), QStringLiteral("Size"), QStringLiteral("Progress"),
        QStringLiteral("Status"), QStringLiteral("Seeds"), QStringLiteral("Peers"),
        QStringLiteral("Downloaded"), QStringLiteral("Down Speed"), QStringLiteral("Up Speed"),
        QStringLiteral("ETA"), QStringLiteral("Ratio")
    });
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setShowGrid(false);
    m_table->setItemDelegate(new TransferSelectionDelegate(m_table));
    m_table->verticalHeader()->hide();
    m_table->horizontalHeader()->setStretchLastSection(false);
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionsMovable(true);
    m_table->horizontalHeader()->setContextMenuPolicy(Qt::CustomContextMenu);
    m_table->setContextMenuPolicy(Qt::CustomContextMenu);
    m_table->setAlternatingRowColors(true);
    m_table->horizontalHeader()->setMinimumSectionSize(64);

    auto* detailTabs = new QTabWidget(transferSplitter);
    detailTabs->setObjectName(QStringLiteral("transferDetailTabs"));
    auto* generalPage = new QWidget(detailTabs);
    auto* details = new QGridLayout(generalPage);
    details->setContentsMargins(10, 8, 10, 8);
    details->setHorizontalSpacing(12);
    details->setVerticalSpacing(6);

    const auto addDetail = [this, details](int row, int column,
                                const QString& label, const QString& key, int span = 1) {
        auto* caption = new QLabel(label, details->parentWidget());
        caption->setObjectName(QStringLiteral("detailCaption"));
        auto* value = new QLabel(QStringLiteral("-"), details->parentWidget());
        value->setObjectName(QStringLiteral("detail_%1").arg(key));
        value->setTextInteractionFlags(Qt::TextSelectableByMouse);
        details->addWidget(caption, row, column * 2);
        details->addWidget(value, row, column * 2 + 1, 1, span);
        m_detailValues.insert(key, value);
    };
    addDetail(0, 0, QStringLiteral("Name"), QStringLiteral("name"), 5);
    addDetail(1, 0, QStringLiteral("Status"), QStringLiteral("status"));
    addDetail(1, 1, QStringLiteral("Progress"), QStringLiteral("progress"));
    addDetail(2, 0, QStringLiteral("Total size"), QStringLiteral("size"));
    addDetail(2, 1, QStringLiteral("Downloaded"), QStringLiteral("downloaded"));
    addDetail(3, 0, QStringLiteral("Uploaded"), QStringLiteral("uploaded"));
    addDetail(3, 1, QStringLiteral("Share ratio"), QStringLiteral("ratio"));
    addDetail(4, 0, QStringLiteral("Download speed"), QStringLiteral("downloadSpeed"));
    addDetail(4, 1, QStringLiteral("Upload speed"), QStringLiteral("uploadSpeed"));
    addDetail(5, 0, QStringLiteral("Seeds"), QStringLiteral("seeds"));
    addDetail(5, 1, QStringLiteral("Peers"), QStringLiteral("peers"));
    addDetail(6, 0, QStringLiteral("ETA"), QStringLiteral("eta"));
    addDetail(6, 1, QStringLiteral("Save path"), QStringLiteral("savePath"), 3);
    details->setColumnStretch(3, 1);
    detailTabs->addTab(generalPage, QStringLiteral("General"));

    transferSplitter->addWidget(m_table);
    transferSplitter->addWidget(detailTabs);
    transferSplitter->setStretchFactor(0, 3);
    transferSplitter->setStretchFactor(1, 1);
    transferSplitter->setSizes({450, 220});
    transferLayout->addWidget(transferSplitter);
    splitter->addWidget(m_categories);
    splitter->addWidget(transferPanel);
    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes({190, 1090});
    layout->addWidget(splitter, 1);

    setCentralWidget(central);
    statusBar()->showMessage(QStringLiteral("Ready"));

    m_downloadRateLabel = new QLabel(QStringLiteral("Down: 0 B/s"), this);
    m_uploadRateLabel = new QLabel(QStringLiteral("Up: 0 B/s"), this);
    statusBar()->addPermanentWidget(m_downloadRateLabel);
    statusBar()->addPermanentWidget(m_uploadRateLabel);

    connect(m_filter, &QLineEdit::textChanged, this, [this](const QString& text) {
        Q_UNUSED(text);
        applyTransferFilter();
    });
    connect(m_categories, &QListWidget::currentRowChanged, this,
        [this](int) { applyTransferFilter(); });
    connect(m_table, &QTableWidget::itemSelectionChanged,
        this, &MainWindow::updateSelectedDetails);
    connect(m_table->horizontalHeader(), &QHeaderView::customContextMenuRequested,
        this, &MainWindow::showColumnMenu);
    connect(m_table, &QTableWidget::customContextMenuRequested,
        this, &MainWindow::showTransferContextMenu);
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
        m_transferSnapshots.remove(id);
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
        updateCategoryCounts();
        updateAggregateRates();
        updateSelectedDetails();
    });
    connect(&m_engine, &TransferEngine::errorOccurred, this, [this](const QString& message) {
        statusBar()->showMessage(message, 8000);
    });

    restoreWindowState();
    applyPreferences();
    updateCategoryCounts();
    updateSelectedDetails();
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
    const auto transfer = m_transferSnapshots.constFind(id);
    if (transfer != m_transferSnapshots.cend() && transfer->paused) {
        m_engine.resume(id);
    } else {
        m_engine.pause(id);
    }
}

void MainWindow::showTransferContextMenu(const QPoint& position)
{
    const QModelIndex index = m_table->indexAt(position);
    if (!index.isValid()) {
        return;
    }

    if (m_table->currentRow() != index.row()) {
        m_table->selectRow(index.row());
    }
    const auto* nameItem = m_table->item(index.row(), 0);
    if (!nameItem) {
        return;
    }

    const quint64 id = nameItem->data(Qt::UserRole).toULongLong();
    const auto transfer = m_transferSnapshots.constFind(id);
    const bool knownTransfer = transfer != m_transferSnapshots.cend();
    const bool paused = knownTransfer && transfer->paused;
    const bool seeding = knownTransfer && !paused
        && transfer->state == QStringLiteral("Seeding");
    const bool downloading = knownTransfer && !paused
        && (transfer->state == QStringLiteral("Downloading")
            || transfer->state == QStringLiteral("Fetching metadata"));

    auto* menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    menu->setObjectName(QStringLiteral("transferContextMenu"));
    if (seeding || downloading) {
        auto* stopAction = menu->addAction(
            seeding ? QStringLiteral("Stop seeding") : QStringLiteral("Stop download"));
        stopAction->setObjectName(seeding
            ? QStringLiteral("stopSeedingAction") : QStringLiteral("stopDownloadAction"));
        connect(stopAction, &QAction::triggered, this, [this, id] {
            m_engine.pause(id);
        });
    } else {
        auto* pauseResumeAction = menu->addAction(
            paused ? QStringLiteral("Resume") : QStringLiteral("Pause"));
        pauseResumeAction->setObjectName(QStringLiteral("pauseResumeAction"));
        pauseResumeAction->setEnabled(knownTransfer);
        connect(pauseResumeAction, &QAction::triggered, this, [this, id, paused] {
            if (paused) {
                m_engine.resume(id);
            } else {
                m_engine.pause(id);
            }
        });
    }

    menu->addSeparator();
    auto* removeAction = menu->addAction(QStringLiteral("Remove torrent"));
    removeAction->setObjectName(QStringLiteral("removeTorrentAction"));
    connect(removeAction, &QAction::triggered, this, [this, id] {
        confirmRemove(id);
    });
    menu->popup(m_table->viewport()->mapToGlobal(position));
}

void MainWindow::removeSelected()
{
    const int row = m_table->currentRow();
    if (row >= 0) {
        confirmRemove(m_table->item(row, 0)->data(Qt::UserRole).toULongLong());
    }
}

void MainWindow::confirmRemove(quint64 id)
{
    const auto transfer = m_transferSnapshots.constFind(id);
    const QString name = transfer == m_transferSnapshots.cend()
        ? QStringLiteral("this torrent") : transfer->name;
    QMessageBox dialog(QMessageBox::Question, QStringLiteral("Remove torrent"),
        QStringLiteral("Remove \"%1\" from the transfer list?").arg(name),
        QMessageBox::NoButton, this);
    dialog.setObjectName(QStringLiteral("removeTorrentConfirmation"));
    dialog.setInformativeText(
        QStringLiteral("Choose whether to keep or permanently delete the downloaded files."));
    auto* removeOnlyButton = dialog.addButton(
        QStringLiteral("Remove torrent only"), QMessageBox::AcceptRole);
    auto* deleteFilesButton = dialog.addButton(
        QStringLiteral("Remove torrent and delete downloaded files"),
        QMessageBox::DestructiveRole);
    auto* cancelButton = dialog.addButton(QMessageBox::Cancel);
    dialog.setDefaultButton(cancelButton);
    dialog.setEscapeButton(cancelButton);
    dialog.exec();

    if (dialog.clickedButton() == removeOnlyButton) {
        m_engine.remove(id, false);
    } else if (dialog.clickedButton() == deleteFilesButton) {
        m_engine.remove(id, true);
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
        QStringLiteral("Name"), QStringLiteral("Size"), QStringLiteral("Progress"),
        QStringLiteral("Status"), QStringLiteral("Seeds"), QStringLiteral("Peers"),
        QStringLiteral("Downloaded"), QStringLiteral("Down Speed"), QStringLiteral("Up Speed"),
        QStringLiteral("ETA"), QStringLiteral("Ratio")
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
    m_table->setProperty("selectionFill",
        QColor(light ? QStringLiteral("#b8cce4") : QStringLiteral("#3c566f")));
    m_table->setProperty("selectionText",
        QColor(light ? QStringLiteral("#202a38") : QStringLiteral("#f1f3f6")));

    if (light) {
        setStyleSheet(QStringLiteral(
            "QMainWindow, QDialog, QWidget { background: #e7e8eb; color: #24262a; }"
            "QMenuBar, QMenu, QToolBar { background: #e1e2e5; color: #24262a; }"
            "QMenuBar::item:selected, QMenu::item:selected { background: #d3d9e3; }"
            "QToolBar { spacing: 5px; padding: 4px; border-bottom: 1px solid #cdd0d5; }"
            "QToolButton { background: #e1e2e5; border: 1px solid transparent; "
            "border-radius: 2px; padding: 5px 8px; }"
            "QToolButton:hover { background: #d9dce1; border-color: #cdd0d5; }"
            "QListWidget { background: #e1e2e5; border: 1px solid #cdd0d5; "
            "padding: 3px; }"
            "QListWidget::item { padding: 7px 6px; }"
            "QListWidget::item:selected { background: #cbd4e1; color: #202a38; }"
            "QTableWidget { background: #f0f1f3; alternate-background-color: #e9eaed; "
            "selection-background-color: #b8cce4; gridline-color: #d9dbe0; "
            "border: 1px solid #cdd0d5; }"
            "QHeaderView::section { background: #e1e2e5; color: #555a62; border: none; "
            "padding: 6px 8px; border-bottom: 1px solid #cdd0d5; }"
            "QLineEdit, QComboBox, QSpinBox { background: #f6f7f8; border: 1px solid #cdd0d5; "
            "border-radius: 2px; padding: 4px; }"
            "QProgressBar { background: transparent; border: 1px solid #c5c8cd; "
            "border-radius: 0px; padding: 1px; text-align: center; }"
            "QProgressBar::chunk { background: #647d9e; border-radius: 0px; }"
            "QTabWidget::pane { border: 1px solid #cdd0d5; }"
            "QTabBar::tab { background: #e1e2e5; padding: 5px 12px; "
            "border: 1px solid #cdd0d5; }"
            "QTabBar::tab:selected { background: #f0f1f3; }"
            "QLabel#detailCaption { color: #626873; }"));
    } else {
        setStyleSheet(QStringLiteral(
            "QMainWindow, QDialog, QWidget { background: #202124; color: #e6e8eb; }"
            "QMenuBar, QMenu, QToolBar { background: #292b2e; color: #e6e8eb; }"
            "QMenuBar::item:selected, QMenu::item:selected { background: #3a414c; }"
            "QToolBar { spacing: 5px; padding: 4px; border-bottom: 1px solid #383a3f; }"
            "QToolButton { background: #292b2e; border: 1px solid transparent; "
            "border-radius: 2px; padding: 5px 8px; }"
            "QToolButton:hover { background: #34373c; border-color: #45484e; }"
            "QListWidget { background: #25272a; border: 1px solid #383a3f; padding: 3px; }"
            "QListWidget::item { padding: 7px 6px; }"
            "QListWidget::item:selected { background: #3a414c; color: #f1f3f6; }"
            "QTableWidget { background: #25272a; alternate-background-color: #292b2e; "
            "selection-background-color: #3c566f; gridline-color: #34363a; "
            "border: 1px solid #383a3f; }"
            "QHeaderView::section { background: #292b2e; color: #aeb3bc; border: none; "
            "padding: 6px 8px; border-bottom: 1px solid #383a3f; }"
            "QLineEdit, QComboBox, QSpinBox { background: #292b2e; border: 1px solid #3c3e43; "
            "border-radius: 2px; padding: 4px; }"
            "QProgressBar { background: transparent; border: 1px solid #45484e; "
            "border-radius: 0px; padding: 1px; text-align: center; }"
            "QProgressBar::chunk { background: #8299b5; border-radius: 0px; }"
            "QTabWidget::pane { border: 1px solid #383a3f; }"
            "QTabBar::tab { background: #292b2e; padding: 5px 12px; "
            "border: 1px solid #383a3f; }"
            "QTabBar::tab:selected { background: #25272a; }"
            "QLabel#detailCaption { color: #aeb3bc; }"));
    }
    m_table->verticalHeader()->setDefaultSectionSize(compact ? 24 : 32);
    m_table->horizontalHeader()->setDefaultSectionSize(compact ? 64 : 82);

    const qint64 downloadLimit = settings.value(QStringLiteral("limits/download"), 0).toLongLong();
    const qint64 uploadLimit = settings.value(QStringLiteral("limits/upload"), 0).toLongLong();
    m_engine.setDownloadLimit(downloadLimit * 1024);
    m_engine.setUploadLimit(uploadLimit * 1024);
}

void MainWindow::updateTransfer(const TransferSnapshot& transfer)
{
    m_transferSnapshots.insert(transfer.id, transfer);
    int row = m_rowById.value(transfer.id, -1);
    if (row < 0) {
        row = m_table->rowCount();
        m_table->insertRow(row);
        m_rowById.insert(transfer.id, row);
        for (int column = 0; column < kColumnCount; ++column) {
            m_table->setItem(row, column, itemFor(QString()));
        }
        m_table->item(row, 0)->setData(Qt::UserRole, QVariant::fromValue(transfer.id));
        auto* progress = new QProgressBar(m_table);
        progress->setObjectName(QStringLiteral("torrentProgress"));
        progress->setMinimumHeight(18);
        m_table->setCellWidget(row, 2, progress);
    }

    m_table->item(row, 0)->setText(transfer.name);
    m_table->item(row, 1)->setText(bytesText(transfer.totalBytes));
    auto* progress = qobject_cast<QProgressBar*>(m_table->cellWidget(row, 2));
    progress->setRange(0, 100);
    progress->setValue(std::clamp(transfer.progressPercent, 0, 100));
    progress->setFormat(QStringLiteral("%1%").arg(transfer.progressPercent));
    m_table->item(row, 3)->setText(transfer.state);
    m_table->item(row, 4)->setText(QString::number(transfer.seeds));
    m_table->item(row, 5)->setText(QString::number(transfer.peers));
    m_table->item(row, 6)->setText(bytesText(transfer.downloadedBytes));
    m_table->item(row, 7)->setText(rateText(transfer.downloadBytesPerSecond));
    m_table->item(row, 8)->setText(rateText(transfer.uploadBytesPerSecond));
    m_table->item(row, 9)->setText(etaText(transfer.etaSeconds));
    m_table->item(row, 10)->setText(transfer.shareRatio < 0.0
        ? QStringLiteral("N/A") : QString::number(transfer.shareRatio, 'f', 2));
    applyTransferFilter();
    updateCategoryCounts();
    updateAggregateRates();
    if (m_table->currentRow() == row) {
        updateSelectedDetails();
    }
}

void MainWindow::applyTransferFilter()
{
    const QString category = m_categories->currentItem()
        ? m_categories->currentItem()->data(Qt::UserRole).toString()
        : QStringLiteral("all");
    const QString needle = m_filter->text().trimmed();
    for (int row = 0; row < m_table->rowCount(); ++row) {
        const quint64 id = m_table->item(row, 0)->data(Qt::UserRole).toULongLong();
        const auto transfer = m_transferSnapshots.constFind(id);
        const bool categoryMatches = transfer == m_transferSnapshots.cend()
            || matchesCategory(transfer.value(), category);
        const bool textMatches = m_table->item(row, 0)->text().contains(
            needle, Qt::CaseInsensitive);
        m_table->setRowHidden(row, !categoryMatches || !textMatches);
    }
}

void MainWindow::updateCategoryCounts()
{
    if (!m_categories) {
        return;
    }
    for (int row = 0; row < m_categories->count(); ++row) {
        auto* item = m_categories->item(row);
        const QString key = item->data(Qt::UserRole).toString();
        int count = 0;
        for (auto transfer = m_transferSnapshots.cbegin();
             transfer != m_transferSnapshots.cend(); ++transfer) {
            if (matchesCategory(transfer.value(), key)) {
                ++count;
            }
        }
        item->setText(QStringLiteral("%1 (%2)")
                          .arg(item->data(Qt::UserRole + 1).toString())
                          .arg(count));
    }
}

void MainWindow::updateSelectedDetails()
{
    const int row = m_table->currentRow();
    const auto setDetail = [this](const QString& key, const QString& value) {
        if (QLabel* label = m_detailValues.value(key, nullptr)) {
            label->setText(value);
        }
    };
    if (row < 0) {
        for (auto it = m_detailValues.cbegin(); it != m_detailValues.cend(); ++it) {
            it.value()->setText(QStringLiteral("-"));
        }
        setDetail(QStringLiteral("name"), QStringLiteral("Select a transfer to view details"));
        return;
    }

    const quint64 id = m_table->item(row, 0)->data(Qt::UserRole).toULongLong();
    const auto it = m_transferSnapshots.constFind(id);
    if (it == m_transferSnapshots.cend()) {
        return;
    }
    const TransferSnapshot& transfer = it.value();
    setDetail(QStringLiteral("name"), transfer.name);
    setDetail(QStringLiteral("status"), transfer.state);
    setDetail(QStringLiteral("progress"), QStringLiteral("%1%").arg(transfer.progressPercent));
    setDetail(QStringLiteral("size"), bytesText(transfer.totalBytes));
    setDetail(QStringLiteral("downloaded"), bytesText(transfer.downloadedBytes));
    setDetail(QStringLiteral("uploaded"), bytesText(transfer.uploadedBytes));
    setDetail(QStringLiteral("ratio"), transfer.shareRatio < 0.0
        ? QStringLiteral("N/A") : QString::number(transfer.shareRatio, 'f', 2));
    setDetail(QStringLiteral("downloadSpeed"), rateText(transfer.downloadBytesPerSecond));
    setDetail(QStringLiteral("uploadSpeed"), rateText(transfer.uploadBytesPerSecond));
    setDetail(QStringLiteral("seeds"), QString::number(transfer.seeds));
    setDetail(QStringLiteral("peers"), QString::number(transfer.peers));
    setDetail(QStringLiteral("eta"), etaText(transfer.etaSeconds));
    setDetail(QStringLiteral("savePath"), transfer.savePath);
}

void MainWindow::updateAggregateRates()
{
    qint64 downloadRate = 0;
    qint64 uploadRate = 0;
    for (auto it = m_transferSnapshots.cbegin(); it != m_transferSnapshots.cend(); ++it) {
        downloadRate += it.value().downloadBytesPerSecond;
        uploadRate += it.value().uploadBytesPerSecond;
    }
    m_downloadRateLabel->setText(QStringLiteral("Down: %1").arg(rateText(downloadRate)));
    m_uploadRateLabel->setText(QStringLiteral("Up: %1").arg(rateText(uploadRate)));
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
