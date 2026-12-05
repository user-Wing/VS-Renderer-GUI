#include "ui/BitstreamAnalysis.h"
#include "backend/ThreeFpPlayer.h"
#include "ui/PreviewPane.h"

#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QScopedValueRollback>
#include <QSignalBlocker>
#include <QStandardPaths>
#include <QTreeWidget>
#include <QtEndian>
#include <algorithm>
#include <cmath>
#include <numeric>

namespace vsr {
namespace {
constexpr qint64 analysisBytes = 64 * 1024 * 1024;

QString localTool(const QString &name)
{
    const QDir base(QCoreApplication::applicationDirPath());
    for (const auto &folder : {QString(), QStringLiteral("tools/ffmpeg/")}) {
        const auto file = base.filePath(folder + name + ".exe");
        if (QFileInfo(file).isFile()) return file;
    }
    return QStandardPaths::findExecutable(name);
}

QJsonObject unit(qint64 offset, qint64 length, int type, const QString &name, int frame = -1, int kind = -1)
{
    return {{"offset", offset}, {"length", length}, {"type", type}, {"typeName", name},
        {"frameNum", frame}, {"sliceType", kind}};
}

struct TraceUnit {
    int type = -1;
    int frame = -1;
    int kind = -1;
    QString syntax;
};

QList<TraceUnit> readTrace(QFile &debug, bool av1, int keepFrom)
{
    static const QRegularExpression obuType("\\bobu_type\\s+\\S+\\s+=\\s+(\\d+)");
    static const QRegularExpression frameType("\\bframe_type\\s+\\S+\\s+=\\s+(\\d+)");
    QList<TraceUnit> items;
    TraceUnit current;
    int frame = -1, kind = -1;
    bool active = false;
    const auto finish = [&] {
        if (active) items.append(current);
        current = {};
        active = false;
    };
    while (!debug.atEnd()) {
        const auto line = debug.readLine();
        if (!line.startsWith("[trace_headers ")) continue;
        const auto text = QString::fromUtf8(line.mid(line.indexOf("] ") + 2)).trimmed();
        if (text.startsWith("Packet:")) {
            finish();
            ++frame;
            kind = text.contains("key frame") ? 2 : 1;
        }
        if (av1 && (frame < 0 || text.startsWith("Packet:"))) continue;
        if (av1 && text == "OBU header") finish();
        if (!active) { current.frame = frame; current.kind = kind; active = true; }
        if (av1 && text.contains("obu_type")) {
            const auto type = obuType.match(text);
            if (type.hasMatch()) current.type = type.captured(1).toInt();
        }
        if (av1 && text.contains("frame_type")) {
            const auto picture = frameType.match(text);
            if (picture.hasMatch()) current.kind = picture.captured(1).toInt() == 0 ? 2 : 1;
        }
        if (frame >= keepFrom) current.syntax += text + '\n';
    }
    finish();
    return items;
}

QJsonArray rawUnits(QFile &file, bool av1)
{
    QJsonArray result;
    const auto size = file.size();
    if (!av1) {
        for (qint64 offset = 32; offset + 12 <= size;) {
            if (!file.seek(offset)) break;
            const auto header = file.read(12);
            if (header.size() != 12) break;
            const auto length = qFromLittleEndian<quint32>(header.constData());
            offset += 12;
            if (length > size - offset) break;
            result.append(unit(offset, length, -1, "VP9 Frame", result.size()));
            offset += length;
        }
        return result;
    }
    const QStringList types{"Reserved", "Sequence Header", "Temporal Delimiter", "Frame Header", "Tile Group",
        "Metadata", "Frame", "Redundant Frame Header", "Tile List"};
    for (qint64 start = 0; start < size;) {
        if (!file.seek(start)) break;
        const auto data = file.read(12);
        if (data.isEmpty()) break;
        int at = 0;
        const auto flags = quint8(data[at++]);
        if (flags & 0x81) break;
        const int type = (flags >> 3) & 15;
        if (flags & 4) ++at;
        if (at > data.size()) break;
        quint64 length = size - start - at;
        if (flags & 2) {
            length = 0;
            bool end = false;
            for (int shift = 0; at < data.size() && shift < 56; shift += 7) {
                const auto byte = quint8(data[at++]);
                length |= quint64(byte & 127) << shift;
                if (byte < 128) { end = true; break; }
            }
            if (!end || length > quint64(size - start - at)) break;
        }
        const auto name = type == 15 ? QStringLiteral("Padding") : types.value(type, QStringLiteral("Reserved"));
        const auto next = start + at + qint64(length);
        result.append(unit(start, next - start, type, "OBU " + name));
        start = next;
    }
    return result;
}

QJsonArray jpegMarkers(const QByteArray &data)
{
    constexpr int unitLimit = 50000;
    if (!data.startsWith(QByteArray::fromHex("ffd8"))) return {};
    QJsonArray result{unit(0, 2, 0xd8, "SOI")};
    for (qsizetype at = 2; at + 1 < data.size() && result.size() < unitLimit;) {
        if (quint8(data[at++]) != 0xff) continue;
        const auto marker = quint8(data[at]);
        if (marker == 0xff) continue;
        const auto start = at++ - 1;
        if (marker == 0 || (marker >= 0xd0 && marker <= 0xd7)) continue;
        if (marker == 0xd9) { result.append(unit(start, 2, marker, "EOI")); break; }
        if (at + 2 > data.size()) break;
        const auto length = qFromBigEndian<quint16>(data.constData() + at);
        if (length < 2 || at + length > data.size()) break;
        const QString name = marker >= 0xe0 && marker <= 0xef ? QString("APP%1").arg(marker - 0xe0)
            : marker == 0xda ? "SOS" : marker == 0xdb ? "DQT" : marker == 0xc4 ? "DHT"
            : marker == 0xc0 ? "SOF0" : marker == 0xc2 ? "SOF2" : QString("Marker %1").arg(marker, 2, 16);
        result.append(unit(start, length + 2, marker, name));
        at += length;
    }
    return result;
}
}

BitstreamAnalysis::~BitstreamAnalysis()
{
    cancelProcess();
}

void BitstreamAnalysis::cancelProcess()
{
    if (!process_) return;
    process_->disconnect(this);
    process_->kill();
    process_->waitForFinished(100);
    process_->deleteLater();
    process_.clear();
}

void BitstreamAnalysis::runProcess(const QString &program, const QStringList &arguments, Result done,
    const QString &directory, const QString &errorFile, int timeoutMs)
{
    cancelProcess();
    auto *process = new QProcess(this);
    process_ = process;
    if (!directory.isEmpty()) process->setWorkingDirectory(directory);
    if (!errorFile.isEmpty()) process->setStandardErrorFile(errorFile);
    connect(process, &QProcess::errorOccurred, this, [this, process, done](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart) return;
        process_.clear();
        process->deleteLater();
        done(-1, {}, process->errorString().toUtf8());
    });
    connect(process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
        [this, process, done](int code, QProcess::ExitStatus exit) {
            process_.clear();
            process->deleteLater();
            done(exit == QProcess::NormalExit ? code : -1, process->readAllStandardOutput(), process->readAllStandardError());
        });
    if (timeoutMs > 0)
        QTimer::singleShot(timeoutMs, process, [process] { if (process->state() != QProcess::NotRunning) process->kill(); });
    process->start(program, arguments);
}

