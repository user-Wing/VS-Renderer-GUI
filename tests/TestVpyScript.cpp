#include "graph/FilterGraph.h"
#include "graph/VpyScriptBuilder.h"
#include "graph/FilterCatalog.h"
#include "graph/PresetStore.h"
#include "graph/HlslPreview.h"
#include "color/CubeLut.h"

#include <QTest>
#include <QFile>
#include <QJsonArray>
#include <QTemporaryDir>

using namespace vsr;

class TestVpyScript final : public QObject {
    Q_OBJECT
private slots:
    void extensionGraph()
    {
        if (!FilterCatalog::find("vs.vszipcl.Deband")) QSKIP("Requires staged extension catalog");
        FilterGraph graph;
        const int row = graph.add("vs.vszipcl.Deband");
        QVERIFY(row >= 0);
        QVERIFY(graph.setParameter(row, "radius", "12"));
        QVERIFY(!graph.setParameter(row, "radius", "0);exit()"));
        QVERIFY(graph.add("vs.havsfunc.LSFmod") >= 0);
        const auto result = VpyScriptBuilder::build("input.mkv", SourceFilter::Ffms2, graph);
        QVERIFY(result.errors.isEmpty());
        QVERIFY(result.script.contains("core.std.LoadPlugin"));
        QVERIFY(result.script.contains("\"radius\": 12"));
        QVERIFY(result.script.indexOf("core.vszipcl.Deband") < result.script.indexOf("havsfunc.LSFmod(clip"));
    }

    void mergedPluginModes()
    {
        if (!FilterCatalog::find("vs.cas.CAS")) QSKIP("Requires staged extension catalog");
        for (const auto &f : FilterCatalog::all()) {
            QVERIFY(!f.category.startsWith("扩展"));
            QSet<QString> ids;
            for (const auto &p : f.parameters) {
                QVERIFY2(!ids.contains(p.id), qPrintable(f.id + "." + p.id));
                ids.insert(p.id);
                if (p.type != ParameterType::Numbers) continue;
                QVERIFY2(!p.samples.isEmpty(), qPrintable(f.id + "." + p.id));
                for (const auto &sample : p.samples)
                    QVERIFY2(p.acceptsNumbers(sample.section('|',0,0)), qPrintable(f.id + "." + p.id));
            }
            for (const auto &id : f.modes) {
                auto *mode = FilterCatalog::find(id);
                QVERIFY(mode);
                QCOMPARE(mode->modes, f.modes);
                QCOMPARE(mode->listed, id == f.modes.first());
            }
        }
        QVERIFY(FilterCatalog::find("cas")->listed);
        QVERIFY(!FilterCatalog::find("vs.cas.CAS")->listed);
        FilterGraph graph;
        const auto cas = graph.add("cas");
        const auto script = [&] { return VpyScriptBuilder::build("input.mkv", SourceFilter::Ffms2, graph).script; };
        QVERIFY(script().contains("core.cas.CAS(clip, sharpness=0.5)"));
        QVERIFY(graph.setParameter(cas, "planes", "0,2"));
        QVERIFY(graph.setParameter(cas, "opt", "1"));
        QVERIFY(script().contains("core.cas.CAS(clip, sharpness=0.5, **{\"planes\": [0, 2], \"opt\": 1})"));
        const int row = graph.add("deband");
        const auto instance = graph.at(row)->instanceId;
        QVERIFY(graph.setMode(row, "vs.vszipcl.Deband"));
        QVERIFY(graph.setParameter(row, "radius", "14"));
        QVERIFY(graph.setMode(row, "vs.vszipcu.Deband"));
        QCOMPARE(graph.at(row)->instanceId, instance);
        QCOMPARE(graph.at(row)->parameters.value("radius").toString(), "14");
        QVERIFY(!graph.setMode(row, "cas"));
        QVERIFY(script().contains("core.vszipcu.Deband("));
        QVERIFY(graph.setMode(row, "deband"));
        QVERIFY(!graph.at(row)->parameters.contains("device_id"));
    }

