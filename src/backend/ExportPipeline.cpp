#include "backend/ExportPipeline.h"

#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QThread>
#include <QLibrary>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <cmath>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace vsr {
namespace {

QString resolveExecutable(const QString &requested, const QString &applicationDirectory,
                          const QString &bundledRelative, const QString &localFallback = {})
{
    const QFileInfo requestedInfo(requested);
    if (requestedInfo.isAbsolute() && requestedInfo.isFile())
        return requestedInfo.absoluteFilePath();
    const QString shared = QDir(applicationDirectory).filePath(requestedInfo.fileName());
    if (QFileInfo::exists(shared))
        return shared;
    const QString bundled = QDir(applicationDirectory).filePath(bundledRelative);
    if (QFileInfo::exists(bundled))
        return bundled;
    const QString found = QStandardPaths::findExecutable(requested);
    if (!found.isEmpty())
        return found;
    if (!localFallback.isEmpty() && QFileInfo::exists(localFallback))
        return localFallback;
    return {};
}

bool isVideoMap(const QString &value)
{
    return value == QStringLiteral("0:v") || value == QStringLiteral("0:v?") ||
        value.startsWith(QStringLiteral("0:v:"));
}

QStringList commandTokens(const QString &command)
{
    auto tokens = QProcess::splitCommand(command.trimmed());
    for (int i = 1; i < tokens.size(); ++i) {
        const auto &option = tokens[i - 1];
        if (option == "-c" || option.startsWith("-c:") || option.startsWith("-codec") || option.endsWith("codec"))
            tokens[i].replace("\\_", "_");
    }
    return tokens;
}

QString encoderFor(const QStringList &tokens, const QString &type, int index)
{
    QString encoder;
    for (int i = 1; i + 1 < tokens.size(); ++i) {
        const auto &option = tokens[i];
        if (option == "-c" || option == "-codec" || option == "-" + type + "codec" ||
            option == "-c:" + type || option == "-codec:" + type ||
            option == QString("-c:%1:%2").arg(type).arg(index) ||
            option == QString("-codec:%1:%2").arg(type).arg(index))
            encoder = tokens[i + 1].toLower();
    }
    return encoder;
}

QStringList videoOptionAdvice(const QStringList &tokens, const QString &encoder)
{
    // FFmpeg uses the last matching option for the output stream.
    QHash<QString, QString> options;
    static const QRegularExpression option(R"(^-(crf|qp|cq|preset|qmin|qmax|pass|vf|filter)(?::v(?::0)?)?$)");
    for (int i = 1; i + 1 < tokens.size(); ++i) {
        const auto match = option.match(tokens[i]);
        if (match.hasMatch()) options[match.captured(1)] = tokens[++i];
    }
    QStringList messages;
    const auto check = [&](const QString &name, int low, int high) {
        if (!options.contains(name)) return;
        bool ok = false;
        const auto value = options[name].toDouble(&ok);
        if (!ok || !std::isfinite(value) || value < low || value > high)
            messages << QStringLiteral("警告：%1 的 %2 值 %3 无效，请将 -%4 设为 %5 至 %6。")
                .arg(encoder, name.toUpper(), options[name], name).arg(low).arg(high);
    };
    if (encoder == "libsvtav1") {
        check("crf", 0, 63);
        check("qp", 0, 63);
        check("preset", -2, 13);
    } else if (encoder == "libaom-av1" || encoder == "libvpx-vp9" || encoder == "libvpx") {
        check("crf", -1, 63);
    } else if (encoder == "libx264" || encoder == "libx265") {
        check("crf", -1, 51);
    } else if (encoder.endsWith("_nvenc")) {
        if (options.contains("crf")) messages << QStringLiteral("警告：%1 不使用 CRF，请改用 -cq。").arg(encoder);
        check("cq", 0, encoder == "av1_nvenc" ? 63 : 51);
    } else if (encoder.endsWith("_qsv") && options.contains("crf")) {
        messages << QStringLiteral("警告：%1 不使用 CRF，请检查 -global_quality。").arg(encoder);
    }
    if (options.contains("crf") && options.contains("qp"))
        messages << QStringLiteral("警告：同时指定了 CRF 和 QP，请只保留一种质量控制方式。");
    if (options.contains("pass") && (options.contains("crf") || options.contains("cq") || options.contains("qp")))
        messages << QStringLiteral("警告：两遍编码与固定质量选项可能冲突，请检查 -pass 和目标码率。");
    if (options.contains("qmin") && options.contains("qmax") && options["qmin"].toDouble() > options["qmax"].toDouble())
        messages << QStringLiteral("警告：-qmin 不能大于 -qmax。");
    if (encoder == "copy" && (options.contains("vf") || options.contains("filter")))
        messages << QStringLiteral("警告：-c:v copy 不能与视频滤镜同时使用，请指定视频编码器。");
    return messages;
}

struct SourceTrack {
    int index;
    int typeIndex;
    QString type;
    QString layout;
    QJsonObject tags;
    QString label() const {
        const auto description = QStringList{tags.value("language").toString(), tags.value("title").toString()};
        const auto info = description.join(' ').trimmed();
        return QString("0:%1:%2%3").arg(type).arg(typeIndex).arg(info.isEmpty() ? QString() : " (" + info + ")");
    }
};

QList<SourceTrack> sourceTracks(const QJsonArray &streams)
{
    QList<SourceTrack> tracks;
    QHash<QString, int> counts;
    for (const auto &entry : streams) {
        const auto stream = entry.toObject();
        const auto type = stream.value("type").toString().left(1);
        if (type.isEmpty()) continue;
        tracks.append({stream.value("index").toInt(-1), counts[type]++, type,
                       stream.value("channelLayout").toString(), stream.value("metadata").toObject()});
    }
    return tracks;
}

QList<int> streamMatches(const QString &map, const QList<SourceTrack> &tracks, bool &understood)
{
    const QString spec = map.startsWith('-') ? map.mid(1) : map;
    const QString bare = spec.endsWith('?') ? spec.chopped(1) : spec;
    if (bare != "0" && !bare.startsWith("0:")) return {};
    static const QRegularExpression supported("^0(?::([vasdtV])(?::(\\d+|m:[^:]+(?::.*)?))?|:(\\d+)|:(m:[^:]+(?::.*)?))?$");
    const auto match = supported.match(bare);
    understood = match.hasMatch() && match.captured(1) != "V";
    if (!understood) return {};
    bool absolute = false, relative = false;
    const int streamIndex = match.captured(3).toInt(&absolute);
    const int typeIndex = match.captured(2).toInt(&relative);
    const auto meta = match.captured(4).isEmpty() ? match.captured(2) : match.captured(4);
    const auto tag = meta.mid(2).section(':', 0, 0);
    QList<int> found;
    for (int i = 0; i < tracks.size(); ++i) {
        const auto &track = tracks[i];
        if (!match.captured(1).isEmpty() && match.captured(1) != track.type) continue;
        if ((absolute && track.index != streamIndex) || (relative && track.typeIndex != typeIndex)) continue;
        if (meta.startsWith("m:") && (!track.tags.contains(tag) ||
            (meta.count(':') >= 2 && track.tags.value(tag).toString() != meta.section(':', 2)))) continue;
        found.append(i);
    }
    return found;
}

}

