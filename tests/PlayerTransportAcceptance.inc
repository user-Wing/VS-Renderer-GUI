void checkTrackPopupKeyboardAndTransportBounds() {
    PlayerWindow player;
    player.resize(1440,720);
    player.show();
    player.activateWindow();
    QTRY_VERIFY(player.isActiveWindow());
    player.setFocus();
    player.media_.insert("streams",QJsonArray{
        QJsonObject{{"type","video"},{"index",0}},QJsonObject{{"type","audio"},{"index",1}},
        QJsonObject{{"type","subtitle"},{"index",2}}});
    const auto press=[&](Qt::Key key) {
        QWidget *popup=QApplication::activePopupWidget();
        QTest::keyClick(popup ? popup : &player,key);
    };
    const auto active=[] {
        const auto *popup=QApplication::activePopupWidget();
        return popup ? popup->objectName() : QString();
    };
    for(auto [key,type]:{std::pair{Qt::Key_Z,"video"},std::pair{Qt::Key_X,"audio"},std::pair{Qt::Key_C,"subtitle"}}) {
        press(key);
        QTRY_COMPARE(active(),"playerTrackMenu-"+QString(type));
        press(key);
        QTRY_VERIFY(!QApplication::activePopupWidget());
    }
    press(Qt::Key_Z);
    QPointer<QWidget> previous=QApplication::activePopupWidget();
    QVERIFY(previous);
    press(Qt::Key_X);
    QTRY_COMPARE(active(),QString("playerTrackMenu-audio"));
    QVERIFY(!previous || !previous->isVisible());
    press(Qt::Key_C);
    QTRY_COMPARE(active(),QString("playerTrackMenu-subtitle"));
    press(Qt::Key_0);
    QTRY_VERIFY(!QApplication::activePopupWidget());

    auto *footer=player.findChild<QWidget*>("playerVolumeFooter");
    auto *files=player.findChild<QWidget*>("playerPreviousFile");
    QVERIFY(footer && files);
    for(int width:{1440,1114,1040,1039,870,810,730,670,540,505,470,1114,1440}) {
        player.resize(width,600);
        QTest::qWait(35);
        player.updateAlgorithmBadges();
        player.layoutChrome();
        QTRY_VERIFY(player.controls_->width()<=player.centralWidget()->width());
        const auto right=footer->mapToGlobal(footer->rect().topRight()).x();
        QVERIFY2(right<=player.centralWidget()->mapToGlobal(player.centralWidget()->rect().topRight()).x(),qPrintable(QString::number(width)));
        if(width==1114) {
            player.videoBadge_->setText("HEVC Main 10");
            player.audioBadge_->setText("TrueHD Atmos");
            QCoreApplication::processEvents();
            QTRY_VERIFY(files->isHidden());
            QTRY_VERIFY(player.controls_->width()<=player.centralWidget()->width());
        }
        if(width<1114)QVERIFY(files->isHidden());
        if(width==1440)QTRY_VERIFY(!files->isHidden());
    }
}