    void extensionNumbers()
    {
        ParameterDefinition p;
        p.choices = {"float[]","required"};
        QVERIFY(p.acceptsNumbers("0.5, 1, -2"));
        QVERIFY(!p.acceptsNumbers("0,"));
        QVERIFY(!p.acceptsNumbers("nan"));
        QVERIFY(!p.acceptsNumbers(""));
        p.choices = {"int"};
        QVERIFY(p.acceptsNumbers(""));
        QVERIFY(!p.acceptsNumbers("1,2"));
        QVERIFY(!p.acceptsNumbers("1.5"));
        QVERIFY(!p.acceptsNumbers("1+2"));
    }

    void basicAndDebandTools()
    {
        for (auto id : {"orient", "borders", "reverse", "select_every", "freeze", "edit_frame", "loop",
                        "field_order", "fields", "bob", "sar", "levels", "binarize", "invert", "gray",
                        "morphology", "edges", "box_blur", "convolution", "frame_info", "plane_stats", "scene_detect",
                        "deband", "neo_f3kdb", "xclean_deband", "placebo_deband", "nrdb", "jet_deband", "deband_mask", "cambi"}) {
            FilterGraph graph;
            QVERIFY2(graph.add(id) >= 0, id);
            const auto result = VpyScriptBuilder::build("input.mkv", SourceFilter::Ffms2, graph);
            QVERIFY2(result.errors.isEmpty(), id);
            QVERIFY2(result.script.contains("clip = core.") || result.script.contains("clip = NRDB.") ||
                     result.script.contains("clip = vsdeband."), id);
        }
        FilterGraph graph;
        const auto row = graph.add("resize");
        QVERIFY(graph.setParameter(row, "kernel", "Lanczos"));
        QVERIFY(graph.setParameter(row, "gpu_resize", true));
        const auto result = VpyScriptBuilder::build("input.mkv", SourceFilter::Ffms2, graph);
        QVERIFY(result.script.contains("GPUDownload(core.resize.Lanczos(core.std.GPUUpload(clip)"));
        QVERIFY(result.script.contains("filter_param_a=3"));
    }

    void colorRangeModes()
    {
        FilterGraph graph;
        const auto row = graph.add("color_range");
        QVERIFY(row >= 0);
        const auto script = [&] { return VpyScriptBuilder::build("input.mkv", SourceFilter::Ffms2, graph).script; };
        QVERIFY(script().contains("range_s='full'"));
        QVERIFY(graph.setParameter(row, "input", "PC"));
        QVERIFY(graph.setParameter(row, "output", "TV"));
        QVERIFY(graph.setParameter(row, "dither", "误差扩散"));
        QVERIFY(script().contains("_Range=vs.RANGE_FULL"));
        QVERIFY(script().contains("range_s='limited', dither_type='error_diffusion'"));
        QVERIFY(graph.setParameter(row, "mapping", "硬限幅"));
        QVERIFY(script().contains("core.std.Limiter"));
        QVERIFY(!script().contains("dither_type="));
        QVERIFY(graph.setParameter(row, "mapping", "仅改标记"));
        QVERIFY(script().contains("core.std.SetFrameProps(clip, _Range=vs.RANGE_LIMITED)"));
        QVERIFY(!script().contains("core.std.Limiter"));
        QVERIFY(!script().contains("_Range=vs.RANGE_FULL"));
    }