bool ExportPipeline::isVideoEnhancer(const QString &command)
{
    auto program = QProcess::splitCommand(command.trimmed()).value(0);
    program.replace('\\', '/');
    return QFileInfo(program).completeBaseName().compare("videoenhancer", Qt::CaseInsensitive) == 0;
}

QString ExportPipeline::videoEnhancerError()
{
    return QStringLiteral("错误：你将VideoEnhancer超分参数传入了VSR。请关闭3FUI中的VideoEnhancer插件后重试。");
}

QString ExportPipeline::ffmpegForCommand(const QString &command, const QString &applicationDirectory, const QString &customFfmpeg)
{
    const auto requested = commandTokens(command).value(0);
    if (requested.isEmpty()) return {};
    const bool custom = !QFileInfo(requested).isAbsolute() && !customFfmpeg.isEmpty();
    if (custom && !QFileInfo(customFfmpeg).isFile()) return {};
    return resolveExecutable(custom ? customFfmpeg : requested, applicationDirectory,
        QStringLiteral("runtime/ffmpeg/ffmpeg.exe"),
        QStringLiteral("C:\\PortableSoft\\FFmpegFreeUI ReadyToRun x64\\ffmpeg.exe"));
}

QStringList ExportPipeline::commandAdvice(const QString &command, const QJsonArray &streams, bool image, QString *hardware)
{
    if (hardware) hardware->clear();
    if (isVideoEnhancer(command)) return {videoEnhancerError()};
    const auto tokens = commandTokens(command);
    if (tokens.size() < 2) return {};
    const auto video = encoderFor(tokens, "v", 0);
    QStringList messages;
    if (!tokens.contains("-vn")) messages = videoOptionAdvice(tokens, video);
    if (!image && !tokens.contains("-vn") && !video.isEmpty() && video != "copy") {
        static const QStringList preferred{"libsvtav1", "libaom-av1", "av1_nvenc", "libvvenc", "av1_qsv"};
        if (!preferred.contains(video)) messages << QStringLiteral("警告：你正在使用非Pareto最优编码器。");
        if (video == "libaom-av1" || video == "libvvenc")
            messages << QStringLiteral("警告：你正在使用极慢的编码器。推荐使用svtav1和av1_nvenc。");
        if (hardware && (video == "av1_nvenc" || video == "av1_qsv")) *hardware = video;
    }
    static const QRegularExpression placebo(R"((?:^|[,;])\s*libplacebo(?:@[^=,;]+)?=(?:[^,;]*:)?(?:custom_shader_\w+|w|h|width|height)=)");
    for (int i = 1; i + 1 < tokens.size(); ++i) {
        if ((tokens[i] == "-vf" || tokens[i] == "-filter:v" || tokens[i].startsWith("-filter:v:")) &&
            placebo.match(tokens[i + 1]).hasMatch()) {
            messages << QStringLiteral("警告：你正在使用ffmpeg调用libplacebo着色器超分，它会排在VS的后面。");
            break;
        }
    }
    if (streams.isEmpty()) return messages;
    const auto tracks = sourceTracks(streams);
    QList<int> mapped;
    bool known = true;
    for (int i = 1; i + 1 < tokens.size(); ++i) {
        if (tokens[i] != "-map") continue;
        const auto map = tokens[++i];
        if (map != "0" && !map.startsWith("0:") && !map.startsWith("-0:")) continue;
        bool understood = true;
        const auto matches = streamMatches(map, tracks, understood);
        known = known && understood;
        if (map.startsWith('-')) {
            for (int match : matches) mapped.removeAll(match);
        } else {
            mapped += matches;
            if (understood && matches.isEmpty() && !isVideoMap(map))
                messages << QStringLiteral("警告：目标视频不存在 %1 流，会自动忽略。").arg(map.endsWith('?') ? map.chopped(1) : map);
        }
    }
    QStringList discarded;
    for (int i = 0; i < tracks.size(); ++i) {
        const auto &track = tracks[i];
        if (track.type != "a" && track.type != "s") continue;
        if (!mapped.contains(i) || tokens.contains(track.type == "a" ? "-an" : "-sn"))
            discarded << track.label();
    }
    if (known && !discarded.isEmpty())
        messages << QStringLiteral("警告：原视频的以下音频/字幕流会被丢弃：%1。").arg(discarded.join(QStringLiteral("、")));
    int audioIndex = 0;
    for (int index : mapped) {
        const auto &track = tracks[index];
        if (track.type != "a" || tokens.contains("-an")) continue;
        const auto codec = encoderFor(tokens, "a", audioIndex);
        if ((codec == "libopus" || codec == "opus") && track.layout == "5.1(side)") {
            bool layoutSet = false;
            for (int i = 1; i + 1 < tokens.size(); ++i) {
                const auto &option = tokens[i];
                const auto &value = tokens[i + 1];
                for (const auto *key : {"-channel_layout", "-ch_layout", "-ac", "-filter", "-mapping_family"}) {
                    if (option == key || option == QString(key) + ":a" || option == QString("%1:a:%2").arg(key).arg(audioIndex)) {
                        if (QString(key) == "-ac") layoutSet |= value.toInt() > 0 && value.toInt() != 6;
                        else if (QString(key) == "-filter") layoutSet |= (value.contains("channelmap") || value.contains("channel_layout")) && value.contains("5.1") && !value.contains("5.1(side)");
                        else if (QString(key) == "-mapping_family") layoutSet |= value == "255";
                        else layoutSet |= value != "5.1(side)";
                    }
                }
                if (option == "-af") layoutSet |= (value.contains("channelmap") || value.contains("channel_layout")) && value.contains("5.1") && !value.contains("5.1(side)");
            }
            if (!layoutSet) messages << QStringLiteral("错误：%1 是 5.1(side)，转 Opus 可能导致 -22。请手动将输出声道布局设为 5.1。").arg(track.label());
        }
        ++audioIndex;
    }
    messages.removeDuplicates();
    return messages;
}