void checkHiddenAv1Keyframe() {
    QFETCH(int,mode);
    const auto path=qEnvironmentVariable("VSR_TEST_AV1_HIDDEN_KEY");
    if(path.isEmpty())QSKIP("Set VSR_TEST_AV1_HIDDEN_KEY to a seekable AV1 clip with hidden keyframes");
    const auto target=qEnvironmentVariable("VSR_TEST_AV1_RESUME_MS","2125").toLongLong()*10000;
    QSettings settings(configPath(),QSettings::IniFormat);
    settings.setValue("decode/mode",mode);
    settings.setValue("player/muted",true);
    settings.setValue("playback/remember",true);
    settings.sync();
    QTemporaryDir history;
    PlayerWindow player;
    player.history_=std::make_unique<QSettings>(history.filePath("history.ini"),QSettings::IniFormat);
    const auto key=QCryptographicHash::hash(QFileInfo(path).absoluteFilePath().toUtf8(),QCryptographicHash::Sha256).toHex();
    player.history_->setValue("positions/"+QString::fromLatin1(key),target);
    player.show();
    QVERIFY(player.openFile(path));
    bool resume=true;
    for(const qint64 at : {target,0LL,target}) {
        if(!resume)player.seekTime(at);
        resume=false;
        const auto before=player.snapshot().presentedVideoFrames;
        QTRY_VERIFY_WITH_TIMEOUT(player.playing_ && player.snapshot().presentedVideoFrames>=before+6 &&
            player.position()>=at && player.position()<at+15000000,5000);
        const auto snap=player.snapshot();
        QCOMPARE(snap.decodeMode,unsigned(mode));
        QCOMPARE(snap.decodeErrors,0u);
        QVERIFY(snap.frameTimeBaseDenominator>0);
        const auto pts=snap.framePts*double(snap.frameTimeBaseNumerator)/snap.frameTimeBaseDenominator;
        QVERIFY(qAbs(pts-snap.position100ns/1e7)<0.25);
    }
}
void checkAv2Playback() {
    QFETCH(int,mode);
    const auto path=qEnvironmentVariable("VSR_TEST_AV2");
    if(path.isEmpty())QSKIP("Set VSR_TEST_AV2 to a seekable AV2 clip of 60 seconds or longer");
    QSettings settings(configPath(),QSettings::IniFormat);
    settings.setValue("decode/mode",mode);
    settings.setValue("playback/remember",false);
    settings.sync();
    PlayerWindow player;player.show();
    QVERIFY(player.openFile(path));
    // Exercise both autoplay and a user seek arriving before Open completes.
    if(mode==2)player.seekTime(0);
    bool opening=true;
    for(const auto at : {0LL,551250000LL,0LL}){
        if(!opening)player.seekTime(at);
        opening=false;
        const auto before=player.snapshot().presentedVideoFrames;
        QTRY_VERIFY_WITH_TIMEOUT(player.playing_ && player.snapshot().presentedVideoFrames>=before+10 &&
            player.position()>=at && player.position()<at+20000000,12000);
        const auto snap=player.snapshot();
        QCOMPARE(snap.decodeMode,1u);
        QCOMPARE(snap.decodeErrors,0u);
        QVERIFY(snap.frameTimeBaseDenominator>0);
        const auto pts=snap.framePts*double(snap.frameTimeBaseNumerator)/snap.frameTimeBaseDenominator;
        QVERIFY(qAbs(pts-snap.position100ns/1e7)<0.25);
        if(at>0){
            const auto frame=player.clock_->capture();
            QVERIFY(!frame.isNull());
            QTest::qWait(450);
            const auto next=player.clock_->capture();
            QVERIFY(!next.isNull() && next!=frame);
            int low=255,high=0;
            for(int y=frame.height()/4;y<3*frame.height()/4;y+=16)
                for(int x=frame.width()/4;x<3*frame.width()/4;x+=16){
                    const int luma=qGray(frame.pixel(x,y));
                    low=qMin(low,luma);
                    high=qMax(high,luma);
                }
            QVERIFY2(high-low>12,"AV2 seek produced a blank frame");
        }
    }
}
void checkFatalPlaybackLog() {
    QTemporaryDir dir;
    QFile bad(dir.filePath("broken.webm"));
    QVERIFY(bad.open(QIODevice::WriteOnly));bad.write("invalid");bad.close();
    PlayerWindow player;player.show();
    QVERIFY(player.openFile(bad.fileName()));
    QTRY_COMPARE_WITH_TIMEOUT(player.snapshot().state,ThreeFpState::Failed,5000);
    QTRY_VERIFY_WITH_TIMEOUT(player.findChild<QDialog*>("playerPlaybackError"),1000);
    auto *dialog=player.findChild<QDialog*>("playerPlaybackError");
    auto *details=dialog->findChild<QPlainTextEdit*>();
    QVERIFY(details);
    const auto log=details->toPlainText();
    QVERIFY(player.clock_->lastError().startsWith("[open /"));
    QVERIFY(log.contains(player.clock_->lastError()));
    QVERIFY(log.contains(VSR_VERSION) && log.contains("3FP") && !log.contains(dir.path()));
    auto *save=dialog->findChild<QPushButton*>("savePlaybackLog");
    QVERIFY(save);
    const auto path=dir.filePath("report.log");
    const auto old=QApplication::testAttribute(Qt::AA_DontUseNativeDialogs);
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    const auto restore=qScopeGuard([&]{QApplication::setAttribute(Qt::AA_DontUseNativeDialogs,old);});
    save->click();
    auto *picker=dialog->findChild<QFileDialog*>();
    QVERIFY(picker);
    picker->reject();
    QTRY_VERIFY(!dialog->findChild<QFileDialog*>());
    QVERIFY(dialog->isVisible() && !QFile::exists(path));
    save->click();
    picker=dialog->findChild<QFileDialog*>();
    QVERIFY(picker);
    auto *edit=picker->findChild<QLineEdit*>("fileNameEdit");
    QVERIFY(edit);
    edit->setText(path);
    QCOMPARE(picker->selectedFiles().first(),path);
    static_cast<QDialog*>(picker)->accept();
    QFile file(path);QTRY_VERIFY(file.exists());QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(QString::fromUtf8(file.readAll()),log);
    dialog->close();QTest::qWait(150);
    QVERIFY(!player.findChild<QDialog*>("playerPlaybackError"));
    QVERIFY(player.close());
    player.showPlaybackFailure(player.snapshot(),QStringLiteral("[render / close]"));
    QVERIFY(!player.findChild<QDialog*>("playerPlaybackError"));
}