    void cubeProfileFromHeaderAndManualOverride()
    {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const auto input = temp.filePath(QStringLiteral("calibration.cube"));
        const auto storage = cubeLibrary(temp.path());
        QVERIFY(PresetStore::write(input, "TITLE \"Camera W0, Display P3\"\n# sRGB transfer\nLUT_3D_SIZE 2\n"));
        const auto imported = importCubeFile(input, storage);
        QCOMPARE(imported, storage.filePath("calibration.cube"));
        QCOMPARE(importCubeFile(input, storage), imported);
        QCOMPARE(cubeLabel(imported), QStringLiteral("Camera W0, Display P3"));
        QVERIFY(cubeUsesDisplayP3(imported));

        FilterGraph graph;
        const int row = graph.add("cube_lut");
        QVERIFY(graph.setParameter(row, "file", imported));
        const auto build = [&] { return VpyScriptBuilder::build("input.jxl", SourceFilter::Ffms2, graph); };
        auto autoProfile = build();
        QCOMPARE(autoProfile.requiredNamespaces, QStringList{QStringLiteral("vsrsource")});
        const auto call = QString("clip = _vsr_cube(clip, %1, ").arg(VpyScriptBuilder::pythonString(imported));
        QVERIFY(autoProfile.script.contains(call + "12)"));
        QVERIFY(graph.setParameter(row, "manual_space", true));
        QVERIFY(build().script.contains(call + "1)"));
    }

    void openNguExportUsesGlsl(){
        FilterGraph graph;const auto index=graph.add("anime4k");graph.at(index)->parameters["mode"]="OpenNGU-AA-Medium-BestMatch-2x-SDR.glsl";
        const auto script=VpyScriptBuilder::build("input.mkv",SourceFilter::Ffms2,graph);QVERIFY(script.errors.isEmpty());QVERIFY(script.script.contains("OpenNGU-AA-Medium-BestMatch-2x-SDR.glsl"));QVERIFY(!script.script.contains("OpenNGU-AA-Medium-BestMatch-2x-SDR.hlsl"));
    }
    void regionalShaderResizesBeforeMergingAndKeepsLegacyRegions()
    {
        FilterGraph graph;
        const int shader = graph.add("anime4k_region");
        const QVariantMap rectangle{{"shape", 0}, {"x1", 10}, {"y1", 12}, {"x2", 60}, {"y2", 38}};
        QVERIFY(graph.setParameter(shader, "regions", QVariantList{rectangle}));
        const auto build = [&](const QString &file) { return VpyScriptBuilder::build(file, SourceFilter::Ffms2, graph); };
        auto result = build("input.mkv");
        QVERIFY(result.errors.isEmpty());
        QVERIFY(result.script.contains("clip.width * 2"));
        QVERIFY(result.script.contains("width=_vsr_shader_input.width, height=_vsr_shader_input.height"));
        QVERIFY(result.script.contains("clip = _vsr_regions(clip, _vsr_local_1, [(0, 10, 12, 60, 38, 0, 0)])"));
        QCOMPARE(hlslPreviewPlan(graph).regions.size(), 1);
        QCOMPARE(hlslOutputSize(hlslPreviewPlan(graph).parameters, QSize(80, 48)), QSize(160, 96));
        QCOMPARE(hlslCompositedSize(hlslPreviewPlan(graph).parameters, QSize(80, 48)), QSize(80, 48));
        const auto filter = qEnvironmentVariable("VSR_TEST_REGION_SHADER");
        if (!filter.isEmpty()) {
            QVERIFY(graph.setParameter(shader, "shader", filter));
            result = build(qEnvironmentVariable("VSR_TEST_REGION_MEDIA"));
            QVERIFY(result.errors.isEmpty());
            QFile file(qEnvironmentVariable("VSR_TEST_REGION_OUTPUT"));
            QVERIFY(file.open(QIODevice::WriteOnly));
            QVERIFY(file.write(result.script.toUtf8()) > 0);
        }
        QVERIFY(graph.setParameter(shader, "regionsEnabled", false));
        QVERIFY(!build("input.mkv").script.contains("clip = _vsr_regions("));
        QVERIFY(hlslPreviewPlan(graph).shaderPath.isEmpty());
    }
    void exactFrameGroupsAndUnknownNodes(){
        QList<FilterTimeGroup> groups{{"A",0,{},QString(),0},{"B",0,{},QString(),12},{"C",1,{},QString(),25}};
        const auto meta=PresetStore::metadata(groups,SourceFilter::Ffms2,"source.mkv",{});QCOMPARE(meta.value("schema").toInt(),3);const auto restored=PresetStore::timeGroups(meta);QCOMPARE(restored[1].startFrame,qint64(12));QCOMPARE(restored[2].startFrame,qint64(25));
        const auto script=VpyScriptBuilder::buildGroups("source.mkv",SourceFilter::Ffms2,restored);
        if(const auto path=qEnvironmentVariable("VSR_TEST_VPY_OUT");!path.isEmpty()){QFile f(path);QVERIFY(f.open(QIODevice::WriteOnly));QVERIFY(f.write(script.script.toUtf8())>0);}QVERIFY2(script.errors.isEmpty(),qPrintable(script.errors.join(";")));QVERIFY(script.script.contains("_vsr_begin, _vsr_end = 12, min(src.num_frames, 25)"));
        auto invalid=meta;QJsonArray nodes{QJsonObject{{"id","new-upstream-unknown-filter"}}};invalid.insert("nodes",nodes);QVERIFY(PresetStore::compatibilityError(invalid).contains(QStringLiteral("更新")));invalid=meta;invalid.insert("schemaVersion",99);QVERIFY(!PresetStore::compatibilityError(invalid).isEmpty());
    }

