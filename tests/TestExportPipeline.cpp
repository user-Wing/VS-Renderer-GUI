#include "backend/ExportPipeline.h"
#include "app/Style.h"
#include <QApplication>
#include <QFont>
#include "ui/ExportWindow.h"
#include <QTreeWidget>
#include <QPlainTextEdit>
#include <QLineEdit>
#include <QComboBox>
#include <QPushButton>

#include <QDir>
#include <QFile>
#include <QJsonObject>
#include <QProcess>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QSettings>
#include <QScopeGuard>
#include <QTest>

using namespace vsr;

class TestExportPipeline final : public QObject {
    Q_OBJECT
private slots:
    void commandQualityWarnings()
    {
        auto advice = [](const QString &args) {
            return ExportPipeline::commandAdvice("ffmpeg -i input " + args + " output.mkv", {}, false).join('\n');
        };
        QVERIFY(advice("-c:v libsvtav1 -crf 85").contains("63"));
        QVERIFY(advice("-c:v libx265 -crf:v:0 52").contains("51"));
        QVERIFY(advice("-c:v libsvtav1 -crf -2").contains("CRF"));
        QVERIFY(!advice("-c:v libx265 -crf 25.5").contains("CRF"));
        QVERIFY(!advice("-c:v libsvtav1 -crf 80 -crf:v 63").contains("CRF"));
        QVERIFY(!advice("-c:v libaom-av1 -crf 55").contains("CRF"));
        QVERIFY(!advice("-c:v other -crf 75").contains("CRF"));
        QVERIFY(advice("-c:v av1_nvenc -crf 25").contains("-cq"));
        QVERIFY(advice("-c:v av1_nvenc -cq 70").contains("63"));
        QVERIFY(advice("-c:v libx264 -crf 20 -qp 24").contains("QP"));
        QVERIFY(advice("-c:v libsvtav1 -preset 19").contains("-preset"));
        QVERIFY(advice("-qmin 42 -qmax 17").contains("-qmin"));
        QVERIFY(advice("-c:v copy -vf scale=1280:720").contains("copy"));
    }

    void warningsShownBeforeExport()
    {
        ExportWindow window;
        auto *command = window.findChild<QPlainTextEdit*>("exportCommand");
        auto *warnings = window.findChild<QPlainTextEdit*>("exportCommandAdvice");
        QVERIFY(command && warnings);
        command->setPlainText("ffmpeg -i <输入文件> -c:v libsvtav1 -crf 85 <输出文件>");
        QTRY_VERIFY(!warnings->isHidden() && warnings->toPlainText().contains("85") && warnings->toPlainText().contains("63"));
        command->setPlainText("ffmpeg -i <输入文件> -c:v libsvtav1 -crf 35 <输出文件>");
        QTRY_VERIFY(!warnings->toPlainText().contains("CRF"));
    }

    void failedTaskShownInWarnings()
    {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const auto old = qgetenv("VSR_EXPORT_ROOT");
        qputenv("VSR_EXPORT_ROOT", temp.path().toUtf8());
        const auto restore = qScopeGuard([&] { qputenv("VSR_EXPORT_ROOT", old); });
        QVERIFY(QDir(temp.path()).mkdir("job-probe"));
        QFile job(temp.filePath("job-probe/job.json"));
        QVERIFY(job.open(QIODevice::WriteOnly));
        job.write(R"({"source":"in.mkv","output":"out.mkv"})");
        job.close();
        QFile status(temp.filePath("job-probe/status.json"));
        QVERIFY(status.open(QIODevice::WriteOnly));
        status.write(R"({"state":"failed","message":"CRF 85 > 63"})");
        status.close();
        ExportWindow window;
        auto *table = window.findChild<QTreeWidget*>("encodingQueue");
        auto *warnings = window.findChild<QPlainTextEdit*>("exportCommandAdvice");
        QVERIFY(table && warnings && table->topLevelItemCount() == 1);
        table->setCurrentItem(table->topLevelItem(0));
        QTRY_VERIFY(warnings->toPlainText().contains("out.mkv") && warnings->toPlainText().contains("CRF 85"));
        window.findChild<QPlainTextEdit*>("exportCommand")->setPlainText("ffmpeg -i input -c:v libsvtav1 -crf 30 output");
        QTRY_VERIFY(!warnings->toPlainText().contains("CRF 85"));
    }