void checkPausedTransport() {
    QTemporaryDir directory;
    QString video=qEnvironmentVariable("VSR_TRANSPORT_MEDIA");
    if(video.isEmpty()){
        video=directory.filePath("transport.mkv");
        QProcess encode;
        encode.start(QDir(QCoreApplication::applicationDirPath()).filePath("ffmpeg.exe"),
            {"-v","error","-f","lavfi","-i","testsrc2=size=320x180:rate=24:duration=15",
             "-c:v","libx264","-threads","2","-g","24","-y",video});
        QVERIFY(encode.waitForFinished(20000));QCOMPARE(encode.exitCode(),0);
    }
    QFETCH(int,mode);
    QSettings settings(configPath(),QSettings::IniFormat);
    settings.setValue("decode/mode",mode);
    settings.setValue("player/preset",QDir(PresetStore::directory()).filePath("builtin/Anime-5-D3D11.vpy"));
    settings.setValue("basic/autoplay",true);settings.setValue("playback/remember",false);settings.sync();
    PlayerWindow player;player.resize(1440,810);player.show();player.activateWindow();
    const auto remembered=qEnvironmentVariable("VSR_TRANSPORT_POSITION").toLongLong();
    if(remembered>0) {
        player.settings_->setValue("playback/remember",true);
        player.history_->setValue("positions/"+QString::fromLatin1(QCryptographicHash::hash(video.toUtf8(),QCryptographicHash::Sha256).toHex()),remembered);
    }
    QVERIFY(player.openFile(video));
    const auto space=[&]{QTest::keyClick(&player,Qt::Key_Space);};
    const auto click=[&](const char *id){auto *button=player.findChild<QPushButton*>(id);QVERIFY(button);QTest::mouseClick(button,Qt::LeftButton);};
    const auto state=[&]{
        const auto s=player.snapshot();
        return QString("state=%1 pos=%2 pending=%3 seekTarget=%4 auto=%5 playing=%6 generation=%7/%8 frames=%9/%10 index=%11 error=%12")
            .arg(int(s.state)).arg(s.position100ns).arg(player.seekPending_).arg(player.seekUiTarget_).arg(player.autoPlay_).arg(player.playing_)
            .arg(s.timelineGeneration).arg(player.generation_).arg(s.presentedVideoFrames).arg(player.seekPresented_).arg(s.frameIndex).arg(player.clock_->lastError());
    };
    QTRY_VERIFY2_WITH_TIMEOUT(player.playing_ && player.snapshot().presentedVideoFrames>2,qPrintable(state()),15000);
    space();QTRY_VERIFY2_WITH_TIMEOUT(player.snapshot().state==ThreeFpState::Paused,qPrintable(state()),2500);
    const auto paused=player.position();
    space();QTRY_VERIFY2_WITH_TIMEOUT(player.snapshot().state==ThreeFpState::Playing && player.position()>paused+2000000,qPrintable(state()),5000);
    for(int round=0;round<3;++round){
        space();QTRY_VERIFY2_WITH_TIMEOUT(player.snapshot().state==ThreeFpState::Paused,qPrintable(state()),2500);
        QList<const char*> buttons{"playerNextFrame","playerPreviousFrame","playerForwardSecond","playerBackwardSecond","playerNextKeyframe","playerPreviousKeyframe"};
        std::rotate(buttons.begin(),buttons.begin()+2*round,buttons.end());
        for(auto id:buttons){
            const auto before=player.snapshot();
            click(id);
            QTRY_VERIFY2_WITH_TIMEOUT(!player.seekPending_ && player.snapshot().presentedVideoFrames>before.presentedVideoFrames,
                qPrintable(QString(id)+" "+state()),6000);
        }
        auto *slider=player.timeline_;
        QTest::mouseClick(slider,Qt::LeftButton,Qt::NoModifier,QPoint(slider->width()*(1+round)/5,slider->height()/2));
        const auto target=player.snapshot().duration100ns*slider->value()/100000;
        QTRY_VERIFY2_WITH_TIMEOUT(!player.seekPending_ && qAbs(player.position()-target)<1000000,qPrintable(state()),7000);
        if(round%2)click("playerPlay");else space();
        QTRY_VERIFY2_WITH_TIMEOUT(player.snapshot().state==ThreeFpState::Playing && player.position()>target+2000000,qPrintable(state()),5000);
    }
    space();QTRY_COMPARE(player.snapshot().state,ThreeFpState::Paused);
    player.seekTime(0);
    QTRY_VERIFY2_WITH_TIMEOUT(!player.seekPending_ && player.position()<1000000,qPrintable(state()),5000);
    click("playerPreviousKeyframe");
    QTest::qWait(100);
    space();
    QTRY_VERIFY2_WITH_TIMEOUT(player.snapshot().state==ThreeFpState::Playing && player.position()>2000000,qPrintable(state()),5000);

}

void checkRapidPauseResume() {
    const auto video=qEnvironmentVariable("VSR_TRANSPORT_MEDIA");
    if(video.isEmpty())QSKIP("Set VSR_TRANSPORT_MEDIA to a local test video with audio.");
    QFETCH(int,mode);
    QSettings settings(configPath(),QSettings::IniFormat);
    settings.setValue("decode/mode",mode);
    settings.setValue("basic/autoplay",true);
    settings.setValue("playback/remember",false);
    settings.setValue("playback/rememberTracks",false);
    settings.setValue("audio/normalize",qEnvironmentVariable("VSR_TRANSPORT_NORMALIZE")!="0");
    settings.setValue("audio/renderer","3FP");
    settings.setValue("player/renderer","D3D11");
    settings.remove("player/preset");
    settings.sync();
    PlayerWindow player;
    player.resize(960,540);
    player.show();
    QVERIFY(player.openFile(video));
    QTRY_VERIFY_WITH_TIMEOUT(player.playing_ && player.position()>=35'000'000,10000);
    const auto first=player.snapshot();
    QVERIFY(first.selectedAudioStream>=0 && first.bufferedAudio100ns>0);
    for(int i=0;i<16;++i) {
        QTest::keyClick(&player,Qt::Key_Space);
        QTRY_COMPARE_WITH_TIMEOUT(player.snapshot().state,ThreeFpState::Paused,1000);
        QTest::keyClick(&player,Qt::Key_Space);
        QTRY_COMPARE_WITH_TIMEOUT(player.snapshot().state,ThreeFpState::Playing,1000);
        QTest::qWait(20+(i%4)*32);
        QVERIFY(player.position()<first.position100ns+30'000'000);
    }
    for(int i=0;i<8;++i) {
        QTest::keyClick(&player,Qt::Key_Space);
        QTest::keyClick(&player,Qt::Key_Space);
        QTRY_COMPARE_WITH_TIMEOUT(player.snapshot().state,ThreeFpState::Playing,1000);
        QVERIFY(player.playing_);
    }
    const auto resumed=player.snapshot();
    QTest::qWait(1100);
    const auto last=player.snapshot();
    QCOMPARE(last.state,ThreeFpState::Playing);
    QVERIFY(last.position100ns<first.position100ns+45'000'000);
    QVERIFY(last.audioPosition100ns>resumed.audioPosition100ns+7'000'000);
    QVERIFY(last.presentedVideoFrames>resumed.presentedVideoFrames);
    QCOMPARE(last.audioUnderruns,first.audioUnderruns);
    QCOMPARE(last.audioRejectedFrames,first.audioRejectedFrames);
    ThreeFpAudioLevels output;
    QTRY_VERIFY_WITH_TIMEOUT(player.clock_->audioLevels(output,false) &&
        output.channels>0 && output.values[0]>.005f,1000);
}