    void hlslWithPostEnhancement(){
        FilterGraph graph;graph.add("crop");const int shader=graph.add("anime4k");graph.setParameter(shader,"shader","test.hlsl");graph.add("sharpen_edges");graph.add("enhance_detail");
        const auto plan=hlslPreviewPlan(graph);QVERIFY(plan.error.isEmpty());QCOMPARE(plan.shaderPath,QString("test.hlsl"));QCOMPARE(plan.enhancements.size(),2);QCOMPARE(plan.graph.nodes().size(),1);QCOMPARE(plan.graph.nodes().first().definitionId,QString("crop"));
        graph.add("resize");QVERIFY(hlslPreviewPlan(graph).shaderPath.isEmpty());
    }
    void rejectsInvalidParameterValues(){
        FilterGraph graph;const int row=graph.add("resize");
        QVERIFY(!graph.setParameter(row,"kernel","Bicubic(clip); __import__('os').system('bad') #"));
        QVERIFY(!graph.setParameter(row,"width",-1));QVERIFY(!graph.setParameter(row,"width",4.5));QVERIFY(!graph.setParameter(row,"width","nan"));
        QVERIFY(graph.setParameter(row,"width",640));QVERIFY(graph.setParameter(row,"kernel","Bicubic"));
        QCOMPARE(graph.nodes()[row].parameters.value("kernel").toString(),QString("Bicubic"));
    }
    void hlslTailPreservesOrderAndDimensions(){
        FilterGraph graph;graph.add("crop");const int shader=graph.add("anime4k");graph.setParameter(shader,"mode","anime4k-a-fast.glsl");
        auto plan=hlslPreviewPlan(graph);QVERIFY(!plan.shaderPath.isEmpty());QCOMPARE(plan.graph.nodes().size(),1);QCOMPARE(plan.graph.nodes().first().definitionId,QString("crop"));
        QCOMPARE(hlslOutputSize(plan.parameters,QSize(1920,1080)),QSize(3840,2160));
        QCOMPARE(hlslCompositedSize(plan.parameters, QSize(1920, 1080)), QSize(3840, 2160));
        graph.setParameter(shader,"output_mode","指定分辨率");graph.setParameter(shader,"dimension_axis","height");graph.setParameter(shader,"height",720);
        plan=hlslPreviewPlan(graph);QCOMPARE(hlslOutputSize(plan.parameters,QSize(1920,1080)),QSize(1280,720));
        graph.setParameter(shader,"keep_aspect",false);graph.setParameter(shader,"width",1000);plan=hlslPreviewPlan(graph);QVERIFY(!hlslAspectCompatible(plan.parameters,QSize(1920,1080),hlslOutputSize(plan.parameters,QSize(1920,1080))));
        graph.add("resize");plan=hlslPreviewPlan(graph);QVERIFY(plan.shaderPath.isEmpty());QVERIFY(!plan.error.isEmpty());QCOMPARE(plan.graph.nodes().size(),3);
        graph.setParameter(shader,"hlsl",false);plan=hlslPreviewPlan(graph);QVERIFY(plan.shaderPath.isEmpty());QVERIFY(plan.error.isEmpty());
    }
    void hlslRejectsModifiedPythonAndTimeGroups(){
        FilterGraph graph;graph.add("anime4k");FilterGraph checked;SourceFilter filter=SourceFilter::Lsmas;
        const auto script=PresetStore::create(graph,SourceFilter::Ffms2,{},{});
        QVERIFY(PresetStore::verifiedGraph(script,&checked,&filter));QCOMPARE(filter,SourceFilter::Ffms2);QCOMPARE(checked.nodes().size(),1);
        QVERIFY(!PresetStore::verifiedGraph(script+"\nclip = core.std.Transpose(clip)\n",&checked,&filter));
        const auto groups=PresetStore::create(QList<FilterTimeGroup>{{"All",0,graph}},SourceFilter::Ffms2,{},{});
        QVERIFY(PresetStore::verifiedGraph(groups,&checked,&filter));
        const auto timed=PresetStore::create(QList<FilterTimeGroup>{{"First",0,graph},{"Next",10,graph}},SourceFilter::Ffms2,{},{});
        QVERIFY(!PresetStore::verifiedGraph(timed,&checked,&filter));
        QVERIFY(!PresetStore::verifiedGraph("import vapoursynth as vs\nclip.set_output()\n",&checked,&filter));
    }
    void timeGroupBoundaries(){
        FilterGraph first,second;first.add("transpose");second.add("resize");
        const auto result=VpyScriptBuilder::buildGroups("input.mkv",SourceFilter::Ffms2,{{"Opening",0,first},{"Main",12,second}});
        QVERIFY(result.errors.isEmpty());QVERIFY(result.script.contains("def _vsr_group_0"));QVERIFY(result.script.contains("def _vsr_group_1"));
        QVERIFY(result.script.contains("12 * src.fps_num"));QVERIFY(result.script.contains("core.std.Splice"));
        QVERIFY(!VpyScriptBuilder::buildGroups("x",SourceFilter::Ffms2,{{"a",2,{}}}).errors.isEmpty());
        QVERIFY(!VpyScriptBuilder::buildGroups("x",SourceFilter::Ffms2,{{"a",0,{}},{"b",0,{}}}).errors.isEmpty());
    }
    void shaderCategoriesAndHardware() {
        QCOMPARE(FilterCatalog::shaderCategory("NVScaler.glsl"),QString("超分"));
        QCOMPARE(FilterCatalog::shaderCategory("NVSharpen.glsl"),QString("基础锐化"));
        QCOMPARE(FilterCatalog::shaderCategory("ArtCNN_C4F16_DS.glsl"),QString("超分"));
        QCOMPARE(FilterCatalog::shaderCategory("mpv/ds/CuNNy-4x16-DS.glsl"),QString("超分"));
        QCOMPARE(FilterCatalog::shaderCategory("SSimDownscaler.glsl"),QString("缩小"));
        QCOMPARE(FilterCatalog::shaderCategory("CfL_Prediction.glsl"),QString("色度重建"));
        QCOMPARE(FilterCatalog::shaderCategory("mpv-shaders/test/AA/SMAA.glsl"),QString("线条增强与抗锯齿"));
        QVERIFY(FilterCatalog::shaderHardwareLabel("NVScaler.glsl").contains("非 N 卡独占"));
        QCOMPARE(FilterCatalog::shaderHardwareLabel("mpv/dp4a/CuNNy-Q.glsl"),QString("需要 DP4A"));
        QVERIFY(FilterCatalog::shaderHardwareLabel("FSR.glsl").isEmpty());
    }
    void shaderOutputResolution() {
        FilterGraph graph;const int node=graph.add("anime4k");graph.setParameter(node,"output_mode","指定分辨率");graph.setParameter(node,"width",2560);graph.setParameter(node,"height",1440);
        auto script=VpyScriptBuilder::build("input.mkv",SourceFilter::Ffms2,graph).script;
        QVERIFY(script.contains("width=2560, height=max(2, int(2560 * clip.height / clip.width + 0.5))"));
        QVERIFY(script.contains(".lstrip('\\ufeff')"));
        graph.setParameter(node,"dimension_axis","height");script=VpyScriptBuilder::build("input.mkv",SourceFilter::Ffms2,graph).script;
        QVERIFY(script.contains("width=max(2, int(1440 * clip.width / clip.height + 0.5)), height=1440"));
        graph.setParameter(node,"keep_aspect",false);script=VpyScriptBuilder::build("input.mkv",SourceFilter::Ffms2,graph).script;
        QVERIFY(script.contains("width=2560, height=1440"));
        graph.setParameter(node,"width",102);graph.setParameter(node,"height",60);
        for(const auto &mode:QStringList{"width","height","unlocked"}){
            graph.setParameter(node,"dimension_axis",mode);graph.setParameter(node,"keep_aspect",mode!="unlocked");
            QFile file(QCoreApplication::applicationDirPath()+"/shader-output-"+mode+"-1.0.4.vpy");QVERIFY(file.open(QIODevice::WriteOnly));file.write(VpyScriptBuilder::build("input.mkv",SourceFilter::Ffms2,graph).script.toUtf8());
        }
    }
    void bundledMpvShaderAndDownscale() {
        const auto *definition=FilterCatalog::find("anime4k");QVERIFY(definition);
        QStringList choices;for(const auto &p:definition->parameters)if(p.id=="mode")choices=p.choices;
        QVERIFY(choices.contains("anime4k-a-fast.glsl"));QVERIFY(choices.contains("自定义 GLSL"));
        FilterGraph graph;const int node=graph.add("anime4k");QVERIFY(!graph.setParameter(node,"mode","mpv-shaders/gist--test/downscale.hook"));QVERIFY(graph.setParameter(node,"mode","自定义 GLSL"));QVERIFY(graph.setParameter(node,"shader","mpv-shaders/gist--test/downscale.hook"));graph.setParameter(node,"scale","0.5×");
        const auto result=VpyScriptBuilder::build("input.mkv",SourceFilter::Ffms2,graph);QVERIFY(result.errors.isEmpty());QVERIFY(result.script.contains("mpv-shaders/gist--test/downscale.hook"));QVERIFY(result.script.contains("int(clip.width * 0.5)"));
    }
    void rejectsMissingSource()
    {
        FilterGraph graph;
        const auto result = VpyScriptBuilder::build({}, SourceFilter::Lsmas, graph);
        QVERIFY(!result.errors.isEmpty());
        QVERIFY(result.script.isEmpty());
    }