void BitstreamAnalysis::openFile(const QString &source)
{
    const QFileInfo file(source);
    if (!file.isFile() || source_ == file.absoluteFilePath()) return;
    reset();
    source_ = file.absoluteFilePath();
    fileName_->setText(file.fileName());
    fileName_->setToolTip(source_);
    resetButton_->show();
    status_->setText(tr("Reading media tracks…"));
    runProcess(localTool("ffprobe"), {"-v", "error", "-show_format", "-show_streams", "-of", "json", source_},
        [this](int code, const QByteArray &bytes, const QByteArray &error) {
            mediaInfo_ = QJsonDocument::fromJson(bytes).object();
            if (code || mediaInfo_.isEmpty()) { showError(QString::fromUtf8(error)); return; }
            {
                const QSignalBlocker block(track_);
                for (const auto &entry : mediaInfo_.value("streams").toArray()) {
                    const auto stream = entry.toObject();
                    if (stream.value("codec_type") != "video") continue;
                    track_->addItem(tr("Stream %1 · %2").arg(stream.value("index").toInt()).arg(stream.value("codec_name").toString()), stream);
                }
                track_->setVisible(track_->count() > 1);
            }
            if (track_->count()) analyzeTrack();
            else installResult({});
        });
}

void BitstreamAnalysis::analyzeTrack()
{
    clearAnalysis();
    const auto stream = track_->currentData().toJsonObject();
    codec_ = stream.value("codec_name").toString();
    status_->setText(tr("Analyzing %1…").arg(codec_.toUpper()));
    const auto extension = QFileInfo(source_).suffix().toLower();
    if (QStringList{"jpg", "jpeg", "png", "webp", "bmp", "gif"}.contains(extension)) {
        readImage(stream);
        return;
    }
    indexTrack();
}