QString ExportPipeline::failureAdvice(const QString &stderrText)
{
    // Use the encoder's own limits. CRF ranges vary with the encoder and build.
    static const QRegularExpression range(
        R"(Value ([-+.\deE]+) for parameter '([\w:-]+)' out of range (\[[^\]\r\n]+\]))",
        QRegularExpression::CaseInsensitiveOption);
    const auto match = range.match(stderrText);
    if (match.hasMatch())
        return QStringLiteral("参数 -%1 的值 %2 超出允许范围 %3，请调整后重试。")
            .arg(match.captured(2), match.captured(1), match.captured(3));
    static const QRegularExpression quality(R"(Valid quality based range:\s*([^\r\n]+))");
    const auto qualityMatch = quality.match(stderrText);
    if (qualityMatch.hasMatch())
        return QStringLiteral("CRF 质量值超出编码器范围 %1，请调整 -crf。").arg(qualityMatch.captured(1));

    // Prefer a specific cause over the cascading failures at the end of the log.
    static const QPair<QString, QString> hints[] = {
        {"No space left on device", "输出磁盘空间不足，请释放空间或更换输出目录。"},
        {"Permission denied", "文件访问被拒绝，请检查目录权限和文件占用。"},
        {"No such file or directory", "文件或目录不存在，请检查输入、字幕、滤镜文件和输出路径。"},
        {"CRF/CQP is incompatible", "CRF/CQP 与其他码率控制选项冲突，请检查两遍编码和码率设置。"},
        {"Invalid crf", "CRF 值无效，请检查 -crf 是否在当前编码器支持的范围内。"},
        {"Error setting option crf", "请检查 -crf 的数值和编码器支持的范围。"},
        {"matches no streams", "找不到指定轨道，请核对 -map 索引，或为可选轨道添加 ?。"},
        {"Unknown encoder", "当前 FFmpeg 缺少指定编码器，请检查 -c:v、-c:a 或更换 FFmpeg。"},
        {"Unrecognized option", "当前 FFmpeg 无法识别参数，请核对选项拼写和版本。"},
        {"No such filter", "当前 FFmpeg 缺少指定滤镜，请核对滤镜名和构建版本。"},
        {"not divisible by 2", "输出尺寸不符合编码要求，请将宽高调整为偶数。"},
        {"Driver does not support the required nvenc API", "NVENC 需要更高版本的 NVIDIA 驱动，请更新驱动或切换软件编码。"},
        {"No capable devices found", "NVENC 未找到可用设备，请检查显卡、驱动、位深和分辨率，或改用软件编码。"},
        {"OpenEncodeSessionEx failed", "NVENC 无法创建编码会话，请降低并发并检查驱动。"},
        {"Invalid channel layout", "音频声道布局无效，请检查声道映射与音频编码器。"},
        {"not supported in container", "当前轨道与容器不兼容，请转码或移除该轨道。"},
        {"Could not find tag for codec", "容器无法封装当前编码，请检查复制的轨道或改用兼容编码。"}
    };
    for (const auto &[pattern, advice] : hints)
        if (stderrText.contains(pattern, Qt::CaseInsensitive)) return advice;
    return {};
}