    void escapesWindowsPath()
    {
        QCOMPARE(VpyScriptBuilder::pythonString(QStringLiteral("C:\\video\\a\"b.mkv")),
                 QStringLiteral("\"C:\\\\video\\\\a\\\"b.mkv\""));
    }

    void gpuSharpenAndLegacyUpgrade() {
        FilterGraph graph;graph.add("sharpen_edges");graph.add("crispen_edges");graph.add("enhance_detail");const auto script=VpyScriptBuilder::build("input.mkv",SourceFilter::Ffms2,graph);
        QVERIFY(script.script.contains("def _vsr_sharpen_shader"));QVERIFY(script.script.contains("clip = _vsr_sharpen_chain(clip, [(\"sharpen_edges\", 0.5, 2), (\"crispen_edges\", 0.25, 0), (\"enhance_detail\", 0.3, 0)])"));QVERIFY(script.requiredNamespaces.contains("placebo"));
        const auto network=VpyScriptBuilder::build("https://example.org/video.mkv?token=value",SourceFilter::Lsmas,FilterGraph());QVERIFY(network.script.contains("def _vsr_network_source"));QVERIFY(network.script.contains("src = _vsr_network_source"));QVERIFY(network.script.contains("cache=False"));
    }

    void preservesOrderAndParameters()
    {
        FilterGraph graph;
        const int crop = graph.add(QStringLiteral("crop"));
        const int deband = graph.add(QStringLiteral("deband"));
        QVERIFY(crop >= 0);
        QVERIFY(deband >= 0);
        QVERIFY(graph.setParameter(crop, QStringLiteral("left"), 12));
        QVERIFY(graph.setParameter(deband, QStringLiteral("range"), 24));

        const auto result = VpyScriptBuilder::build(QStringLiteral("D:\\src.mkv"), SourceFilter::Lsmas, graph);
        QVERIFY2(result.errors.isEmpty(), qPrintable(result.errors.join('\n')));
        const int cropAt = result.script.indexOf(QStringLiteral("core.std.Crop"));
        const int debandAt = result.script.indexOf(QStringLiteral("core.vszip.Deband"));
        QVERIFY(cropAt > 0);
        QVERIFY(debandAt > cropAt);
        QVERIFY(result.script.contains(QStringLiteral("left=12")));
        QVERIFY(result.script.contains(QStringLiteral("range=24")));
        QVERIFY(result.script.contains(QStringLiteral("src.set_output(1)")));
        QVERIFY(result.script.contains(QStringLiteral("clip.set_output(0)")));
        QVERIFY(result.requiredNamespaces.contains(QStringLiteral("vszip")));
        QVERIFY(result.requiredNamespaces.contains(QStringLiteral("fmtc")));
    }