void BitstreamAnalysis::indexTrack()
{
    status_->setText(tr("Indexing the full %1 track…").arg(codec_.toUpper()));
    const auto stream = track_->currentData().toJsonObject();
    runProcess(localTool("ffprobe"), {"-v", "error", "-select_streams", QString::number(stream.value("index").toInt()),
        "-show_packets", "-show_entries", "packet=pts_time,dts_time,size,pos,flags", "-of", "compact=p=0:nk=0", source_},
        [this, stream](int code, const QByteArray &output, const QByteArray &error) {
            if (code) { showError(QString::fromUtf8(error)); return; }
            qsizetype start = 0;
            const QByteArrayView data(output);
            while (start < data.size()) {
                auto end = data.indexOf('\n', start);
                if (end < 0) end = data.size();
                auto line = data.sliced(start, end - start).trimmed();
                start = end + 1;
                ScopeFrame packet;
                double pts = 0, dts = 0;
                bool hasPts = false, hasDts = false, valid = false;
                while (!line.isEmpty()) {
                    auto split = line.indexOf('|');
                    if (split < 0) split = line.size();
                    const auto field = line.first(split);
                    if (field.startsWith("pts_time=")) pts = field.sliced(9).toDouble(&hasPts);
                    else if (field.startsWith("dts_time=")) dts = field.sliced(9).toDouble(&hasDts);
                    else if (field.startsWith("size=")) packet.bytes = field.sliced(5).toLongLong(&valid);
                    else if (field.startsWith("pos=")) {
                        bool known = false;
                        const auto offset = field.sliced(4).toLongLong(&known);
                        if (known) packet.offset = offset;
                    } else if (field.startsWith("flags=")) packet.key = field.sliced(6).contains('K');
                    line = line.sliced(qMin(split + 1, line.size()));
                }
                if (!valid) continue;
                packet.number = int(frames_.size());
                if (hasPts || hasDts) packet.time = std::llround((hasPts ? pts : dts) * 10000000.0);
                if (packet.key) packet.type = 2;
                frames_.append(std::move(packet));
            }
            if (frames_.isEmpty()) { installResult({{"streamInfo", stream}}); return; }
            indexed_ = true;
            const auto format = mediaInfo_.value("format").toObject();
            bool startKnown = false;
            const auto timestamp = format.value("start_time").toString().toDouble(&startKnown);
            originTime_ = startKnown ? std::llround(timestamp * 10000000.0) : 0;
            displayOrder_.resize(frames_.size());
            std::iota(displayOrder_.begin(), displayOrder_.end(), 0);
            timed_ = std::all_of(frames_.cbegin(), frames_.cend(), [](const auto &frame) {
                return frame.time != std::numeric_limits<qint64>::min();
            });
            if (timed_) std::stable_sort(displayOrder_.begin(), displayOrder_.end(), [this](int a, int b) {
                return frames_[a].time < frames_[b].time;
            });
            for (int i = 0; i < displayOrder_.size(); ++i) frames_[displayOrder_[i]].display = i;
            result_ = {{"streamInfo", stream}};
            presentResult();
            readFrameDetails(0);
        }, {}, {}, 0);
}