ExportPipeline::ExportPipeline(QObject *parent)
    : QObject(parent), ffmpeg_(new QProcess(this)), vspipe_(new QProcess(this))
{
    vspipe_->setStandardOutputProcess(ffmpeg_);
    connect(ffmpeg_, &QProcess::readyReadStandardError, this, [this] {
        const auto data = ffmpeg_->readAllStandardError();
        ffmpegErrors_.append(data);
        if (ffmpegErrors_.size() > 65536) ffmpegErrors_.remove(0, ffmpegErrors_.size() - 65536);
        emit logMessage(QString::fromLocal8Bit(data).trimmed());
    });
    connect(vspipe_, &QProcess::readyReadStandardError, this, [this] {
        const auto data = vspipe_->readAllStandardError();
        emit logMessage(QString::fromLocal8Bit(data).trimmed());
        producerBuffer_ += data;
        int end;
        while ((end = producerBuffer_.indexOf('\n')) >= 0) {
            const auto line = producerBuffer_.left(end).trimmed();
            producerBuffer_.remove(0, end + 1);
            if (line.startsWith("__VSR_DURATION__=")) emit durationKnown(line.mid(17).toDouble());
            if (awaitingSegment_ && !stopping_ && line.startsWith("__VSR_SEGMENT__="))
                startSegment(line.mid(16));
        }
    });
    connect(ffmpeg_, &QProcess::readyReadStandardOutput, this, &ExportPipeline::readProgress);
    for (auto *process : {ffmpeg_, vspipe_}) {
        connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error) {
            if (error != QProcess::FailedToStart)
                return;
            processError_ = process->errorString();
            if (vspipe_->state() != QProcess::NotRunning)
                vspipe_->kill();
            finishIfDone();
        });
        connect(process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
                [this, process](int, QProcess::ExitStatus) {
            if (process == ffmpeg_ && vspipe_->state() != QProcess::NotRunning) {
                consumerFinishedEarly_ = ffmpeg_->exitStatus() == QProcess::NormalExit && ffmpeg_->exitCode() == 0;
                vspipe_->kill();
            }
            finishIfDone();
        });
    }
}