    void skipsDisabledNodes()
    {
        FilterGraph graph;
        const int row = graph.add(QStringLiteral("cas"));
        QVERIFY(graph.setEnabled(row, false));
        const auto result = VpyScriptBuilder::build(QStringLiteral("D:\\src.mkv"), SourceFilter::Ffms2, graph);
        QVERIFY(!result.script.contains(QStringLiteral("core.cas.CAS")));
        QVERIFY(!result.requiredNamespaces.contains(QStringLiteral("cas")));
    }

    void mapsGuidePlugins()
    {
        struct PluginCase {
            const char *id;
            const char *pluginNamespace;
            const char *scriptFragment;
        };
        const PluginCase cases[] = {
            {"ttempsmooth", "zsmooth", "core.zsmooth.TTempSmooth"},
            {"deblock", "deblock", "core.deblock.Deblock"},
            {"znedi3", "znedi3", "core.znedi3.nnedi3"},
            {"eedi3", "eedi3m", "core.eedi3m.EEDI3"},
            {"sangnom", "sangnom", "core.sangnom.SangNom"},
            {"bwdif", "bwdif", "core.bwdif.Bwdif"},
            {"vivtc", "vivtc", "core.vivtc.VFM"},
            {"anime4k", "placebo", "getattr(core, 'vsrplacebo', core.placebo).Shader"},
        };

        for (const auto &plugin : cases) {
            FilterGraph graph;
            QVERIFY2(graph.add(QString::fromLatin1(plugin.id)) >= 0, plugin.id);
            const auto result = VpyScriptBuilder::build(QStringLiteral("D:\\src.mkv"), SourceFilter::Lsmas, graph);
            QVERIFY2(result.errors.isEmpty(), qPrintable(result.errors.join('\n')));
            QVERIFY2(result.script.contains(QString::fromLatin1(plugin.scriptFragment)), plugin.scriptFragment);
            QVERIFY2(result.requiredNamespaces.contains(QString::fromLatin1(plugin.pluginNamespace)), plugin.pluginNamespace);
        }

        FilterGraph ivtc;
        QVERIFY(ivtc.add(QStringLiteral("vivtc")) >= 0);
        const auto ivtcResult = VpyScriptBuilder::build(QStringLiteral("D:\\src.mkv"), SourceFilter::Lsmas, ivtc);
        QVERIFY(ivtcResult.script.contains(QStringLiteral("core.vivtc.VDecimate")));
    }

