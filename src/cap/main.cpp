#include <QMessageBox>
#include "runtime/PortableSession.h"
#include "runtime/PortableQtPlugins.h"
#include "runtime/PortableLayout.h"
#include "runtime/OptionalRuntime.h"
#include <QtWidgets>
#include <QtGui/qscreen_platform.h>
#include <QAbstractNativeEventFilter>
#include <QProcess>
#include <QSettings>
#include <QImageReader>
#include <QStandardPaths>
#include <QPointer>
#include <QDateTime>
#include <QSaveFile>
#include <QFutureWatcher>
#include <QtConcurrentRun>
#include <QAbstractTextDocumentLayout>
#include <windows.h>
#include <dwmapi.h>
#include <functional>
#include <cmath>
#include <cstring>
#include "DesktopCapture.h"
#include "CaptureEncoding.h"
#include "UiAccess.h"
#include "HotkeyEdit.h"
#include "image/ImageJxl.h"
#include "image/ScreenshotPng.h"
#include "image/ImageHdrSurface.h"
#include "ui/About.h"

static QString defaultDirectory()
{
    return QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
}

using cap::savePng;

static void copyImage(const QImage &image, unsigned attempt=0, unsigned request=0)
{
    static unsigned latest=0;
    if(!attempt)request=++latest;
    if(request!=latest)return;
    auto *mime=new QMimeData;
    auto preview=cap::preview(image);if(image.text("capHdr")=="scRGB-FP16")preview.setText("capHdr",{});mime->setImageData(preview);
    QByteArray png;QBuffer buffer(&png);buffer.open(QIODevice::WriteOnly);
    preview.save(&buffer,"PNG");mime->setData("image/png",png);
    if(image.text("capHdr")=="scRGB-FP16") {
        QByteArray raw;QDataStream stream(&raw,QIODevice::WriteOnly);
        stream<<qint32(image.width())<<qint32(image.height());
        for(int y=0;y<image.height();++y)raw.append(reinterpret_cast<const char*>(image.constScanLine(y)),image.width()*16);
        mime->setData("application/x-vscap-scrgb",raw);
        mime->setData("application/x-vscap-sdr-white-nits",QByteArray::number(cap::sdrWhiteNits(image),'g',17));
        mime->setData("application/x-vscap-color-evidence",QJsonDocument(vsr::screenshot::json(vsr::screenshot::evidence(image))).toJson(QJsonDocument::Compact));
    }
    QApplication::clipboard()->setMimeData(mime);
    // Clipboard viewers can briefly hold OpenClipboard while processing a copy.
    if(!QApplication::clipboard()->ownsClipboard() && attempt<4)
        QTimer::singleShot(100,qApp,[image,attempt,request]{copyImage(image,attempt+1,request);});
}

class CaptureTextBox final : public QWidget {
    QRect bounds_;
    QPoint dragOrigin_, startPosition_;
    bool dragging_ = false;
public:
    QTextEdit *editor;
    QColor ink;
    std::function<void()> selected, changed, beforeMove, moved, undo, cancel;
    CaptureTextBox(QWidget *parent, const QRect &bounds, const QFont &font, const QColor &color)
        : QWidget(parent), bounds_(bounds), ink(color) {
        setObjectName("capTextBox");setCursor(Qt::SizeAllCursor);
        setToolTip(QStringLiteral("框内编辑文字，拖动虚线边缘移动"));
        editor=new QTextEdit(this);editor->setObjectName("capTextEditor");
        editor->setAcceptRichText(false);editor->setUndoRedoEnabled(false);
        editor->setFrameShape(QFrame::NoFrame);editor->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        editor->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);editor->setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        editor->document()->setDocumentMargin(0);editor->setFont(font);
        editor->setStyleSheet("QTextEdit{background:transparent;border:0;padding:0;}");
        editor->viewport()->setAutoFillBackground(false);editor->installEventFilter(this);
        connect(editor->document(),&QTextDocument::contentsChanged,this,[this]{fit();if(changed)changed();});
        setInk(color);fit();
    }
    void setInk(const QColor &color) {
        ink=color;auto palette=editor->palette();palette.setColor(QPalette::Text,color);editor->setPalette(palette);
    }
    void fit() {
        auto *document=editor->document();document->setTextWidth(-1);
        const int boxWidth=qMin(bounds_.width(),qMax(90,int(std::ceil(document->idealWidth()))+12));
        document->setTextWidth(qMax(1,boxWidth-12));
        const int boxHeight=qMin(bounds_.height(),qMax(36,int(std::ceil(document->size().height()))+12));
        resize(boxWidth,boxHeight);editor->setGeometry(rect().adjusted(6,6,-6,-6));moveWithin(pos());
    }
    void moveWithin(const QPoint &point) {
        const auto old=geometry();move(qBound(bounds_.left(),point.x(),bounds_.right()-width()+1),
             qBound(bounds_.top(),point.y(),bounds_.bottom()-height()+1));
        parentWidget()->update(old.united(geometry()).adjusted(-3,-3,3,3));
    }
protected:
    bool eventFilter(QObject *object,QEvent *event) override {
        if(object==editor){
            if(event->type()==QEvent::FocusIn && selected)selected();
            if(event->type()==QEvent::ShortcutOverride && static_cast<QKeyEvent*>(event)->matches(QKeySequence::Undo)){event->accept();return true;}
            if(event->type()==QEvent::KeyPress){
                auto *key=static_cast<QKeyEvent*>(event);
                if(key->matches(QKeySequence::Undo)){if(undo)undo();return true;}
                if(key->key()==Qt::Key_Escape){if(cancel)cancel();return true;}
            }
        }
        return QWidget::eventFilter(object,event);
    }
    void mousePressEvent(QMouseEvent *event) override {
        if(event->button()!=Qt::LeftButton)return;
        if(selected)selected();dragOrigin_=event->globalPosition().toPoint();startPosition_=pos();dragging_=false;
    }
    void mouseMoveEvent(QMouseEvent *event) override {
        if(!event->buttons().testFlag(Qt::LeftButton))return;
        const auto delta=event->globalPosition().toPoint()-dragOrigin_;if(delta.isNull())return;
        if(!dragging_){if(beforeMove)beforeMove();dragging_=true;}
        moveWithin(startPosition_+delta);
    }
    void mouseReleaseEvent(QMouseEvent *) override {if(dragging_ && moved)moved();dragging_=false;}
};