ExportPlan ExportPipeline::buildPlan(const QString &command, const QString &sourcePath,
                                     const QString &outputPath, const QString &scriptPath,
                                     const QString &applicationDirectory, const QString &customFfmpeg,
                                     const QJsonArray &streams, const QString &script)
{
    ExportPlan plan;
    if (isVideoEnhancer(command)) {
        plan.error = videoEnhancerError();
        return plan;
    }
    QStringList tokens = commandTokens(command);
    if (tokens.size() < 2) {
        plan.error = QStringLiteral("请输入完整 FFmpeg 命令。");
        return plan;
    }
    if (tokens.contains(QStringLiteral("-filter_complex")) || tokens.contains(QStringLiteral("-lavfi"))) {
        plan.error = QStringLiteral("3FUI 参数兼容模式暂不接受 -filter_complex/-lavfi；请使用 -filter:v 和 -filter:a。");
        return plan;
    }

    const QString requestedFfmpeg = tokens.takeFirst();
    const QFileInfo explicitPath(requestedFfmpeg);
    if (!customFfmpeg.isEmpty() && !explicitPath.isAbsolute() && !QFileInfo(customFfmpeg).isFile()) {
        plan.error = QStringLiteral("自定义 FFmpeg 路径已失效，请在设置中更新或清空。");
        return plan;
    }
    plan.ffmpegProgram = ffmpegForCommand(command, applicationDirectory, customFfmpeg);
    plan.vspipeProgram = resolveExecutable(
        QStringLiteral("vspipe.exe"), applicationDirectory,
        QStringLiteral("tools/vapoursynth/Lib/site-packages/vapoursynth/vspipe.exe"));
    if (plan.ffmpegProgram.isEmpty()) {
        plan.error = QStringLiteral("找不到 ffmpeg.exe；请把它放在程序目录、PATH，或使用绝对路径开头的命令。");
        return plan;
    }
    if (plan.vspipeProgram.isEmpty()) {
        plan.error = QStringLiteral("便携 VapourSynth 运行时缺少 vspipe.exe。");
        return plan;
    }
    if (!QFileInfo::exists(sourcePath) || outputPath.trimmed().isEmpty() || scriptPath.trimmed().isEmpty()) {
        plan.error = QStringLiteral("源文件、输出路径或 VPY 脚本无效。");
        return plan;
    }

    if (QFileInfo(outputPath).suffix().compare(QStringLiteral("mkv"), Qt::CaseInsensitive) != 0) {
        plan.error = QStringLiteral("导出仅支持 MKV，请使用 .mkv 扩展名。");
        return plan;
    }
    if (QFileInfo(outputPath).absoluteFilePath().compare(QFileInfo(sourcePath).absoluteFilePath(), Qt::CaseInsensitive) == 0) {
        plan.error = QStringLiteral("输出文件不能覆盖源视频。");
        return plan;
    }

    const auto tracks = sourceTracks(streams);
    static const QRegularExpression indexedMap("^0:[as](?::\\d+)?$");
    static const QRegularExpression numberedStream("^0:\\d+\\??$");
    int sourceIndex = -1;
    int outputIndex = -1;
    bool videoMapped = false;
    for (int i = 0; i < tokens.size(); ++i) {
        if (tokens[i] == QStringLiteral("<输入文件>")) {
            sourceIndex = i;
            tokens[i] = QDir::toNativeSeparators(sourcePath);
        } else if (tokens[i] == QStringLiteral("<输出文件>")) {
            outputIndex = i;
            tokens[i] = QDir::toNativeSeparators(outputPath);
        }
        if (tokens[i] == QStringLiteral("-map") && i + 1 < tokens.size() && isVideoMap(tokens[i + 1])) {
            tokens[i + 1] = QStringLiteral("1:v:0?");
            videoMapped = true;
        } else if (tokens[i] == "-map" && i + 1 < tokens.size()) {
            auto &map = tokens[i + 1];
            bool understood = true;
            const auto matches = streamMatches(map, tracks, understood);
            if (map == "0") {
                tokens.insert(i + 2, QStringLiteral("-map"));
                tokens.insert(i + 3, QStringLiteral("-0:v?"));
                i += 3;
            } else if (numberedStream.match(map).hasMatch() && matches.size() == 1 && tracks[matches.first()].type == "v") {
                map = QStringLiteral("1:v:0?");
                videoMapped = true;
            } else if (indexedMap.match(map).hasMatch() || (!tracks.isEmpty() && !map.startsWith('-') &&
                matches.isEmpty() && understood && map.startsWith("0:") && !map.endsWith('?'))) {
                map += '?';
            }
        }
        if ((tokens[i] == QStringLiteral("-filter:v") || tokens[i] == QStringLiteral("-filter:v:0") ||
             tokens[i] == QStringLiteral("-vf")) && i + 1 < tokens.size() &&
            tokens[i + 1].contains(QStringLiteral("scale_cuda")) &&
            !tokens[i + 1].contains(QStringLiteral("hwupload_cuda"))) {
            tokens[i + 1].prepend(QStringLiteral("hwupload_cuda,"));
        }
    }
    if (sourceIndex < 1 || tokens[sourceIndex - 1] != QStringLiteral("-i")) {
        plan.error = QStringLiteral("命令必须包含 -i <输入文件>。");
        return plan;
    }
    if (outputIndex < 0) {
        plan.error = QStringLiteral("命令必须包含 <输出文件>。");
        return plan;
    }

    const auto full = script.lastIndexOf("_Range=vs.RANGE_FULL");
    const auto limited = script.lastIndexOf("_Range=vs.RANGE_LIMITED");
    const bool tagged = full >= 0 || limited >= 0;
    const bool preserveProperties = tagged || script.contains("core.resize.Bob(") || script.contains("_SARNum=");
    tokens.insert(sourceIndex + 1, QStringLiteral("-f"));
    tokens.insert(sourceIndex + 2, preserveProperties ? QStringLiteral("matroska") : QStringLiteral("yuv4mpegpipe"));
    tokens.insert(sourceIndex + 3, QStringLiteral("-i"));
    tokens.insert(sourceIndex + 4, QStringLiteral("-"));
    outputIndex += 4;
    if (!videoMapped) {
        tokens.insert(outputIndex, QStringLiteral("-map"));
        tokens.insert(outputIndex + 1, QStringLiteral("1:v:0?"));
    }

    tokens.prepend(QStringLiteral("-nostdin"));
    tokens.prepend(QStringLiteral("pipe:1"));
    tokens.prepend(QStringLiteral("-progress"));
    // End other streams when the VS video pipe reaches EOF, including stop.
    const int destination = tokens.indexOf(QDir::toNativeSeparators(outputPath));
    if(destination<0){plan.error=QStringLiteral("无法定位输出文件参数。");return plan;}
    tokens.insert(destination, QStringLiteral("-shortest"));
    tokens.insert(destination + 1, QStringLiteral("-f"));
    tokens.insert(destination + 2, QStringLiteral("matroska"));
    // FFV1 may otherwise discard the range carried by the Matroska input.
    if (tagged && tokens.filter(QRegularExpression("^-color_range(:|$)")).isEmpty()) {
        tokens.insert(destination + 3, "-color_range:v");
        tokens.insert(destination + 4, full > limited ? "pc" : "tv");
    }
    plan.ffmpegArguments = tokens;
    plan.vspipeArguments = {
        QStringLiteral("--requests"), QString::number(qMax(4, QThread::idealThreadCount())),
        QStringLiteral("--container"), preserveProperties ? QStringLiteral("mkv") : QStringLiteral("y4m"),
        QDir::toNativeSeparators(scriptPath), QStringLiteral("-")};
    if (preserveProperties) {
        plan.vspipeArguments.prepend("0");
        plan.vspipeArguments.prepend("--outputindex");
    }
    return plan;
}