    void convertsFriendlyChoicesToPluginValues()
    {
        FilterGraph graph;
        const int nnedi = graph.add(QStringLiteral("znedi3"));
        QVERIFY(nnedi >= 0);
        QVERIFY(graph.setParameter(nnedi, QStringLiteral("mode"), QStringLiteral("4 - 纵向 2×，保留下场")));
        QVERIFY(graph.setParameter(nnedi, QStringLiteral("nns"), QStringLiteral("4 - 256")));

        const int smooth = graph.add(QStringLiteral("ttempsmooth"));
        QVERIFY(smooth >= 0);
        QVERIFY(graph.setParameter(smooth, QStringLiteral("thresh_y"), 6));
        QVERIFY(graph.setParameter(smooth, QStringLiteral("thresh_c"), 9));

        const auto result = VpyScriptBuilder::build(QStringLiteral("D:\\src.mkv"), SourceFilter::Lsmas, graph);
        QVERIFY2(result.errors.isEmpty(), qPrintable(result.errors.join('\n')));
        QVERIFY(result.script.contains(QStringLiteral("field=0, dh=True")));
        QVERIFY(result.script.contains(QStringLiteral("width=clip.width * 2")));
        QVERIFY(result.script.contains(QStringLiteral("nns=4")));
        QVERIFY(result.script.contains(QStringLiteral("thresh=[6, 9, 9]")));
    }