    void encoderFailureAdvice()
    {
        const auto range = ExportPipeline::failureAdvice(
            "[libsvtav1 @ 001] Value 85.000000 for parameter 'crf' out of range [0 - 63]\n"
            "Error opening output files: Result too large");
        QVERIFY(range.contains("85") && range.contains("63") && range.contains("-crf"));
        QVERIFY(ExportPipeline::failureAdvice("x265 [error]: Valid quality based range: -qpBDOffsetY to 51").contains("51"));
        QVERIFY(ExportPipeline::failureAdvice("CRF/CQP is incompatible with 2pass").contains("CRF"));
        QVERIFY(ExportPipeline::failureAdvice("No capable devices found").contains("NVENC"));
        QVERIFY(ExportPipeline::failureAdvice("Stream map '0:a:1' matches no streams.").contains("-map"));
        QVERIFY(ExportPipeline::failureAdvice("No space left on device\nConversion failed!").contains(QStringLiteral("空间")));
        QVERIFY(ExportPipeline::failureAdvice("crf=23.0 qp=24\nConversion failed!").isEmpty());
        QVERIFY(ExportPipeline::failureAdvice("10 bit encode not supported\nNvenc initialized successfully").isEmpty());
    }

    void commandAdviceFollowsMappedTracks()
    {
        const QJsonArray streams{
            QJsonObject{{"type", "video"}, {"index", 0}},
            QJsonObject{{"type", "audio"}, {"index", 1}, {"channelLayout", "5.1(side)"}},
            QJsonObject{{"type", "audio"}, {"index", 2}, {"channelLayout", "stereo"}},
            QJsonObject{{"type", "subtitle"}, {"index", 3}},
        };
        const auto command = QStringLiteral("ffmpeg -i <输入文件> -map 0:v -map 0:a:0 -map 0:s:8 "
            "-c:a:0 libopus -c:v libaom-av1 -vf libplacebo=w=1920:h=1080 <输出文件>");
        const auto messages = ExportPipeline::commandAdvice(command, streams, false).join('\n');
        QVERIFY(messages.contains("5.1(side)") && messages.contains("-22"));
        QVERIFY(messages.contains("0:a:1") && messages.contains("0:s:0"));
        QVERIFY(messages.contains("0:s:8"));
        QVERIFY(messages.contains(QStringLiteral("VS的后面")));
        QVERIFY(messages.contains(QStringLiteral("极慢")));
        QVERIFY(!ExportPipeline::commandAdvice(command + " -ch_layout:a:0 5.1", streams, false).join('\n').contains("-22"));
        QVERIFY(ExportPipeline::commandAdvice("\"C:\\Program Files\\VideoEnhancer.exe\" --input a", streams, false)
            .contains(ExportPipeline::videoEnhancerError()));
    }

    void submitForCrashFixture(){
        const auto root=qEnvironmentVariable("VSR_GUI_WORKER_FIXTURE");if(root.isEmpty())QSKIP("Only launched by bounded GUI-death test driver");QDir dir(root);ExportWindow window;QString error;const auto command=QString("\"%1\" -i <输入文件> -c:v ffv1 <输出文件>").arg(dir.filePath("muxer.exe"));QVERIFY2(window.addJob(command,dir.filePath("out.mkv"),dir.filePath("source.mkv"),"# frozen producer fixture",30,&error),qPrintable(error));QTest::qWait(120000);
    }