bool ExportPipeline::start(const ExportPlan &plan)
{
    if (isRunning() || !plan.error.isEmpty())
        return false;
    finishing_ = false;
    stopping_ = false;
    paused_ = false;
    awaitingSegment_ = plan.timeGroup;
    consumerFinishedEarly_ = false;
    processError_.clear();
    ffmpegErrors_.clear();
    progressBuffer_.clear();
    producerBuffer_.clear();
    frames_ = outputMicroseconds_ = 0;
    ffmpeg_->setProgram(plan.ffmpegProgram);
    ffmpeg_->setArguments(plan.ffmpegArguments);
    vspipe_->setProgram(plan.vspipeProgram);
    vspipe_->setArguments(plan.vspipeArguments);
    vspipe_->start();
    if (!vspipe_->waitForStarted(3000))
        return false;
    if (plan.timeGroup)
        return true;
    ffmpeg_->start();
    if (!ffmpeg_->waitForStarted(3000)) {
        vspipe_->kill();
        return false;
    }
    return true;
}

void ExportPipeline::startSegment(const QByteArray &timing)
{
    awaitingSegment_ = false;
    const auto values = timing.split(',');
    bool validStart = false, validDuration = false;
    const double start = values.value(0).toDouble(&validStart);
    const double duration = values.value(1).toDouble(&validDuration);
    auto args = ffmpeg_->arguments();
    const int input = args.indexOf(QStringLiteral("-i"));
    if (!validStart || !validDuration || !std::isfinite(start) || !std::isfinite(duration) ||
        start < 0 || duration <= 0 || input < 0 || args.size() <= input + 2) {
        processError_ = QStringLiteral("无法确定所选时间组的音视频范围。");
        vspipe_->kill();
        return;
    }
    if (args.contains("-ss") || args.contains("-sseof") || args.contains("-t") || args.contains("-to")) {
        processError_ = QStringLiteral("时间组已指定导出范围，请移除 FFmpeg 命令中的时间裁剪参数。");
        vspipe_->kill();
        return;
    }
    if (start > 0) {
        args.insert(input, QStringLiteral("-ss"));
        args.insert(input + 1, QString::number(start, 'f', 9));
    }
    args.removeAll(QStringLiteral("-shortest"));
    // Input seeking can leave whole packets before the cut when an audio or
    // subtitle stream is copied. Do not let those packets shift the VS video.
    args.insert(args.size() - 1, QStringLiteral("-copypriorss"));
    args.insert(args.size() - 1, QStringLiteral("0"));
    args.insert(args.size() - 1, QStringLiteral("-t"));
    args.insert(args.size() - 1, QString::number(duration, 'f', 9));
    ffmpeg_->setArguments(args);
    ffmpeg_->start();
}