    void anime4kUsesShaderPathAndUniformScale()
    {
        FilterGraph graph;
        const int row = graph.add(QStringLiteral("anime4k"));
        QVERIFY(row >= 0);
        QVERIFY(graph.setParameter(row, QStringLiteral("shader"), QStringLiteral("D:\\Shaders\\Anime4K.glsl")));
        QVERIFY(graph.setParameter(row, QStringLiteral("scale"), QStringLiteral("3×")));

        const auto result = VpyScriptBuilder::build(QStringLiteral("D:\\src.mkv"), SourceFilter::Lsmas, graph);
        QVERIFY2(result.errors.isEmpty(), qPrintable(result.errors.join('\n')));
        QVERIFY(result.requiredNamespaces.contains(QStringLiteral("placebo")));
        QVERIFY(result.script.contains(QStringLiteral("clip.format.replace(bits_per_sample=16, sample_type=vs.INTEGER)")));
        QVERIFY(!result.script.contains(QStringLiteral("format=vs.YUV420P16")));
        QVERIFY(result.script.contains(QStringLiteral("_shader_path = \"D:\\\\Shaders\\\\Anime4K.glsl\"")));
        QVERIFY(result.script.contains(QStringLiteral("open(_shader_path, encoding='utf-8')")));
        QVERIFY(result.script.contains(QStringLiteral("width=max(2, int(clip.width * 3)), height=max(2, int(clip.height * 3))")));
    }

    void interpolationMapsParametersAndKeepsOriginalBranch()
    {
        FilterGraph graph;
        const int mv = graph.add(QStringLiteral("mvtools"));
        QVERIFY(mv >= 0);
        QVERIFY(graph.setParameter(mv, QStringLiteral("block"), QStringLiteral("32")));
        QVERIFY(graph.setParameter(mv, QStringLiteral("overlap"), true));
        const int rife = graph.add(QStringLiteral("rife"));
        QVERIFY(rife >= 0);
        QVERIFY(graph.setParameter(rife, QStringLiteral("inference_scale"), QStringLiteral("2 - 半宽半高")));
        const auto result = VpyScriptBuilder::build(QStringLiteral("D:\\source.mkv"), SourceFilter::Lsmas, graph);
        QVERIFY(result.errors.isEmpty());
        QVERIFY(result.requiredNamespaces.contains(QStringLiteral("mv")));
        QVERIFY(result.requiredNamespaces.contains(QStringLiteral("rife")));
        QVERIFY(result.script.contains(QStringLiteral("block=32, pel=1, overlap=True")));
        QVERIFY(result.script.contains(QStringLiteral("core.mv.Super(work, pel=pel, chroma=True)")));
        QVERIFY(result.script.contains(QStringLiteral("scene=True, scale=2")));
        QVERIFY(result.script.contains(QStringLiteral("branches = [c]")));
        QVERIFY(result.script.contains(QStringLiteral("middle[:-1] + c[-1]")));
    }
};

QTEST_GUILESS_MAIN(TestVpyScript)

#include "TestVpyScript.moc"
