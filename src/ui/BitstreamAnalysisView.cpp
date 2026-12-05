#include "ui/BitstreamAnalysis.h"
#include "backend/ThreeFpPlayer.h"
#include "ui/PreviewPane.h"

#include <QComboBox>
#include <QDialog>
#include <QDir>
#include <QDragEnterEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QHeaderView>
#include <QIntValidator>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMimeData>
#include <QPaintEvent>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSaveFile>
#include <QScopedValueRollback>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStackedWidget>
#include <QTabBar>
#include <QTextBlock>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QtEndian>
#include <QWheelEvent>
#include <bit>
#include <climits>

namespace vsr {
namespace {
const QColor accent("#0e8cff");

QString valueText(const QJsonValue &value)
{
    if (value.isObject() || value.isArray()) return {};
    return value.isNull() || value.isUndefined() ? QStringLiteral("—") : value.toVariant().toString();
}

void jsonTree(QTreeWidgetItem *parent, const QJsonValue &value)
{
    const auto object = value.toObject();
    for (auto it = object.begin(); it != object.end(); ++it) {
        auto *row = new QTreeWidgetItem(parent, {it.key(), valueText(it.value())});
        jsonTree(row, it.value());
    }
    int index = 0;
    for (const auto &entry : value.toArray()) {
        auto *row = new QTreeWidgetItem(parent, {QString::number(index++), valueText(entry)});
        jsonTree(row, entry);
    }
}

QTreeWidget *table(const QStringList &columns, QWidget *parent)
{
    auto *widget = new QTreeWidget(parent);
    widget->setHeaderLabels(columns);
    widget->setUniformRowHeights(true);
    widget->setRootIsDecorated(false);
    return widget;
}

QVBoxLayout *column(QWidget *parent)
{
    auto *layout = new QVBoxLayout(parent);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    return layout;
}
QHBoxLayout *bar(QVBoxLayout *layout, const char *name = "scopeBar")
{
    auto *host = new QWidget;
    host->setObjectName(QLatin1String(name));
    auto *row = new QHBoxLayout(host);
    row->setContentsMargins(8, 4, 8, 4);
    row->setSpacing(6);
    layout->addWidget(host);
    return row;
}
QPushButton *button(QBoxLayout *layout, const QString &text)
{
    auto *control = new QPushButton(text);
    layout->addWidget(control);
    return control;
}
}

class ScopePlot final : public QWidget {
public:
    ScopePlot(const QList<ScopeFrame> &frames, const int &selected, bool bitrate, QWidget *parent, QScrollBar *scroll = nullptr)
        : QWidget(parent), frames_(frames), selected_(selected), bitrate_(bitrate), scroll_(scroll)
    {
        setMinimumHeight(bitrate ? 110 : 75);
        if (scroll_) connect(scroll_, &QScrollBar::valueChanged, this, qOverload<>(&QWidget::update));
    }
    std::function<void(int)> choose;
    void zoom(int step) { pitch_ = qBound(8, pitch_ + step, 76); refresh(); }
    void refresh()
    {
        if (scroll_) {
            const int page = qMax(1, width() / pitch_);
            scroll_->setPageStep(page);
            scroll_->setRange(0, qMax(0, int(frames_.size()) - page));
        } else {
            maxBytes_ = 1;
            for (const auto &frame : frames_) maxBytes_ = qMax(maxBytes_, frame.bytes);
        }
        update();
    }
    void ensureFrame(int index)
    {
        if (index < scroll_->value()) scroll_->setValue(index);
        else if (index >= scroll_->value() + scroll_->pageStep()) scroll_->setValue(index - scroll_->pageStep() + 1);
    }
protected:
    void resizeEvent(QResizeEvent *) override { if (scroll_) refresh(); }
    void wheelEvent(QWheelEvent *event) override
    {
        if (!scroll_) { event->ignore(); return; }
        const auto delta = event->angleDelta();
        scroll_->setValue(scroll_->value() - (delta.x() ? delta.x() : delta.y()) / 30);
        event->accept();
    }
    void paintEvent(QPaintEvent *event) override
    {
        QPainter p(this);
        p.fillRect(rect(), QColor("#1e1e1e"));
        if (frames_.isEmpty()) return;
        const QColor colors[]{QColor("#00b354"), QColor("#4a90e2"), QColor("#e21b24")};
        const double pitch = bitrate_ ? double(width()) / frames_.size() : pitch_;
        const int offset = scroll_ ? scroll_->value() : 0;
        const int first = qMax(0, int(event->rect().left() / pitch) + offset);
        const int end = qMin(int(frames_.size()), int(event->rect().right() / pitch) + offset + 1);
        auto font = p.font();
        font.setPixelSize(9);
        p.setFont(font);
        QSet<int> references;
        if (!bitrate_ && selected_ >= 0 && selected_ < frames_.size()) {
            const auto &pocs = frames_[selected_].references;
            QSet<int> remaining(pocs.begin(), pocs.end());
            for (int i = selected_ - 1; i >= 0 && !remaining.isEmpty(); --i) {
                if (remaining.remove(frames_[i].poc)) references.insert(i);
            }
        }
        for (int i = first; i < end; ++i) {
            const auto &frame = frames_[i];
            const int h = bitrate_ ? qMax(1, int(double(frame.bytes) / maxBytes_ * (height() - 22))) : 36;
            const int left = int((i - offset) * pitch + qMin(10.0, pitch / 4));
            const QRect box(left, height() - h - 8, qMax(1, int(pitch / 2)), h);
            p.fillRect(box, frame.type >= 0 && frame.type <= 2 ? colors[frame.type] : QColor("#9a9a9a"));
            if (i == selected_) { p.setPen(QPen(accent.lighter(), 2)); p.drawRect(box.adjusted(-2, -2, 1, 1)); }
            if (references.contains(i)) { p.setPen(QColor("#ffae27")); p.drawRect(box.adjusted(-2, -2, 1, 1)); }
            if (!bitrate_ && i % qMax(1, 100 / pitch_) == 0) {
                p.setPen(QColor("#b5b5b5"));
                p.drawText(QPoint(left, 14), QString::number(frame.number));
                if (frame.poc >= 0) p.drawText(QPoint(left, 24), QString::number(frame.poc));
            }
        }
    }
    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() != Qt::LeftButton || frames_.isEmpty() || !choose) return;
        const double pitch = bitrate_ ? double(width()) / frames_.size() : pitch_;
        const int offset = scroll_ ? scroll_->value() : 0;
        choose(qBound(0, offset + int(event->position().x() / pitch), int(frames_.size() - 1)));
    }