bool ExportPipeline::isRunning() const
{
    return ffmpeg_->state() != QProcess::NotRunning || vspipe_->state() != QProcess::NotRunning;
}

void ExportPipeline::cancel()
{
    if (!isRunning() || stopping_)
        return;
    if (paused_ && !setPaused(false))
        return;
    stopping_ = true;
    // EOF lets FFmpeg drain packets and write the trailer; never kill the muxer.
    if (vspipe_->state() != QProcess::NotRunning)
        vspipe_->kill();
}

bool ExportPipeline::isPaused() const { return paused_; }

bool ExportPipeline::setPaused(bool paused)
{
    if (!isRunning() || stopping_) return false;
    if (paused == paused_) return true;
#ifdef Q_OS_WIN
    using ProcessControl = LONG (NTAPI *)(HANDLE);
    const auto suspend = reinterpret_cast<ProcessControl>(QLibrary::resolve(QStringLiteral("ntdll"), "NtSuspendProcess"));
    const auto resume = reinterpret_cast<ProcessControl>(QLibrary::resolve(QStringLiteral("ntdll"), "NtResumeProcess"));
    if (!suspend || !resume) return false;
    QList<HANDLE> handles;
    for (auto *process : {vspipe_, ffmpeg_}) {
        if (process->state() == QProcess::NotRunning) continue;
        HANDLE handle = OpenProcess(PROCESS_SUSPEND_RESUME, FALSE, static_cast<DWORD>(process->processId()));
        if (!handle || (paused ? suspend(handle) : resume(handle)) < 0) {
            if (handle) CloseHandle(handle);
            for (HANDLE changed : handles) {
                if (paused) resume(changed); else suspend(changed);
                CloseHandle(changed);
            }
            emit logMessage(QStringLiteral("无法更改编码进程的暂停状态。"));
            return false;
        }
        handles.append(handle);
    }
    for (HANDLE handle : handles) CloseHandle(handle);
    paused_ = paused;
    return true;
#else
    return false;
#endif
}