    void idleWorkerExitsButKeepsPausedQueue()
    {
        QTemporaryDir jobs;
        QVERIFY(jobs.isValid());
        QVERIFY(QDir(jobs.path()).mkdir("job-probe"));
        const auto write = [&](const QString &name, const QByteArray &contents) {
            QFile file(jobs.filePath(name));
            return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
        };
        QVERIFY(write("queue.json", R"({"paused":true})"));
        QVERIFY(write("job-probe/status.json", R"({"state":"waiting"})"));
        QProcess worker;
        worker.start(QCoreApplication::applicationDirPath()+"/vs-export-worker.exe", {"--root",jobs.path()});
        QVERIFY(worker.waitForStarted());
        const auto lock = jobs.filePath("worker.lock");
        QTRY_VERIFY(QFileInfo::exists(lock));
        QVERIFY(!worker.waitForFinished(11500));
        QVERIFY(write("job-probe/command-stop.json", R"({"action":"stop"})"));
        QVERIFY(worker.waitForFinished(15000));
        QCOMPARE(worker.exitStatus(), QProcess::NormalExit);
        QCOMPARE(worker.exitCode(), 0);
        QVERIFY(!QFileInfo::exists(lock));
        QFile state(jobs.filePath("job-probe/status.json"));
        QVERIFY(state.open(QIODevice::ReadOnly));
        QVERIFY(state.readAll().contains("stopped"));
    }

    void sameSourcePersistentQueue(){
        QTemporaryDir temp;const auto old=qgetenv("VSR_EXPORT_ROOT"),worker=qgetenv("VSR_EXPORT_WORKER");qputenv("VSR_EXPORT_ROOT",temp.filePath("jobs").toUtf8());qputenv("VSR_EXPORT_WORKER",temp.filePath("dummy-worker.exe").toUtf8());const auto restore=qScopeGuard([&]{qputenv("VSR_EXPORT_ROOT",old);qputenv("VSR_EXPORT_WORKER",worker);});
        QFile fake(temp.filePath("dummy-worker.exe"));QVERIFY(fake.open(QIODevice::WriteOnly));fake.write("fixture");fake.close();QFile source(temp.filePath("source.mkv"));QVERIFY(source.open(QIODevice::WriteOnly));source.write("fixture");source.close();QFile producer(temp.filePath("vspipe.exe"));QVERIFY(producer.open(QIODevice::WriteOnly));producer.write("fixture");producer.close();
        const auto savedPath=qgetenv("PATH");qputenv("PATH",temp.path().toUtf8()+";"+savedPath);const auto restorePath=qScopeGuard([&]{qputenv("PATH",savedPath);});
        const auto command=QString("\"%1\" -i <输入文件> -c:v ffv1 <输出文件>").arg(fake.fileName());QString error;
        {ExportWindow window;QVERIFY2(window.addJob(command,temp.filePath("out_路1.mkv"),source.fileName(),"# frozen 1",1,&error),qPrintable(error));QVERIFY2(window.addJob(command,temp.filePath("out_路2.mkv"),source.fileName(),"# frozen 2",1,&error),qPrintable(error));QVERIFY(!window.addJob(command,temp.filePath("out_路1.mkv"),source.fileName(),"# conflict",1,&error));QCOMPARE(window.findChild<QTreeWidget*>("encodingQueue")->topLevelItemCount(),2);}
        ExportWindow restored;QCOMPARE(restored.findChild<QTreeWidget*>("encodingQueue")->topLevelItemCount(),2);
    }

    void externalCommandAndHistory(){
        QSettings settings;const auto saved=settings.value("export/commandHistory");const auto restore=qScopeGuard([&]{if(saved.isValid())settings.setValue("export/commandHistory",saved);else settings.remove("export/commandHistory");});
        ExportWindow window;window.show();QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto *command=window.findChild<QPlainTextEdit*>("exportCommand");auto *history=window.findChild<QComboBox*>("exportCommandHistory");QVERIFY(command && history);
        const QString text="ffmpeg -i \"input file.mkv\" -c:v libx264 output.mkv";
        auto *queue=window.findChild<QTreeWidget*>("encodingQueue");QVERIFY(queue);const int initialJobs=queue->topLevelItemCount();
        window.receiveExternalCommand(text);QCOMPARE(command->toPlainText(),text);QCOMPARE(history->itemText(0),text);
        QCOMPARE(queue->topLevelItemCount(),initialJobs);
    }
    void initTestCase()
    {
        QFont font(QStringLiteral("Segoe UI Variable"));
        font.setPixelSize(13);
        qApp->setFont(font);
        qApp->setStyleSheet(applicationStyleSheet());
    }