private:
    const QList<ScopeFrame> &frames_;
    const int &selected_;
    bool bitrate_;
    QScrollBar *scroll_;
    int pitch_ = 38;
    qint64 maxBytes_ = 1;
};

BitstreamAnalysis::BitstreamAnalysis(ThreeFpApi &api, QWidget *parent) : QWidget(parent), api_(api)
{
    setObjectName("codecScopePage");
    setAcceptDrops(true);
    setFont(QFont("Segoe UI", 9));
    setStyleSheet(QStringLiteral(R"(
        QWidget { background: #1e1e1e; color: #d4d4d4; font-family: "Segoe UI"; font-size: 12px; }
        QWidget#scopeTop, QLabel#scopeStatus { background: #333; }
        QWidget#scopeBar, QLabel#scopeStats { background: #2b2b2d; border-bottom: 1px solid #3c3c3c; }
        QLabel { background: transparent; }
        QLabel#scopePill { color: #aaa; background: #2b2b2d; border: 1px solid #3c3c3c; border-radius: 11px; padding: 3px 9px; }
        QLabel#scopeCodec { color: #93d1ff; background: #193654; border: 1px solid #0e8cff; border-radius: 12px; padding: 4px 12px; }
        QLabel#scopeStats, QLabel#scopeStatus { padding: 6px 11px; }
        QPushButton, QComboBox, QLineEdit {
            background: #2d2d30; border: 1px solid #3c3c3c; padding: 1px 7px; min-height: 20px; border-radius: 4px; }
        QPushButton:hover, QComboBox:hover { border-color: #0e8cff; }
        QWidget#scopeTop QPushButton { border-radius: 13px; padding: 2px 11px; min-height: 22px; }
        QPushButton#scopeOpen, QPushButton#scopePlay { background: #0e8cff; border-color: #0e8cff; color: white; }
        QPushButton#scopeDropZone { background: #252526; color: #a6a6a6; border: 2px dashed #3c3c3c; border-radius: 8px; }
        QPushButton#scopeDropZone:hover { background: #222d39; border-color: #0e8cff; }
        QTabBar::tab { border: 1px solid #3c3c3c; border-radius: 4px; padding: 3px 8px; margin: 1px; }
        QTabBar::tab:selected { background: #0e8cff; color: white; border-color: #0e8cff; }
        QTreeWidget, QPlainTextEdit, QScrollArea { border: 0; }
        QTreeWidget::item { border-bottom: 1px solid #2d2d30; padding: 1px 3px; }
        QTreeWidget::item:selected { background: #1a3a5c; color: #f4f4f4; }
        QHeaderView::section { background: #2d2d30; color: #aaa; border: 0; padding: 4px 7px; }
        QSplitter::handle { background: #3c3c3c; }
    )"));
    buildUi();
    player_ = std::make_unique<ThreeFpPlayer>(api_, preview_->surface());
    connect(preview_, &PreviewPane::redrawRequested, player_.get(), &ThreeFpPlayer::redraw);
    connect(player_.get(), &ThreeFpPlayer::errorOccurred, previewInfo_, &QLabel::setText);
    unitTimer_.setSingleShot(true);
    unitTimer_.setInterval(100);
    connect(&unitTimer_, &QTimer::timeout, this, [this] { if (selectedUnit_ >= 0) readNal(selectedUnit_, false); });
    previewTimer_.setInterval(42);
    connect(&previewTimer_, &QTimer::timeout, this, &BitstreamAnalysis::updatePreview);
    reset();
}

void BitstreamAnalysis::buildUi()
{
    auto *layout = column(this);
    auto *top = bar(layout, "scopeTop");
    auto *name = new QLabel("<b>Codec<span style='color:#0e8cff'>Scope</span></b>");
    name->setTextFormat(Qt::RichText);
    top->addWidget(name);
    top->addStretch();
    codecBadge_ = new QLabel;
    codecBadge_->setObjectName("scopeCodec");
    top->addWidget(codecBadge_);
    resetButton_ = button(top, QStringLiteral("Reset"));
    fileName_ = new QLabel;
    fileName_->setObjectName("scopePill");
    fileName_->setTextFormat(Qt::PlainText);
    fileName_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    fileName_->setMinimumWidth(100);
    fileName_->setMaximumWidth(245);
    top->addWidget(fileName_, 1);
    track_ = new QComboBox;
    track_->setObjectName("bitstreamVideoTrack");
    top->addWidget(track_);
    auto *help = button(top, tr("? Help"));
    auto *plugin = button(top, tr("⚙ Plugin"));
    exportButton_ = button(top, tr("⬇ Export"));
    auto *compare = button(top, tr("⇄ Compare"));
    auto *version = new QLabel("v1.0.0");
    version->setObjectName("scopePill");
    top->addWidget(version);
    auto *open = button(top, tr("Open File"));
    open->setObjectName("scopeOpen");

    dropZone_ = new QWidget(this);
    auto *dropLayout = new QVBoxLayout(dropZone_);
    dropLayout->setContentsMargins(16, 16, 16, 16);
    auto *drop = button(dropLayout, tr("Drop a .h264 / .h265 / .h266 / .mp4 / .mkv / .webm / .ivf bitstream here\n\n"
        "Supports H.264 / HEVC / VVC / AV1 / VP9, common containers, and images (auto detect)."));
    drop->setObjectName("scopeDropZone");
    drop->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
    layout->addWidget(dropZone_, 1);
    panels_ = new QWidget(this);
    auto *body = column(panels_);
    stats_ = new QLabel;
    stats_->setObjectName("scopeStats");
    stats_->setTextFormat(Qt::RichText);
    body->addWidget(stats_);
    auto *timelineHeader = bar(body);
    timelineHeader->addWidget(new QLabel(tr("Frame Structure (Slice Timeline)")));
    timelineHeader->addWidget(new QLabel(tr("<span style='color:#e21b24'>I</span> <span style='color:#4a90e2'>P</span>"
        " <span style='color:#00b354'>B</span> <span style='color:#ffae27'>ref</span> | Frame# / POC | Click a frame to preview | Zoom")));
    auto *zoomIn = button(timelineHeader, "+"), *zoomOut = button(timelineHeader, "−");
    auto *frameBack = button(timelineHeader, "|◀"), *frameNext = button(timelineHeader, "▶|");
    timelineHeader->addStretch();
    auto *jump = new QLineEdit;
    jump->setObjectName("scopeGoToFrame");
    jump->setPlaceholderText(tr("Go to frame…"));
    jump->setToolTip(tr("Enter a zero-based frame number and press Enter."));
    jump->setValidator(new QIntValidator(0, INT_MAX, jump));
    jump->setFixedWidth(108);
    timelineHeader->addWidget(jump);
    timelineScroll_ = new QScrollBar(Qt::Horizontal, panels_);
    timelineScroll_->setObjectName("scopeTimelineScroll");
    timeline_ = new ScopePlot(frames_, selectedFrame_, false, panels_, timelineScroll_);
    timeline_->setObjectName("bitstreamTimeline");
    timeline_->setFixedHeight(75);
    body->addWidget(timeline_);
    body->addWidget(timelineScroll_);

    auto *rows = new QSplitter(Qt::Vertical, panels_);
    auto *main = new QSplitter(Qt::Horizontal, rows);
    auto *left = new QWidget(main);
    auto *leftLayout = column(left);
    auto *unitBar = bar(leftLayout);
    unitCount_ = new QLabel;
    unitBar->addWidget(unitCount_);
    unitBar->addStretch();
    unitFilter_ = new QComboBox;
    unitFilter_->setObjectName("bitstreamUnitFilter");
    unitBar->addWidget(unitFilter_);
    unitsView_ = table({tr("Offset"), tr("Length"), tr("Type"), tr("Frame"), tr("Info")}, left);
    unitsView_->setObjectName("bitstreamUnits");
    unitsView_->setHeaderHidden(true);
    unitsView_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    unitsView_->setStyleSheet("QTreeWidget#bitstreamUnits { font-family: Consolas; }");
    auto *footer = new QHeaderView(Qt::Horizontal, left);
    footer->setModel(unitsView_->model());
    footer->setStretchLastSection(true);
    footer->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    footer->setFixedHeight(23);
    const QList<int> widths{100, 62, 122, 49};
    for (int i = 0; i < widths.size(); ++i) {
        footer->resizeSection(i, widths[i]);
        unitsView_->setColumnWidth(i, widths[i]);
    }
    connect(footer, &QHeaderView::sectionResized, unitsView_, [this](int i, int, int width) { unitsView_->setColumnWidth(i, width); });
    leftLayout->addWidget(unitsView_, 1);
    leftLayout->addWidget(footer);

    auto *right = new QWidget(main);
    auto *rightLayout = column(right);
    auto *syntaxLayout = bar(rightLayout);
    detailTitle_ = new QLabel(tr("Syntax Elements"));
    syntaxLayout->addWidget(detailTitle_);
    syntaxTitle_ = new QLabel;
    syntaxTitle_->setTextFormat(Qt::PlainText);
    QSizePolicy syntaxPolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    syntaxPolicy.setRetainSizeWhenHidden(true);
    syntaxTitle_->setSizePolicy(syntaxPolicy);
    syntaxLayout->addWidget(syntaxTitle_, 1);
    search_ = new QLineEdit;
    search_->setObjectName("bitstreamSyntaxSearch");
    search_->setPlaceholderText(tr("Search fields…"));
    search_->setFixedWidth(150);
    syntaxLayout->addWidget(search_);
    tabs_ = new QTabBar;
    tabs_->setObjectName("bitstreamTabs");
    tabs_->setExpanding(false);
    for (const auto &name : {tr("Syntax"), tr("Preview"), tr("Hex"), tr("MediaInfo"), tr("Bitrate")}) tabs_->addTab(name);
    syntaxLayout->addWidget(tabs_);
    details_ = new QStackedWidget(right);
    rightLayout->addWidget(details_, 1);
    syntax_ = table({tr("Syntax")}, details_);
    syntax_->setObjectName("bitstreamFields");
    syntax_->setRootIsDecorated(true);
    syntax_->setHeaderHidden(true);
    details_->addWidget(syntax_);

    auto *previewPage = new QWidget(details_);
    previewPage->setObjectName("scopePreviewPage");
    previewPage->setAttribute(Qt::WA_StyledBackground);
    previewPage->setStyleSheet(QStringLiteral("QWidget#scopePreviewPage { background:#1e1e1e; }"));
    auto *previewLayout = new QHBoxLayout(previewPage);
    previewLayout->setContentsMargins(8, 8, 8, 8);
    preview_ = new PreviewPane({}, {}, previewPage);
    preview_->setChromeVisible(false);
    preview_->setObjectName("bitstreamPreview");
    previewLayout->addWidget(preview_, 1);
    auto *controls = new QVBoxLayout;
    auto *buttons = new QHBoxLayout;
    playButton_ = button(buttons, tr("▶ Play"));
    playButton_->setObjectName("scopePlay");
    auto *previous = button(buttons, tr("|◀ Prev"));
    auto *next = button(buttons, tr("Next ▶|"));
    controls->addLayout(buttons);
    previewOrder_ = button(controls, tr("Decode Order"));
    controls->setAlignment(previewOrder_, Qt::AlignLeft);
    previewInfo_ = new QLabel;
    previewInfo_->setWordWrap(true);
    previewInfo_->setTextFormat(Qt::PlainText);
    previewInfo_->setMaximumWidth(215);
    controls->addWidget(previewInfo_);
    controls->addStretch();
    previewLayout->addLayout(controls);
    details_->addWidget(previewPage);

    auto *hexPage = new QWidget(details_);
    auto *hexLayout = column(hexPage);
    hexInfo_ = new QLabel;
    hexInfo_->setObjectName("scopeStats");
    hexInfo_->setWordWrap(true);
    hexLayout->addWidget(hexInfo_);
    hex_ = new QPlainTextEdit;
    hex_->setObjectName("bitstreamHex");
    hex_->setFont(QFont("Consolas", 10));
    hex_->setReadOnly(true);
    hex_->setLineWrapMode(QPlainTextEdit::NoWrap);
    hexLayout->addWidget(hex_, 1);
    details_->addWidget(hexPage);
    media_ = table({tr("Field"), tr("Value")}, details_);
    media_->setObjectName("bitstreamMediaInfo");
    media_->setRootIsDecorated(true);
    media_->setColumnWidth(0, 205);
    details_->addWidget(media_);
    bitrate_ = new ScopePlot(frames_, selectedFrame_, true, details_);
    bitrate_->setObjectName("bitstreamBitrate");
    details_->addWidget(bitrate_);
    main->setStretchFactor(0, 4);
    main->setStretchFactor(1, 5);
    main->setSizes({440, 560});

    auto *bottom = new QSplitter(Qt::Horizontal, rows);
    auto *colorPanel = new QWidget(bottom);
    auto *colorLayout = column(colorPanel);
    bar(colorLayout)->addWidget(new QLabel(tr("HDR / Color Info")));
    hdr_ = table({tr("Field"), tr("Value")}, colorPanel);
    hdr_->setObjectName("bitstreamHdr");
    hdr_->setHeaderHidden(true);
    hdr_->setRootIsDecorated(true);
    hdr_->setColumnWidth(0, 155);
    colorLayout->addWidget(hdr_);
    auto *warningPanel = new QWidget(bottom);
    auto *warningLayout = column(warningPanel);
    auto *warningBar = bar(warningLayout);
    warningCount_ = new QLabel;
    warningBar->addWidget(warningCount_);
    warningBar->addStretch();
    warningFilter_ = new QComboBox;
    warningFilter_->addItems({tr("All"), tr("Out of range"), tr("Missing ref structure"), tr("Profile conformance")});
    warningBar->addWidget(warningFilter_);
    warnings_ = table({tr("Offset"), tr("Message")}, warningPanel);
    warnings_->setObjectName("bitstreamWarnings");
    warningLayout->addWidget(warnings_);
    bottom->setStretchFactor(0, 1);
    bottom->setStretchFactor(1, 3);
    rows->setStretchFactor(0, 3);
    rows->setStretchFactor(1, 1);
    rows->setSizes({720, 280});
    body->addWidget(rows, 1);
    layout->addWidget(panels_, 1);
    status_ = new QLabel(this);
    status_->setObjectName("scopeStatus");
    status_->setTextFormat(Qt::PlainText);
    status_->setWordWrap(true);
    layout->addWidget(status_);

    const auto choose = [this] { openFile(suggestedMediaFile(tr("Open media or bitstream"))); };
    connect(open, &QPushButton::clicked, this, choose);
    connect(drop, &QPushButton::clicked, this, choose);
    connect(resetButton_, &QPushButton::clicked, this, &BitstreamAnalysis::reset);
    connect(exportButton_, &QPushButton::clicked, this, &BitstreamAnalysis::exportReport);
    connect(compare, &QPushButton::clicked, this, &BitstreamAnalysis::compareFile);
    connect(plugin, &QPushButton::clicked, this, &BitstreamAnalysis::configurePlugins);
    connect(help, &QPushButton::clicked, this, [this] {
        QMessageBox::information(this, tr("CodecScope Help & About"), tr(
            "CodecScope by codec2021 · native Qt page\n\n"
            "Open a local media file or drag it here. Select a unit for Syntax and Hex, or click a frame to preview it. "
            "Use MediaInfo, Bitrate, Compare and Export to inspect or save the results.\n\n"
            "H.264, HEVC and VVC use the bundled GPL-2.0 CodecScope parser. FFmpeg reads containers, AV1 and VP9."));
    });
    connect(track_, &QComboBox::currentIndexChanged, this, [this](int i) { if (i >= 0) analyzeTrack(); });
    connect(unitFilter_, &QComboBox::currentIndexChanged, this, &BitstreamAnalysis::filterUnits);
    connect(warningFilter_, &QComboBox::currentIndexChanged, this, &BitstreamAnalysis::filterWarnings);
    connect(search_, &QLineEdit::textChanged, this, &BitstreamAnalysis::filterSyntax);
    connect(hex_, &QPlainTextEdit::selectionChanged, this, &BitstreamAnalysis::updateInspector);
    connect(unitsView_, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *item) { showUnit(item); });
    connect(tabs_, &QTabBar::currentChanged, this, [this](int tab) {
        if (tab != 1) {
            pausePreview();
            preview_->setSurfaceActive(false);
        }
        details_->setCurrentIndex(tab);
        detailTitle_->setText(tab == 1 ? tr("Frame Preview") : tr("Syntax Elements"));
        syntaxTitle_->setVisible(tab == 0);
        search_->setVisible(tab == 0);
        if (tab == 1) {
            preparePreview();
            if (selectedFrame_ >= 0) {
                previewFrame_ = frames_[selectedFrame_].display;
                seekPreview();
            }
        }
    });
    timeline_->choose = bitrate_->choose = [this](int frame) { tabs_->setCurrentIndex(1); showFrame(frame); };
    connect(jump, &QLineEdit::returnPressed, this, [this, jump] {
        const int frame = jump->text().toInt();
        if (frame >= frames_.size()) {
            status_->setText(tr("Frame number is outside this track."));
            return;
        }
        timeline_->choose(frame);
    });
    connect(zoomIn, &QPushButton::clicked, this, [this] { timeline_->zoom(8); });
    connect(zoomOut, &QPushButton::clicked, this, [this] { timeline_->zoom(-8); });
    for (auto *control : {frameBack, previous}) connect(control, &QPushButton::clicked, this, [this] { stepFrame(-1); });
    for (auto *control : {frameNext, next}) connect(control, &QPushButton::clicked, this, [this] { stepFrame(1); });
    connect(previewOrder_, &QPushButton::clicked, this, [this] {
        displayPreviewOrder_ = !displayPreviewOrder_;
        previewOrder_->setText(displayPreviewOrder_ ? tr("Display Order") : tr("Decode Order"));
    });
    connect(playButton_, &QPushButton::clicked, this, [this] {
        if (player_->snapshot().state == ThreeFpState::Playing) { pausePreview(); return; }
        preparePreview();
        if (!previewOpening_ && player_->play()) playButton_->setText(tr("❚❚ Pause"));
    });
}

QString BitstreamAnalysis::suggestedMediaFile(const QString &title)
{
    return QFileDialog::getOpenFileName(this, title, QFileInfo(source_).absolutePath());
}

void BitstreamAnalysis::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->mimeData()->hasUrls() && event->mimeData()->urls().first().isLocalFile()) event->acceptProposedAction();
}

void BitstreamAnalysis::dropEvent(QDropEvent *event)
{
    if (!event->mimeData()->hasUrls()) return;
    openFile(event->mimeData()->urls().first().toLocalFile());
    event->acceptProposedAction();
}

void BitstreamAnalysis::clearAnalysis()
{
    cancelProcess();
    if (pluginProcess_) pluginProcess_->kill();
    unitTimer_.stop();
    previewTimer_.stop();
    player_->stop();
    codecBadge_->hide();
    exportButton_->setEnabled(false);
    preview_->setImage({});
    preview_->setSurfaceActive(false);
    preview_->setPlaceholderText(tr("Click a frame on the timeline to preview"));
    previewInfo_->clear();
    playButton_->setText(tr("▶ Play"));
    previewOpening_ = false;
    selectedUnit_ = selectedFrame_ = previewFrame_ = previewTrack_ = -1;
    indexed_ = timed_ = readingDetail_ = false;
    originTime_ = 0;
    detailStart_ = detailFirst_ = loadedFirst_ = 0;
    detailLast_ = loadedLast_ = -1;
    timelineScroll_->setValue(0);
    frames_.clear();
    displayOrder_.clear();
    unitRows_.clear();
    units_ = {};
    result_ = {};
    unitsView_->clear();
    syntax_->clear();
    media_->clear();
    hdr_->clear();
    warnings_->clear();
    trace_.clear();
    selectedBytes_.clear();
    hex_->clear();
    bitstream_.clear();
    codec_.clear();
    syntaxTitle_->clear();
    timeline_->refresh();
    bitrate_->refresh();
    panels_->hide();
    dropZone_->show();
    tabs_->setCurrentIndex(0);
}

void BitstreamAnalysis::reset()
{
    clearAnalysis();
    source_.clear();
    mediaInfo_ = {};
    fileName_->setText(tr("No file loaded"));
    fileName_->setToolTip({});
    resetButton_->hide();
    track_->clear();
    track_->hide();
    status_->setText(tr("Ready. Drop a bitstream file or click Open File."));
}

void BitstreamAnalysis::showError(const QString &message)
{
    status_->setText(tr("Analysis failed. %1").arg(message.trimmed().section('\n', -1).left(280)));
    status_->setToolTip(message);
    emit analysisFailed(status_->text());
}

void BitstreamAnalysis::presentResult()
{
    const auto info = result_.value("streamInfo").toObject();
    const auto track = track_->currentData().toJsonObject();
    const auto format = mediaInfo_.value("format").toObject();
    const auto value = [&](const QString &key) { return valueText(info.value(key)); };
    QString rate = value("fps");
    if (rate == "—" || rate == "-1") rate = track.value("avg_frame_rate").toString();
    const QString units = codec_ == "av1" ? "OBUs" : "NALUs";
    QString codecLabel = codec_.toUpper();
    if (codec_ == "h264") codecLabel = "AVC";
    if (info.contains("bitDepth")) codecLabel += tr(" · %1-bit").arg(value("bitDepth"));
    const QStringList formats{"4:0:0", "4:2:0", "4:2:2", "4:4:4"};
    if (info.contains("chromaFormat")) codecLabel += " · " + formats.value(info.value("chromaFormat").toInt(-1));
    codecBadge_->setText(codecLabel);
    codecBadge_->setVisible(!codec_.isEmpty());
    const QString width = valueText(track.value("width")), height = valueText(track.value("height"));
    stats_->setText(tr("%1 <b>%2</b>　 Slices <b>%3</b>　 I <b>%4</b>　 P <b>%5</b>　 B <b>%6</b>　 "
                       "Resolution <b>%7</b>　 Profile <b>%8</b>　 Level <b>%9</b>　 Tier <b>%10</b>　 FPS <b>%11</b>")
        .arg(units).arg(units_.size()).arg(frames_.size()).arg(value("i"), value("p"), value("b"),
            width + "×" + height, value("profile").toHtmlEscaped(), value("level").toHtmlEscaped(),
            value("tier").toHtmlEscaped(), rate.toHtmlEscaped()));
    const QSignalBlocker block(unitsView_);
    selectedUnit_ = -1;
    unitTimer_.stop();
    unitRows_.clear();
    unitsView_->clear();
    unitsView_->setEnabled(true);
    syntax_->clear();
    hex_->clear();
    media_->clear();
    hdr_->clear();
    warnings_->clear();
    QSet<QString> types;
    unitsView_->setUpdatesEnabled(false);
    for (int i = 0; i < units_.size(); ++i) {
        const auto entry = units_[i].toObject();
        const auto offset = entry.value("offset").toInteger(-1);
        const auto frame = entry.value("frameNum").toInt(-1);
        const auto type = entry.value("typeName").toString();
        auto *row = new QTreeWidgetItem(unitsView_, {offset < 0 ? QStringLiteral("—") : QString("0x%1").arg(offset, 8, 16, QChar('0')),
            valueText(entry.value("length")), type, frame >= 0 ? QString::number(frame) : QString(), entry.value("info").toString()});
        row->setData(0, Qt::UserRole, i);
        const QColor color(entry.value("color").toString());
        if (color.isValid()) row->setForeground(4, color);
        if (frame >= 0) row->setForeground(3, accent.lighter());
        unitRows_.append(row);
        types.insert(type);
    }
    unitsView_->setUpdatesEnabled(true);
    {
        const QSignalBlocker selected(unitFilter_);
        unitFilter_->clear();
        unitFilter_->addItem(tr("All (%1)").arg(units_.size()), QString());
        auto names = types.values();
        names.sort(Qt::CaseInsensitive);
        for (const auto &name : names) unitFilter_->addItem(name, name);
    }
    filterUnits();
    auto *general = new QTreeWidgetItem(media_, {tr("General"), format.value("format_long_name").toString()});
    jsonTree(general, format);
    general->setExpanded(true);
    for (const auto &entry : mediaInfo_.value("streams").toArray()) {
        const auto stream = entry.toObject();
        auto *row = new QTreeWidgetItem(media_, {tr("%1 #%2").arg(stream.value("codec_type").toString()).arg(stream.value("index").toInt()), stream.value("codec_name").toString()});
        jsonTree(row, stream);
    }
    auto hdr = result_.value("hdr").toObject();
    for (const auto &key : {"color_primaries", "color_transfer", "color_space", "color_range"})
        if (track.contains(key)) hdr.insert(QLatin1String(key), track.value(key));
    jsonTree(hdr_->invisibleRootItem(), hdr);
    filterWarnings();
    timeline_->refresh();
    bitrate_->refresh();
    dropZone_->hide();
    panels_->show();
    exportButton_->setEnabled(true);
    status_->setToolTip({});
    status_->setText(tr("Parsed %1 · %2 units · %3 frames").arg(codec_.toUpper()).arg(units_.size()).arg(frames_.size()));
    if (indexed_) status_->setToolTip(tr("The timeline and bitrate cover the full video track. Syntax, Hex and Export use the selected frame range."));
    if (!unitRows_.isEmpty()) {
        auto *row = selectedFrame_ >= loadedFirst_ && selectedFrame_ <= loadedLast_
            ? unitRows_.value(frames_[selectedFrame_].unit) : nullptr;
        if (!row) row = unitRows_.first();
        const QScopedValueRollback selecting(selectingFrame_, indexed_ && selectedFrame_ >= 0);
        unitsView_->setCurrentItem(row);
        unitsView_->scrollToItem(row);
        showUnit(row);
    }
}

void BitstreamAnalysis::filterUnits()
{
    const auto selected = unitFilter_->currentData().toString();
    int count = 0;
    for (auto *row : unitRows_) {
        const bool visible = selected.isEmpty() || row->text(2) == selected;
        row->setHidden(!visible);
        count += visible;
    }
    auto title = tr("%1 (%2/%3)").arg(codec_ == "av1" ? tr("OBU Unit List") : tr("NAL Unit List"))
        .arg(count).arg(unitRows_.size());
    if (indexed_ && loadedLast_ >= 0) title += tr(" · Frames %1–%2").arg(loadedFirst_).arg(loadedLast_);
    unitCount_->setText(title);
}

void BitstreamAnalysis::filterWarnings()
{
    warnings_->clear();
    const int filter = warningFilter_->currentIndex();
    for (const auto &entry : result_.value("warnings").toArray()) {
        const auto warning = entry.toObject();
        if (filter && warning.value("type").toInt() != filter) continue;
        new QTreeWidgetItem(warnings_, {valueText(warning.value("offset")), warning.value("message").toString()});
    }
    warningCount_->setText(tr("Warnings (%1)").arg(warnings_->topLevelItemCount()));
}

void BitstreamAnalysis::showSyntax(const QJsonObject &node)
{
    syntax_->clear();
    const auto add = [&](const auto &self, QTreeWidgetItem *parent, const QJsonObject &entry) -> void {
        auto *item = new QTreeWidgetItem(parent, {valueText(entry.value("n"))});
        for (const auto &child : entry.value("c").toArray()) self(self, item, child.toObject());
    };
    add(add, syntax_->invisibleRootItem(), node);
    syntax_->expandToDepth(1);
    filterSyntax();
}

void BitstreamAnalysis::filterSyntax()
{
    const auto find = search_->text().trimmed();
    const auto filter = [&](const auto &self, QTreeWidgetItem *item, bool matchedParent) -> bool {
        const bool match = matchedParent || item->text(0).contains(find, Qt::CaseInsensitive);
        bool descendant = false;
        for (int i = 0; i < item->childCount(); ++i) descendant |= self(self, item->child(i), match);
        item->setHidden(!match && !descendant);
        if (!find.isEmpty() && descendant) item->setExpanded(true);
        return match || descendant;
    };
    for (int i = 0; i < syntax_->topLevelItemCount(); ++i) filter(filter, syntax_->topLevelItem(i), false);
}

void BitstreamAnalysis::updateInspector()
{
    if (selectedBytes_.isEmpty()) { hexInfo_->clear(); return; }
    const auto cursor = hex_->textCursor();
    const auto indexOf = [this](int position) {
        const auto block = hex_->document()->findBlock(position);
        const int col = position - block.position();
        return qBound(0, block.blockNumber() * 16 + qBound(0, col >= 59 ? col - 59 : (col - 10) / 3, 15),
                      int(selectedBytes_.size()) - 1);
    };
    const int first = indexOf(cursor.selectionStart()), last = indexOf(qMax(cursor.selectionStart(), cursor.selectionEnd() - 1));
    const auto *bytes = selectedBytes_.constData() + first;
    const int count = qMax(1, last - first + 1);
    QString text = tr("%1 byte(s)　U8 %2　I8 %3").arg(count).arg(quint8(*bytes)).arg(qint8(*bytes));
    if (count >= 2) text += QString("　U16 LE/BE %1 / %2").arg(qFromLittleEndian<quint16>(bytes)).arg(qFromBigEndian<quint16>(bytes));
    if (count >= 4) {
        const auto le = qFromLittleEndian<quint32>(bytes), be = qFromBigEndian<quint32>(bytes);
        text += QString("　U32 LE/BE %1 / %2　F32 %3 / %4").arg(le).arg(be).arg(std::bit_cast<float>(le)).arg(std::bit_cast<float>(be));
    }
    if (count >= 8) {
        const auto le = qFromLittleEndian<quint64>(bytes), be = qFromBigEndian<quint64>(bytes);
        text += QString("　U64 LE/BE %1 / %2　F64 %3 / %4").arg(le).arg(be).arg(std::bit_cast<double>(le)).arg(std::bit_cast<double>(be));
    }
    hexInfo_->setText(text);
}

void BitstreamAnalysis::showFrame(int frame, bool fromPreview)
{
    if (frame < 0 || frame >= frames_.size()) return;
    const auto &entry = frames_[frame];
    selectedFrame_ = frame;
    timeline_->update();
    bitrate_->update();
    timeline_->ensureFrame(frame);
    auto info = tr("Frame %1 · POC %2 · %3 bytes").arg(entry.number).arg(entry.poc < 0 ? QStringLiteral("—") : QString::number(entry.poc)).arg(entry.bytes);
    if (timed_) info += tr("\n%1 s").arg(double(entry.time - originTime_) / 10000000.0, 0, 'f', 3);
    previewInfo_->setText(info);
    if (tabs_->currentIndex() == 1 && !fromPreview) {
        preparePreview();
        previewFrame_ = entry.display;
        seekPreview();
    }
    if (!fromPreview) readFrameDetails(frame);
    if (!readingDetail_ && !selectingFrame_ && unitRows_.value(entry.unit) && !unitRows_[entry.unit]->isHidden()) {
        const QScopedValueRollback guard(selectingFrame_, true);
        unitsView_->setCurrentItem(unitRows_[entry.unit]);
        unitsView_->scrollToItem(unitRows_[entry.unit]);
    }
}

void BitstreamAnalysis::stepFrame(int delta)
{
    if (frames_.isEmpty()) return;
    pausePreview();
    tabs_->setCurrentIndex(1);
    const int current = selectedFrame_ >= 0
        ? (displayPreviewOrder_ ? frames_[selectedFrame_].display : selectedFrame_) : (delta > 0 ? -1 : int(frames_.size()));
    const int next = qBound(0, current + delta, int(frames_.size()) - 1);
    showFrame(displayPreviewOrder_ ? displayOrder_[next] : next);
}

void BitstreamAnalysis::exportReport()
{
    const auto path = QFileDialog::getSaveFileName(this, tr("Export analysis report"),
        QFileInfo(source_).absolutePath() + "/" + QFileInfo(source_).completeBaseName() + "-codecscope.md", tr("Markdown (*.md)"));
    if (path.isEmpty()) return;
    QByteArray report = (QString("# CodecScope — %1\n\n%2\n\n## MediaInfo\n\n").arg(QFileInfo(source_).fileName(), status_->text())).toUtf8();
    const QByteArray fence(3, char(96));
    report += fence + "json\n" + QJsonDocument(mediaInfo_).toJson() + fence
        + "\n\n## Units, color and warnings\n\n" + fence + "json\n" + QJsonDocument(result_).toJson() + fence + '\n';
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(report) != report.size() || !file.commit()) showError(file.errorString());
    else status_->setText(tr("Report saved to %1").arg(QDir::toNativeSeparators(path)));
}

void BitstreamAnalysis::compareFile()
{
    if (source_.isEmpty() || !exportButton_->isEnabled()) { status_->setText(tr("Open and analyze a file first.")); return; }
    const auto path = suggestedMediaFile(tr("Compare with another file"));
    if (path.isEmpty()) return;
    auto *dialog = new QDialog(this);
    dialog->setWindowTitle(tr("Compare Files"));
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->resize(740, 440);
    auto *layout = column(dialog);
    auto *progress = new QLabel(tr("Analyzing second file…"), dialog);
    layout->addWidget(progress);
    auto *comparison = table({tr("Field"), QFileInfo(source_).fileName(), QFileInfo(path).fileName()}, dialog);
    comparison->setColumnWidth(0, 190);
    comparison->setColumnWidth(1, 230);
    layout->addWidget(comparison);
    auto *second = new BitstreamAnalysis(api_, dialog);
    second->hide();
    connect(second, &BitstreamAnalysis::analysisFailed, progress, &QLabel::setText);
    const auto first = result_;
    connect(second, &BitstreamAnalysis::analysisReady, dialog, [first, second, progress, comparison] {
        const auto a = first.value("streamInfo").toObject(), b = second->result_.value("streamInfo").toObject();
        QSet<QString> keys;
        for (auto it = a.begin(); it != a.end(); ++it) keys.insert(it.key());
        for (auto it = b.begin(); it != b.end(); ++it) keys.insert(it.key());
        auto ordered = keys.values();
        ordered.sort();
        const auto append = [comparison](const QString &name, const QString &first, const QString &second) {
            auto *row = new QTreeWidgetItem(comparison, {name, first, second});
            if (first != second) for (int i : {1, 2}) row->setForeground(i, QColor("#ec7777"));
        };
        for (const auto &key : ordered) append(key, valueText(a.value(key)), valueText(b.value(key)));
        QMap<QString, int> distributions[2];
        const QJsonArray sources[]{first.value("nalus").toArray(), second->units_};
        for (int i : {0, 1}) for (const auto &item : sources[i]) ++distributions[i][item.toObject().value("typeName").toString()];
        QSet<QString> types;
        for (const auto &map : distributions) for (auto it = map.begin(); it != map.end(); ++it) types.insert(it.key());
        auto names = types.values();
        names.sort();
        for (const auto &type : names) append(type, QString::number(distributions[0].value(type)), QString::number(distributions[1].value(type)));
        progress->setText(tr("Stream parameters and unit distribution"));
    });
    dialog->show();
    second->openFile(path);
}
}