void ExportPipeline::readProgress()
{
    progressBuffer_ += ffmpeg_->readAllStandardOutput();
    int end = -1;
    while ((end = progressBuffer_.indexOf('\n')) >= 0) {
        const QByteArray line = progressBuffer_.left(end).trimmed();
        progressBuffer_.remove(0, end + 1);
        const int equals = line.indexOf('=');
        const auto key = line.left(equals);
        const auto value = line.mid(equals + 1);
        if (key == "frame") frames_ = value.toLongLong();
        if (key == "out_time_us") outputMicroseconds_ = value.toLongLong();
        if (key == "progress") emit progress(frames_, outputMicroseconds_);
    }
}

void ExportPipeline::finishIfDone()
{
    if (finishing_ || isRunning())
        return;
    finishing_ = true;
    paused_ = false;
    readProgress();
    if (awaitingSegment_ && !stopping_) processError_ = QStringLiteral("未读到所选时间组的范围。");
    const bool muxed = !awaitingSegment_ && processError_.isEmpty() && ffmpeg_->exitStatus() == QProcess::NormalExit
        && ffmpeg_->exitCode() == 0;
    const bool success = muxed && !stopping_ && (vspipe_->exitCode() == 0 || consumerFinishedEarly_);
    if (!muxed && !stopping_ && processError_.isEmpty())
        processError_ = failureAdvice(QString::fromUtf8(ffmpegErrors_));
    emit finished(success, stopping_
        ? (muxed ? QStringLiteral("已停止，已输出的文件已保留。")
                 : QStringLiteral("已停止并保留输出文件；编码器异常退出，请检查文件完整性。"))
        : (success ? QStringLiteral("导出完成。")
                   : QStringLiteral("导出失败：FFmpeg %1，vspipe %2。%3")
                         .arg(ffmpeg_->exitCode()).arg(vspipe_->exitCode()).arg(processError_)));
}

}