    void batchOutputNames()
    {
        QTemporaryDir directory;
        const QString source = directory.filePath(QStringLiteral("sample.name.mp4"));
        const QString plain = ExportWindow::outputPath(source, {}, false);
        QCOMPARE(plain, directory.filePath(QStringLiteral("sample.name.mkv")));
        const QString stamped = ExportWindow::outputPath(source, {}, true);
        QVERIFY(stamped.startsWith(directory.filePath(QStringLiteral("sample.name_"))));
        QVERIFY(stamped.endsWith(QStringLiteral(".mkv")));
        QVERIFY(stamped != plain);
        const QString target = directory.filePath(QStringLiteral("output"));
        QVERIFY(QDir().mkpath(target));
        QCOMPARE(ExportWindow::outputPath(source, target, false), QDir(target).filePath(QStringLiteral("sample.name.mkv")));
    }

    void rewritesThreeFuiMapsAndPlaceholders()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString source = directory.filePath(QStringLiteral("input.mkv"));
        const QString script = directory.filePath(QStringLiteral("preview.vpy"));
        const QString ffmpeg = directory.filePath(QStringLiteral("runtime/ffmpeg/ffmpeg.exe"));
        const QString vspipe = directory.filePath(QStringLiteral("tools/vapoursynth/Lib/site-packages/vapoursynth/vspipe.exe"));
        QDir().mkpath(QFileInfo(ffmpeg).absolutePath());
        QDir().mkpath(QFileInfo(vspipe).absolutePath());
        for (const QString &path : {source, script, ffmpeg, vspipe}) {
            QFile file(path);
            QVERIFY(file.open(QIODevice::WriteOnly));
        }
        const QString output = directory.filePath(QStringLiteral("output.mkv"));
        const QString command = QStringLiteral(
            "ffmpeg.exe -hide_banner -y -hwaccel cuda -i <输入文件> "
            "-map 0:v:0? -map 0:a:0? -c:v:0 av1\\_nvenc -c:a:0 libopus <输出文件>");

        const auto plan = ExportPipeline::buildPlan(command, source, output, script, directory.path());
        QVERIFY2(plan.error.isEmpty(), qPrintable(plan.error));
        QCOMPARE(QDir::cleanPath(plan.ffmpegProgram), QDir::cleanPath(ffmpeg));
        QVERIFY(plan.ffmpegArguments.contains(QStringLiteral("1:v:0?")));
        QVERIFY(plan.ffmpegArguments.contains(QStringLiteral("0:a:0?")));
        QVERIFY(plan.ffmpegArguments.contains(QStringLiteral("av1_nvenc")));
        const auto extra=ExportPipeline::buildPlan(command+QStringLiteral(" -metadata comment=C:\\_keep"),source,output,script,directory.path());
        QVERIFY(extra.error.isEmpty());QVERIFY(extra.ffmpegArguments.contains(QStringLiteral("comment=C:\\_keep")));
        QVERIFY(plan.ffmpegArguments.contains(QDir::toNativeSeparators(source)));
        QVERIFY(plan.ffmpegArguments.contains(QDir::toNativeSeparators(output)));
        const auto tagged = ExportPipeline::buildPlan(command, source, output, script, directory.path(), {}, {}, "_Range=vs.RANGE_LIMITED\n_Range=vs.RANGE_FULL");
        QVERIFY(tagged.error.isEmpty());
        QCOMPARE(tagged.vspipeArguments.mid(0, 2), QStringList({"--outputindex", "0"}));
        QVERIFY(tagged.vspipeArguments.contains("mkv"));
        QVERIFY(tagged.ffmpegArguments.contains("-color_range:v"));
        QVERIFY(tagged.ffmpegArguments.contains("pc"));
        QVERIFY(!tagged.ffmpegArguments.contains("yuv4mpegpipe"));
        const int pipeInput = plan.ffmpegArguments.indexOf(QStringLiteral("yuv4mpegpipe"));
        QVERIFY(pipeInput > 0);
        QCOMPARE(plan.ffmpegArguments.at(pipeInput + 1), QStringLiteral("-i"));
        QCOMPARE(plan.ffmpegArguments.at(pipeInput + 2), QStringLiteral("-"));