class CaptureOverlay final : public QWidget {
    QImage canvas_, display_;
    vsr::ImageHdrSurface *hdrSurface_=nullptr;
    bool renderingChrome_=false, chromeUpdatePending_=false;
    QString previewStatus_;
    void updatePreviewStatus(){
        const auto facts=vsr::screenshot::evidence(canvas_);
        setProperty("capPreviewStatus",previewStatus_);
        bar_->setToolTip(QStringLiteral("预览：%1\n捕获：%2；源存储 %3 位；有效精度未测量\n%4")
            .arg(previewStatus_,facts.backend).arg(facts.sourceBits).arg(facts.degradation));
    }
    bool displayDirty_ = true, embedded_ = false, constrainShape_ = false;
    std::function<void()> positionExternalBar_;
    QRect selection_, hoveredWindow_, pressedWindow_;
    // Capture pixels are authoritative; widget coordinates vary with Windows DPI.
    QRect selectionPixels_;
    QList<QRect> windows_;
    QPoint origin_, last_;
    bool selecting_ = true, dragging_ = false;
    bool movingSelection_ = false;
    int resizeEdges_ = 0;
    QRect startSelection_;
    enum Tool { Selection, Pen, Rect, Ellipse, Text, Line, Pan } tool_ = Selection;
    QColor color_ = Qt::red;
    int lineMode_ = 0;
    int penWidth_ = 3;
    bool filled_ = false;
    QComboBox *options_ = nullptr;
    QSpinBox *penWidthInput_ = nullptr;
    QToolButton *strokeButton_ = nullptr, *fillButton_ = nullptr;
    QFontComboBox *fontFamily_ = nullptr;
    QSpinBox *fontSize_ = nullptr;
    QToolButton *bold_ = nullptr, *italic_ = nullptr;
    QWidget *fontOptions_ = nullptr;
    QButtonGroup *tools_ = nullptr;
    QFont textFont_;
    QList<CaptureTextBox*> texts_;
    QPointer<CaptureTextBox> activeText_, typingText_;
    struct TextState { QString text; QFont font; QColor ink; QPoint position; };
    QHash<CaptureTextBox*,TextState> textStates_;
    bool restoringText_ = false;
    QPushButton *colorButton_ = nullptr, *undoButton_ = nullptr;
    struct Edit { QRect area; QImage pixels; QPointer<CaptureTextBox> text; TextState before; bool created=false; };
    QList<Edit> history_;
    QWidget *bar_ = nullptr;
    std::function<bool(QImage, bool, QString, bool)> output_;
public:
    CaptureOverlay(QScreen *screen, QImage shot, std::function<bool(QImage,bool,QString,bool)> output, bool embedded=false)
        : canvas_(std::move(shot)), embedded_(embedded), output_(std::move(output)) {
        QSettings settings(vsr::configFile("cap.ini"),QSettings::IniFormat);
        color_=QColor(settings.value("editor/color","#ff0000").toString());
        lineMode_=qBound(0,settings.value("editor/lineMode",0).toInt(),2);
        penWidth_=qBound(1,settings.value("editor/penWidth",3).toInt(),512);
        setWindowFlags(embedded_?Qt::Widget:Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
        if(!embedded_ && QApplication::activeModalWidget())setWindowModality(Qt::ApplicationModal);
        setAttribute(Qt::WA_DeleteOnClose,!embedded_);
        setAttribute(Qt::WA_OpaquePaintEvent);
        setMouseTracking(true);
        setCursor(Qt::CrossCursor);
        if(embedded_){resize(canvas_.size());selecting_=false;selection_=rect();selectionPixels_=canvas_.rect();tool_=Pen;}
        else {
            setGeometry(screen->geometry());
            MONITORINFO monitor{};monitor.cbSize=sizeof(monitor);
            if(const auto *native=screen->nativeInterface<QNativeInterface::QWindowsScreen>())if(GetMonitorInfoW(native->handle(),&monitor))
                cap::placeCaptureWindow(this,QRect(monitor.rcMonitor.left,monitor.rcMonitor.top,monitor.rcMonitor.right-monitor.rcMonitor.left,monitor.rcMonitor.bottom-monitor.rcMonitor.top));
            struct Scan { CaptureOverlay *self; QScreen *screen; RECT monitor; } scan{this,screen,monitor.rcMonitor};
            EnumWindows([](HWND hwnd,LPARAM param)->BOOL {
                auto *data=reinterpret_cast<Scan*>(param);
                if(!IsWindowVisible(hwnd) || IsIconic(hwnd))return TRUE;
                BOOL cloaked=FALSE;
                if(SUCCEEDED(DwmGetWindowAttribute(hwnd,DWMWA_CLOAKED,&cloaked,sizeof(cloaked))) && cloaked)return TRUE;
                RECT native{};
                if(FAILED(DwmGetWindowAttribute(hwnd,DWMWA_EXTENDED_FRAME_BOUNDS,&native,sizeof(native))))
                    if(!GetWindowRect(hwnd,&native))return TRUE;
                const double dpr=data->screen->devicePixelRatio();
                QRect window(qRound((native.left-data->monitor.left)/dpr),qRound((native.top-data->monitor.top)/dpr),
                             qRound((native.right-native.left)/dpr),qRound((native.bottom-native.top)/dpr));
                window=window.intersected(data->self->rect());
                if(window.width()>24 && window.height()>24 && window!=data->self->rect())data->self->windows_.append(window);
                return TRUE;
            },reinterpret_cast<LPARAM>(&scan));
            const auto pos=QCursor::pos()-geometry().topLeft();
            for(const auto &window:windows_)if(window.contains(pos)){hoveredWindow_=window;break;}
        }
        bar_ = new QWidget(this);bar_->setObjectName("capToolBar");bar_->setCursor(Qt::ArrowCursor);
        qApp->installEventFilter(this);
        auto *layout = new QHBoxLayout(bar_);
        layout->setContentsMargins(4,4,4,4);
        layout->setSpacing(3);
        auto add = [this, layout](const QString &name, std::function<void()> fn) {
            auto *button = new QPushButton(name, bar_);
            button->setMinimumWidth(35);
            QObject::connect(button, &QPushButton::clicked, bar_, std::move(fn));
            layout->addWidget(button);
            return button;
        };
        colorButton_=add(QStringLiteral("颜色"), [this] {
            // A proxy-embedded dialog cannot receive view input while the pin is in Pan mode.
            const auto c = QColorDialog::getColor(color_, bar_->window(), QStringLiteral("颜色"), QColorDialog::DontUseNativeDialog);
            if(c.isValid()){if(tool_==Text && activeText_)rememberText(activeText_);color_=c;if(tool_==Text && activeText_){activeText_->setInk(c);textStates_[activeText_]=textState(activeText_);}updateColor();}
        });
        options_=new QComboBox(bar_);options_->setObjectName("capToolOptions");layout->addWidget(options_);
        penWidthInput_=new QSpinBox(bar_);penWidthInput_->setObjectName("capPenWidth");penWidthInput_->setRange(1,512);penWidthInput_->setPrefix(QStringLiteral("粗细 "));penWidthInput_->setSuffix(" px");penWidthInput_->setValue(penWidth_);layout->addWidget(penWidthInput_);
        connect(penWidthInput_,&QSpinBox::valueChanged,this,[this](int width){penWidth_=width;saveBrush();});
        textFont_.setPointSize(18);
        fontOptions_=new QWidget(bar_);auto *fonts=new QHBoxLayout(fontOptions_);fonts->setContentsMargins(0,0,0,0);fonts->setSpacing(3);
        fontFamily_=new QFontComboBox(fontOptions_);fontFamily_->setObjectName("capFontFamily");fontFamily_->setEditable(true);fontFamily_->setFixedWidth(160);
        fontFamily_->completer()->setCaseSensitivity(Qt::CaseInsensitive);fontFamily_->completer()->setCompletionMode(QCompleter::PopupCompletion);
        fontFamily_->setToolTip(QStringLiteral("字体（可输入名称并自动补全）"));fonts->addWidget(fontFamily_);
        fontSize_=new QSpinBox(fontOptions_);fontSize_->setObjectName("capFontSize");fontSize_->setRange(1,512);fontSize_->setPrefix(QStringLiteral("字号 "));fontSize_->setValue(18);fonts->addWidget(fontSize_);
        const auto styleButton=[&](const QString &name,const QString &tip){auto *button=new QToolButton(fontOptions_);button->setText(name);button->setToolTip(tip);button->setCheckable(true);fonts->addWidget(button);return button;};
        bold_=styleButton("B",QStringLiteral("加粗"));bold_->setObjectName("capFontBold");italic_=styleButton("I",QStringLiteral("斜体"));italic_->setObjectName("capFontItalic");layout->addWidget(fontOptions_);
        connect(fontFamily_,&QFontComboBox::currentFontChanged,this,[this](const QFont &font){textFont_.setFamily(font.family());applyTextFont();});
        connect(fontSize_,&QSpinBox::valueChanged,this,[this](int size){textFont_.setPointSize(size);applyTextFont();});
        connect(bold_,&QToolButton::toggled,this,[this](bool checked){textFont_.setBold(checked);applyTextFont();});
        connect(italic_,&QToolButton::toggled,this,[this](bool checked){textFont_.setItalic(checked);applyTextFont();});
        tools_=new QButtonGroup(this);tools_->setExclusive(true);
        const auto tool=[&](const QString &name,Tool value){
            auto *button=add(name,[this,value]{typingText_=nullptr;tool_=value;updateOptions();});
            button->setCheckable(true);button->setChecked(value==tool_);tools_->addButton(button,value);
        };
        if(!embedded_)tool(QStringLiteral("选区"),Selection);
        if(embedded_)tool(QStringLiteral("拖动"),Pan);
        tool(QStringLiteral("画笔"),Pen);
        strokeButton_=new QToolButton(bar_);strokeButton_->setObjectName("capShapeWidth");strokeButton_->setText(QStringLiteral("●"));strokeButton_->setCheckable(true);strokeButton_->setChecked(true);strokeButton_->setToolTip(QStringLiteral("边框模式；滚轮调节矩形/圆形线条粗细"));strokeButton_->installEventFilter(this);layout->addWidget(strokeButton_);
        fillButton_=new QToolButton(bar_);fillButton_->setObjectName("capShapeFill");fillButton_->setText(QStringLiteral("■"));fillButton_->setToolTip(QStringLiteral("纯色填充"));fillButton_->setCheckable(true);layout->addWidget(fillButton_);
        QPixmap fillIcon(QSize(20,20)*devicePixelRatioF());fillIcon.setDevicePixelRatio(devicePixelRatioF());fillIcon.fill(Qt::transparent);
        {QPainter painter(&fillIcon);painter.fillRect(QRect(2,2,16,16),Qt::white);}fillButton_->setText({});fillButton_->setIcon(QIcon(fillIcon));fillButton_->setIconSize(QSize(20,20));
        auto *shapeModes=new QButtonGroup(this);shapeModes->setExclusive(true);shapeModes->addButton(strokeButton_);shapeModes->addButton(fillButton_);
        connect(fillButton_,&QToolButton::toggled,this,[this](bool enabled){filled_=enabled;});
        tool(QStringLiteral("矩形"),Rect);
        tool(QStringLiteral("圆形"),Ellipse);tool(QStringLiteral("线"),Line);tool(QStringLiteral("文字"),Text);
        tools_->button(Rect)->setToolTip(QStringLiteral("按住 Ctrl 画正方形"));tools_->button(Ellipse)->setToolTip(QStringLiteral("按住 Ctrl 画圆形"));
        connect(options_,&QComboBox::currentIndexChanged,this,[this](int index){if(tool_==Line)lineMode_=index;else penWidth_=options_->currentData().toInt();saveBrush();});
        undoButton_=add(QStringLiteral("撤销"),[this]{undo();});undoButton_->setEnabled(false);
        if(!embedded_){auto *undoShortcut=new QShortcut(QKeySequence::Undo,this);connect(undoShortcut,&QShortcut::activated,this,[this]{undo();});}
        add(QStringLiteral("保存"), [this] {
            QSettings preferences(vsr::configFile("cap.ini"),QSettings::IniFormat);
            deliver(false,preferences.value("save/format","jxl").toString());
        })->setToolTip(QStringLiteral("使用设置中的默认格式保存"));
        add(QStringLiteral("JXL"), [this] {deliver(false,"jxl");});
        add(QStringLiteral("AVIF"), [this] {deliver(false,"avif");});
        add(QStringLiteral("PNG"), [this] {deliver(false,"png");});
        add(QStringLiteral("贴图"), [this] {deliver(true,"jxl");});
        add(QStringLiteral("✓"), [this] {if(embedded_)bar_->hide();else deliver(false,"jxl",true);})->setToolTip(embedded_?QStringLiteral("隐藏工具栏"):QStringLiteral("复制到剪贴板"));
        bar_->setStyleSheet("QWidget{background:#252831;} QPushButton,QComboBox,QToolButton{color:white;background:#3b414e;padding:5px;border:1px solid transparent;} QPushButton:checked,QToolButton:checked{border:2px solid #78baff;background:#24496a;} QPushButton:disabled{color:#858585;} QSpinBox{color:white;background:#3b414e;padding:4px 24px 4px 5px;border:1px solid transparent;min-height:24px;} QSpinBox::up-button{subcontrol-origin:border;subcontrol-position:top right;width:20px;height:16px;} QSpinBox::down-button{subcontrol-origin:border;subcontrol-position:bottom right;width:20px;height:16px;}");
        const int shapeHeight=tools_->button(Rect)->sizeHint().height();strokeButton_->setFixedHeight(shapeHeight);fillButton_->setFixedSize(shapeHeight,shapeHeight);
        updateColor();updateOptions();
        bar_->adjustSize();
        bar_->hide();
        if(!embedded_ && vsr::screenshot::evidence(canvas_).units==vsr::screenshot::Units::ScRgb80Nits){
            hdrSurface_=new vsr::ImageHdrSurface(this);hdrSurface_->setGeometry(rect());
            if(QGuiApplication::platformName()=="windows")hdrSurface_->setHdrEnabled(true);
            previewStatus_=hdrSurface_->status();updatePreviewStatus();
        }
        if(!embedded_){show();raise();activateWindow();}
    }
    QWidget *takeToolBar(QWidget *parent,std::function<void()> position) {
        positionExternalBar_=std::move(position);bar_->setParent(parent,Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);bar_->hide();return bar_;
    }
    void exportImage(bool pin,const QString &format,bool copy=false){deliver(pin,format,copy);}
    void undoEdit(){undo();}
    bool isPanTool() const { return tool_==Pan; }
private:
    TextState textState(CaptureTextBox *box) const {return {box->editor->toPlainText(),box->editor->font(),box->ink,box->pos()};}
    void selectText(CaptureTextBox *box) {
        if(activeText_!=box)typingText_=nullptr;
        activeText_=box;textFont_=box->editor->font();color_=box->ink;tool_=Text;tools_->button(Text)->setChecked(true);
        const QSignalBlocker family(fontFamily_),size(fontSize_),bold(bold_),italic(italic_);
        fontFamily_->setCurrentFont(textFont_);fontSize_->setValue(textFont_.pointSize());bold_->setChecked(textFont_.bold());italic_->setChecked(textFont_.italic());
        updateColor();updateOptions();
    }
    void rememberText(CaptureTextBox *box,bool typing=false) {
        if(restoringText_)return;
        if(!typing || typingText_!=box){Edit edit;edit.text=box;edit.before=textStates_.value(box);history_.append(edit);trimHistory();}
        typingText_=typing?box:nullptr;undoButton_->setEnabled(true);
    }
    void applyTextFont() {
        if(!activeText_ || tool_!=Text)return;
        rememberText(activeText_);restoringText_=true;activeText_->editor->setFont(textFont_);activeText_->fit();restoringText_=false;
        textStates_[activeText_]=textState(activeText_);
    }
    void addText(const QPoint &point) {
        auto *box=new CaptureTextBox(this,rect(),textFont_,color_);box->moveWithin(point);texts_.append(box);textStates_[box]=textState(box);
        box->selected=[this,box]{selectText(box);};box->undo=[this]{undo();};
        box->cancel=[this]{if(embedded_)bar_->hide();else close();};
        box->changed=[this,box]{rememberText(box,true);textStates_[box]=textState(box);};
        box->beforeMove=[this,box]{rememberText(box);};
        box->moved=[this,box]{textStates_[box]=textState(box);};
        Edit edit;edit.text=box;edit.created=true;history_.append(edit);trimHistory();typingText_=nullptr;undoButton_->setEnabled(true);
        box->show();box->raise();bar_->raise();selectText(box);box->editor->setFocus();
    }
    void updateColor(){colorButton_->setStyleSheet(QString("border-bottom:3px solid %1;").arg(color_.name()));saveBrush();}
    void saveBrush(){QSettings settings(vsr::configFile("cap.ini"),QSettings::IniFormat);settings.setValue("editor/color",color_.name(QColor::HexArgb));settings.setValue("editor/lineMode",lineMode_);settings.setValue("editor/penWidth",penWidth_);}
    void updateOptions(){
        for(auto *box:texts_)box->setAttribute(Qt::WA_TransparentForMouseEvents,tool_==Selection || tool_==Pan);
        const QSignalBlocker block(options_);options_->clear();
        if(tool_==Line){options_->addItems({QStringLiteral("直线"),QStringLiteral("箭头"),QStringLiteral("虚线")});options_->setCurrentIndex(lineMode_);}
        else{for(int width:{2,3,5,8})options_->addItem(QStringLiteral("%1 px").arg(width),width);if(options_->findData(penWidth_)<0)options_->addItem(QStringLiteral("%1 px").arg(penWidth_),penWidth_);options_->setCurrentIndex(options_->findData(penWidth_));}
        const QSignalBlocker width(penWidthInput_);penWidthInput_->setValue(penWidth_);
        options_->setVisible(tool_!=Selection && tool_!=Text && tool_!=Pen && tool_!=Pan);penWidthInput_->setVisible(tool_==Pen || tool_==Line);fontOptions_->setVisible(tool_==Text);
        strokeButton_->setVisible(tool_==Rect || tool_==Ellipse);fillButton_->setVisible(tool_==Rect || tool_==Ellipse);positionBar();
    }
    void remember(const QRect &area){
        const auto pixels=pixelRect(area).intersected(canvas_.rect());if(pixels.isEmpty())return;
        Edit edit;edit.area=pixels;edit.pixels=canvas_.copy(pixels);history_.append(edit);typingText_=nullptr;trimHistory();
        undoButton_->setEnabled(true);
    }
    void trimHistory(){
        qint64 bytes=0;for(const auto &edit:history_)bytes+=edit.pixels.sizeInBytes();
        while(history_.size()>1 && (history_.size()>32 || bytes>128*1024*1024)){bytes-=history_.first().pixels.sizeInBytes();history_.removeFirst();}
    }
    void undo(){
        if(dragging_ || history_.isEmpty())return;
        const auto edit=history_.takeLast();typingText_=nullptr;
        if(edit.text){
            auto *box=edit.text.data();restoringText_=true;
            if(edit.created){texts_.removeOne(box);textStates_.remove(box);if(activeText_==box)activeText_=nullptr;box->hide();box->deleteLater();setFocus();}
            else{box->editor->setPlainText(edit.before.text);box->editor->setFont(edit.before.font);box->setInk(edit.before.ink);box->fit();box->moveWithin(edit.before.position);textStates_[box]=textState(box);selectText(box);}
            restoringText_=false;
        }else{QPainter painter(&canvas_);painter.setCompositionMode(QPainter::CompositionMode_Source);painter.drawImage(edit.area.topLeft(),edit.pixels);displayDirty_=true;}
        undoButton_->setEnabled(!history_.isEmpty());update();
    }
    QRect shapeRect() const {
        QPoint to=last_;
        if(constrainShape_ && (tool_==Rect || tool_==Ellipse)){
            const auto delta=to-origin_;const int size=qMin(qAbs(delta.x()),qAbs(delta.y()));
            to=origin_+QPoint(delta.x()<0?-size:size,delta.y()<0?-size:size);
        }
        return QRect(origin_,to).normalized();
    }
    void drawLine(QPainter &p,const QPoint &from,const QPoint &to){
        p.drawLine(from,to);if(lineMode_!=1 || from==to)return;
        const QPointF direction=QPointF(to-from);const double length=std::hypot(direction.x(),direction.y());
        const QPointF unit=direction/length,normal(-unit.y(),unit.x());const double size=qMax(12,penWidth_*4);
        p.drawLine(QPointF(to),QPointF(to)-unit*size+normal*size*.5);p.drawLine(QPointF(to),QPointF(to)-unit*size-normal*size*.5);
    }
    void positionBar() {
        bar_->adjustSize();if(positionExternalBar_){positionExternalBar_();return;}
        const int x = qBound(0, selection_.right() - bar_->width(), qMax(0,width() - bar_->width()));
        const int y = qBound(0, selection_.bottom() + 8, height() - bar_->height());
        bar_->move(x,y);
    }
    void deliver(bool pin, const QString &format, bool copy = false) {
        if(selection_.isEmpty()) return;
        QImage composite=canvas_;
        if(!texts_.isEmpty()){
            QPainter painter(&composite);painter.scale(double(canvas_.width())/width(),double(canvas_.height())/height());
            for(auto *box:texts_){
                painter.save();painter.translate(box->pos()+QPoint(6,6));painter.setClipRect(box->editor->viewport()->rect(),Qt::IntersectClip);
                QAbstractTextDocumentLayout::PaintContext context;context.palette.setColor(QPalette::Text,annotationInk(box->ink));
                box->editor->document()->documentLayout()->draw(&painter,context);painter.restore();
            }
        }
        const QImage crop = composite.copy(selectionPixels_);
        if(copy) copyImage(crop);
        const bool accepted=embedded_ && copy?true:output_(crop,pin,format,copy);
        if(!embedded_ && accepted)close();
    }
protected:
    bool eventFilter(QObject *object,QEvent *event) override {
        auto *widget=qobject_cast<QWidget*>(object);
        if(hdrSurface_ && hdrSurface_->hdrActive() && !renderingChrome_ && widget && widget!=this && widget!=hdrSurface_ && isAncestorOf(widget) &&
           (event->type()==QEvent::Paint || event->type()==QEvent::UpdateRequest || event->type()==QEvent::Show || event->type()==QEvent::Hide) && !chromeUpdatePending_){
            chromeUpdatePending_=true;QTimer::singleShot(0,this,[this]{chromeUpdatePending_=false;update();});
        }
        if(object==strokeButton_ && event->type()==QEvent::Wheel){
            const auto steps=static_cast<QWheelEvent*>(event)->angleDelta().y()/120;
            penWidth_=qBound(1,penWidth_+steps,512);penWidthInput_->setValue(penWidth_);updateOptions();event->accept();return true;
        }
        if(event->type()==QEvent::MouseButtonPress && widget && (widget==this || isAncestorOf(widget) || widget==bar_ || bar_->isAncestorOf(widget))){
            const auto boxes=texts_;
            for(auto *box:boxes)if(box->editor->toPlainText().isEmpty() && widget!=box && !box->isAncestorOf(widget)){
                history_.removeIf([box](const Edit &edit){return edit.text==box;});texts_.removeOne(box);textStates_.remove(box);
                if(activeText_==box)activeText_=nullptr;if(typingText_==box)typingText_=nullptr;
                update(box->geometry());box->hide();box->deleteLater();undoButton_->setEnabled(!history_.isEmpty());
            }
        }
        return QWidget::eventFilter(object,event);
    }
    QRect pixelRect(const QRect &area) const {
        const double sx=double(canvas_.width())/width(),sy=double(canvas_.height())/height();
        return QRect(qRound(area.x()*sx),qRound(area.y()*sy),qRound(area.width()*sx),qRound(area.height()*sy));
    }
    QPoint pixelPoint(const QPoint &point) const {
        return {qRound(double(point.x())*canvas_.width()/width()),qRound(double(point.y())*canvas_.height()/height())};
    }
    void setSelectionPixels(QRect pixels) {
        pixels=pixels.intersected(canvas_.rect());
        pixels.setSize(QSize(pixels.width()&~1,pixels.height()&~1));
        selectionPixels_=pixels;
        selection_=QRect(QPoint(qRound(double(pixels.x())*width()/canvas_.width()),qRound(double(pixels.y())*height()/canvas_.height())),
                         QSize(qRound(double(pixels.width())*width()/canvas_.width()),qRound(double(pixels.height())*height()/canvas_.height())));
    }
    QColor annotationInk(QColor ink) const {
        if(canvas_.text("capHdr")=="scRGB-FP16") {
            const auto linear=[](float c){return c<=.04045f?c/12.92f:std::pow((c+.055f)/1.055f,2.4f);};
            const float white=float(cap::sdrWhiteNits(canvas_)/80.0);
            ink=QColor::fromRgbF(linear(ink.redF())*white,linear(ink.greenF())*white,linear(ink.blueF())*white);
        }
        return ink;
    }
    void annotationPainter(QPainter &p) {
        p.scale(double(canvas_.width())/width(),double(canvas_.height())/height());
        p.setPen(QPen(annotationInk(color_),penWidth_,tool_==Line && lineMode_==2?Qt::DashLine:Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
        p.setBrush(filled_ && (tool_==Rect || tool_==Ellipse)?QBrush(annotationInk(color_)):Qt::NoBrush);
    }
    int selectionEdges(const QPoint &point) const {
        if(embedded_ || selecting_ || selection_.isEmpty() || !selection_.adjusted(-6,-6,6,6).contains(point))return 0;
        int edges=0;
        if(qAbs(point.x()-selection_.left())<=6)edges|=1;
        else if(qAbs(point.x()-selection_.right())<=6)edges|=2;
        if(qAbs(point.y()-selection_.top())<=6)edges|=4;
        else if(qAbs(point.y()-selection_.bottom())<=6)edges|=8;
        return edges;
    }
    void adjustSelection(const QPoint &point) {
        const auto delta=pixelPoint(point)-pixelPoint(origin_);
        const auto step=[](int value,int minimum,int maximum){return qBound((minimum/2)*2,(value/2)*2,(maximum/2)*2);};
        auto pixels=startSelection_;
        if(movingSelection_){
            pixels.translate(step(delta.x(),-pixels.left(),canvas_.width()-1-pixels.right()),step(delta.y(),-pixels.top(),canvas_.height()-1-pixels.bottom()));
        }else{
            if(resizeEdges_&1)pixels.setLeft(pixels.left()+step(delta.x(),-pixels.left(),pixels.width()-4));
            if(resizeEdges_&2)pixels.setRight(pixels.right()+step(delta.x(),4-pixels.width(),canvas_.width()-1-pixels.right()));
            if(resizeEdges_&4)pixels.setTop(pixels.top()+step(delta.y(),-pixels.top(),pixels.height()-4));
            if(resizeEdges_&8)pixels.setBottom(pixels.bottom()+step(delta.y(),4-pixels.height(),canvas_.height()-1-pixels.bottom()));
        }
        setSelectionPixels(pixels);
        positionBar();update();
    }
    void paintChrome(QPainter &p,bool native) {
        if(!embedded_){
            if(native){
                QRegion mask(rect());
                if(!selection_.isEmpty())mask-=QRegion(selection_);
                else if(selecting_ && !dragging_ && !hoveredWindow_.isEmpty())mask-=QRegion(hoveredWindow_);
                p.save();p.setClipRegion(mask);p.fillRect(rect(),QColor(0,0,0,105));p.restore();
            }else p.fillRect(rect(), QColor(0,0,0,105));
        }
        if(!embedded_ && selecting_ && !dragging_ && !hoveredWindow_.isEmpty()){
            if(!native)p.drawImage(hoveredWindow_,display_,pixelRect(hoveredWindow_));
            p.setPen(QPen(QColor(110,190,255),2));p.setBrush(Qt::NoBrush);p.drawRect(hoveredWindow_.adjusted(1,1,-1,-1));
        }
        if (!embedded_ && !selection_.isEmpty()) {
            if(!native)p.drawImage(selection_, display_, selectionPixels_);
            p.setPen(QPen(Qt::white,1,Qt::DashLine));
            p.drawRect(selection_);
            const auto finalSize=selectionPixels_.size();
            p.fillRect(QRect(selection_.left(),qMax(0,selection_.top()-24),300,22),QColor(20,22,25,220));p.drawText(QPoint(selection_.left()+5,qMax(17,selection_.top()-7)),QString("输出 %1 × %2").arg(finalSize.width()).arg(finalSize.height()));
            p.setPen(QColor(70,135,200));p.setBrush(Qt::white);
            for(const auto point:{selection_.topLeft(),QPoint(selection_.center().x(),selection_.top()),selection_.topRight(),QPoint(selection_.right(),selection_.center().y()),selection_.bottomRight(),QPoint(selection_.center().x(),selection_.bottom()),selection_.bottomLeft(),QPoint(selection_.left(),selection_.center().y())})p.drawRect(QRect(point-QPoint(3,3),QSize(7,7)));
            p.setBrush(Qt::NoBrush);
        }
        p.setPen(QPen(Qt::white,2,Qt::DashLine));
        for(auto *box:texts_)p.drawRect(box->geometry().adjusted(2,2,-3,-3));
        if (dragging_ && !selecting_ && !resizeEdges_ && !movingSelection_ && (tool_==Rect || tool_==Ellipse || tool_==Line)) {
            p.setPen(QPen(color_,penWidth_,tool_==Line && lineMode_==2?Qt::DashLine:Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
            p.setBrush(filled_ && (tool_==Rect || tool_==Ellipse)?QBrush(color_):Qt::NoBrush);
            const QRect drawRect=shapeRect();
            if(tool_==Rect)p.drawRect(drawRect);else if(tool_==Ellipse)p.drawEllipse(drawRect);else drawLine(p,origin_,last_);
        }
    }
    void paintEvent(QPaintEvent *) override {
        if(hdrSurface_ && hdrSurface_->hdrActive()){
            hdrSurface_->setGeometry(rect());
            RECT client{};GetClientRect(reinterpret_cast<HWND>(winId()),&client);
            cap::placeCaptureWindow(hdrSurface_,QRect(0,0,client.right,client.bottom));
            const auto pixels=hdrSurface_->presentationPixelSize();QImage chrome(pixels,QImage::Format_RGBA8888);chrome.fill(Qt::transparent);
            renderingChrome_=true;
            {QPainter painter(&chrome);painter.scale(double(pixels.width())/width(),double(pixels.height())/height());paintChrome(painter,true);
                for(auto *box:texts_)if(box->isVisible())box->render(&painter,box->pos(),QRegion(),QWidget::DrawChildren);
                if(bar_->isVisible())bar_->render(&painter,bar_->pos());}
            renderingChrome_=false;
            hdrSurface_->present(canvas_,rect(),chrome,0,cap::sdrWhiteNits(canvas_),true);
            if(hdrSurface_->hdrActive()){hdrSurface_->raise();return;}
            previewStatus_=hdrSurface_->status();updatePreviewStatus();
        }
        QPainter p(this);
        if(displayDirty_){display_=cap::preview(canvas_);displayDirty_=false;}
        p.drawImage(rect(),display_);paintChrome(p,false);
    }
    void mousePressEvent(QMouseEvent *e) override {
        if(e->button()==Qt::RightButton){if(!embedded_)close();return;}
        if(e->button()!=Qt::LeftButton) return;
        origin_=last_=e->pos();pressedWindow_=hoveredWindow_;constrainShape_=e->modifiers().testFlag(Qt::ControlModifier);
        resizeEdges_=selectionEdges(e->pos());movingSelection_=!selecting_ && tool_==Selection && selection_.contains(e->pos()) && !resizeEdges_;
        if(resizeEdges_ || movingSelection_){startSelection_=selectionPixels_;dragging_=true;return;}
        if(!selecting_ && tool_==Selection)return;
        dragging_=true;
        if(selecting_) {setSelectionPixels(QRect(pixelPoint(origin_),QSize(1,1)));bar_->hide();}
        else if(tool_==Text) {
            dragging_=false;
            addText(e->pos());
        }else if(!selecting_ && tool_==Pen){
            remember(rect());
        }
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if(!dragging_){
            if(selecting_ && !embedded_){hoveredWindow_={};for(const auto &window:windows_)if(window.contains(e->pos())){hoveredWindow_=window;break;}update();}
            const int edges=selectionEdges(e->pos());
            setCursor((edges==5 || edges==10)?Qt::SizeFDiagCursor:(edges==6 || edges==9)?Qt::SizeBDiagCursor:(edges&3)?Qt::SizeHorCursor:(edges&12)?Qt::SizeVerCursor:(!selecting_ && tool_==Selection && selection_.contains(e->pos()))?Qt::SizeAllCursor:Qt::CrossCursor);
            return;
        }
        last_=e->pos();constrainShape_=e->modifiers().testFlag(Qt::ControlModifier);
        if(resizeEdges_ || movingSelection_){adjustSelection(last_);return;}
        if(selecting_) setSelectionPixels(QRect(pixelPoint(origin_),pixelPoint(last_)).normalized());
        else if(tool_==Pen){
            QPainter p(&canvas_);annotationPainter(p);
            p.drawLine(origin_,last_);origin_=last_;displayDirty_=true;
        }
        update();
    }
    void mouseReleaseEvent(QMouseEvent *e) override {
        if(e->button()!=Qt::LeftButton || !dragging_)return;
        dragging_=false;last_=e->pos();constrainShape_=e->modifiers().testFlag(Qt::ControlModifier);
        if(resizeEdges_ || movingSelection_){adjustSelection(last_);resizeEdges_=0;movingSelection_=false;return;}
        if(selecting_){
            setSelectionPixels(QRect(pixelPoint(origin_),pixelPoint(last_)).normalized());
            if(selectionPixels_.width()<4 || selectionPixels_.height()<4){
                setSelectionPixels(pixelRect(pressedWindow_));if(selectionPixels_.isEmpty()){update();return;}
            }
            selecting_=false; positionBar();bar_->show();bar_->raise();
        }else if(tool_==Rect || tool_==Ellipse || tool_==Line){
            const int margin=qMax(40,penWidth_*5+2);remember(shapeRect().adjusted(-margin,-margin,margin,margin).intersected(rect()));
            QPainter p(&canvas_);annotationPainter(p);
            const QRect r=shapeRect();
            if(tool_==Rect)p.drawRect(r);else if(tool_==Ellipse)p.drawEllipse(r);else drawLine(p,origin_,last_);displayDirty_=true;
        }
        update();
    }
    void keyPressEvent(QKeyEvent *e) override {
        if(e->key()==Qt::Key_Escape){if(embedded_ && bar_)bar_->hide();else close();}
        else if(e->key()==Qt::Key_Control){constrainShape_=true;update();}
        else QWidget::keyPressEvent(e);
    }
    void keyReleaseEvent(QKeyEvent *e) override {
        if(e->key()==Qt::Key_Control){constrainShape_=false;update();}
        else QWidget::keyReleaseEvent(e);
    }
};

class PinView final : public QGraphicsView {
    QPoint drag_;
public:
    std::function<bool()> editing;
    std::function<void(int)> zoom;
    std::function<void(const QPoint&)> menu;
    explicit PinView(QWidget *parent):QGraphicsView(parent){
        setFrameShape(QFrame::NoFrame);setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setRenderHint(QPainter::SmoothPixmapTransform,false);setViewportUpdateMode(QGraphicsView::FullViewportUpdate);
        setAlignment(Qt::AlignLeft | Qt::AlignTop);setTransformationAnchor(QGraphicsView::NoAnchor);setResizeAnchor(QGraphicsView::NoAnchor);
    }
protected:
    void mousePressEvent(QMouseEvent *event) override {
        if(event->button()==Qt::LeftButton && !editing()){drag_=event->globalPosition().toPoint()-parentWidget()->pos();event->accept();}
        else QGraphicsView::mousePressEvent(event);
    }
    void mouseMoveEvent(QMouseEvent *event) override {
        if(event->buttons().testFlag(Qt::LeftButton) && !editing()){parentWidget()->move(event->globalPosition().toPoint()-drag_);event->accept();}
        else QGraphicsView::mouseMoveEvent(event);
    }
    void mouseReleaseEvent(QMouseEvent *event) override {if(!editing())event->accept();else QGraphicsView::mouseReleaseEvent(event);}
    void wheelEvent(QWheelEvent *event) override {zoom(event->angleDelta().y());event->accept();}
    void contextMenuEvent(QContextMenuEvent *event) override {menu(event->globalPos());event->accept();}
};

class PinWindow final : public QWidget {
    static constexpr int borderWidth_ = 2;
    CaptureOverlay *canvas_;
    PinView *view_;
    QWidget *bar_ = nullptr;
    QMenu *menu_ = nullptr;
    double zoom_ = 1;
public:
    explicit PinWindow(QImage image,std::function<bool(QImage,bool,QString,bool)> output) {
        setWindowFlags(Qt::Tool | Qt::WindowStaysOnTopHint | Qt::FramelessWindowHint);setAttribute(Qt::WA_DeleteOnClose);
        setWindowTitle(QStringLiteral("VS Cap 贴图"));
        canvas_=new CaptureOverlay(qApp->primaryScreen(),std::move(image),std::move(output),true);
        canvas_->setObjectName("capPinCanvas");
        auto *undoShortcut=new QShortcut(QKeySequence::Undo,this);connect(undoShortcut,&QShortcut::activated,this,[this]{canvas_->undoEdit();});
        view_=new PinView(this);view_->setObjectName("capPinView");auto *scene=new QGraphicsScene(view_);view_->setScene(scene);
        scene->addWidget(canvas_);scene->setSceneRect(canvas_->rect());
        bar_=canvas_->takeToolBar(this,[this]{positionBar();});
        view_->editing=[this]{return bar_->isVisible() && !canvas_->isPanTool();};view_->zoom=[this](int delta){if(delta)setZoom(zoom_*std::pow(1.2,delta/120.0));};
        view_->menu=[this](const QPoint &point){menu_->exec(point);};
        menu_=new QMenu(this);menu_->setObjectName("capPinMenu");
        menu_->addAction(QStringLiteral("显示工具栏"),this,[this]{if(bar_->isVisible())bar_->hide();else showToolBar();});
        connect(menu_,&QMenu::aboutToShow,this,[this]{menu_->actions().first()->setText(bar_->isVisible()?QStringLiteral("隐藏工具栏"):QStringLiteral("显示工具栏"));});
        menu_->addAction(QStringLiteral("复制"),this,[this]{canvas_->exportImage(false,"jxl",true);});
        menu_->addAction(QStringLiteral("保存为JXL"),this,[this]{canvas_->exportImage(false,"jxl");});
        menu_->addAction(QStringLiteral("保存为AVIF"),this,[this]{canvas_->exportImage(false,"avif");});
        menu_->addAction(QStringLiteral("保存为PNG"),this,[this]{canvas_->exportImage(false,"png");});
        menu_->addAction(QStringLiteral("销毁"),this,&QWidget::close);
        auto *targetScreen=QGuiApplication::screenAt(QCursor::pos());if(!targetScreen)targetScreen=qApp->primaryScreen();
        const auto available=targetScreen->availableGeometry();
        // Match image pixels to physical screen pixels even with desktop DPI scaling.
        setZoom(qMin(1.0/targetScreen->devicePixelRatio(),qMin(double(available.width()-2*borderWidth_)/canvas_->width(),double(available.height()-2*borderWidth_)/canvas_->height())));
        const auto position=QCursor::pos()-QPoint(width()/2,height()/2);
        move(qBound(available.left(),position.x(),available.right()-width()+1),qBound(available.top(),position.y(),available.bottom()-height()+1));show();
    }
    void showToolBar(){positionBar();bar_->show();bar_->raise();}
private:
    void positionBar(){
        if(!bar_)return;bar_->adjustSize();const auto screen=screenGeometry();
        const int x=qBound(screen.left(),geometry().right()-bar_->width()+1,qMax(screen.left(),screen.right()-bar_->width()+1));
        const int below=geometry().bottom()+6;const int y=below+bar_->height()<=screen.bottom()?below:qMax(screen.top(),geometry().top()-bar_->height()-6);
        bar_->move(x,y);
    }
    QRect screenGeometry() const {return screen()?screen()->availableGeometry():qApp->primaryScreen()->availableGeometry();}
    void setZoom(double value){
        const auto center=geometry().center();zoom_=qBound(.01,value,8.0);
        view_->setTransform(QTransform::fromScale(zoom_,zoom_));
        resize(qMax(1,qRound(canvas_->width()*zoom_))+2*borderWidth_,qMax(1,qRound(canvas_->height()*zoom_))+2*borderWidth_);
        view_->setGeometry(rect().adjusted(borderWidth_,borderWidth_,-borderWidth_,-borderWidth_));move(center-QPoint(width()/2,height()/2));positionBar();
    }
protected:
    void paintEvent(QPaintEvent *) override {QPainter painter(this);painter.fillRect(rect(),QColor(70,135,200));}
    void moveEvent(QMoveEvent *event) override {positionBar();QWidget::moveEvent(event);}
    void contextMenuEvent(QContextMenuEvent *event) override {menu_->exec(event->globalPos());}
};


class CapApp final : public QObject, public QAbstractNativeEventFilter {
    friend class TestCapWorkflow;
    struct SaveJob {QImage image;QString path,format,encoder;cap::AvifOptions avif;};
    QList<SaveJob> saveQueue_, failedSaves_;bool saveBusy_=false;
    QSettings settings_;
    QSystemTrayIcon tray_;
    QList<QPointer<PinWindow>> pins_;
    int hotA_ = 0, hotT_ = 0;
public:
    CapApp() : settings_(vsr::configFile("cap.ini"), QSettings::IniFormat) {
        auto icon=QApplication::style()->standardIcon(QStyle::SP_ComputerIcon);
        tray_.setIcon(icon);tray_.setToolTip("VS Cap");
        auto *menu=new QMenu;
        menu->addAction(QStringLiteral("截图"),this,[this]{capture();});
        menu->addAction(QStringLiteral("贴图（剪贴板）"),this,[this]{pastePin();});
        menu->addAction(QStringLiteral("设置"),this,[this]{configure();});
        menu->addSeparator();
        menu->addAction(QStringLiteral("重试失败的保存"),this,[this]{while(!failedSaves_.isEmpty()&&saveQueue_.size()<8)saveQueue_.append(failedSaves_.takeFirst());pumpSaves();});
        menu->addAction(QStringLiteral("退出"),this,[this]{if(saveBusy_||!saveQueue_.isEmpty()){tray_.showMessage("VS Cap",QStringLiteral("后台仍在保存，请等待完成后退出；不会丢弃已排队截图。"));return;}if(!failedSaves_.isEmpty()&&QMessageBox::warning(nullptr,"VS Cap",QStringLiteral("仍有保存失败的截图，可在托盘重试。确认放弃并退出？"),QMessageBox::Yes|QMessageBox::No)!=QMessageBox::Yes)return;QApplication::quit();});
        tray_.setContextMenu(menu);
        connect(&tray_,&QSystemTrayIcon::activated,this,[this](QSystemTrayIcon::ActivationReason why) {
            if(why==QSystemTrayIcon::Trigger)capture();
        });
        tray_.show();
        QApplication::instance()->installNativeEventFilter(this);
        bindHotkeys(settings_.value("hotkeys/capture","Alt+A").toString(),
                    settings_.value("hotkeys/pin","Alt+T").toString());
        if(!settings_.value("general/minimizeToTray",true).toBool())QTimer::singleShot(0,this,[this]{configure();});
    }
    ~CapApp() override {
        UnregisterHotKey(nullptr,1001);
        UnregisterHotKey(nullptr,1002);
    }
    bool nativeEventFilter(const QByteArray &, void *message, qintptr *) override {
        auto *m=static_cast<MSG*>(message);
        if(m->message != WM_HOTKEY)return false;
        if(m->wParam==1001){capture();return true;}
        if(m->wParam==1002){pastePin();return true;}
        return false;
    }
private:
    void applyTopPriority(QWidget *widget) {
        if(!settings_.value("general/uiAccess",false).toBool())return;
        if(!cap::hasUiAccess()){
            tray_.showMessage("VS Cap",QStringLiteral("UIAccess 未启用：重启截图工具并确认 Windows 管理员授权后生效。"),QSystemTrayIcon::Information);
            return;
        }
        SetWindowPos(reinterpret_cast<HWND>(widget->winId()),HWND_TOPMOST,0,0,0,0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
    static bool sequence(const QString &value, UINT &mod, UINT &key) {
        QKeySequence seq=QKeySequence::fromString(value,QKeySequence::PortableText);
        if(seq.isEmpty() || !cap::allowedHotkey(seq))return false;
        const auto comb=seq[0];const auto k=comb.key();
        const auto m=comb.keyboardModifiers();
        mod=MOD_NOREPEAT;
        if(m&Qt::AltModifier)mod|=MOD_ALT;
        if(m&Qt::ControlModifier)mod|=MOD_CONTROL;
        if(m&Qt::ShiftModifier)mod|=MOD_SHIFT;
        if(m&Qt::MetaModifier)mod|=MOD_WIN;
        if(mod==MOD_NOREPEAT)return false;
        if(k>=Qt::Key_A && k<=Qt::Key_Z)key=UINT('A'+k-Qt::Key_A);
        else if(k>=Qt::Key_0 && k<=Qt::Key_9)key=UINT('0'+k-Qt::Key_0);
        else if(k>=Qt::Key_F1 && k<=Qt::Key_F12)key=UINT(VK_F1+k-Qt::Key_F1);
        else return false;
        return true;
    }
    bool bindHotkeys(const QString &capture, const QString &pin) {
        UINT m1=0,k1=0,m2=0,k2=0;
        if((!capture.isEmpty() && !sequence(capture,m1,k1)) || (!pin.isEmpty() && !sequence(pin,m2,k2)) || (!capture.isEmpty() && !pin.isEmpty() && m1==m2 && k1==k2))return false;
        UnregisterHotKey(nullptr,1001);UnregisterHotKey(nullptr,1002);
        const bool a=capture.isEmpty() || RegisterHotKey(nullptr,1001,m1,k1);
        const bool b=pin.isEmpty() || RegisterHotKey(nullptr,1002,m2,k2);
        if(!a || !b){
            UnregisterHotKey(nullptr,1001);UnregisterHotKey(nullptr,1002);
            tray_.showMessage("VS Cap",QStringLiteral("快捷键冲突或已被占用，请打开设置更换"),QSystemTrayIcon::Warning);
            return false;
        }
        hotA_=1001;hotT_=1002;return true;
    }
    void addPin(QImage image) {
        pins_.removeIf([](const QPointer<PinWindow> &pin){return pin.isNull();});
        auto *pin=new PinWindow(std::move(image),[this](QImage shot,bool paste,QString format,bool copy){return output(std::move(shot),paste,format,copy);});
        const int index=pins_.size();
        if(index) {
            const auto area=pin->screen()->availableGeometry();
            const int shift=index%8*26;
            pin->move(qBound(area.left(),pin->x()+shift,qMax(area.left(),area.right()-pin->width()+1)),
                      qBound(area.top(),pin->y()+shift,qMax(area.top(),area.bottom()-pin->height()+1)));
        }
        pins_.append(pin);
        applyTopPriority(pin);
    }
    QString makePath(const QString &ext,bool automatic=false) {
        const auto dir=settings_.value(automatic?"save/defaultDirectory":"save/lastDirectory",defaultDirectory()).toString();
        return QDir(dir).filePath(QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss-zzz")+"."+ext);
    }
    static bool saveCapture(const QImage &image,const QString &path,const QString &format) {
        const auto write=[&](const QImage &pixels,const QString &destination){return format=="jxl"?vsr::writeJxl(destination,cap::pngPixels(pixels)).isEmpty():savePng(pixels,destination);};
        if(!write(image,path))return false;
        if(image.text("capHdr")!="scRGB-FP16")return true;
        const auto info=QFileInfo(path);
        const auto sdrPath=QDir(info.absolutePath()).filePath(info.completeBaseName()+"_SDR."+format);
        return write(cap::preview(image),sdrPath);
    }
    void saveHdrCaptureAsync(const QImage &image) {
        if(image.text("capHdr")!="scRGB-FP16")return;
        const auto format=settings_.value("save/format","jxl").toString();enqueueSave(image,makePath(format,true),format);
    }
    void storeDir(const QString &path){settings_.setValue("save/lastDirectory",QFileInfo(path).absolutePath());settings_.sync();}
    static QString encodeAvif(const SaveJob &job){
        auto image=cap::evenImage(job.image);if(image.isNull())return QStringLiteral("无法分配偶数尺寸图像。");
        if(job.avif.color=="srgb"&&image.text("capHdr")=="scRGB-FP16"){image=cap::preview(image);image.setText("capHdr",{});}
        else if(job.avif.color=="pq2020"&&image.text("capHdr")!="scRGB-FP16"){
            if(!image.colorSpace().isValid())image.setColorSpace(QColorSpace::SRgb);
            image=image.convertedToColorSpace(QColorSpace::SRgbLinear,QImage::Format_RGBA32FPx4);image.setText("capHdr","scRGB-FP16");image.setText("capSdrWhiteNits","80");
        }
        if(job.avif.color=="pq2020"){
            auto facts=vsr::screenshot::evidence(image);facts.advancedSdr=false;facts.units=vsr::screenshot::Units::ScRgb80Nits;vsr::screenshot::attach(image,facts);
        }
        auto plan=vsr::screenshot::exportPlan(image);
        QTemporaryDir work(QDir::tempPath()+"/vscap-XXXXXX");if(!work.isValid())return QStringLiteral("无法创建编码暂存目录。");
        const auto input=work.filePath("input.png"),encoded=work.filePath("result.avif");
        auto pixels=vsr::screenshot::exportPixels(image,plan);
        if(!plan.cicpPrimaries || !plan.cicpTransfer){
            if(!pixels.colorSpace().isValid())pixels.setColorSpace(QColorSpace::SRgb);
            pixels=pixels.convertedToColorSpace(QColorSpace::SRgb,QImage::Format_RGBA64);plan=vsr::screenshot::exportPlan(pixels);
        }
        const auto stagedError=vsr::screenshot::writePng(input,pixels,plan,true);if(!stagedError.isEmpty())return stagedError;
        QStringList args{"-o",work.path(),"--format","avif","--template","result","--quality",QString::number(job.avif.quality),"--avif-encoder","aom","--avif-color-representation","yuv","--speed",QString::number(job.avif.speed),"--alpha","auto","--image-size-limit","none","--keep-metadata","--no-summary","--no-log"};
        args+=job.avif.pixelArguments();
        args<<"--color-primaries"<<QString::number(plan.cicpPrimaries)<<"--transfer-characteristics"<<QString::number(plan.cicpTransfer)<<"--matrix-coefficients"<<QString::number(plan.yuvMatrix)<<"--color-range"<<"1";
        args<<"-i"<<input;
        QProcess process;process.setProcessChannelMode(QProcess::MergedChannels);process.start(job.encoder,args);if(!process.waitForStarted(10000))return process.errorString();
#ifdef Q_OS_WIN
        HANDLE child=OpenProcess(PROCESS_SET_INFORMATION,FALSE,DWORD(process.processId()));if(child){SetPriorityClass(child,BELOW_NORMAL_PRIORITY_CLASS);CloseHandle(child);}
#endif
        QByteArray log;QElapsedTimer timer;timer.start();
        process.closeWriteChannel();while(!process.waitForFinished(100)){log=(log+process.readAll()).right(65536);if(timer.elapsed()>300000){process.kill();process.waitForFinished();return QStringLiteral("AVIF编码超时。");}}
        log=(log+process.readAll()).right(65536);if(process.exitCode()!=0||process.exitStatus()!=QProcess::NormalExit||!QFileInfo::exists(encoded))return QStringLiteral("AVIF编码失败：")+QString::fromUtf8(log.right(1200));
        QFile source(encoded);QSaveFile dest(job.path);if(!source.open(QIODevice::ReadOnly)||!dest.open(QIODevice::WriteOnly))return QStringLiteral("AVIF输出不可写。");while(!source.atEnd()){const auto data=source.read(4*1024*1024);if(data.isEmpty()||dest.write(data)!=data.size())return QStringLiteral("AVIF输出写入失败。");}return dest.commit()?QString():dest.errorString();
    }
    bool enqueueSave(QImage image,const QString &path,const QString &format){
        if(saveQueue_.size()+failedSaves_.size()>=8){tray_.showMessage("VS Cap",QStringLiteral("保存队列已满，请等待或重试失败任务。截图窗口保留，可稍后保存。"),QSystemTrayIcon::Warning);return false;}
        SaveJob job{vsr::screenshot::FrozenFrame(image).pixels(),path,format,{},cap::AvifOptions::load(settings_)};
        if(format=="avif"){QString error;job.encoder=vsr::optionalRuntimeExecutable("awj","AWJ.com",true,&error);if(job.encoder.isEmpty()){tray_.showMessage("VS Cap",error,QSystemTrayIcon::Warning);return false;}}
        saveQueue_.append(std::move(job));pumpSaves();return true;
    }
    void pumpSaves(){
        if(saveBusy_||saveQueue_.isEmpty())return;saveBusy_=true;const auto job=saveQueue_.takeFirst();auto *watcher=new QFutureWatcher<QString>(this);
        tray_.setToolTip(QString("VS Cap · 保存中 · 等待 %1").arg(saveQueue_.size()));
        connect(watcher,&QFutureWatcher<QString>::finished,this,[this,watcher,job]{const auto error=watcher->result();watcher->deleteLater();saveBusy_=false;if(!error.isEmpty()){failedSaves_.append(job);tray_.showMessage("VS Cap",error+QStringLiteral("；可在托盘重试。"),QSystemTrayIcon::Warning);}else tray_.showMessage("VS Cap",QStringLiteral("已保存：")+job.path,QSystemTrayIcon::Information);tray_.setToolTip("VS Cap");pumpSaves();});
        watcher->setFuture(QtConcurrent::run([job]{if(!QDir().mkpath(QFileInfo(job.path).absolutePath()))return QStringLiteral("无法创建保存目录。");return job.format=="avif"?encodeAvif(job):saveCapture(job.image,job.path,job.format)?QString():QStringLiteral("截图或SDR副本写入失败，请检查目录与磁盘空间。");}));
    }
    bool startAvif(const QImage &image,const QString &path){return enqueueSave(image,path,"avif");}
    bool output(QImage image, bool pin, const QString &format, bool copy) {
        if(image.isNull())return false;
        if(pin) {addPin(std::move(image));return true;}
        if(copy)return true;
        const auto ext=format;
        const auto path=QFileDialog::getSaveFileName(QApplication::activeModalWidget(),QStringLiteral("保存截图"),makePath(ext),
                         QString("%1 (*.%2)").arg(format.toUpper(),format));
        if(path.isEmpty())return false;
        storeDir(path);
        return enqueueSave(image,path,format);
    }
    void capture() {
        QScreen *screen=QGuiApplication::screenAt(QCursor::pos());
        if(!screen)screen=QGuiApplication::primaryScreen();
        if(!screen)return;
        QString error;
        const QImage shot=cap::captureScreen(screen,&error);
        if(shot.isNull()){tray_.showMessage("VS Cap",error,QSystemTrayIcon::Warning);return;}
        auto *overlay=new CaptureOverlay(screen,shot,[this](QImage shot,bool pin,QString format,bool copy){
            return output(std::move(shot),pin,format,copy);
        });
        applyTopPriority(overlay);
        saveHdrCaptureAsync(shot);
    }
    void pastePin() {
        QImage pic=QApplication::clipboard()->image();
        const auto raw=QApplication::clipboard()->mimeData()->data("application/x-vscap-scrgb");
        if(raw.size()>=8) {
            QDataStream stream(raw);qint32 w=0,h=0;stream>>w>>h;
            if(w>0 && h>0 && qint64(w)*h*16==raw.size()-8) {
                pic=QImage(w,h,QImage::Format_RGBA32FPx4);
                for(int y=0;y<h;++y)memcpy(pic.scanLine(y),raw.constData()+8+qint64(y)*w*16,w*16);
                pic.setColorSpace(QColorSpace::SRgbLinear);pic.setText("capHdr","scRGB-FP16");
                pic.setText("capSdrWhiteNits",QString::fromLatin1(QApplication::clipboard()->mimeData()->data("application/x-vscap-sdr-white-nits")));
                pic.setText("vsrColorEvidence",QString::fromUtf8(QApplication::clipboard()->mimeData()->data("application/x-vscap-color-evidence")));
            }
        }
        const bool hadImage=!pic.isNull();
        if(hadImage)addPin(std::move(pic));
        int added=0;
        for(const auto &url:QApplication::clipboard()->mimeData()->urls()){
            if(!url.isLocalFile())continue;
            QImageReader reader(url.toLocalFile());reader.setAutoTransform(true);
            const auto next=QFileInfo(url.toLocalFile()).suffix().compare("jxl",Qt::CaseInsensitive)==0?vsr::readJxl(url.toLocalFile()):reader.read();if(next.isNull())continue;
            addPin(next);++added;
        }
        if(!hadImage && !added)tray_.showMessage("VS Cap",QStringLiteral("剪贴板中没有可读取的图片或图片文件"));
    }
    void configure() {
        QDialog dialog;
        dialog.setWindowTitle(QStringLiteral("VS Cap 设置"));
        QVBoxLayout outer(&dialog);QTabWidget tabs;outer.addWidget(&tabs);
        QWidget general;tabs.addTab(&general,QStringLiteral("基本设置"));
        auto *about = vsr::aboutLabel("VS Cap");
        about->setAlignment(Qt::AlignTop | Qt::AlignLeft);
        about->setMargin(12);
        tabs.addTab(about,QStringLiteral("关于"));
        QFormLayout layout(&general);
        cap::HotkeyEdit screenshot(QKeySequence(settings_.value("hotkeys/capture","Alt+A").toString()));
        cap::HotkeyEdit pin(QKeySequence(settings_.value("hotkeys/pin","Alt+T").toString()));
        QCheckBox autostart(QStringLiteral("开机自启"));
        QCheckBox elevatedStartup(QStringLiteral("以管理员身份开机自启"));elevatedStartup.setObjectName("capElevatedStartup");elevatedStartup.setChecked(settings_.value("general/elevatedStartup",false).toBool());
        connect(&elevatedStartup,&QCheckBox::clicked,&dialog,[&](bool enabled){
            QString error;if(!cap::configureElevatedStartup(enabled,&error)){const QSignalBlocker block(&elevatedStartup);elevatedStartup.setChecked(!enabled);QMessageBox::warning(&dialog,"VS Cap",error);return;}
            settings_.setValue("general/elevatedStartup",enabled);
            if(enabled){autostart.setChecked(true);settings_.setValue("general/autostart",true);QSettings startup("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run",QSettings::NativeFormat);startup.remove("VS Cap");}
            else if(settings_.value("general/autostart",false).toBool()){QSettings startup("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run",QSettings::NativeFormat);startup.setValue("VS Cap",QDir::toNativeSeparators("\""+QCoreApplication::applicationFilePath()+"\""));}
        });
        QCheckBox trayMode(QStringLiteral("启动时最小化到托盘"));
        QCheckBox uiAccess(QStringLiteral("UIAccess 高优先级置顶（重启后生效，需要管理员授权）"));
        uiAccess.setObjectName("capUiAccess");uiAccess.setChecked(settings_.value("general/uiAccess",false).toBool());
        QComboBox format;format.setObjectName("capDefaultFormat");format.addItem("JXL · 16-bit 无损","jxl");format.addItem("AVIF · AWJ","avif");format.addItem("PNG · 16-bit 无损","png");
        format.setCurrentIndex(qMax(0,format.findData(settings_.value("save/format","jxl").toString())));
        QSpinBox quality;quality.setObjectName("capAvifQuality");quality.setRange(1,100);quality.setValue(settings_.value("avif/quality",70).toInt());quality.setSuffix(QStringLiteral("（推荐 70）"));
        QComboBox pixelFormat;pixelFormat.setObjectName("capAvifPixelFormat");
        pixelFormat.addItem(QStringLiteral("yuv444p12le"), QStringLiteral("444p12"));
        pixelFormat.addItem(QStringLiteral("yuv444p10le"), QStringLiteral("444p10"));
        pixelFormat.addItem(QStringLiteral("yuv420p10le"), QStringLiteral("420p10"));
        pixelFormat.setCurrentIndex(pixelFormat.findData(cap::AvifOptions::load(settings_).format));
        QComboBox color; color.setObjectName("capAvifColor");color.addItem(QStringLiteral("自动：SDR sRGB / HDR BT.2020 PQ"),"auto");color.addItem(QStringLiteral("sRGB SDR（HDR生成桌面白位副本）"),"srgb");color.addItem(QStringLiteral("BT.2020 PQ（SDR以80nit白位转换）"),"pq2020");color.setCurrentIndex(qMax(0,color.findData(settings_.value("avif/color","auto"))));
        QSpinBox speed;speed.setObjectName("capAvifSpeed");speed.setRange(0,10);speed.setValue(settings_.value("avif/speed",6).toInt());
        QWidget saveLocation;QHBoxLayout saveLayout(&saveLocation);saveLayout.setContentsMargins(0,0,0,0);
        QLineEdit saveDirectory(settings_.value("save/defaultDirectory",defaultDirectory()).toString());saveDirectory.setObjectName("capDefaultSaveDirectory");
        QPushButton browse(QStringLiteral("浏览…"));saveLayout.addWidget(&saveDirectory);saveLayout.addWidget(&browse);
        connect(&browse,&QPushButton::clicked,&dialog,[&]{const auto path=QFileDialog::getExistingDirectory(&dialog,QStringLiteral("截图默认保存路径"),saveDirectory.text());if(!path.isEmpty())saveDirectory.setText(path);});
        autostart.setChecked(settings_.value("general/autostart",false).toBool());
        trayMode.setChecked(settings_.value("general/minimizeToTray",true).toBool());
        layout.addRow(QStringLiteral("截图快捷键"),&screenshot);
        layout.addRow(QStringLiteral("贴图快捷键"),&pin);
        layout.addRow(QStringLiteral("截图默认保存路径"),&saveLocation);
        layout.addRow(QStringLiteral("默认保存格式"),&format);
        layout.addRow(QStringLiteral("AWJ AVIF 质量"),&quality);layout.addRow(QStringLiteral("AVIF像素格式"),&pixelFormat);layout.addRow(QStringLiteral("AVIF色彩"),&color);layout.addRow(QStringLiteral("AVIF编码速度（低值更慢）"),&speed);
        QLabel dimensions(QStringLiteral("AVIF输出宽高严格为偶数；奇数选区右/下补齐，不重采样。全屏高精度编辑底图与选区外标注保持不变。"));dimensions.setWordWrap(true);layout.addRow(&dimensions);
        layout.addRow(&uiAccess);
        layout.addRow(&autostart);layout.addRow(&elevatedStartup);layout.addRow(&trayMode);
        QLabel note(QStringLiteral("默认 JXL，16bit×4 通道无损，原生携带 HDR 色彩信息；PNG 为兼容候选。HDR 自动按所选格式保存，JXL/PNG 同时提供 SDR 副本，不生成浮点附件。AWJ AVIF 使用 AOM、默认质量 70。UIAccess 默认关闭，启用后下次启动会请求 Windows 管理员授权，无需驱动或安装证书。"));
        note.setWordWrap(true);layout.addRow(&note);
        QDialogButtonBox buttons(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
        layout.addRow(&buttons);
        connect(&buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
        connect(&buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
        if(dialog.exec()!=QDialog::Accepted)return;
        if(!autostart.isChecked() && settings_.value("general/elevatedStartup",false).toBool()){
            QString error;if(!cap::configureElevatedStartup(false,&error)){QMessageBox::warning(nullptr,"VS Cap",error);return;}settings_.setValue("general/elevatedStartup",false);
        }
        const QString a=screenshot.keySequence().toString(QKeySequence::PortableText);
        const QString b=pin.keySequence().toString(QKeySequence::PortableText);
        if(!bindHotkeys(a,b)){
            QMessageBox::warning(nullptr,QStringLiteral("VS Cap"),QStringLiteral("快捷键无效或与其它程序冲突"));
            bindHotkeys(settings_.value("hotkeys/capture","Alt+A").toString(),
                        settings_.value("hotkeys/pin","Alt+T").toString());
            return;
        }
        settings_.setValue("hotkeys/capture",a);
        settings_.setValue("hotkeys/pin",b);
        settings_.setValue("save/defaultDirectory",saveDirectory.text().trimmed().isEmpty()?defaultDirectory():QDir::cleanPath(saveDirectory.text().trimmed()));
        settings_.setValue("general/autostart",autostart.isChecked());
        settings_.setValue("general/minimizeToTray",trayMode.isChecked());
        settings_.setValue("avif/pixelFormat",pixelFormat.currentData());settings_.setValue("avif/color",color.currentData());settings_.setValue("avif/speed",speed.value());
        settings_.setValue("save/format",format.currentData().toString());
        settings_.setValue("avif/quality",quality.value());
        settings_.setValue("general/uiAccess",uiAccess.isChecked());
        settings_.sync();
        QSettings startup("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run",QSettings::NativeFormat);
        if(autostart.isChecked() && !settings_.value("general/elevatedStartup",false).toBool())startup.setValue("VS Cap",QDir::toNativeSeparators("\""+QCoreApplication::applicationFilePath()+"\""));
        else startup.remove("VS Cap");
    }
};
int main(int argc,char **argv) {
    vsr::registerPortableQtPlugins();
    QApplication app(argc,argv);
    vsr::PortableSession session;
    if (!session.start()) {
        QMessageBox::warning(nullptr, "VS", QStringLiteral("请将软件放在可写目录中，无法在 config 下创建临时文件。"));
        return 1;
    }
    vsr::migratePortableLayout();
    if(app.arguments().contains("--capture-test")) {
        QString error;const auto image=cap::captureScreen(app.primaryScreen(),&error);
        qInfo()<<"CAPTURE"<<image.size()<<image.depth()<<image.text("capHdr")<<error;
        return image.isNull()?1:0;
    }
    if (app.arguments().contains("--self-test")) {
        const QString path=QDir(QDir::tempPath()).filePath("vs-cap-test-16bit.png");
        QImage gradient(32,32,QImage::Format_RGBA64);
        for(int y=0;y<32;++y) for(int x=0;x<32;++x)
            gradient.setPixelColor(x,y,QColor::fromRgba64(qRgba64(x*2114,y*2114,32768,65535)));
        const bool saved=savePng(gradient,path);
        const QImage output=QImageReader(path).read();
        QFile::remove(path);
        qInfo().noquote()<<"CAP_TEST_PNG16"<<(saved && output.depth()==64 && output.pixelColor(10,10)==gradient.pixelColor(10,10))
                         <<"DEPTH"<<output.depth();
        return saved && output.depth()==64 && output.pixelColor(10,10)==gradient.pixelColor(10,10) ? 0:1;
    }
    app.setQuitOnLastWindowClosed(false);
    app.setApplicationName("VS Cap");
    app.setApplicationVersion(VSR_VERSION);
    const int startupArgument=app.arguments().indexOf("--startup-task");
    if(startupArgument>=0)return cap::runStartupTaskCommand(app.arguments().value(startupArgument+1)=="enable",app.arguments().value(startupArgument+2));
    const int waitArgument=app.arguments().indexOf("--wait-parent");
    if(waitArgument>=0){const auto parent=OpenProcess(SYNCHRONIZE,FALSE,app.arguments().value(waitArgument+1).toULong());if(parent){WaitForSingleObject(parent,10000);CloseHandle(parent);}}
    QSettings preferences(vsr::configFile("cap.ini"),QSettings::IniFormat);
    if((preferences.value("general/uiAccess",false).toBool() || app.arguments().contains("--uiaccess-launch")) && !cap::hasUiAccess()){
        QString error;if(cap::restartWithUiAccess(&error))return 0;
        QMessageBox::warning(nullptr,"VS Cap",QStringLiteral("UIAccess 启动失败，继续使用普通置顶。\n")+error);
    }
    HANDLE instance=CreateMutexW(nullptr,FALSE,L"Local\\VSRenderer-VSCap");
    if(!instance){QMessageBox::warning(nullptr,"VS Cap",QStringLiteral("无法建立单实例锁。"));return 1;}
    if(GetLastError()==ERROR_ALREADY_EXISTS){CloseHandle(instance);return 0;}
    CapApp controller;
    const int result=app.exec();if(instance)CloseHandle(instance);return result;
}