QStringList BitstreamAnalysis::detailInput() const
{
    QStringList args{"-nostdin", "-y"};
    if (detailStart_ > 0) {
        const auto &start = frames_[detailStart_];
        if (timed_) {
            args << "-seek_timestamp" << "1" << "-ss" << QString::number(double(start.time) / 10000000.0, 'f', 7);
        } else if (start.offset > 0 && QStringList{"h264", "hevc", "vvc"}.contains(codec_)
            && mediaInfo_.value("format").toObject().value("format_name").toString() == codec_) {
            args << "-skip_initial_bytes" << QString::number(start.offset) << "-f" << codec_;
        }
    }
    args << "-i" << source_ << "-map" << QString("0:%1").arg(track_->currentData().toJsonObject().value("index").toInt())
         << "-c:v" << "copy" << "-frames:v" << QString::number(detailLast_ - detailStart_ + 1);
    return args;
}

void BitstreamAnalysis::readFrameDetails(int frame)
{
    if (!indexed_ || frame < 0 || frame >= frames_.size()) return;
    if (readingDetail_ && frame >= detailFirst_ && frame <= detailLast_) return;
    if (!readingDetail_ && frame >= loadedFirst_ && frame <= loadedLast_) return;
    cancelProcess();
    unitTimer_.stop();
    readingDetail_ = true;
    detailLast_ = qMin(int(frames_.size()) - 1, frame + 63);
    detailStart_ = frame;
    while (detailStart_ > 0 && !frames_[detailStart_].key) --detailStart_;
    detailFirst_ = qMax(detailStart_, frame - 24);
    if (!timed_ && mediaInfo_.value("format").toObject().value("format_name").toString() != codec_) detailStart_ = 0;
    status_->setText(tr("Indexed %1 frames · reading details near frame %2…").arg(frames_.size()).arg(frame));
    unitsView_->setEnabled(false);
    parser_ = QDir(QCoreApplication::applicationDirPath()).filePath("tools/codecscope/codecscope.exe");
    if (!temporary_.isValid() || !QStringList{"h264", "hevc", "vvc"}.contains(codec_) || !QFileInfo(parser_).isFile()) {
        analyzeOtherCodec();
        return;
    }
    bitstream_ = temporary_.filePath("stream." + codec_);
    runProcess(localTool("ffmpeg"), QStringList{"-v", "error"} + detailInput() +
        QStringList{"-bsf:v", codec_ + "_mp4toannexb", "-f", codec_, bitstream_},
        [this](int code, const QByteArray &, const QByteArray &) {
            if (code) { bitstream_.clear(); analyzeOtherCodec(); return; }
            readNal(0, true);
        }, {}, {}, 0);
}

void BitstreamAnalysis::readNal(int index, bool summarize)
{
    // The standalone parser accepts a simple relative file name on Windows.
    const auto format = codec_ == "h264" ? QStringLiteral("avc") : codec_;
    const int parserIndex = summarize ? 0 : units_[index].toObject().value("parserIndex").toInt(index);
    runProcess(parser_, {QFileInfo(bitstream_).fileName(), format, QString::number(parserIndex)},
        [this, summarize, index](int code, const QByteArray &summary, const QByteArray &rawSyntax) {
            if (summarize) {
                const auto document = QJsonDocument::fromJson(summary).object();
                if (code || document.value("nalus").toArray().isEmpty()) { bitstream_.clear(); analyzeOtherCodec(); return; }
                installResult(document);
                return;
            }
            if (selectedUnit_ != index) return;
            const int start = rawSyntax.indexOf('{');
            const auto document = start >= 0 ? QJsonDocument::fromJson(rawSyntax.mid(start).trimmed()).object() : QJsonObject();
            showSyntax(document.isEmpty() ? QJsonObject{{"n", QString::fromUtf8(rawSyntax.trimmed())}} : document);
            runPlugins(index, selectedBytes_);
        }, temporary_.path(), {}, summarize ? 0 : 30000);
}

void BitstreamAnalysis::readImage(const QJsonObject &stream)
{
    bitstream_ = source_;
    QFile file(source_);
    if (!file.open(QIODevice::ReadOnly)) { showError(file.errorString()); return; }
    QJsonArray items;
    if (codec_ == "mjpeg") items = jpegMarkers(file.read(analysisBytes));
    if (items.isEmpty()) items.append(unit(0, file.size(), -1, codec_.toUpper(), 0));
    installResult({{"nalus", items}, {"streamInfo", stream}});
    QImage image(source_);
    if (!image.isNull()) { preview_->setImage(image); return; }
    runProcess(localTool("ffmpeg"), {"-v", "error", "-nostdin", "-i", source_, "-frames:v", "1",
        "-vf", "scale=1280:720:force_original_aspect_ratio=decrease", "-f", "image2pipe", "-vcodec", "png", "pipe:1"},
        [this](int code, const QByteArray &bytes, const QByteArray &error) {
            if (code) { previewInfo_->setText(QString::fromUtf8(error.trimmed())); return; }
            preview_->setImage(QImage::fromData(bytes, "PNG"));
        });
}