        const auto custom = directory.filePath("other ffmpeg.exe");
        QFile customFile(custom);
        QVERIFY(customFile.open(QIODevice::WriteOnly));
        customFile.close();
        const auto selected = ExportPipeline::buildPlan(command, source, output, script, directory.path(), custom);
        QVERIFY2(selected.error.isEmpty(), qPrintable(selected.error));
        QCOMPARE(selected.ffmpegProgram, custom);
        const auto explicitCommand = QStringLiteral("\"%1\"").arg(ffmpeg) + command.mid(QStringLiteral("ffmpeg.exe").size());
        const auto explicitPlan = ExportPipeline::buildPlan(explicitCommand, source, output, script, directory.path(), custom);
        QVERIFY2(explicitPlan.error.isEmpty(), qPrintable(explicitPlan.error));
        QCOMPARE(explicitPlan.ffmpegProgram, ffmpeg);
        QVERIFY(!ExportPipeline::buildPlan(command, source, output, script, directory.path(), custom + ".missing").error.isEmpty());
    }

    void addsVideoMapAndCudaUploadWhenNeeded()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString source = directory.filePath(QStringLiteral("input.mkv"));
        const QString script = directory.filePath(QStringLiteral("preview.vpy"));
        const QString ffmpeg = directory.filePath(QStringLiteral("runtime/ffmpeg/ffmpeg.exe"));
        const QString vspipe = directory.filePath(QStringLiteral("tools/vapoursynth/Lib/site-packages/vapoursynth/vspipe.exe"));
        QDir().mkpath(QFileInfo(ffmpeg).absolutePath());
        QDir().mkpath(QFileInfo(vspipe).absolutePath());
        for (const QString &path : {source, script, ffmpeg, vspipe}) {
            QFile file(path);
            QVERIFY(file.open(QIODevice::WriteOnly));
        }
        const auto plan = ExportPipeline::buildPlan(
            QStringLiteral("ffmpeg.exe -y -i <输入文件> -map 0:a:0? -filter:v scale_cuda=format=p010le <输出文件>"),
            source, directory.filePath(QStringLiteral("out.mkv")), script, directory.path());
        QVERIFY2(plan.error.isEmpty(), qPrintable(plan.error));
        QVERIFY(plan.ffmpegArguments.contains(QStringLiteral("1:v:0?")));
        QVERIFY(plan.ffmpegArguments.contains(QStringLiteral("hwupload_cuda,scale_cuda=format=p010le")));
    }

    void rejectsUnsupportedComplexGraph()
    {
        const auto plan = ExportPipeline::buildPlan(
            QStringLiteral("ffmpeg.exe -i <输入文件> -filter_complex [0:v]null[v] <输出文件>"),
            QStringLiteral("input.mkv"), QStringLiteral("output.mkv"), QStringLiteral("preview.vpy"), {});
        QVERIFY(!plan.error.isEmpty());
    }

    void exportsThroughRealProcessPipe_data()
    {
        QTest::addColumn<bool>("stopEarly");
        QTest::addColumn<QString>("extension");
        QTest::newRow("complete-mkv") << false << QStringLiteral("mkv");
        QTest::newRow("stop-mkv") << true << QStringLiteral("mkv");
    }

    void exportsThroughRealProcessPipe()
    {
        QFETCH(bool, stopEarly);
        QFETCH(QString, extension);
        QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg.exe"));
        if (ffmpeg.isEmpty())
            ffmpeg = QStringLiteral("C:\\PortableSoft\\FFmpegFreeUI ReadyToRun x64\\ffmpeg.exe");
        const QString appDir = QCoreApplication::applicationDirPath();
        const QString vspipe = QDir(appDir).filePath(
            QStringLiteral("tools/vapoursynth/Lib/site-packages/vapoursynth/vspipe.exe"));
        if (!QFileInfo::exists(ffmpeg) || !QFileInfo::exists(vspipe))
            QSKIP("Real FFmpeg/VapourSynth runtime is not available.");

        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString source = directory.filePath(QStringLiteral("source.mkv"));
        const QString script = directory.filePath(QStringLiteral("preview.vpy"));
        const QString output = directory.filePath(QStringLiteral("output.") + extension);
        QProcess generator;
        generator.start(ffmpeg, {
            QStringLiteral("-hide_banner"), QStringLiteral("-loglevel"), QStringLiteral("error"),
            QStringLiteral("-y"), QStringLiteral("-f"), QStringLiteral("lavfi"),
            QStringLiteral("-i"), QStringLiteral("testsrc2=size=64x36:rate=6:duration=10"),
            QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
            QStringLiteral("anullsrc=r=48000:cl=stereo"), QStringLiteral("-shortest"),
            QStringLiteral("-c:v"), QStringLiteral("ffv1"), QStringLiteral("-c:a"),
            QStringLiteral("pcm_s16le"), source});
        QVERIFY(generator.waitForFinished(30000));
        QCOMPARE(generator.exitCode(), 0);

        QFile scriptFile(script);
        QVERIFY(scriptFile.open(QIODevice::WriteOnly));
        scriptFile.write(stopEarly ?
            "import time\nimport vapoursynth as vs\n"
            "clip = vs.core.std.BlankClip(width=64, height=36, format=vs.YUV420P8, length=600, fpsnum=6)\n"
            "def slow(n, f):\n    time.sleep(0.1)\n    return f\n"
            "clip = vs.core.std.ModifyFrame(clip, clips=clip, selector=slow)\nclip.set_output()\n"
            :
            "import vapoursynth as vs\n"
            "clip = vs.core.std.BlankClip(width=64, height=36, format=vs.YUV420P8, "
            "length=3, fpsnum=6, fpsden=1)\n"
            "clip.set_output(1)\n"
            "clip = vs.core.std.SetFrameProps(clip, _Range=vs.RANGE_FULL)\n"
            "clip.set_output()\n");
        scriptFile.close();

        const QString command = QStringLiteral(
            "\"%1\" -hide_banner -loglevel error -y -i <输入文件> "
            "-map 0:v:0? -map 0:a:0? -c:v mpeg4 -c:a aac <输出文件>").arg(ffmpeg);
        ExportPlan plan = ExportPipeline::buildPlan(command, source, output, script, appDir, {}, {}, stopEarly ? QString() : QString("_Range=vs.RANGE_FULL"));
        QVERIFY2(plan.error.isEmpty(), qPrintable(plan.error));

        ExportPipeline pipeline;
        plan.vspipeArguments[plan.vspipeArguments.indexOf("--requests") + 1] = QStringLiteral("1");
        QSignalSpy progress(&pipeline, &ExportPipeline::progress);
        QSignalSpy finished(&pipeline, &ExportPipeline::finished);
        QVERIFY(pipeline.start(plan));
        if (stopEarly) {
            QTRY_VERIFY_WITH_TIMEOUT(!progress.isEmpty() && progress.last().at(0).toLongLong() >= 3, 15000);
            QVERIFY(pipeline.setPaused(true));
            QVERIFY(pipeline.isPaused());
            QTest::qWait(150);
            const auto pausedSize = QFileInfo(output).size();
            const auto pausedCount = progress.count();
            QTest::qWait(600);
            QCOMPARE(QFileInfo(output).size(), pausedSize);
            QCOMPARE(progress.count(), pausedCount);
            QVERIFY(pipeline.setPaused(false));
            QTRY_VERIFY_WITH_TIMEOUT(progress.count() > pausedCount, 5000);
            QVERIFY(pipeline.setPaused(true));
            pipeline.cancel();
            QVERIFY(!pipeline.isPaused());
            QVERIFY(pipeline.isRunning());
        }
        QTRY_VERIFY_WITH_TIMEOUT(!finished.isEmpty(), 30000);
        const QList<QVariant> result = finished.takeFirst();
        QCOMPARE(result.at(0).toBool(), !stopEarly);
        if (stopEarly) QVERIFY2(result.at(1).toString().contains(QStringLiteral("已输出的文件已保留")), qPrintable(result.at(1).toString()));
        QCOMPARE(finished.size(), 0);
        QVERIFY(!pipeline.isRunning());
        QProcess decode;
        decode.start(ffmpeg, {QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-i"), output,
            QStringLiteral("-map"), QStringLiteral("0:v:0"), QStringLiteral("-f"), QStringLiteral("null"), QStringLiteral("-")});
        QVERIFY(decode.waitForFinished(10000));
        QVERIFY2(decode.exitCode() == 0, decode.readAllStandardError().constData());
        QVERIFY(QFileInfo(output).size() > 0);
        if (!stopEarly) {
            const auto jobs=directory.filePath("jobs");QDir().mkpath(jobs);
            const auto previous=qgetenv("VSR_EXPORT_ROOT");qputenv("VSR_EXPORT_ROOT",jobs.toUtf8());
            const auto restore=qScopeGuard([&]{
                QFile lock(QDir(jobs).filePath("worker.lock"));if(lock.open(QIODevice::ReadOnly)){
                    const auto pid=lock.readLine().trimmed();lock.close();if(pid.toLongLong()>0){QProcess stop;stop.setStandardOutputFile(QProcess::nullDevice());stop.setStandardErrorFile(QProcess::nullDevice());stop.start("taskkill.exe",{"/PID",QString::fromLatin1(pid),"/F"});stop.waitForFinished(5000);}
                }
                if(previous.isNull())qunsetenv("VSR_EXPORT_ROOT");else qputenv("VSR_EXPORT_ROOT",previous);
            });
            QFile queue(QDir(jobs).filePath("queue.json"));QVERIFY(queue.open(QIODevice::WriteOnly));queue.write("{\"paused\":true}");queue.close();
            QVERIFY(scriptFile.open(QIODevice::ReadOnly));const auto snapshot=QString::fromUtf8(scriptFile.readAll());scriptFile.close();
            ExportWindow window;window.show();
            const auto first=directory.filePath("queue1.mkv"),second=directory.filePath("queue2.mkv");
            QVERIFY(window.addJob(command,first,source,snapshot,.5));QVERIFY(window.addJob(command,second,source,snapshot,.5));
            QString error;QVERIFY(!window.addJob(command,first,source,snapshot,.5,&error));QVERIFY(!error.isEmpty());
            auto *table=window.findChild<QTreeWidget *>();QVERIFY(table);QCOMPARE(table->topLevelItemCount(),2);
            window.close();QVERIFY(window.isBusy());window.show();QTest::qWait(300);
            window.findChild<QPushButton *>("pauseQueue")->click();QTRY_VERIFY_WITH_TIMEOUT(!window.isBusy(),15000);
            for(int row=0;row<2;++row){QCOMPARE(table->topLevelItem(row)->text(1),QStringLiteral("已完成"));QVERIFY(table->topLevelItem(row)->text(3).toLongLong()>0);}
            QVERIFY(QFileInfo(first).size()>0);QVERIFY(QFileInfo(second).size()>0);
            ExportWindow reconnected;QCOMPARE(reconnected.findChild<QTreeWidget *>()->topLevelItemCount(),2);
        }

    }
};

QTEST_MAIN(TestExportPipeline)
#include "TestExportPipeline.moc"
