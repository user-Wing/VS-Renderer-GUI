#include "render/ShaderPackage.h"
#include "render/CustomShader.h"
#include <QTest>
#include <qfloat16.h>
#include <d3d11shader.h>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QProcess>
#include <QDir>
#include <QCryptographicHash>
#include <QJsonDocument>
#include <QJsonObject>

using namespace vsr;
namespace {
bool writeFile(const QString &path,const QByteArray &data) {
    QFile file(path);return file.open(QIODevice::WriteOnly) && file.write(data)==data.size();
}
QByteArray readFile(const QString &path) {
    QFile file(path);return file.open(QIODevice::ReadOnly)?file.readAll():QByteArray();
}
const QByteArray identity=R"(Texture2D<float4> image:register(t0);SamplerState sampleState:register(s0);
float4 main(float2 uv:TEXCOORD0):SV_Target{return image.Sample(sampleState,uv);})";
}

class TestShaderPackage final : public QObject {
    Q_OBJECT
private slots:
    void openNguLocalPackage(){
        const auto folder=qEnvironmentVariable("VSR_OPENNGU_DIRECTORY");if(folder.isEmpty())QSKIP("Set VSR_OPENNGU_DIRECTORY to the locally supplied private package");
        const auto hlsl=ShaderPackage::prepare(QDir(folder).filePath("OpenNGU-AA-Medium-BestMatch-2x-SDR.hlsl"));
        const auto glsl=ShaderPackage::prepare(QDir(folder).filePath("OpenNGU-AA-Medium-BestMatch-2x-SDR.glsl"));
        QVERIFY2(hlsl.error.isEmpty(),qPrintable(hlsl.error));QVERIFY2(glsl.error.isEmpty(),qPrintable(glsl.error));
        Microsoft::WRL::ComPtr<ID3D11Device> device;Microsoft::WRL::ComPtr<ID3D11DeviceContext> context;
        QVERIFY(SUCCEEDED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&device,nullptr,&context)));
        const QSize inputSize(48,32);QVector<qfloat16> pixels(48*32*4);
        for(int y=0;y<32;++y)for(int x=0;x<48;++x)for(int c=0;c<4;++c)pixels[(y*48+x)*4+c]=qfloat16(c==3?1.f:float((x*13+y*7+c*41)%251)/250.f);
        for(const auto size:{QSize(48,32),QSize(24,16),QSize(72,48),QSize(96,64),QSize(144,96)}){
            QVector<float> values[2];int n=0;
            for(const auto &package:{hlsl.packagePath,glsl.packagePath}){
                shader::Pipeline pipeline;QVERIFY(pipeline.load(package.toUtf8().constData(),0,0,device.Get()));auto *input=pipeline.input(device.Get(),48,32);QVERIFY(input);
                Microsoft::WRL::ComPtr<ID3D11Resource> resource;input->GetResource(&resource);context->UpdateSubresource(resource.Get(),0,nullptr,pixels.constData(),48*8,0);
                QVERIFY2(pipeline.process(context.Get(),size.width(),size.height()),pipeline.error().c_str());
                const auto expected=size.width()>48?size:inputSize;QCOMPARE(pipeline.width(),unsigned(expected.width()));QCOMPARE(pipeline.height(),unsigned(expected.height()));
                pipeline.output()->GetResource(resource.ReleaseAndGetAddressOf());D3D11_TEXTURE2D_DESC desc{};desc.Width=pipeline.width();desc.Height=pipeline.height();desc.MipLevels=desc.ArraySize=1;desc.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;desc.SampleDesc.Count=1;desc.Usage=D3D11_USAGE_STAGING;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
                Microsoft::WRL::ComPtr<ID3D11Texture2D> readback;QVERIFY(SUCCEEDED(device->CreateTexture2D(&desc,nullptr,&readback)));context->CopyResource(readback.Get(),resource.Get());D3D11_MAPPED_SUBRESOURCE mapped{};QVERIFY(SUCCEEDED(context->Map(readback.Get(),0,D3D11_MAP_READ,0,&mapped)));
                for(unsigned y=0;y<desc.Height;++y){const auto *row=reinterpret_cast<const qfloat16*>(static_cast<const char*>(mapped.pData)+y*mapped.RowPitch);for(unsigned x=0;x<desc.Width*4;++x)values[n].append(float(row[x]));}context->Unmap(readback.Get(),0);++n;
            }
            QCOMPARE(values[0].size(),values[1].size());float maximum=0;for(int i=0;i<values[0].size();++i)maximum=std::max(maximum,std::abs(values[0][i]-values[1][i]));qInfo()<<"OpenNGU GPU"<<size<<"HLSL/GLSL max RGBA"<<maximum;QVERIFY(maximum<=1.f/512);
        }
    }
    void moesrIntegerLoadEquivalence(){
        const auto original=qEnvironmentVariable("VSR_MOESR_ORIGINAL"),optimized=qEnvironmentVariable("VSR_MOESR_OPTIMIZED");if(original.isEmpty() || optimized.isEmpty())QSKIP("Set both MoeSR shader paths");
        const auto cache=QDir::current().filePath("moesr-test-cache");const auto a=ShaderPackage::prepare(original,cache),b=ShaderPackage::prepare(optimized,cache);QVERIFY2(a.error.isEmpty(),qPrintable(a.error));QVERIFY2(b.error.isEmpty(),qPrintable(b.error));
        Microsoft::WRL::ComPtr<ID3D11Device> device;Microsoft::WRL::ComPtr<ID3D11DeviceContext> context;QVERIFY(SUCCEEDED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&device,nullptr,&context)));
        for(const auto size:{QSize(32,18),QSize(257,145),QSize(1920,1080)}){
            QVector<qfloat16> pixels(size.width()*size.height()*4);for(int y=0;y<size.height();++y)for(int x=0;x<size.width();++x)for(int c=0;c<4;++c)pixels[(y*size.width()+x)*4+c]=qfloat16(c==3?1.f:float((x*13+y*7+c*41)%251)/250.f);
            QVector<float> outputs[2];int n=0;for(const auto &path:{a.packagePath,b.packagePath}){
                shader::Pipeline pipeline;QVERIFY2(pipeline.load(path.toUtf8().constData(),0,0,device.Get()),pipeline.error().c_str());auto *target=pipeline.input(device.Get(),size.width(),size.height());QVERIFY(target);
                Microsoft::WRL::ComPtr<ID3D11Resource> resource;target->GetResource(&resource);context->UpdateSubresource(resource.Get(),0,nullptr,pixels.constData(),size.width()*8,0);QVERIFY2(pipeline.process(context.Get(),size.width()*2,size.height()*2),pipeline.error().c_str());QCOMPARE(pipeline.width(),unsigned(size.width()*2));
                pipeline.output()->GetResource(resource.ReleaseAndGetAddressOf());D3D11_TEXTURE2D_DESC desc{};desc.Width=pipeline.width();desc.Height=pipeline.height();desc.MipLevels=desc.ArraySize=1;desc.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;desc.SampleDesc.Count=1;desc.Usage=D3D11_USAGE_STAGING;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
                Microsoft::WRL::ComPtr<ID3D11Texture2D> readback;QVERIFY(SUCCEEDED(device->CreateTexture2D(&desc,nullptr,&readback)));context->CopyResource(readback.Get(),resource.Get());D3D11_MAPPED_SUBRESOURCE mapped{};QVERIFY(SUCCEEDED(context->Map(readback.Get(),0,D3D11_MAP_READ,0,&mapped)));
                auto &out=outputs[n++];out.reserve(desc.Width*desc.Height*3);for(unsigned y=0;y<desc.Height;++y){const auto *row=reinterpret_cast<const qfloat16*>(static_cast<const char*>(mapped.pData)+y*mapped.RowPitch);for(unsigned x=0;x<desc.Width;++x)for(int c=0;c<3;++c)out.append(float(row[x*4+c]));}context->Unmap(readback.Get(),0);
            }
            double maximum=0,sum=0;for(int i=0;i<outputs[0].size();++i){const double error=std::abs(outputs[0][i]-outputs[1][i]);maximum=std::max(maximum,error);sum+=error;}const double mean=sum/outputs[0].size();qInfo()<<"MoeSR GPU equivalence"<<size<<"max"<<maximum<<"mean"<<mean;QVERIFY(maximum<0.01);QVERIFY(mean<0.0005);
        }
    }
    void modeAEnhancedSpatialOutput(){
        const auto original=QTest::qFindTestData("../assets/builtin-shaders/anime4k-mode-a.glsl",__FILE__,__LINE__);QVERIFY(!original.isEmpty());
        const auto cache=QDir::current().filePath("moesr-test-cache");const auto a=ShaderPackage::prepare(original,cache),b=ShaderPackage::enhance(a,{{{"mode","sharpen_edges"},{"strength",0.3},{"threshold",2}},{{"mode","enhance_detail"},{"strength",0.3}}},cache);QVERIFY2(a.error.isEmpty(),qPrintable(a.error));QVERIFY2(b.error.isEmpty(),qPrintable(b.error));
        Microsoft::WRL::ComPtr<ID3D11Device> device;Microsoft::WRL::ComPtr<ID3D11DeviceContext> context;QVERIFY(SUCCEEDED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&device,nullptr,&context)));
        for(const auto size:{QSize(257,145)}){
            QVector<qfloat16> pixels(size.width()*size.height()*4);for(int y=0;y<size.height();++y)for(int x=0;x<size.width();++x)for(int c=0;c<4;++c)pixels[(y*size.width()+x)*4+c]=qfloat16(c==3?1.f:float((x*13+y*7+c*41)%251)/250.f);
            QVector<float> outputs[2];int n=0;for(const auto &path:{a.packagePath,b.packagePath}){
                shader::Pipeline pipeline;QVERIFY2(pipeline.load(path.toUtf8().constData(),0,0,device.Get()),pipeline.error().c_str());auto *target=pipeline.input(device.Get(),size.width(),size.height());QVERIFY(target);
                Microsoft::WRL::ComPtr<ID3D11Resource> resource;target->GetResource(&resource);context->UpdateSubresource(resource.Get(),0,nullptr,pixels.constData(),size.width()*8,0);QVERIFY2(pipeline.process(context.Get(),size.width()*2,size.height()*2),pipeline.error().c_str());QCOMPARE(pipeline.width(),unsigned(size.width()*2));
                pipeline.output()->GetResource(resource.ReleaseAndGetAddressOf());D3D11_TEXTURE2D_DESC desc{};desc.Width=pipeline.width();desc.Height=pipeline.height();desc.MipLevels=desc.ArraySize=1;desc.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;desc.SampleDesc.Count=1;desc.Usage=D3D11_USAGE_STAGING;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
                Microsoft::WRL::ComPtr<ID3D11Texture2D> readback;QVERIFY(SUCCEEDED(device->CreateTexture2D(&desc,nullptr,&readback)));context->CopyResource(readback.Get(),resource.Get());D3D11_MAPPED_SUBRESOURCE mapped{};QVERIFY(SUCCEEDED(context->Map(readback.Get(),0,D3D11_MAP_READ,0,&mapped)));
                auto &out=outputs[n++];out.reserve(desc.Width*desc.Height*3);for(unsigned y=0;y<desc.Height;++y){const auto *row=reinterpret_cast<const qfloat16*>(static_cast<const char*>(mapped.pData)+y*mapped.RowPitch);for(unsigned x=0;x<desc.Width;++x)for(int c=0;c<3;++c)out.append(float(row[x*4+c]));}context->Unmap(readback.Get(),0);
            }
            double maximum=0,sum=0;for(int i=0;i<outputs[0].size();++i){const double error=std::abs(outputs[0][i]-outputs[1][i]);maximum=std::max(maximum,error);sum+=error;}const double mean=sum/outputs[0].size();qInfo()<<"Mode A enhancement difference"<<size<<"max"<<maximum<<"mean"<<mean;QVERIFY(mean<0.05);
        }
    }
    void nativeRegionalShaderDownsamplesAndPreservesOutside()
    {
        QTemporaryDir dir;
        const auto path = dir.filePath("sample.hlsl");
        QVERIFY(writeFile(path, "float4 main(float4 p:SV_Position):SV_Target { return float4(float((uint(p.x) % 4)) * .25, 1, 0, 1); }"));
        const QVariantList areas{
            QVariantMap{{"shape", 0}, {"x1", 1}, {"y1", 1}, {"x2", 4}, {"y2", 4}},
            QVariantMap{{"shape", 1}, {"x1", 6}, {"y1", 1}, {"x2", 10}, {"y2", 5}, {"corner", 2}},
            QVariantMap{{"shape", 2}, {"x1", 11}, {"y1", 8}, {"radius", 2}}};
        const auto result = ShaderPackage::maskRegions(ShaderPackage::prepare(path, dir.path()), areas, dir.path());
        QVERIFY2(result.error.isEmpty(), qPrintable(result.error));
        Microsoft::WRL::ComPtr<ID3D11Device> device;
        Microsoft::WRL::ComPtr<ID3D11DeviceContext> context;
        QVERIFY(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0,
            D3D11_SDK_VERSION, &device, nullptr, &context)));
        shader::Pipeline pipeline;
        QVERIFY(pipeline.load(result.packagePath.toUtf8().constData(), 32, 24, device.Get()));
        auto *target = pipeline.input(device.Get(), 16, 12);
        QVERIFY(target);
        const float original[]{0, 0, .5, 1};
        context->ClearRenderTargetView(target, original);
        QVERIFY2(pipeline.process(context.Get(), 32, 24), pipeline.error().c_str());
        QCOMPARE(pipeline.width(), 16u);
        QCOMPARE(pipeline.height(), 12u);
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = 16;
        desc.Height = 12;
        desc.MipLevels = desc.ArraySize = 1;
        desc.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
        desc.SampleDesc.Count = 1;
        desc.Usage = D3D11_USAGE_STAGING;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        Microsoft::WRL::ComPtr<ID3D11Texture2D> readback;
        Microsoft::WRL::ComPtr<ID3D11Resource> resource;
        pipeline.output()->GetResource(&resource);
        QVERIFY(SUCCEEDED(device->CreateTexture2D(&desc, nullptr, &readback)));
        context->CopyResource(readback.Get(), resource.Get());
        D3D11_MAPPED_SUBRESOURCE mapped{};
        QVERIFY(SUCCEEDED(context->Map(readback.Get(), 0, D3D11_MAP_READ, 0, &mapped)));
        const auto channel = [&](int x, int y, int component) {
            const auto *row = reinterpret_cast<const qfloat16 *>(static_cast<const char *>(mapped.pData) + y * mapped.RowPitch);
            return float(row[x * 4 + component]);
        };
        QCOMPARE(channel(0, 0, 2), .5f);
        QCOMPARE(channel(2, 2, 1), 1.f);
        QCOMPARE(channel(2, 2, 0), .125f);
        QCOMPARE(channel(3, 2, 0), .625f);
        QCOMPARE(channel(6, 4, 1), 1.f);
        QCOMPARE(channel(9, 1, 2), .5f);
        QCOMPARE(channel(11, 8, 1), 1.f);
        QCOMPARE(channel(13, 10, 2), .5f);
        context->Unmap(readback.Get(), 0);
    }

    void enhancementUsesProcessedImage(){
        QTemporaryDir dir;const auto path=dir.filePath("constant.hlsl");QVERIFY(writeFile(path,"float4 main(float2 uv:TEXCOORD0):SV_Target{return float4(uv.x,uv.y,(uv.x+uv.y)*0.5,1);}"));
        const auto result=ShaderPackage::enhance(ShaderPackage::prepare(path,dir.path()),{{{"mode","sharpen_edges"},{"strength",0.3},{"threshold",2}},{{"mode","enhance_detail"},{"strength",0.3}}},dir.path());QVERIFY2(result.error.isEmpty(),qPrintable(result.error));
        Microsoft::WRL::ComPtr<ID3D11Device> device;Microsoft::WRL::ComPtr<ID3D11DeviceContext> context;QVERIFY(SUCCEEDED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&device,nullptr,&context)));
        shader::Pipeline pipeline;QVERIFY(pipeline.load(result.packagePath.toUtf8().constData(),8,8,device.Get()));auto *target=pipeline.input(device.Get(),4,4);QVERIFY(target);const float black[]{0,0,0,1};context->ClearRenderTargetView(target,black);QVERIFY2(pipeline.process(context.Get(),8,8),pipeline.error().c_str());QCOMPARE(pipeline.width(),8u);
        Microsoft::WRL::ComPtr<ID3D11Resource> resource;pipeline.output()->GetResource(&resource);D3D11_TEXTURE2D_DESC desc{};desc.Width=desc.Height=8;desc.MipLevels=desc.ArraySize=1;desc.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;desc.SampleDesc.Count=1;desc.Usage=D3D11_USAGE_STAGING;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;Microsoft::WRL::ComPtr<ID3D11Texture2D> readback;QVERIFY(SUCCEEDED(device->CreateTexture2D(&desc,nullptr,&readback)));context->CopyResource(readback.Get(),resource.Get());D3D11_MAPPED_SUBRESOURCE mapped{};QVERIFY(SUCCEEDED(context->Map(readback.Get(),0,D3D11_MAP_READ,0,&mapped)));const float value=float(*static_cast<const qfloat16*>(mapped.pData));context->Unmap(readback.Get(),0);QVERIFY(std::abs(value-0.0625f)<0.05f);
    }
    void imageResamplerConstantLayout(){
        const char source[]="cbuffer C:register(b0){float2 inputSize;float2 outputSize;uint algorithm;float3 padding;};float4 main():SV_Target{return float4(inputSize+outputSize,float(algorithm)+padding.x,padding.y+padding.z);}";
        Microsoft::WRL::ComPtr<ID3DBlob> code;QVERIFY(SUCCEEDED(D3DCompile(source,sizeof(source),nullptr,nullptr,nullptr,"main","ps_5_0",0,0,&code,nullptr)));
        Microsoft::WRL::ComPtr<ID3D11ShaderReflection> reflection;QVERIFY(SUCCEEDED(D3DReflect(code->GetBufferPointer(),code->GetBufferSize(),IID_ID3D11ShaderReflection,reinterpret_cast<void**>(reflection.GetAddressOf()))));
        D3D11_SHADER_BUFFER_DESC description{};QVERIFY(SUCCEEDED(reflection->GetConstantBufferByName("C")->GetDesc(&description)));QCOMPARE(description.Size,32u);
    }
    void sixteenBindingsReachGpu() {
        QTemporaryDir directory;QByteArray source;
        for(int i=0;i<16;++i)source+="//!HOOK MAIN\n//!BIND HOOKED\n//!SAVE T"+QByteArray::number(i)+"\nvec4 hook(){return vec4("+QByteArray::number((i+1)/32.0)+");}\n";
        source+="//!HOOK MAIN\n";
        for(int i=0;i<16;++i)source+="//!BIND T"+QByteArray::number(i)+"\n";
        source+="vec4 hook(){return (";
        for(int i=0;i<16;++i){if(i)source+="+";source+="T"+QByteArray::number(i)+"_tex(T"+QByteArray::number(i)+"_pos)";}
        source+=")/16.0;}\n";
        const auto path=directory.filePath("sixteen.glsl");QVERIFY(writeFile(path,source));
        const auto result=ShaderPackage::prepare(path,directory.filePath("cache"));QVERIFY2(result.error.isEmpty(),qPrintable(result.error));
        const auto stamp=QFileInfo(result.packagePath).lastModified();
        QCOMPARE(ShaderPackage::prepare(path,directory.filePath("cache")).packagePath,result.packagePath);
        QCOMPARE(QFileInfo(result.packagePath).lastModified(),stamp);
        Microsoft::WRL::ComPtr<ID3D11Device> device;Microsoft::WRL::ComPtr<ID3D11DeviceContext> context;
        QVERIFY(SUCCEEDED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&device,nullptr,&context)));
        shader::Pipeline pipeline;QVERIFY2(pipeline.load(result.packagePath.toUtf8().constData(),0,0,device.Get()),pipeline.error().c_str());
        QVERIFY(pipeline.input(device.Get(),2,2));QVERIFY2(pipeline.process(context.Get(),2,2),pipeline.error().c_str());
        Microsoft::WRL::ComPtr<ID3D11Resource> resource;pipeline.output()->GetResource(&resource);
        D3D11_TEXTURE2D_DESC desc{};desc.Width=desc.Height=2;desc.MipLevels=desc.ArraySize=1;desc.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;desc.SampleDesc.Count=1;desc.Usage=D3D11_USAGE_STAGING;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        Microsoft::WRL::ComPtr<ID3D11Texture2D> readback;QVERIFY(SUCCEEDED(device->CreateTexture2D(&desc,nullptr,&readback)));context->CopyResource(readback.Get(),resource.Get());
        D3D11_MAPPED_SUBRESOURCE mapped{};QVERIFY(SUCCEEDED(context->Map(readback.Get(),0,D3D11_MAP_READ,0,&mapped)));
        const auto value=*static_cast<const quint16*>(mapped.pData);context->Unmap(readback.Get(),0);
        QCOMPARE(value,quint16(0x3440)); // 0.265625, including textures 9 through 16.
        source.replace("//!HOOK MAIN\n//!BIND T0", "//!HOOK MAIN\n//!BIND HOOKED\n//!BIND T0");
        QVERIFY(writeFile(path,source));const auto rejected=ShaderPackage::prepare(path,directory.filePath("cache"));
        QVERIFY(rejected.packagePath.isEmpty());QVERIFY2(rejected.error.contains("16"),qPrintable(rejected.error));
    }
    void completeModeACompiles() {
        QTemporaryDir directory;QByteArray source;
        for(const auto *part:{"Restore/Anime4K_Clamp_Highlights.glsl","Restore/Anime4K_Restore_CNN_VL.glsl","Upscale/Anime4K_Upscale_CNN_x2_VL.glsl","Upscale/Anime4K_AutoDownscalePre_x2.glsl","Upscale/Anime4K_AutoDownscalePre_x4.glsl","Upscale/Anime4K_Upscale_CNN_x2_M.glsl"}){
            const auto path=QTest::qFindTestData((QByteArray("../assets/mpv-shaders/bloc97--Anime4K/glsl/")+part).constData(),__FILE__,__LINE__);QVERIFY(!path.isEmpty());source+=readFile(path)+"\n";
        }
        const auto path=directory.filePath("mode-a.glsl");QVERIFY(writeFile(path,source));const auto result=ShaderPackage::prepare(path,directory.filePath("cache"));
        QVERIFY2(result.error.isEmpty(),qPrintable(result.error));QCOMPARE(readFile(result.packagePath).mid(8,4),QByteArray::fromHex("31000000"));
    }
    void bundledArchiveUsesPrecompiledPackage(){
        QTemporaryDir directory;QDir().mkpath(directory.filePath("mpv-shaders"));const auto source=directory.filePath("mpv-shaders/identity.hlsl");QVERIFY(writeFile(source,identity));
        const auto compiled=ShaderPackage::prepare(source,directory.filePath("compile"));QVERIFY2(compiled.error.isEmpty(),qPrintable(compiled.error));const auto bytes=readFile(compiled.packagePath);QVERIFY(writeFile(source+".vsrhlsl",bytes));
        QVERIFY(writeFile(source+".vsrhlsl.json",QJsonDocument(QJsonObject{{"semantics","luma-main-prekernel-v7"},{"sha256",QString::fromLatin1(QCryptographicHash::hash(identity,QCryptographicHash::Sha256).toHex())}}).toJson()));
        QProcess archive;archive.setWorkingDirectory(directory.path());archive.start(QDir(QCoreApplication::applicationDirPath()).filePath("runtime/tools/7z.exe"),{"a","mpv-shaders.7z","mpv-shaders","-bso0"});QVERIFY(archive.waitForFinished(30000));QCOMPARE(archive.exitCode(),0);
        for(const auto &suffix:QStringList{"",".vsrhlsl",".vsrhlsl.json"})QVERIFY(QFile::remove(source+suffix));
        const auto loaded=ShaderPackage::prepare(source,directory.filePath("import"));QVERIFY2(loaded.error.isEmpty(),qPrintable(loaded.error));QVERIFY(loaded.packagePath.contains("/bundled/"));QCOMPARE(readFile(loaded.packagePath),bytes);
    }
    void nativeMultipassHlsl() {
        QTemporaryDir directory;QVERIFY(directory.isValid());
        const auto source=directory.filePath("multipass.hlsl");
        QVERIFY(writeFile(source,R"(//!HOOK MAIN
//!BIND MAIN
//!SAVE FEATURES
Texture2D<float4> image:register(t0);SamplerState s:register(s0);
float4 main(float2 uv:TEXCOORD0):SV_Target{return image.SampleLevel(s,uv,0)*0.5;}
//!HOOK MAIN
//!BIND FEATURES
//!WIDTH MAIN.w 2 *
//!HEIGHT MAIN.h 2 *
Texture2D<float4> image:register(t0);SamplerState s:register(s0);
float4 main(float2 uv:TEXCOORD0):SV_Target{return image.SampleLevel(s,uv,0)*2;}
)"));
        const auto result=ShaderPackage::prepare(source,directory.filePath("cache"));
        QVERIFY2(result.error.isEmpty(),qPrintable(result.error));
        const auto bytes=readFile(result.packagePath);QVERIFY(bytes.startsWith("VSRHLSL1"));
        QCOMPARE(bytes.mid(8,4),QByteArray::fromHex("02000000"));
    }
    void cacheReuseInvalidationAndRepair() {
        QTemporaryDir directory;QVERIFY(directory.isValid());
        const auto source=directory.filePath("自定义 shader.hlsl"),cache=directory.filePath("cache");
        QVERIFY(writeFile(source,identity));const auto first=ShaderPackage::prepare(source,cache);
        QVERIFY2(first.error.isEmpty(),qPrintable(first.error));QVERIFY(!first.packagePath.isEmpty());
        const auto original=readFile(first.packagePath);QVERIFY(original.startsWith("VSRHLSL1"));
        const auto modified=QFileInfo(first.packagePath).lastModified();QTest::qWait(20);
        const auto again=ShaderPackage::prepare(source,cache);QCOMPARE(again.packagePath,first.packagePath);
        QCOMPARE(QFileInfo(again.packagePath).lastModified(),modified);
        QVERIFY(writeFile(source,identity+"\n// changed source\n"));
        const auto changed=ShaderPackage::prepare(source,cache);QVERIFY2(changed.error.isEmpty(),qPrintable(changed.error));
        QVERIFY(changed.packagePath!=first.packagePath);
        QVERIFY(writeFile(source,identity));QVERIFY(writeFile(first.packagePath,original.left(13)));
        const auto repaired=ShaderPackage::prepare(source,cache);QVERIFY2(repaired.error.isEmpty(),qPrintable(repaired.error));
        QCOMPARE(repaired.packagePath,first.packagePath);QCOMPARE(readFile(repaired.packagePath),original);
    }
    void glslMainPrekernelAndComponents() {
        QTemporaryDir directory;QVERIFY(directory.isValid());const auto source=directory.filePath("multipass.glsl");
        QVERIFY(writeFile(source,R"(//!HOOK MAIN
//!BIND HOOKED
//!SAVE MONO
//!COMPONENTS 1
//!WIDTH HOOKED.width
//!HEIGHT HOOKED.height
//!WHEN OUTPUT.w 0 >
vec4 hook(){return vec4(HOOKED_tex(HOOKED_pos).r,0.7,0.8,0.4);}
//!HOOK PREKERNEL
//!BIND MONO
//!SAVE PREKERNEL
vec4 hook(){return vec4(MONO_tex(MONO_pos).rgb,1);}
)"));
        const auto result=ShaderPackage::prepare(source,directory.filePath("cache"));
        QVERIFY2(result.error.isEmpty(),qPrintable(result.error));QVERIFY(!result.packagePath.isEmpty());
    }
    void bundledAnimeShadersCompile() {
        QTemporaryDir directory;QVERIFY(directory.isValid());
        for(const auto &name:{"../assets/anime4k-a-fast.glsl","../assets/anime4k-no-cnn.glsl"}){
            const auto path=QTest::qFindTestData(name,__FILE__,__LINE__);QVERIFY(!path.isEmpty());
            const auto result=ShaderPackage::prepare(path,directory.filePath("cache"));
            QVERIFY2(result.error.isEmpty(),qPrintable(result.error));QVERIFY(!result.packagePath.isEmpty());
        }
    }
    void rejectsUnsupportedContracts_data() {
        QTest::addColumn<QByteArray>("source");QTest::addColumn<QString>("extension");QTest::addColumn<QString>("reason");
        const QByteArray shader="//!HOOK MAIN\n//!BIND HOOKED\nvec4 hook(){return HOOKED_tex(HOOKED_pos);}\n";
        auto luma=shader;luma.replace("HOOK MAIN","HOOK CHROMA");QTest::newRow("chroma")<<luma<<QString("glsl")<<QString("CHROMA");
        QTest::newRow("compute")<<(QByteArray("//!COMPUTE 8 8\n")+shader)<<QString("glsl")<<QString("COMPUTE");
        QTest::newRow("offset")<<(QByteArray("//!OFFSET 1 0\n")+shader)<<QString("glsl")<<QString("OFFSET");
        QTest::newRow("native-pixels")<<QByteArray("//!HOOK MAIN\n//!BIND NATIVE\nvec4 hook(){return NATIVE_tex(NATIVE_pos);}\n")<<QString("glsl")<<QString("NATIVE");
        QTest::newRow("include")<<(QByteArray("#include \"extra.hlsl\"\n")+identity)<<QString("hlsl")<<QString("#include");
        QTest::newRow("uint-texture")<<QByteArray(
            "Texture2D<uint4> image:register(t0);float4 main(float2 uv:TEXCOORD0):SV_Target{return float4(image.Load(int3(uv*64,0)));}")
            <<QString("hlsl")<<QString("bindings");
        QTest::newRow("wrong-constants")<<QByteArray(
            "cbuffer Sizes:register(b0){float4 sourceSize;uint4 outputSize;};float4 main(float2 uv:TEXCOORD0):SV_Target{return sourceSize+float4(outputSize);}")
            <<QString("hlsl")<<QString("bindings");
        QTest::newRow("comparison-sampler")<<QByteArray(
            "Texture2D<float> image:register(t0);SamplerComparisonState s:register(s0);float4 main(float2 uv:TEXCOORD0):SV_Target{return image.SampleCmpLevelZero(s,uv,0.5).xxxx;}")
            <<QString("hlsl")<<QString("bindings");
    }
    void rejectsUnsupportedContracts() {
        QFETCH(QByteArray,source);QFETCH(QString,extension);QFETCH(QString,reason);
        QTemporaryDir directory;QVERIFY(directory.isValid());const auto path=directory.filePath("unsupported."+extension);
        QVERIFY(writeFile(path,source));const auto result=ShaderPackage::prepare(path,directory.filePath("cache"));
        QVERIFY(result.packagePath.isEmpty());QVERIFY2(result.error.contains(reason),qPrintable(result.error));
    }
};
QTEST_GUILESS_MAIN(TestShaderPackage)
#include "TestShaderPackage.moc"