void exactSeekTargetsData() {
    QTest::addColumn<QString>("operation");
    QTest::addColumn<int>("mode");
    for(int mode:{1,2})for(const QString operation:{"frame","time","burst","mixed"})
        QTest::newRow(qPrintable(operation+(mode==1?"-SW":"-HW")))<<operation<<mode;
}

void checkExactSeekTargets() {
    QFETCH(QString,operation);
    QFETCH(int,mode);
    QTemporaryDir directory;
    auto video=qEnvironmentVariable("VSR_TRANSPORT_MEDIA");
    const bool generated=video.isEmpty();
    if(generated){
        video=directory.filePath("exact-seek.mkv");
        QProcess encode;
        encode.start(QDir(QCoreApplication::applicationDirPath()).filePath("ffmpeg.exe"),
            {"-v","error","-f","lavfi","-i","testsrc2=size=160x90:rate=30:duration=22",
             "-c:v","libx264","-threads","2","-g","240","-sc_threshold","0","-y",video});
        QVERIFY(encode.waitForFinished(20000));QCOMPARE(encode.exitCode(),0);
    }
    QSettings settings(configPath(),QSettings::IniFormat);
    settings.setValue("decode/mode",mode);settings.setValue("basic/autoplay",true);
    settings.setValue("player/preset",QDir(PresetStore::directory()).filePath("builtin/Anime-5-D3D11.vpy"));
    settings.setValue("playback/remember",false);settings.sync();
    PlayerWindow player;player.resize(1440,810);player.show();
    QVERIFY(player.openFile(video));
    QTRY_VERIFY_WITH_TIMEOUT(player.playing_ && player.snapshot().presentedVideoFrames>2,10000);
    QTest::keyClick(&player,Qt::Key_Space);
    QTRY_COMPARE(player.snapshot().state,ThreeFpState::Paused);
    QTest::qWait(450); // Exercise the first deliberate seek after key repeat has stopped.
    const auto before=player.snapshot();
    QVERIFY(player.direct_);
    const auto frame=qEnvironmentVariableIntValue("VSR_SEEK_TEST_FRAME")>0?qEnvironmentVariableIntValue("VSR_SEEK_TEST_FRAME"):441;
    const auto timestamp=qEnvironmentVariableIntValue("VSR_SEEK_TEST_MS")>0?qint64(qEnvironmentVariableIntValue("VSR_SEEK_TEST_MS"))*10000:153000000;
    QElapsedTimer elapsed;elapsed.start();
    if(operation=="frame") {
        player.frame_->setText(QString::number(frame));player.frameEditPending_=true;
        QTest::keyClick(player.frame_,Qt::Key_Return);
        QTRY_VERIFY2_WITH_TIMEOUT(player.snapshot().frameIndex==frame && !player.seekPending_,
            qPrintable(QString("frame=%1 requested=%2 pending=%3 position=%4 presented=%5 total=%6")
                .arg(player.snapshot().frameIndex).arg(frame).arg(player.seekPending_).arg(player.position())
                .arg(player.snapshot().presentedVideoFrames-before.presentedVideoFrames).arg(player.clip_.totalFrames)),12000);
    } else {
        auto target=timestamp;
        if(operation=="time")player.seekTime(target);
        else {
            auto* forward=player.findChild<QPushButton*>("playerForwardSecond");
            auto* back=player.findChild<QPushButton*>("playerBackwardSecond");
            QVERIFY(forward && back);
            target=before.position100ns;
            for(int i=0;i<6;++i){
                const bool reverse=operation=="mixed" && (i==2 || i==4);
                (reverse?back:forward)->click();
                target+=reverse?-10000000:10000000;
                if(operation=="mixed" && i<5)QTest::qWait(12);
            }
        }
        QTRY_VERIFY_WITH_TIMEOUT(!player.seekPending_ && player.queuedSeek_<0 && player.relativeSeeks_.isEmpty(),12000);
        QVERIFY2(qAbs(player.snapshot().position100ns-target)<500000,qPrintable(QString("target=%1 actual=%2").arg(target).arg(player.snapshot().position100ns)));
    }
    const auto after=player.snapshot();
    qInfo()<<operation<<"decoder"<<after.decodeMode<<"ms"<<elapsed.elapsed()<<"pts"<<after.framePts<<"presented"<<after.presentedVideoFrames-before.presentedVideoFrames;
    if(operation=="frame" && qEnvironmentVariableIsSet("VSR_SEEK_TEST_PTS"))
        QCOMPARE(after.framePts,qEnvironmentVariable("VSR_SEEK_TEST_PTS").toLongLong());
    const bool relative=operation!="time" && operation!="frame";
    QCOMPARE(after.presentedVideoFrames-before.presentedVideoFrames,quint64(relative?6:1));
    if(generated && operation=="frame"){
        player.frame_->setText("10000");player.frameEditPending_=true;
        QTest::keyClick(player.frame_,Qt::Key_Return);
        QTRY_VERIFY_WITH_TIMEOUT(!player.seekPending_ && player.snapshot().frameIndex==659,6000);
        QCOMPARE(player.snapshot().framePts,qint64(21967));
        QCOMPARE(player.snapshot().presentedVideoFrames-after.presentedVideoFrames,quint64(1));
    }
}