void BitstreamAnalysis::analyzeOtherCodec()
{
    const bool av1 = codec_ == "av1", vp9 = codec_ == "vp9";
    const auto traceFile = temporary_.filePath("headers.txt");
    auto args = QStringList{"-hide_banner"} + detailInput() + QStringList{"-bsf:v", "trace_headers"};
    if ((av1 || vp9) && temporary_.isValid()) {
        bitstream_ = temporary_.filePath(av1 ? "stream.obu" : "stream.ivf");
        args << "-f" << (av1 ? "obu" : "ivf") << bitstream_;
    } else {
        bitstream_.clear();
        args << "-f" << "null" << "-";
    }
    runProcess(localTool("ffmpeg"), args, [this, av1, vp9, traceFile](int code, const QByteArray &, const QByteArray &error) {
        QFile log(traceFile);
        if (code || !log.open(QIODevice::ReadOnly)) {
            bitstream_.clear();
            QJsonArray packets;
            trace_.clear();
            for (int frame = detailFirst_; frame <= detailLast_; ++frame) {
                packets.append(unit(-1, frames_[frame].bytes, -1, tr("Video packet"), frame - detailStart_, frames_[frame].type));
                trace_.append(QString{});
            }
            installResult({{"nalus", packets}});
            status_->setToolTip(error.isEmpty() ? tr("Syntax tracing is unavailable for this track.") : QString::fromUtf8(error));
            return;
        }
        const auto details = readTrace(log, av1, detailFirst_ - detailStart_);
        log.close();
        QFile::remove(traceFile);
        QJsonArray items;
        QFile raw(bitstream_);
        if (!bitstream_.isEmpty() && raw.open(QIODevice::ReadOnly)) items = rawUnits(raw, av1);
        trace_.clear();
        if (items.isEmpty()) {
            for (const auto &entry : details) {
                items.append(unit(-1, 0, -1, entry.frame < 0 ? tr("Track header") : tr("Packet"), entry.frame, entry.kind));
                trace_.append(entry.syntax);
            }
        } else {
            int detail = vp9 && !details.isEmpty() && details.first().frame < 0 ? 1 : 0;
            for (int row = 0; row < items.size(); ++row) {
                auto item = items[row].toObject();
                if (detail < details.size() && (!av1 || details[detail].type == item.value("type").toInt())) {
                    const auto &entry = details[detail++];
                    trace_.append(entry.syntax);
                    item["frameNum"] = entry.frame;
                    item["sliceType"] = entry.kind;
                } else {
                    if (av1 && detail < details.size()) item["frameNum"] = details[detail].frame;
                    trace_.append(QString{});
                }
                items.replace(row, item);
            }
        }
        installResult({{"nalus", items}});
    }, {}, traceFile, 0);
}

void BitstreamAnalysis::installResult(QJsonObject result)
{
    result_ = std::move(result);
    units_ = result_.value("nalus").toArray();
    if (indexed_) {
        for (int frame = loadedFirst_; frame <= loadedLast_; ++frame) frames_[frame].unit = -1;
        const bool hasTrace = !trace_.isEmpty();
        QStringList selectedTrace;
        QJsonArray selectedUnits;
        int frame = detailStart_;
        for (int i = 0; i < units_.size(); ++i) {
            auto entry = units_[i].toObject();
            const int relative = entry.value("frameNum").toInt(-1);
            if (relative >= 0) frame = detailStart_ + relative;
            if (frame < detailFirst_ || frame > detailLast_ || frame >= frames_.size()) continue;
            entry["parserIndex"] = i;
            if (relative >= 0) {
                entry["frameNum"] = frame;
                auto &packet = frames_[frame];
                const int type = entry.value("type").toInt();
                const bool picture = codec_ != "av1" || type == 3 || type == 6;
                if (picture && packet.unit < 0) {
                    packet.unit = int(selectedUnits.size());
                    packet.poc = entry.value("slicePoc").toInt(-1);
                    const int kind = entry.value("sliceType").toInt(-1);
                    if (kind >= 0) packet.type = kind;
                    const auto info = entry.value("info").toString();
                    if (info.startsWith("P Slice")) packet.type = 1;
                    if (info.startsWith("B Slice")) packet.type = 0;
                    if (info.startsWith("I Slice") || info.startsWith("IDR Slice")) packet.type = 2;
                    packet.references.clear();
                    for (const auto &reference : entry.value("refPocs").toArray()) packet.references.append(reference.toInt());
                }
                if (packet.unit < 0 && i + 1 == units_.size()) packet.unit = int(selectedUnits.size());
            }
            selectedUnits.append(entry);
            if (hasTrace) selectedTrace.append(trace_.value(i));
        }
        units_ = std::move(selectedUnits);
        trace_ = std::move(selectedTrace);
        loadedFirst_ = detailFirst_;
        loadedLast_ = detailLast_;
        readingDetail_ = false;
        result_["nalus"] = units_;
        result_["firstFrame"] = loadedFirst_;
        result_["lastFrame"] = loadedLast_;
        result_["totalFrames"] = frames_.size();
        presentResult();
        emit analysisReady();
        return;
    }
    QMap<int, ScopeFrame> frames;
    for (int index = 0; index < units_.size(); ++index) {
        const auto entry = units_[index].toObject();
        const int number = entry.value("frameNum").toInt(-1);
        if (number < 0) continue;
        auto &frame = frames[number];
        frame.number = number;
        frame.bytes += entry.value("length").toInteger();
        if (frame.unit < 0) {
            frame.unit = index;
            frame.poc = entry.value("slicePoc").toInt(-1);
            frame.type = entry.value("sliceType").toInt(-1);
            const auto info = entry.value("info").toString();
            if (info.startsWith("P Slice")) frame.type = 1;
            if (info.startsWith("B Slice")) frame.type = 0;
            if (info.startsWith("I Slice") || info.startsWith("IDR Slice")) frame.type = 2;
            for (const auto &reference : entry.value("refPocs").toArray()) frame.references.append(reference.toInt());
        }
    }
    frames_ = frames.values();
    displayOrder_.resize(frames_.size());
    std::iota(displayOrder_.begin(), displayOrder_.end(), 0);
    for (int begin = 0; begin < frames_.size();) {
        int end = begin + 1;
        while (end < frames_.size() && frames_[end].poc != 0) ++end;
        const auto first = displayOrder_.begin() + begin, last = displayOrder_.begin() + end;
        if (std::all_of(first, last, [this](int frame) { return frames_[frame].poc >= 0; }))
            std::stable_sort(first, last, [this](int a, int b) { return frames_[a].poc < frames_[b].poc; });
        begin = end;
    }
    for (int i = 0; i < displayOrder_.size(); ++i) frames_[displayOrder_[i]].display = i;
    presentResult();
    emit analysisReady();
}