void keyTransportData() {
    QTest::addColumn<QString>("operation");
    QTest::addColumn<int>("mode");
    for(int mode:{1,2})for(const QString operation:{"playing","pausedKeys","seconds","playingSeconds","keyThenSecond","resume"})
        QTest::newRow(qPrintable(operation+(mode==1?"-SW":"-HW")))<<operation<<mode;
}

void checkKeyTransport() {
    QFETCH(QString,operation);
    QFETCH(int,mode);
    QTemporaryDir dir;
    auto source=qEnvironmentVariable("VSR_TRANSPORT_MEDIA");
    qint64 first=2000,second=4000;
    if(source.isEmpty()){
        source=dir.filePath("keys.mkv");
        QProcess encode;
        encode.start(QDir(QCoreApplication::applicationDirPath()).filePath("ffmpeg.exe"),
            {"-v","error","-f","lavfi","-i","testsrc2=size=160x90:rate=30:duration=9",
             "-c:v","libx264","-threads","2","-g","60","-sc_threshold","0","-y",source});
        QVERIFY(encode.waitForFinished(20000));QCOMPARE(encode.exitCode(),0);
    }else{
        first=qEnvironmentVariableIntValue("VSR_KEY_FIRST_MS");second=qEnvironmentVariableIntValue("VSR_KEY_SECOND_MS");
        QVERIFY(first>0 && second>first);
    }
    QSettings settings(configPath(),QSettings::IniFormat);
    settings.setValue("decode/mode",mode);settings.setValue("basic/autoplay",true);
    settings.setValue("player/preset",QDir(PresetStore::directory()).filePath("builtin/Anime-5-D3D11.vpy"));
    settings.setValue("playback/remember",false);settings.sync();
    PlayerWindow player;player.resize(1440,810);player.show();
    QVERIFY(player.openFile(source));
    QTRY_VERIFY_WITH_TIMEOUT(player.playing_ && player.snapshot().presentedVideoFrames>2,12000);
    const QFileInfo video(source);
    if(operation=="resume" && QFileInfo::exists(video.dir().filePath(video.completeBaseName()+".mka")))
        QTRY_VERIFY_WITH_TIMEOUT(player.snapshot().isExternalAudio,3000);
    const bool playing=operation=="playing" || operation=="playingSeconds";
    if(!playing){
        QTest::keyClick(&player,Qt::Key_Space);
        QTRY_COMPARE(player.snapshot().state,ThreeFpState::Paused);
    }
    const bool seconds=operation=="seconds" || operation=="playingSeconds";
    auto* button=player.findChild<QPushButton*>(seconds?"playerForwardSecond":"playerNextKeyframe");
    QVERIFY(button && button->isVisible());
    auto* window=button->window()->windowHandle();
    const auto point=window->mapFromGlobal(button->mapToGlobal(button->rect().center()));
    int clicks=0;connect(button,&QPushButton::clicked,&player,[&]{++clicks;});
    const auto before=player.snapshot();
    const bool singleKey=operation=="resume" || operation=="keyThenSecond";
    if(singleKey)QTest::mouseClick(window,Qt::LeftButton,{},point);
    else QTest::mouseDClick(window,Qt::LeftButton,{},point);
    QCOMPARE(clicks,singleKey?1:2);
    if(operation=="keyThenSecond"){
        QTest::mouseClick(player.findChild<QPushButton*>("playerForwardSecond"),Qt::LeftButton);
        QTRY_VERIFY2_WITH_TIMEOUT(!player.seekPending_ && qAbs(player.snapshot().framePts-first-1000)<50,
            qPrintable(QString("key+1s actual=%1").arg(player.snapshot().framePts)),4000);
        return;
    }
    if(seconds){
        const auto target=before.position100ns+20000000;
        QTRY_VERIFY2_WITH_TIMEOUT(!player.seekPending_ && player.snapshot().framePts*10000>=target-500000 &&
            player.snapshot().framePts*10000<target+(playing?8000000:500000),
            qPrintable(QString("second target=%1 actual=%2").arg(target).arg(player.snapshot().framePts)),5000);
        QCOMPARE(player.playing_,playing);
        if(!playing){
            auto* back=player.findChild<QPushButton*>("playerBackwardSecond");
            QVERIFY(back && back->isVisible());
            QTest::mouseDClick(window,Qt::LeftButton,{},window->mapFromGlobal(back->mapToGlobal(back->rect().center())));
            QTRY_VERIFY_WITH_TIMEOUT(!player.seekPending_ && qAbs(player.snapshot().position100ns-before.position100ns)<1000000,4000);
            QCOMPARE(player.snapshot().state,ThreeFpState::Paused);
        }
        return;
    }
    if(operation=="playing")QVERIFY(player.playing_);
    const auto expected=operation=="resume"?first:second;
    QTRY_VERIFY2_WITH_TIMEOUT(player.snapshot().framePts>=expected && player.snapshot().framePts<expected+1000,
        qPrintable(QString("expected=%1 actual=%2").arg(expected).arg(player.snapshot().framePts)),4000);
    if(operation=="playing"){
        QTRY_VERIFY_WITH_TIMEOUT(player.snapshot().state==ThreeFpState::Playing && player.snapshot().framePts>expected+150,2000);
        return;
    }
    QCOMPARE(player.snapshot().state,ThreeFpState::Paused);
    QCOMPARE(player.snapshot().framePts,expected);
    if(operation=="pausedKeys"){
        auto* previous=player.findChild<QPushButton*>("playerPreviousKeyframe");
        QVERIFY(previous);
        QTest::mouseClick(previous,Qt::LeftButton);
        QTRY_COMPARE_WITH_TIMEOUT(player.snapshot().framePts,first,3000);
        QCOMPARE(player.snapshot().state,ThreeFpState::Paused);
    }
    if(operation=="resume"){
        const auto displayed=player.snapshot().presentedVideoFrames;
        QElapsedTimer timer;timer.start();QTest::keyClick(&player,Qt::Key_Space);
        QTRY_VERIFY_WITH_TIMEOUT(player.snapshot().presentedVideoFrames>displayed && player.snapshot().framePts>expected,4000);
        qInfo()<<"resume after keyframe ms"<<timer.elapsed()<<"pts"<<player.snapshot().framePts<<"from"<<expected;
        QVERIFY(player.snapshot().framePts<expected+900);
        QVERIFY2(timer.elapsed()<1200,"Playback did not resume promptly after the keyframe was visible");
    }
}

void checkPausedPictureNavigation() {
    QFETCH(int,mode);
    const auto path=qEnvironmentVariable("VSR_JOG_BURST_MEDIA");
    if(path.isEmpty())QSKIP("Set VSR_JOG_BURST_MEDIA to a moving 48 fps sample");
    QSettings settings(configPath(),QSettings::IniFormat);
    settings.setValue("decode/mode",mode);settings.setValue("basic/autoplay",true);
    settings.setValue("playback/remember",false);
    settings.setValue("player/preset",QDir(PresetStore::directory()).filePath("builtin/Anime-5-D3D11.vpy"));
    settings.sync();
    PlayerWindow player;player.resize(1440,810);player.show();
    QVERIFY(player.openFile(path));
    QTRY_VERIFY_WITH_TIMEOUT(player.snapshot().framePts>=2200 && player.playing_,12000);
    const auto space=[&]{QTest::keyClick(&player,Qt::Key_Space);};
    space();QTRY_COMPARE(player.snapshot().state,ThreeFpState::Paused);
    const auto pausedPts=player.snapshot().framePts;
    QElapsedTimer restart;restart.start();space();
    QTRY_VERIFY_WITH_TIMEOUT(player.snapshot().framePts>pausedPts && player.snapshot().state==ThreeFpState::Playing,8000);
    const auto plainResume=restart.elapsed();qInfo()<<"plain-resume-ms"<<plainResume;
    space();QTRY_COMPARE(player.snapshot().state,ThreeFpState::Paused);
    const auto picture=[&]{return player.clock_->capture().scaled(192,108);};
    auto current=player.snapshot();auto image=picture();QVERIFY(!image.isNull());
    QList<qint64> timings;
    for(const auto& op: {std::pair{"playerNextFrame",21}, {"playerPreviousFrame",-21},
                         {"playerForwardSecond",1000},{"playerBackwardSecond",-1000}}){
        auto *button=player.findChild<QPushButton*>(op.first);
        QVERIFY(button && button->isVisible() && button->isEnabled());
        QElapsedTimer t;t.start();QTest::mouseClick(button,Qt::LeftButton);
        const auto origin=qAbs(op.second)==21?current.framePts:current.position100ns/10000;
        const auto target=origin+op.second;
        QTRY_VERIFY_WITH_TIMEOUT(!player.seekPending_ && player.snapshot().presentedVideoFrames>current.presentedVideoFrames &&
            qAbs(player.snapshot().framePts-target)<(qAbs(op.second)==21?2:24),12000);
        timings<<t.elapsed();
        const auto next=picture();QVERIFY(!next.isNull());QVERIFY2(image!=next,op.first);image=next;
        current=player.snapshot();QCOMPARE(current.state,ThreeFpState::Paused);
        qInfo()<<op.first<<"elapsed-ms"<<timings.last()<<"from"<<origin<<"actual"<<current.framePts;
    }
    QElapsedTimer t;t.start();space();
    QTRY_VERIFY_WITH_TIMEOUT(player.snapshot().framePts>current.framePts && player.snapshot().swapChainPresents>current.swapChainPresents,8000);
    const auto resume=t.elapsed();qInfo()<<"resume-ms"<<resume<<"from"<<current.framePts<<"to"<<player.snapshot().framePts;
    QVERIFY2(plainResume<400 && resume<400,"Resume should display a new picture within 400 ms");
    QVERIFY2(timings[0]<450 && timings[1]<450,"Adjacent frame navigation exceeded 450 ms");
    QVERIFY2(timings[2]<1500 && timings[3]<1500,"One-second navigation exceeded 1500 ms");
}