void BitstreamAnalysis::showUnit(QTreeWidgetItem *item)
{
    if (!item) return;
    unitTimer_.stop();
    selectedUnit_ = item->data(0, Qt::UserRole).toInt();
    const auto entry = units_[selectedUnit_].toObject();
    const auto offset = entry.value("offset").toInteger(-1);
    const auto length = entry.value("length").toInteger();
    syntaxTitle_->setText(tr("#%1 %2 @ %3").arg(selectedUnit_).arg(entry.value("typeName").toString())
        .arg(offset < 0 ? QStringLiteral("—") : QString("0x%1").arg(offset, 8, 16, QChar('0'))));
    selectedBytes_.clear();
    QFile file(bitstream_);
    if (offset >= 0 && length > 0 && file.open(QIODevice::ReadOnly) && file.seek(offset))
        selectedBytes_ = file.read(qMin<qint64>(length, 64 * 1024));
    QString dump;
    for (qsizetype at = 0; at < selectedBytes_.size(); at += 16) {
        const auto row = selectedBytes_.mid(at, 16);
        QString ascii;
        for (unsigned char byte : row) ascii += byte >= 32 && byte < 127 ? QChar(byte) : QChar('.');
        dump += QString("%1  %2  %3\n").arg(offset + at, 8, 16, QChar('0'))
            .arg(QString::fromLatin1(row.toHex(' ')).leftJustified(47), ascii);
    }
    hex_->setPlainText(dump);
    updateInspector();
    if (length > selectedBytes_.size() && !selectedBytes_.isEmpty())
        hexInfo_->setText(tr("Showing %1 of %2 bytes.").arg(selectedBytes_.size()).arg(length));
    if (!selectingFrame_) {
        const auto frame = std::find_if(frames_.cbegin(), frames_.cend(),
            [&entry](const ScopeFrame &value) { return value.number == entry.value("frameNum").toInt(-1); });
        if (frame != frames_.cend()) {
            const QScopedValueRollback selecting(selectingFrame_, true);
            showFrame(int(frame - frames_.cbegin()));
        }
    }
    if (trace_.isEmpty() && (codec_ == "h264" || codec_ == "hevc" || codec_ == "vvc") && bitstream_ != source_) {
        syntax_->clear();
        unitTimer_.start();
    } else {
        auto text = trace_.value(selectedUnit_);
        if (text.isEmpty()) text = QString::fromUtf8(QJsonDocument(entry).toJson());
        QJsonArray fields;
        for (const auto &line : text.split('\n', Qt::SkipEmptyParts)) fields.append(QJsonObject{{"n", line}});
        showSyntax({{"n", entry.value("typeName")}, {"c", fields}});
    }
}

void BitstreamAnalysis::preparePreview()
{
    if (source_.isEmpty() || !preview_->image().isNull() || track_->currentIndex() < 0) return;
    const int stream = track_->currentData().toJsonObject().value("index").toInt();
    if (previewTrack_ == stream && player_->snapshot().state != ThreeFpState::Failed) {
        preview_->setSurfaceActive(true);
        player_->redraw();
        return;
    }
    player_->stop();
    preview_->setSurfaceActive(true);
    player_->setMuted(true);
    previewTrack_ = stream;
    previewOpening_ = player_->openFile(source_);
    previewTimer_.start();
    if (!previewOpening_) previewInfo_->setText(player_->lastError());
}

void BitstreamAnalysis::pausePreview()
{
    if (player_->snapshot().state == ThreeFpState::Playing) player_->pause();
    playButton_->setText(tr("▶ Play"));
}

void BitstreamAnalysis::seekPreview()
{
    if (previewOpening_ || previewTrack_ < 0) return;
    if (timed_ && previewFrame_ >= 0 && previewFrame_ < displayOrder_.size())
        player_->seek(qMax<qint64>(0, frames_[displayOrder_[previewFrame_]].time - originTime_));
    else player_->seekFrame(qMax(0, previewFrame_));
}

void BitstreamAnalysis::updatePreview()
{
    const auto snap = player_->snapshot();
    if (snap.state == ThreeFpState::Failed) {
        previewInfo_->setText(player_->lastError());
        previewOpening_ = false;
        previewTimer_.stop();
        playButton_->setText(tr("▶ Play"));
        return;
    }
    if (previewOpening_ && (snap.state == ThreeFpState::Ready || snap.state == ThreeFpState::Paused)) {
        previewOpening_ = false;
        if (snap.selectedVideoStream != previewTrack_ && !player_->selectVideo(previewTrack_)) {
            previewInfo_->setText(player_->lastError());
            return;
        }
        preview_->setVideoSize(QSize(snap.videoWidth, snap.videoHeight));
        seekPreview();
    }
    if (snap.state == ThreeFpState::Playing && snap.frameIndex >= 0 && !displayOrder_.isEmpty()) {
        int next = int(qBound<qint64>(0, snap.frameIndex, displayOrder_.size() - 1));
        if (timed_) {
            const auto after = std::upper_bound(displayOrder_.cbegin(), displayOrder_.cend(), snap.position100ns + originTime_,
                [this](qint64 time, int frame) { return time < frames_[frame].time; });
            next = qMax(0, int(after - displayOrder_.cbegin()) - 1);
        }
        if (next != previewFrame_) {
            previewFrame_ = next;
            showFrame(displayOrder_[next], true);
        }
    }
    if (snap.state == ThreeFpState::Ended) playButton_->setText(tr("▶ Play"));
}
}