void checkFrameClickBurst(bool seconds=false) {
    QFETCH(int,mode);
    const auto path=qEnvironmentVariable("VSR_JOG_BURST_MEDIA");
    if(path.isEmpty())QSKIP("Set VSR_JOG_BURST_MEDIA to the 48 fps jog fixture");
    QSettings settings(configPath(),QSettings::IniFormat);
    settings.setValue("decode/mode",mode);settings.setValue("basic/autoplay",true);
    settings.setValue("playback/remember",false);
    settings.setValue("player/preset",QDir(PresetStore::directory()).filePath("builtin/Anime-5-D3D11.vpy"));
    settings.sync();
    PlayerWindow player;player.setWindowFlag(Qt::WindowStaysOnTopHint);
    player.resize(1280,760);player.move(player.screen()->availableGeometry().center()-player.rect().center());
    player.show();player.raise();player.activateWindow();
    QVERIFY(player.openFile(path));
    QTRY_VERIFY_WITH_TIMEOUT(player.playing_ && player.snapshot().framePts>=1000,15000);
    const auto hwnd=reinterpret_cast<HWND>(player.winId());
    ShowWindow(hwnd,SW_SHOW);SetWindowPos(hwnd,HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_SHOWWINDOW);
    const bool verifyDisplay=qEnvironmentVariableIsSet("VSR_VERIFY_JOG_DISPLAY");
    QTemporaryDir captureDir;
    QProcess probe;
    const auto csvPath=captureDir.filePath("screen.csv"),stopPath=captureDir.filePath("stop");
    const auto externalRoi=qEnvironmentVariable("VSR_JOG_SCREEN_ROI");
    const auto roi=verifyDisplay?captureDir.filePath("center.txt"):externalRoi;
    const auto screenCenter=[&]{
        const auto surface=reinterpret_cast<HWND>(player.pane_->surface()->winId());
        RECT rect{};GetClientRect(surface,&rect);POINT center{rect.right/2,rect.bottom/2};
        ClientToScreen(surface,&center);return QPoint(center.x,center.y);
    };
    const auto measuredCenter=screenCenter();
    if(!roi.isEmpty()){
        POINT center{measuredCenter.x(),measuredCenter.y()};DWORD owner=0;GetWindowThreadProcessId(WindowFromPoint(center),&owner);
        qInfo()<<"screen-center"<<center.x<<center.y<<"visible-owner"<<owner<<"test-pid"<<GetCurrentProcessId();
        QCOMPARE(owner,GetCurrentProcessId());
        QFile file(roi);QVERIFY(file.open(QIODevice::WriteOnly));file.write(QByteArray::number(center.x)+" "+QByteArray::number(center.y));file.close();
        if(verifyDisplay){
            probe.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* args){args->flags|=CREATE_NO_WINDOW;});
            probe.start(QDir(QCoreApplication::applicationDirPath()).filePath("vsr_jog_display_probe.exe"),
                {csvPath,"75",roi,stopPath});
            QVERIFY(probe.waitForStarted(5000));
        }
        QTest::qWait(100);
    }
    QTRY_VERIFY_WITH_TIMEOUT(player.playing_ && player.snapshot().framePts>=5500,15000);
    QTest::keyClick(&player,Qt::Key_Space);QTRY_COMPARE(player.snapshot().state,ThreeFpState::Paused);
    QCOMPARE(static_cast<int>(player.snapshot().decodeMode),mode);
    qInfo()<<"jog-ready"<<"decoder"<<mode<<"queued"<<player.snapshot().queuedVideoFrames
        <<"predecode"<<player.decodePoolFrames_<<"bytes"<<player.decodePoolBytes_<<"direct"<<player.direct_;
    if(!roi.isEmpty())QCOMPARE(screenCenter(),measuredCenter);
    const auto ackName=qEnvironmentVariable("VSR_JOG_DISPLAY_ACK");
    HANDLE mapping=nullptr;
    if(!ackName.isEmpty()){
        const auto openMapping=[&]{if(!mapping)mapping=OpenFileMappingW(FILE_MAP_READ,FALSE,reinterpret_cast<LPCWSTR>(ackName.utf16()));return mapping!=nullptr;};
        QTRY_VERIFY_WITH_TIMEOUT(openMapping(),5000);
    }
    const auto observed=mapping?static_cast<const volatile LONG*>(MapViewOfFile(mapping,FILE_MAP_READ,0,0,sizeof(LONG))):nullptr;
    const auto releaseAck=qScopeGuard([&]{if(observed)UnmapViewOfFile(const_cast<const LONG*>(observed));if(mapping)CloseHandle(mapping);});
    QVERIFY(ackName.isEmpty() || observed);
    const int count=seconds?10:200;
    const int firstDirection=qEnvironmentVariableIsSet("VSR_JOG_REVERSE_FIRST")?-1:1;
    QList<QPair<qint64,qint64>> intervals;
    QVector<qint64> secondTargets;
    bool prompt=true;
    for(int dir:{firstDirection,-firstDirection}){
        auto* button=player.findChild<QPushButton*>(seconds?(dir>0?"playerForwardSecond":"playerBackwardSecond"):
            (dir>0?"playerNextFrame":"playerPreviousFrame"));
        QVERIFY(button && button->isVisible() && button->isEnabled());
        auto* window=button->window()->windowHandle();const auto point=window->mapFromGlobal(button->mapToGlobal(button->rect().center()));
        int clicks=0;const auto connection=connect(button,&QPushButton::clicked,&player,[&]{++clicks;});
        QVector<qint64> seen;const auto start=player.snapshot();qint64 last=start.framePts;
        LARGE_INTEGER begin,end;QueryPerformanceCounter(&begin);
        QElapsedTimer wall;wall.start();qint64 inputMs=0;
        const LONG firstVisible=observed?*observed:0;
        while(wall.elapsed()<18000){
            // In the optional display-throughput run an independent monitor acknowledges
            // changed desktop pixels. Both modes must still deliver every click within 2 s.
            const auto visible=observed?*observed:0;
            if(clicks<count && (!observed || clicks<visible-firstVisible+2) &&
                wall.nsecsElapsed()>=qint64(clicks)*(observed?9200000:9800000)){
                QTest::mouseClick(window,Qt::LeftButton,{},point,0);
                if(clicks==count)inputMs=wall.elapsed();
            }
            QCoreApplication::processEvents(QEventLoop::AllEvents,1);
            const auto s=player.snapshot();if(s.framePts!=last){seen.append(s.framePts);last=s.framePts;}
            if(clicks==count && s.presentedVideoFrames>=start.presentedVideoFrames+count &&
                (!seconds || (!player.seekPending_ && player.relativeSeeks_.isEmpty())))break;
            QThread::msleep(1);
        }
        QueryPerformanceCounter(&end);disconnect(connection);
        intervals.append({begin.QuadPart,end.QuadPart});
        const auto s=player.snapshot();const auto elapsed=wall.elapsed();
        qInfo()<<"jog-burst"<<dir<<"clicks"<<clicks<<"input-ms"<<inputMs<<"end-ms"<<elapsed
            <<"distinct-observed"<<seen.size()<<"presents"<<s.presentedVideoFrames-start.presentedVideoFrames
            <<"coalesced"<<s.coalescedVideoFrames-start.coalescedVideoFrames<<"pts"<<start.framePts<<s.framePts
            <<"qpc"<<begin.QuadPart<<end.QuadPart;
        QCOMPARE(clicks,count);QVERIFY(inputMs>0 && inputMs<=2000);
        QCOMPARE(s.presentedVideoFrames-start.presentedVideoFrames,quint64(count));
        QCOMPARE(s.coalescedVideoFrames,start.coalescedVideoFrames);
        QVERIFY(qAbs((s.framePts-start.framePts)*dir-(seconds?10000:4171))<=(seconds?24:2));
        // Sampling can miss a snapshot while the GUI thread is descheduled.
        auto previous=start.framePts;
        for(auto pts:seen){QVERIFY((pts-previous)*dir>0);previous=pts;}
        if(seconds){
            QCOMPARE(seen.size(),count);
            for(int i=0;i<count;++i)
                QVERIFY(qAbs((seen[i]-start.framePts)*dir-(i+1)*1000)<=24);
            seen.prepend(start.framePts);
            if(secondTargets.isEmpty())secondTargets=seen;
            else{std::reverse(seen.begin(),seen.end());QCOMPARE(seen,secondTargets);}
        }
        prompt &= seconds || elapsed<=2000;
        QTest::qWait(250);
    }
    if(verifyDisplay){
        QFile stop(stopPath);QVERIFY(stop.open(QIODevice::WriteOnly));stop.close();
        QVERIFY(probe.waitForFinished(5000));QCOMPARE(probe.exitCode(),0);
        QFile csv(csvPath);QVERIFY(csv.open(QIODevice::ReadOnly));
        const auto samples=csv.readAll().split('\n');
        LARGE_INTEGER frequency;QueryPerformanceFrequency(&frequency);
        QList<quint64> first;
        for(const auto& interval:intervals){
            QList<quint64> sequence;
            for(const auto& sample:samples){
                const auto fields=sample.split(',');if(fields.size()!=3)continue;
                bool ok=false;const auto tick=fields[0].toLongLong(&ok);if(!ok)continue;
                const auto hash=fields[2].trimmed().toULongLong();
                if(tick<=interval.first){sequence={hash};continue;}
                if(tick>interval.second+frequency.QuadPart/6)break;
                if(sequence.isEmpty() || sequence.back()!=hash)sequence.append(hash);
            }
            qInfo()<<"desktop changes"<<sequence.size()-1<<"distinct pictures"<<QSet<quint64>(sequence.begin(),sequence.end()).size();
            QCOMPARE(sequence.size(),count+1);
            QCOMPARE(QSet<quint64>(sequence.begin(),sequence.end()).size(),count+1);
            if(!seconds){
                if(first.isEmpty())first=sequence;
                else{std::reverse(sequence.begin(),sequence.end());QCOMPARE(sequence,first);}
            }
        }
    }
    QVERIFY2(prompt,"Frame presentation fell behind the click burst");
}
