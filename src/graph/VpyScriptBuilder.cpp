#include "graph/VpyScriptBuilder.h"

#include "graph/FilterCatalog.h"
#include "color/CubeLut.h"
#include "graph/FilterGraph.h"

#include <QLocale>
#include <QCoreApplication>
#include <QSet>
#include <QFile>
#include <QFileInfo>
#include <QUrl>
#include <QRegularExpression>

#include <algorithm>

namespace vsr {
namespace {
QString fuseSharpen(QString script) {
    const QRegularExpression sequence("clip = _vsr_sharpen\\(clip, ([^\\n]+)\\)\\n((?:\\n|#[^\\n]*\\n)*)clip = _vsr_sharpen\\(clip, ([^\\n]+)\\)");
    for(auto match=sequence.match(script);match.hasMatch();match=sequence.match(script))script.replace(match.capturedStart(),match.capturedLength(),match.captured(2)+"clip = _vsr_sharpen_chain(clip, [("+match.captured(1)+"), ("+match.captured(3)+")])");
    const QRegularExpression more("clip = _vsr_sharpen_chain\\(clip, \\[(.+)\\]\\)\\n((?:\\n|#[^\\n]*\\n)*)clip = _vsr_sharpen\\(clip, ([^\\n]+)\\)");
    for(auto match=more.match(script);match.hasMatch();match=more.match(script))script.replace(match.capturedStart(),match.capturedLength(),match.captured(2)+"clip = _vsr_sharpen_chain(clip, ["+match.captured(1)+", ("+match.captured(3)+")])");
    return script;
}

QString number(const QVariantMap &p, const QString &key)
{
    return QString::number(p.value(key).toInt());
}

QString realNumber(const QVariantMap &p, const QString &key)
{
    return QLocale::c().toString(p.value(key).toDouble(), 'g', 12);
}

QString booleanValue(const QVariantMap &p, const QString &key)
{
    return p.value(key).toBool() ? QStringLiteral("True") : QStringLiteral("False");
}

int choiceCode(const QVariantMap &p, const QString &key)
{
    return p.value(key).toString().section(' ', 0, 0).toInt();
}

QString choiceNumber(const QVariantMap &p, const QString &key)
{
    return QString::number(choiceCode(p, key));
}

QString interpolationField(const QVariantMap &p)
{
    const int mode = choiceCode(p, QStringLiteral("mode"));
    return QString::number(mode < 4 ? mode : mode - 4);
}

QString interpolationDoubleHeight(const QVariantMap &p)
{
    return choiceCode(p, QStringLiteral("mode")) >= 4 ? QStringLiteral("True") : QStringLiteral("False");
}

QString preserveDoubleHeightAspect(const QVariantMap &p)
{
    return choiceCode(p, QStringLiteral("mode")) >= 4
        ? QStringLiteral("\nclip = core.resize.Spline36(clip, width=clip.width * 2, height=clip.height)")
        : QString();
}

QString pluginArguments(const FilterNode &node, const FilterDefinition &filter, int first)
{
    const auto quote = VpyScriptBuilder::pythonString;
    QStringList args;
    for (int i = first; i < filter.parameters.size(); ++i) {
        const auto &parameter = filter.parameters[i];
        const auto value = node.parameters.value(parameter.id, parameter.defaultValue).toString();
        if (value.isEmpty()) continue;
        QString literal;
        if (parameter.type == ParameterType::Choice) {
            if (value == "插件默认") continue;
            literal = value == "原始画面" ? "src" : value == "当前亮度" ? "core.std.ShufflePlanes(clip, 0, vs.GRAY)" : "clip";
        } else if (parameter.type == ParameterType::Numbers) {
            if (parameter.choices.first() == "bool") {
                args << quote(parameter.id) + ": " + (value.toInt() ? "True" : "False");
                continue;
            }
            QStringList numbers;
            for (const auto &entry : value.split(','))
                numbers.append(parameter.choices.first().startsWith("int") ? QString::number(entry.toInt()) : QString::number(entry.toDouble(), 'g', 12));
            literal = parameter.choices.first().endsWith("[]") ? "[" + numbers.join(", ") + "]" : numbers.first();
        } else {
            literal = quote(value);
        }
        args << quote(parameter.id) + ": " + literal;
    }
    return args.join(", ");
}

QString extensionScript(const FilterNode &node)
{
    const auto &filter = *FilterCatalog::find(node.definitionId);
    const auto ns = filter.pluginNamespace;
    const auto fn = filter.id.section('.', 2);
    const auto quote = VpyScriptBuilder::pythonString;
    QStringList code;
    if (filter.scriptFunction) code << "import " + ns;
    if (!filter.pluginFile.isEmpty()) {
        const auto test = ns == "avs" ? "hasattr(core.avs, " + quote(fn) + ")" : "hasattr(core, " + quote(ns) + ")";
        code << "if not " + test + ":"
             << "    core." + (ns == "avs" ? QString("avs") : QString("std")) +
                ".LoadPlugin(os.path.join(os.path.dirname(vs.__file__), 'extra', " + quote(filter.pluginFile) + "))";
    }
    const auto call = (filter.scriptFunction ? QString() : QString("core.")) + ns + "." + fn;
    code << "_args = {" + pluginArguments(node, filter, 0) + "}";
    if (!filter.inputFormat.isEmpty()) {
        code << "_target = getattr(vs, " + quote(filter.inputFormat) + ")"
             << "def _convert(c):"
             << "    if c.format.id == _target: return c"
             << "    dst = core.get_video_format(_target).color_family"
             << "    matrix = {'matrix_in_s':'709'} if c.format.color_family == vs.YUV and dst == vs.RGB else {}"
             << "    if c.format.color_family == vs.RGB and dst != vs.RGB: matrix['matrix_s'] = '709'"
             << "    return core.resize.Bicubic(c, format=_target, **matrix)"
             << "clip = _convert(clip)"
             << "_args = {k: _convert(v) if isinstance(v, vs.VideoNode) else v for k,v in _args.items()}";
    }
    if (ns == "dfttest2_cpu")
        code << "import dfttest2" << "clip = dfttest2.DFTTest2(clip, backend=dfttest2.Backend.CPU(), **_args)";
    else
        code << "clip = " + call + "(clip, **_args)";
    if (ns == "avs") {
        code.insert(code.size() - 1, "_original = clip");
        code << "clip = core.std.CopyFrameProps(clip, _original)";
    }
    return code.join('\n');
}

QString emitNode(const FilterNode &node, bool gpu = true)
{
    const auto &p = node.parameters;
    if (node.definitionId.startsWith("vs.")) return extensionScript(node);
    const auto fallback = [&p](const QString &key, const QString &text) {
        return p.value(key).toString().isEmpty() ? text : QString();
    };
    QString extra;
    if (const auto *filter = FilterCatalog::find(node.definitionId); filter && filter->firstExtra >= 0) {
        const auto options = pluginArguments(node, *filter, filter->firstExtra);
        if (!options.isEmpty()) extra = ", **{" + options + "}";
    }
    if (node.definitionId == "trim")
        return QString("clip = core.std.Trim(clip, first=%1, last=%2)").arg(number(p, "first"), number(p, "last"));
    if (node.definitionId == "crop" && p.value("cropBox").toList().size() == 4) {
        const auto box = p.value("cropBox").toList();
        return QString("clip = _vsr_crop_box(clip, %1, %2, %3, %4)")
            .arg(box[0].toInt()).arg(box[1].toInt()).arg(box[2].toInt()).arg(box[3].toInt());
    }
    if (node.definitionId == "crop")
        return QString("clip = core.std.Crop(clip, left=%1, right=%2, top=%3, bottom=%4)")
            .arg(number(p, "left"), number(p, "right"), number(p, "top"), number(p, "bottom"));
    const auto &id = node.definitionId;
    const auto mode = p.value("mode").toString();
    if (id == "orient" || id == "morphology")
        return QString("clip = core.std.%1(clip)").arg(mode);
    if (id == "borders")
        return QString("clip = core.std.AddBorders(clip, left=%1, right=%2, top=%3, bottom=%4)")
            .arg(number(p, "left"), number(p, "right"), number(p, "top"), number(p, "bottom"));
    if (id == "reverse") return "clip = core.std.Reverse(clip)";
    if (id == "select_every")
        return QString("clip = core.std.SelectEvery(clip, cycle=%1, offsets=%2, modify_duration=%3)")
            .arg(number(p, "cycle"), number(p, "offset"), booleanValue(p, "adjust"));
    if (id == "freeze")
        return QString("clip = core.std.FreezeFrames(clip, first=%1, last=%2, replacement=%3)")
            .arg(number(p, "first"), number(p, "last"), number(p, "frame"));
    if (id == "edit_frame") return QString("clip = core.std.%1(clip, frames=%2)").arg(mode, number(p, "frame"));
    if (id == "loop") return QString("clip = core.std.Loop(clip, times=%1)").arg(number(p, "times"));
    if (id == "sar")
        return QString("clip = core.std.SetFrameProps(clip, _SARNum=%1, _SARDen=%2)").arg(number(p, "num"), number(p, "den"));
    if (id == "field_order")
        return QString("clip = core.std.SetFieldBased(clip, value=%1)").arg(p.value("order") == "上场优先" ? 2 : p.value("order") == "下场优先" ? 1 : 0);
    if (id == "fields") return QString("clip = core.std.%1(clip, tff=%2)").arg(mode, booleanValue(p, "tff"));
    if (id == "bob")
        return QString("clip = core.resize.Bob(clip, filter='%1', tff=%2)").arg(p.value("kernel").toString().toLower(), booleanValue(p, "tff"));
    if (id == "levels")
        return QString("_unit = (1 if clip.format.sample_type == vs.FLOAT else (1 << clip.format.bits_per_sample) - 1) / 255\n"
                       "clip = core.std.Levels(clip, min_in=%1*_unit, max_in=%2*_unit, gamma=%3, min_out=%4*_unit, max_out=%5*_unit, planes=0 if clip.format.color_family == vs.YUV else None)")
            .arg(number(p, "low"), number(p, "high"), realNumber(p, "gamma"), number(p, "out_low"), number(p, "out_high"));
    if (id == "gray")
        return "if clip.format.color_family == vs.RGB:\n    clip = core.resize.Point(clip, format=clip.format.replace(color_family=vs.GRAY).id, matrix_s='709')\n"
               "else:\n    clip = core.std.ShufflePlanes(clip, 0, vs.GRAY)";
    if (id == "invert") return "clip = core.std.Invert(clip)";
    if (id == "binarize") return "clip = core.std.Binarize(clip)";
    if (id == "edges") return QString("clip = core.std.%1(clip, scale=%2)").arg(mode, realNumber(p, "scale"));
    if (id == "box_blur")
        return QString("clip = core.std.BoxBlur(clip, hradius=%1, vradius=%1, hpasses=%2, vpasses=%2)").arg(number(p, "radius"), number(p, "passes"));
    if (id == "convolution")
        return QString("clip = core.std.Convolution(clip, matrix=[%1])").arg(
            mode == "锐化" ? "0,-1,0,-1,5,-1,0,-1,0" : mode == "均值" ? "1,1,1,1,1,1,1,1,1" : "1,2,1,2,4,2,1,2,1");
    if (id == "plane_stats") return "clip = core.std.PlaneStats(clip)";
    if (id == "scene_detect") return QString("clip = core.misc.SCDetect(clip, threshold=%1)").arg(realNumber(p, "threshold"));
    if (id == "frame_info") return QString("clip = core.text.%1(clip)").arg(mode);
    if (node.definitionId == "transpose")
        return QStringLiteral("clip = core.std.Transpose(clip)");
    if (node.definitionId == "assume_fps")
        return QString("clip = core.std.AssumeFPS(clip, fpsnum=%1, fpsden=%2)")
            .arg(number(p, "fpsnum"), number(p, "fpsden"));
    if (node.definitionId == "depth") {
        const int dmode = p.value("dmode_ordered").toBool() ? 1 : 3;
        return QString("clip = core.fmtc.bitdepth(clip, bits=%1, dmode=%2" + extra + ")")
            .arg(p.value("bits").toString()).arg(dmode);
    }
    if (node.definitionId == "resize") {
        const QString kernel = p.value("kernel").toString();
        const QString suffix = kernel == "Lanczos" ? QString(", filter_param_a=%1").arg(number(p, "taps")) : QString();
        const bool useGpu = p.value("gpu_resize").toBool();
        const auto resized = QString("core.resize.%1(%2, width=%3, height=%4%5)")
            .arg(kernel, useGpu ? "core.std.GPUUpload(clip)" : "clip", number(p, "width"), number(p, "height"), suffix);
        return useGpu ? "clip = core.std.GPUDownload(" + resized + ")" : "clip = " + resized;
    }
    if(node.definitionId=="ncnn_still")return QString("clip = _vsr_ncnn(clip, globals().get('_vsr_directory', %1), %2, %3)").arg(VpyScriptBuilder::pythonString(QCoreApplication::applicationDirPath()),VpyScriptBuilder::pythonString(p.value("model").toString()),number(p,"gpu"));
    if (FilterCatalog::isShader(node.definitionId)) {
        const bool regional = node.definitionId == "anime4k_region";
        const double scale = std::clamp(p.value("scale").toString().section(QChar(0x00d7), 0, 0).toDouble(), .5, 4.0);
        QString dimensions=QString("width=max(2, int(clip.width * %1)), height=max(2, int(clip.height * %1))").arg(scale);
        if(!regional && p.value("output_mode").toString()=="指定分辨率"){
            const int width=std::clamp(p.value("width",1920).toInt(),2,65536),height=std::clamp(p.value("height",1080).toInt(),2,65536);
            dimensions=QString("width=%1, height=%2").arg(width).arg(height);
            if(p.value("keep_aspect",true).toBool())dimensions=p.value("dimension_axis","width").toString()=="height"
                ?QString("width=max(2, int(%1 * clip.width / clip.height + 0.5)), height=%1").arg(height)
                :QString("width=%1, height=max(2, int(%1 * clip.height / clip.width + 0.5))").arg(width);
        }
        const QString shader = QString("if clip.format.color_family != vs.YUV: clip = core.resize.Bicubic(clip, format=vs.YUV444P16, **({'matrix': _vsr_matrix(clip)} if clip.format.color_family == vs.RGB else {}))\n"
                       "if clip.format.bits_per_sample != 16 or clip.format.sample_type != vs.INTEGER: clip = core.resize.Point(clip, format=clip.format.replace(bits_per_sample=16, sample_type=vs.INTEGER))\n"
                       "_shader_path = %1\n"
                       "if os.path.isfile(_shader_path):\n"
                       "    with open(_shader_path, encoding='utf-8') as _shader_file: _shader_text = _shader_file.read().lstrip('\\ufeff')\n"
                       "else:\n"
                       "    import subprocess as _shader_process, sys as _shader_sys\n"
                       "    _shader_root = os.path.dirname(_shader_path)\n"
                       "    while not os.path.isfile(os.path.join(_shader_root, 'mpv-shaders.7z')):\n"
                       "        _shader_parent = os.path.dirname(_shader_root)\n"
                       "        if _shader_parent == _shader_root: raise FileNotFoundError(_shader_path)\n"
                       "        _shader_root = _shader_parent\n"
                       "    _shader_archive = os.path.join(_shader_root, 'mpv-shaders.7z')\n"
                       "    _shader_member = os.path.relpath(_shader_path, _shader_root).replace('\\\\', '/')\n"
                       "    _shader_key = (_shader_archive, _shader_member, os.stat(_shader_archive).st_mtime_ns)\n"
                       "    _shader_cached = getattr(_shader_sys, '_vsr_last_shader', (None, None))\n"
                       "    if _shader_cached[0] != _shader_key:\n"
                       "        _shader_tool = os.path.join(_shader_root, '..', 'tools', '7z', '7z.exe')\n"
                       "        _shader_text = _shader_process.check_output([_shader_tool, 'x', '-so', '-bd', '-bsp0', '-spd', _shader_archive, _shader_member], creationflags=0x08000000).decode('utf-8').lstrip('\\ufeff')\n"
                       "        _shader_sys._vsr_last_shader = (_shader_key, _shader_text)\n"
                       "    else: _shader_text = _shader_cached[1]\n"
                       "if os.path.basename(_shader_path).lower().startswith('openngu-'):\n"
                       "    _shader_text = '//!HOOK'.join(b.replace('//!BIND HOOKED\\n', '').replace('HOOKED', 'MAIN') if b.startswith(' MAIN\\n') and '//!BIND MAIN\\n' in b and '//!BIND HOOKED\\n' in b else b for b in _shader_text.split('//!HOOK'))\n"
                       "clip = getattr(core, 'vsrplacebo', core.placebo).Shader(clip, shader_s=_shader_text, %2)")
            .arg((p.value("mode").toString() == QStringLiteral("自定义 GLSL") || !p.value("shader").toString().isEmpty()
                 ? VpyScriptBuilder::pythonString(p.value("shader").toString())
                 : QString("os.path.join(globals().get('_vsr_directory', %1), 'shaders', %2)")
                     .arg(VpyScriptBuilder::pythonString(QCoreApplication::applicationDirPath()), VpyScriptBuilder::pythonString(p.value("mode").toString()=="anime4k-v4-a.glsl" ? QString("anime4k-mode-a.glsl") : p.value("mode").toString())))).arg(dimensions);
        if (!regional) return shader;
        return QStringLiteral("_vsr_shader_input = clip\n") + shader + QStringLiteral(
            "\nclip = core.resize.Lanczos(clip, width=_vsr_shader_input.width, height=_vsr_shader_input.height,"
            " format=_vsr_shader_input.format.id, filter_param_a=3, **({'matrix_in': _vsr_matrix(_vsr_shader_input)}"
            " if _vsr_shader_input.format.color_family == vs.RGB else {}))"
            "\nclip = core.std.CopyFrameProps(clip, _vsr_shader_input)");
    }
    if (node.definitionId == "qtgmc" || node.definitionId == "smdegrain") {
        const auto prepare=QStringLiteral("import havsfunc as haf\nclip = core.resize.Point(clip, format=vs.YUV444P16, **({'matrix': _vsr_matrix(clip)} if clip.format.color_family == vs.RGB else {}))\n");
        if(node.definitionId=="qtgmc")return prepare+QString("clip = core.std.SetFrameProps(clip, _FieldBased=%1)\nclip = haf.QTGMC(clip, Preset=%2, TFF=%3, FPSDivisor=%4)").arg(p.value("tff").toBool()?2:1).arg(VpyScriptBuilder::pythonString(p.value("preset").toString()),booleanValue(p,"tff")).arg(p.value("half_rate").toBool()?2:1);
        return prepare+QString("clip = haf.SMDegrain(clip, tr=%1, thSAD=%2, chroma=%3" + extra + ")").arg(number(p,"radius"),number(p,"threshold"),booleanValue(p,"chroma"));
    }
    if(node.definitionId=="bm3d")return QString("clip = core.resize.Point(clip, format=vs.YUV444P16, **({'matrix': _vsr_matrix(clip)} if clip.format.color_family == vs.RGB else {}))\n_bm3d_source = clip\nclip = core.bm3d.Basic(clip, sigma=[%1]*3, profile=%2)\n%3").arg(realNumber(p,"sigma"),VpyScriptBuilder::pythonString(p.value("profile").toString()),p.value("refine").toBool()?QString("clip = core.bm3d.Final(_bm3d_source, ref=clip, sigma=[%1]*3, profile=%2)").arg(realNumber(p,"sigma"),VpyScriptBuilder::pythonString(p.value("profile").toString())):QString());
    if(node.definitionId=="fft3d")return QString("clip = core.fft3dfilter.FFT3DFilter(clip, sigma=%1, bt=%2" + extra + ")").arg(realNumber(p,"sigma"),number(p,"temporal"));
    if (node.definitionId == "remove_grain")
        return QString("clip = core.rgvs.RemoveGrain(clip, mode=%1)").arg(number(p, "mode"));
    if (node.definitionId == "bilateral")
        return QString("clip = core.vszip.Bilateral(clip, sigmaS=%1, sigmaR=%2" + extra + ")")
            .arg(realNumber(p, "sigmaS"), realNumber(p, "sigmaR"));
    if (node.definitionId == "nlmeans")
        return QString("clip = core.nlm_ispc.NLMeans(clip, d=%1, wmode=%2, h=%3" + extra + ")")
            .arg(number(p, "d"), number(p, "wmode"), number(p, "h"));
    if (node.definitionId == "ttempsmooth")
        return QString("clip = core.zsmooth.TTempSmooth(clip, maxr=%1, thresh=[%2, %3, %3], mdiff=[%4, %5, %5], strength=%6, " + fallback("scthresh", "scthresh=0.0, ") + "fp=%7" + extra + ")")
            .arg(number(p, "maxr"), number(p, "thresh_y"), number(p, "thresh_c"), number(p, "mdiff_y"),
                 number(p, "mdiff_c"), number(p, "strength"), booleanValue(p, "fp"));
    if (id == "neo_f3kdb" || id == "xclean_deband") {
        QString options;
        if (id == "xclean_deband") {
            const bool chroma = p.value("chroma").toBool();
            options = QString("range=16, preset='%1', grainy=max(clip.height, clip.width//4*3)//15, grainc=%2")
                .arg(chroma ? "high" : "luma", chroma ? "max(clip.height, clip.width//4*3)//16" : "0");
        } else {
            options = QString("range=%1, y=%2, cb=%3, cr=%3, grainy=%4, grainc=%4, sample_mode=%5, dynamic_grain=%6")
                .arg(number(p, "range"), number(p, "y"), number(p, "c"), number(p, "grain"), number(p, "sample"), booleanValue(p, "dynamic"));
        }
        return QString("if not hasattr(core.avs, 'neo_f3kdb'):\n"
                       "    core.avs.LoadPlugin(os.path.join(os.path.dirname(vs.__file__), 'avs', 'neo-f3kdb.dll'))\n"
                       "_db = core.avs.neo_f3kdb(clip, %1)\nclip = core.std.CopyFrameProps(_db, clip)").arg(options);
    }
    if (id == "placebo_deband") {
        const bool jet = p.value("jet").toBool();
        return QString("_fmt = clip.format\n"
                       "if _fmt.bits_per_sample not in (8, 16, 32):\n    clip = core.resize.Point(clip, format=_fmt.replace(bits_per_sample=16).id)\n"
                       "%1(clip, iterations=%2, %3=%4, radius=%5, grain=%6" + (jet ? QString() : extra) + ")\n"
                       "if clip.format.id != _fmt.id:\n    clip = core.resize.Point(clip, format=_fmt.id, dither_type='error_diffusion')")
            .arg(jet ? "import vsdeband\nclip = vsdeband.placebo_deband" : "clip = core.placebo.Deband",
                 number(p, "iterations"), jet ? "thr" : "threshold", realNumber(p, "threshold"), realNumber(p, "radius"), realNumber(p, "grain"));
    }
    if (id == "nrdb")
        return QString("import NRDB\nclip = NRDB.NRDB(clip, nr='core.fft3dfilter.FFT3DFilter({clip}, sigma=%1, planes=0, bt=1)', "
                       "deband='core.vszip.Deband({clip}, range=%2, thr=[%3/255,0,0], grain=0)')")
            .arg(realNumber(p, "sigma"), number(p, "range"), number(p, "y"));
    if (id == "jet_deband")
        return QString("import vsdeband\nclip = vsdeband.%1(clip, radius=%2, thr=%3)").arg(mode, number(p, "range"), number(p, "threshold"));
    if (id == "deband_mask")
        return QString("import vsdeband\nclip = vsdeband.deband_detail_mask(clip, sigma=%1)").arg(realNumber(p, "sigma"));
    if (id == "cambi")
        return QString("_score = core.cambi.Cambi(core.resize.Point(clip, format=vs.YUV420P10, **({'matrix_s':'709'} if clip.format.color_family == vs.RGB else {})))\n"
                       "clip = core.std.CopyFrameProps(clip, _score, props=['CAMBI'])%1")
            .arg(p.value("show").toBool() ? "\nclip = core.text.FrameProps(clip, props=['CAMBI'])" : "");
    if (node.definitionId == "deband")
        return QString("clip = core.vszip.Deband(clip, range=%1, thr=[%2 / 255.0, %3 / 255.0, %4 / 255.0], grain=[%5 / 255.0, %6 / 255.0]" + extra + ")\n"
                       "clip = core.fmtc.bitdepth(clip, bits=%7, dmode=3)")
            .arg(number(p, "range"), number(p, "y"), number(p, "cb"), number(p, "cr"),
                 number(p, "grainy"), number(p, "grainc"), p.value("output_depth").toString());
    if (node.definitionId == "deblock")
        return QString("clip = core.deblock.Deblock(clip, quant=%1, aoffset=%2, boffset=%3" + extra + ")")
            .arg(number(p, "quant"), number(p, "aoffset"), number(p, "boffset"));
    if (node.definitionId == "dering")
        return QString("_blur = core.std.Convolution(clip, matrix=[1,2,1,2,4,2,1,2,1])\n"
                       "_lo = core.std.Minimum(_blur)\n_hi = core.std.Maximum(_blur)\n"
                       "_limited = core.std.Expr([clip, _lo, _hi], expr='x y max z min')\n"
                       "clip = core.std.Merge(clip, _limited, weight=%1)").arg(realNumber(p, "strength"));
    if (node.definitionId == "thin_edges")
        return QString("_thin = core.std.Maximum(clip, planes=[0])\n"
                       "clip = core.std.Merge(clip, _thin, weight=[%1, 0, 0] if clip.format.num_planes == 3 else [%1])")
            .arg(realNumber(p, "strength"));
    if (node.definitionId == "sharpen_edges" || node.definitionId == "crispen_edges" || node.definitionId == "enhance_detail") {
        if(gpu) return QString("clip = _vsr_sharpen(clip, %1, %2, %3)").arg(VpyScriptBuilder::pythonString(node.definitionId),realNumber(p,"strength"),p.contains("threshold")?realNumber(p,"threshold"):QStringLiteral("0"));
        QString expression;
        if (node.definitionId == "sharpen_edges")
            expression = QString("x y - abs %1 {scale} * > x x y - %2 * + x ?")
                .arg(realNumber(p, "threshold"), realNumber(p, "strength"));
        else if (node.definitionId == "crispen_edges")
            expression = QString("x x y - %1 * +").arg(realNumber(p, "strength"));
        else
            expression = QString("x x y - y z - 0.5 * + %1 * +").arg(realNumber(p, "strength"));
        const QString matrix = node.definitionId == "crispen_edges"
            ? QStringLiteral("[0,1,0,1,4,1,0,1,0]") : QStringLiteral("[1,2,1,2,4,2,1,2,1]");
        const bool detail = node.definitionId == "enhance_detail";
        return QString("_blur = core.std.Convolution(clip, matrix=%1, planes=[0])\n"
                       "%3"
                       "_scale = 1 / 255 if clip.format.sample_type == vs.FLOAT else (1 << max(0, clip.format.bits_per_sample - 8))\n"
                       "_expr = %2.replace('{scale}', str(_scale))\n"
                       "_sharp = core.std.Expr(%4, expr=[_expr, '', ''] if clip.format.num_planes == 3 else [_expr])\n"
                       "_lo = core.std.Minimum(clip, planes=[0])\n_hi = core.std.Maximum(clip, planes=[0])\n"
                       "clip = core.std.Expr([_sharp, _lo, _hi], expr=['x y max z min', '', ''] if clip.format.num_planes == 3 else ['x y max z min'])")
            .arg(matrix, VpyScriptBuilder::pythonString(expression),
                 detail ? QStringLiteral("_wide = core.std.Convolution(_blur, matrix=[1,2,1,2,4,2,1,2,1], planes=[0])\n") : QString(),
                 detail ? QStringLiteral("[clip, _blur, _wide]") : QStringLiteral("[clip, _blur]"));
    }
    if (node.definitionId == "cas")
        return QString("clip = core.cas.CAS(clip, sharpness=%1" + extra + ")").arg(realNumber(p, "sharpness"));
    if (node.definitionId == "znedi3")
        return QString("clip = core.znedi3.nnedi3(clip, field=%1, dh=%2, nsize=%3, nns=%4, qual=%5, pscrn=%6" + extra + ")%7")
            .arg(interpolationField(p), interpolationDoubleHeight(p), choiceNumber(p, "nsize"),
                 choiceNumber(p, "nns"), choiceNumber(p, "qual"), choiceNumber(p, "pscrn"),
                 preserveDoubleHeightAspect(p));
    if (node.definitionId == "eedi3")
        return QString("clip = core.eedi3m.EEDI3(clip, field=%1, dh=%2, alpha=%3, beta=%4, gamma=%5, nrad=%6, mdis=%7" + extra + ")%8")
            .arg(interpolationField(p), interpolationDoubleHeight(p), realNumber(p, "alpha"), realNumber(p, "beta"),
                 realNumber(p, "gamma"), number(p, "nrad"), number(p, "mdis"), preserveDoubleHeightAspect(p));
    if (node.definitionId == "sangnom")
        return QString("clip = core.sangnom.SangNom(clip, order=%1, dh=%2, aa=[%3, %4, %4]" + extra + ")%5")
            .arg(choiceNumber(p, "order"), booleanValue(p, "dh"), number(p, "aa_y"), number(p, "aa_c"),
                 p.value("dh").toBool()
                    ? QStringLiteral("\nclip = core.resize.Spline36(clip, width=clip.width * 2, height=clip.height)")
                    : QString());
    if (node.definitionId == "bwdif")
        return QString("clip = core.bwdif.Bwdif(clip, field=%1" + extra + ")").arg(choiceNumber(p, "field"));
    if (node.definitionId == "vivtc")
        return QString("clip = core.vivtc.VFM(clip, order=%1, field=2, mode=%2, mchroma=%3, cthresh=%4, mi=%5)\n"
                       "clip = core.vivtc.VDecimate(clip, cycle=%6, dupthresh=%7)")
            .arg(choiceNumber(p, "order"), choiceNumber(p, "mode"), booleanValue(p, "mchroma"),
                 number(p, "cthresh"), number(p, "mi"), number(p, "cycle"), realNumber(p, "dupthresh"));
    if (node.definitionId == "temporal_median")
        return QString("clip = core.zsmooth.TemporalMedian(clip, radius=%1" + fallback("scenechange", ", scenechange=True") + extra + ")").arg(number(p,"radius"));
    if (node.definitionId == "flux_t")
        return QString("clip = core.zsmooth.FluxSmoothT(clip, temporal_threshold=[%1]" + fallback("scalep", ", scalep=True") + extra + ")").arg(realNumber(p,"threshold"));
    if (node.definitionId == "flux_st")
        return QString("clip = core.zsmooth.FluxSmoothST(clip, temporal_threshold=[%1], spatial_threshold=[%2]" + fallback("scalep", ", scalep=True") + extra + ")").arg(realNumber(p,"temporal"),realNumber(p,"spatial"));
    if (node.definitionId == "smart_median")
        return QString("clip = core.zsmooth.SmartMedian(clip, radius=[%1], threshold=[%2]" + fallback("scalep", ", scalep=True") + extra + ")").arg(number(p,"radius"),realNumber(p,"threshold"));
    if (node.definitionId == "iq_mean")
        return QString("clip = core.zsmooth.InterQuartileMean(clip, radius=[%1]" + extra + ")").arg(number(p,"radius"));
    if (node.definitionId == "degrain_median")
        return QString("clip = core.zsmooth.DegrainMedian(clip, limit=[%1], mode=[%2]" + fallback("scalep", ", scalep=True") + extra + ")").arg(realNumber(p,"limit"),number(p,"mode"));
    if (node.definitionId == "cnr4")
        return QString("clip = core.zsmooth.Cnr4(clip, radius=%1, str=[0,%2,%2])").arg(number(p,"radius"),number(p,"strength"));
    if (node.definitionId == "ccd")
        return QString("_ccd_matrix = _vsr_matrix(clip)\n"
                       "clip = core.resize.Bicubic(clip, format=vs.RGBS, **({'matrix_in': _ccd_matrix} if clip.format.color_family == vs.YUV else {}))\n"
                       "clip = core.zsmooth.CCD(clip, threshold=%1, temporal_radius=%2, scale=max(1.0, clip.height / 240.0))\n"
                       "clip = core.resize.Bicubic(clip, format=vs.YUV444P16, matrix=_ccd_matrix)").arg(realNumber(p,"threshold"),number(p,"radius"));
    if (node.definitionId == "dct_filter")
        return QString("clip = core.zsmooth.DCTFilter(clip, factors=[1,1,1,1,1,%1,%1,%1]" + extra + ")").arg(realNumber(p,"high"));
    if (node.definitionId == "temporal_soften")
        return QString("clip = core.zsmooth.TemporalSoften(clip, radius=%1, threshold=[%2]" + fallback("scenechange", ", scenechange=0") + fallback("scalep", ", scalep=True") + extra + ")").arg(number(p,"radius"),realNumber(p,"threshold"));
    if (node.definitionId == "vertical_cleaner")
        return QString("clip = core.zsmooth.VerticalCleaner(clip, mode=[%1])").arg(choiceNumber(p,"mode"));
    if (node.definitionId == "clahe")
        return QString("_clahe_src = core.resize.Point(clip, format=vs.YUV444P8)\n"
                       "_clahe_y = core.std.ShufflePlanes(_clahe_src, planes=0, colorfamily=vs.GRAY)\n"
                       "_clahe_y = core.vszip.CLAHE(_clahe_y, limit=%1, tiles=[%2,%2])\n"
                       "clip = core.std.ShufflePlanes([_clahe_y,_clahe_src], planes=[0,1,2], colorfamily=vs.YUV)").arg(number(p,"limit"),number(p,"tiles"));
    if (node.definitionId == "descale")
        return QString("_descale_y = core.std.ShufflePlanes(clip, planes=0, colorfamily=vs.GRAY)\n"
                       "_descale_y = core.resize.Point(_descale_y, format=vs.GRAYS)\n"
                       "_descale_y = core.descale.%1(_descale_y, width=%2, height=%3)\n"
                       "_descale_y = core.resize.Point(_descale_y, format=vs.GRAY16)\n"
                       "_descale_uv = core.resize.Spline36(clip, width=%2, height=%3, format=vs.YUV444P16)\n"
                       "clip = core.std.ShufflePlanes([_descale_y,_descale_uv], planes=[0,1,2], colorfamily=vs.YUV)").arg(p.value("kernel").toString(),number(p,"width"),number(p,"height"));
    if (node.definitionId == "mvtools")
        return QString("clip = _vsr_mvtools(clip, block=%1, pel=%2, overlap=%3, chroma=%4, searchparam=%5, blend=%6, scale=%7)")
            .arg(p.value("block").toString(), p.value("pel").toString(), booleanValue(p,"overlap"),
                 booleanValue(p,"chroma"), number(p,"searchparam"), booleanValue(p,"blend"))
            .arg(qMax(1, choiceCode(p,"inference_scale")));
    if (node.definitionId == "rife")
        return QString("_model = os.path.join(os.path.dirname(vs.__file__), 'plugins', 'models', %1)\n"
                       "clip = _vsr_rife(clip, model=_model, factor=%2, gpu=%3, threads=%4, scene=%5, scale=%6)")
            .arg(VpyScriptBuilder::pythonString(p.value("model").toString()=="4.26 Heavy"?"rife-v4.26-heavy":"rife-v4.26"),
                 number(p,"factor"),number(p,"gpu"),number(p,"threads"),booleanValue(p,"scene"))
            .arg(qMax(1, choiceCode(p,"inference_scale")));
    if (node.definitionId == "grain_add")
        return QString("clip = core.grain.Add(clip, var=%1, constant=%2" + extra + ")")
            .arg(realNumber(p, "var"), booleanValue(p, "constant"));
    if (node.definitionId == "color_range") {
        const bool full = p.value("output") == "PC";
        const auto tag = [](bool pc) {
            return QString("clip = core.std.SetFrameProps(clip, _Range=vs.RANGE_%1)").arg(pc ? "FULL" : "LIMITED");
        };
        const auto mapping = p.value("mapping").toString();
        if (mapping == "仅改标记") return tag(full);
        if (mapping == "硬限幅") {
            return QStringLiteral(R"PY(_fmt = clip.format
if _fmt.sample_type == vs.FLOAT or %1:
    _float = _fmt.sample_type == vs.FLOAT
    _scale = 1 / 255 if _float else 2 ** (_fmt.bits_per_sample - 8)
    _lo, _hi = (0, 1) if %2 else (16 * _scale, 235 * _scale)
    _uv = 0.5 if %2 else 112 * _scale
    _center = 0 if _float else 128 * _scale
    if _fmt.color_family == vs.YUV:
        clip = core.std.Limiter(clip, min=[_lo] + [_center - _uv]*2, max=[_hi] + [_center + _uv]*2)
    else:
        clip = core.std.Limiter(clip, min=_lo, max=_hi)
%3)PY").arg(full ? "False" : "True", full ? "True" : "False", tag(full));
        }
        const auto input = p.value("input").toString();
        const QMap<QString, QString> dithers{{"有序", "ordered"}, {"随机", "random"}, {"误差扩散", "error_diffusion"}};
        // zimg normalizes floating-point samples regardless of the range flag.
        return (input == "自动" ? QString() : tag(input == "PC") + '\n') +
            QStringLiteral(R"PY(if clip.format.sample_type == vs.INTEGER:
    clip = core.resize.Point(clip, range_s='%1', dither_type='%2')
else:
    _y = '%3'
    _uv = '%4'
    _expr = [_y, _uv, _uv] if clip.format.color_family == vs.YUV else [_y]
    _mapped = core.std.Expr(clip, expr=_expr)
    clip = core.std.FrameEval(clip, lambda n, f, src=clip, dst=_mapped:
        src if f.props.get('_Range', vs.RANGE_FULL) == vs.RANGE_%5 else dst, prop_src=clip)
    %6)PY").arg(full ? "full" : "limited", dithers.value(p.value("dither").toString(), "none"),
                full ? "x 255 * 16 - 219 / 0 max 1 min" : "x 219 * 16 + 255 /",
                full ? "x 255 * 224 / -0.5 max 0.5 min" : "x 224 * 255 /",
                full ? "FULL" : "LIMITED", tag(full));
    }
    if (node.definitionId == "cube_lut") {
        const auto path = p.value("file").toString();
        const bool p3 = p.value("manual_space").toBool()
            ? p.value("space").toString() == "Display P3 SDR"
            : cubeUsesDisplayP3(QDir(QCoreApplication::applicationDirPath()).absoluteFilePath(path));
        return QString("clip = _vsr_cube(clip, %1, %2)")
            .arg(VpyScriptBuilder::pythonString(path), p3 ? "12" : "1");
    }
    return {};
}

}

QString VpyScriptBuilder::cubeHelper()
{
    return QStringLiteral(R"PY(
def _vsr_cube(c, path, lut_primaries):
    import os
    import vapoursynth as vs
    core = vs.core
    root = globals().get('_vsr_directory', %1)
    if path and not os.path.isabs(path):
        path = os.path.join(root, path)
    if not path.lower().endswith('.cube') or not os.path.isfile(path):
        raise ValueError('Select a local .cube file')
    if os.path.getsize(path) > 32 * 1024 * 1024:
        raise ValueError('Cube LUT exceeds 32 MiB')
    if not hasattr(core, 'vsrsource'):
        core.std.LoadPlugin(path=os.path.join(root, 'vsr-source.dll'))
    if c.format is None:
        raise ValueError('Cube requires a constant video format')
    with c.get_frame(0) as frame:
        props = frame.props
        p = props.get('_Primaries', 2)
        t = props.get('_Transfer', 2)
        m = props.get('_Matrix', 2)
        rng = props.get('_ColorRange', 2)
    if t in (16, 18):
        raise ValueError('SDR Cube LUT requires SDR input')
    p = 1 if p in (0, 2) else p
    t = (13 if c.format.color_family == vs.RGB else 1) if t in (0, 2) else t
    is_yuv = c.format.color_family == vs.YUV
    if is_yuv and m in (0, 2):
        m = 9 if p == 9 else 1
    rng = rng if rng in (0, 1) else (1 if is_yuv else 0)
    source = core.resize.Bicubic(c, format=vs.RGBS, primaries_in=p, transfer_in=t, range_in=rng,
        primaries=lut_primaries, transfer=13, range=0, **({'matrix_in': m} if is_yuv else {}))
    graded = core.vsrsource.Cube(source, file=path)
    return core.resize.Bicubic(graded, format=c.format.id, primaries_in=lut_primaries, transfer_in=13,
        range_in=0, primaries=p, transfer=t, range=rng, **({'matrix': m} if is_yuv else {}))
)PY").arg(pythonString(QCoreApplication::applicationDirPath()));
}

ScriptBuildResult VpyScriptBuilder::build(const QString &sourcePath, SourceFilter sourceFilter,
                                          const FilterGraph &graph)
{
    ScriptBuildResult result;
    if (sourcePath.trimmed().isEmpty()) {
        result.errors.append(QStringLiteral("尚未选择源视频。"));
        return result;
    }
    // Bundled FFMS2 and L-SMASH do not expose still JPEG XL as a video track.
    if (QFileInfo(sourcePath).suffix().compare("jxl", Qt::CaseInsensitive) == 0)
        sourceFilter = SourceFilter::Native;

    QSet<QString> namespaces;
    namespaces.insert(sourceFilter == SourceFilter::Native ? QStringLiteral("vsrsource") :
                      sourceFilter == SourceFilter::Lsmas ? QStringLiteral("lsmas") : QStringLiteral("ffms2"));

    QStringList body;
    body << QStringLiteral("# Generated by VS Renderer. Edit the graph instead of this cache file.")
         << QStringLiteral("import vapoursynth as vs\nimport os")
         << QStringLiteral("_vsr_color_dll = os.path.abspath(os.path.join(os.path.dirname(vs.__file__), '../../../../../color/v3_placebo-360.dll'))\n"
                           "if os.name == 'nt' and os.path.isfile(_vsr_color_dll):\n"
                           "    import ctypes\n"
                           "    _vsr_color_lib = ctypes.WinDLL(_vsr_color_dll)\n"
                           "    _vsr_planar = os.path.join(os.path.dirname(vs.__file__), 'plugins', 'vsrplacebo.dll')\n"
                           "    if os.path.isfile(_vsr_planar) and not hasattr(vs.core, 'vsrplacebo'):\n"
                           "        vs.core.std.LoadPlugin(_vsr_planar)")
         << QStringLiteral("core = vs.core")
         << QString();

    const QString path = QString("globals().get('_vsr_source', %1)").arg(pythonString(sourcePath));
    if (sourceFilter == SourceFilter::Native) {
        body << QStringLiteral("# Native source indexes every decoded frame once; unsupported formats raise an error.")
             << QStringLiteral("if not hasattr(core, 'vsrsource'):")
             << QString("    _vsr_source_plugin = os.path.join(globals().get('_vsr_directory', %1), 'vsr-source.dll')")
                    .arg(pythonString(QCoreApplication::applicationDirPath()))
             << QStringLiteral("    if not os.path.isfile(_vsr_source_plugin): raise RuntimeError('3FP native VS source plugin is missing: ' + _vsr_source_plugin)")
             << QStringLiteral("    core.std.LoadPlugin(path=_vsr_source_plugin)")
             << QString("src = core.vsrsource.Source(source=%1)").arg(path);
    } else if (sourceFilter == SourceFilter::Lsmas)
        body << QString("src = core.lsmas.LWLibavSource(source=%1, cache=0)").arg(path);
    else
        body << QString("src = core.ffms2.Source(source=%1, cache=False)").arg(path);
    body << QStringLiteral(
        "def _vsr_scene_detect(c):\n"
        "    nxt = c[1:] + c[-1] if c.num_frames > 1 else c\n"
        "    prv = c[0] + c[:-1] if c.num_frames > 1 else c\n"
        "    next_stats = core.std.PlaneStats(c, nxt, prop='Next')\n"
        "    prev_stats = core.std.PlaneStats(c, prv, prop='Prev')\n"
        "    def mark(n, f):\n"
        "        out = f[0].copy()\n"
        "        out.props['_SceneChangeNext'] = int(f[1].props['NextDiff'] > 0.1)\n"
        "        out.props['_SceneChangePrev'] = int(f[2].props['PrevDiff'] > 0.1)\n"
        "        return out\n"
        "    return core.std.ModifyFrame(c, clips=[c, next_stats, prev_stats], selector=mark)\n");
    if (std::any_of(graph.nodes().cbegin(), graph.nodes().cend(), [](const FilterNode &node) {
        return node.enabled && (FilterCatalog::isShader(node.definitionId) || node.definitionId == "ccd" ||
                               node.definitionId == "rife" || node.definitionId == "mvtools" || node.definitionId == "qtgmc" || node.definitionId == "smdegrain" || node.definitionId == "bm3d");
    })) body << QStringLiteral(R"PY(
def _vsr_matrix(c):
    props = c.get_frame(0).props
    matrix = props.get('_Matrix', 2)
    if matrix in (1, 4, 5, 6, 7, 9, 10, 14):
        return matrix
    primaries = props.get('_Primaries', 2)
    return 9 if primaries == 9 else 5 if primaries == 5 else 6 if primaries in (6, 7) else 1
)PY");
    body << QStringLiteral("clip = src");
    if (std::any_of(graph.nodes().cbegin(), graph.nodes().cend(), [](const FilterNode &node) {
        return node.enabled && node.definitionId == "cube_lut";
    })) body << cubeHelper();

    const bool hasInterpolation = std::any_of(graph.nodes().cbegin(), graph.nodes().cend(), [](const FilterNode &node) {
        return node.enabled && (node.definitionId == "rife" || node.definitionId == "mvtools" || node.definitionId == "qtgmc" || node.definitionId == "smdegrain" || node.definitionId == "bm3d");
    });
    if (hasInterpolation)
        body << QStringLiteral(R"PY(
def _vsr_mvtools(c, block, pel, overlap, chroma, searchparam, blend, scale=1):
    if c.format is None or c.fps_num <= 0:
        raise ValueError('MVTools requires constant format and frame rate')
    if c.format.color_family not in (vs.YUV, vs.GRAY) or c.format.sample_type != vs.INTEGER:
        c = core.resize.Bicubic(c, format=vs.YUV444P16,
                                **({'matrix': _vsr_matrix(c)} if c.format.color_family == vs.RGB else {}))
    if c.num_frames == 1:
        return core.std.Interleave([c, c])
    work = c
    if scale > 1:
        work = core.resize.Bicubic(c, width=max(64, ((c.width + scale - 1) // scale + 1) // 2 * 2),
                                   height=max(64, ((c.height + scale - 1) // scale + 1) // 2 * 2))
    work_width, work_height = work.width, work.height
    # FlowInter's vector masks need a usable block grid, including on tiny previews.
    pad_w = max(128, (work.width + block - 1) // block * block) - work.width
    pad_h = max(128, (work.height + block - 1) // block * block) - work.height
    if pad_w or pad_h:
        work = core.std.AddBorders(work, right=pad_w, bottom=pad_h)
    # FlowInter needs populated UV planes even when Analyse searches luma only.
    sup = core.mv.Super(work, pel=pel, chroma=True)
    args = dict(blksize=block, overlap=block // 2 if overlap else 0,
                search=2, searchparam=searchparam, chroma=chroma, truemotion=True)
    backward = core.mv.Analyse(sup, isb=True, **args)
    forward = core.mv.Analyse(sup, isb=False, **args)
    middle = core.mv.FlowInter(work, sup, backward, forward, time=50, blend=blend)
    if pad_w or pad_h:
        middle = core.std.CropAbs(middle, width=work_width, height=work_height)
    if scale > 1:
        middle = core.resize.Bicubic(middle, width=c.width, height=c.height)
    return core.std.Interleave([c, middle[:-1] + c[-1]])

def _vsr_rife(c, model, factor, gpu, threads, scene, scale):
    if c.format is None or c.fps_num <= 0:
        raise ValueError('RIFE requires constant format and frame rate')
    if c.num_frames == 1:
        return core.std.Interleave([c] * factor)
    w = max(32, ((c.width + scale - 1) // scale + 1) // 2 * 2) if scale > 1 else c.width
    h = max(32, ((c.height + scale - 1) // scale + 1) // 2 * 2) if scale > 1 else c.height
    rgb = core.resize.Bicubic(c, width=w, height=h, format=vs.RGBS,
                              **({'matrix_in': _vsr_matrix(c)} if c.format.color_family == vs.YUV else {}))
    generated = core.rife.RIFE(rgb, model_path=model, factor_num=factor,
                               gpu_id=gpu, gpu_thread=threads, sc=scene)
    branches = [c]
    for offset in range(1, factor):
        middle = core.std.SelectEvery(generated, cycle=factor, offsets=offset)
        middle = core.resize.Bicubic(middle, width=c.width, height=c.height, format=c.format.id,
                                     **({'matrix': _vsr_matrix(c)} if c.format.color_family == vs.YUV else {}))
        # The final source frame has no successor: hold it without a RGB round trip.
        branches.append(middle[:-1] + c[-1] if c.num_frames > 1 else c)
    return core.std.Interleave(branches)
)PY");

    int emitted = 0;
    for (const auto &node : graph.nodes()) {
        if (!node.enabled)
            continue;
        const auto *definition = FilterCatalog::find(node.definitionId);
        if (!definition) {
            result.errors.append(QString("未知滤镜节点：%1").arg(node.definitionId));
            continue;
        }
        const auto regions = FilterCatalog::supportsRegions(node.definitionId) ? activeFilterRegions(node.parameters) : QVariantList{};
        if (node.definitionId == "anime4k_region" && regions.isEmpty()) continue;
        if(FilterCatalog::isShader(node.definitionId) && QFileInfo(node.parameters.value("shader").toString()).suffix().compare("hlsl",Qt::CaseInsensitive)==0){result.errors.append(QStringLiteral("原生 HLSL 需要位于处理链末尾并启用原生预览；VapourSynth 编码导出请选择 GLSL。"));continue;}
        namespaces.insert(definition->pluginNamespace);
        if (node.definitionId == "color_range" && node.parameters.value("mapping") == "线性映射")
            namespaces.insert("resize");
        if(node.definitionId=="qtgmc"){namespaces.insert("znedi3");namespaces.insert("rgvs");namespaces.insert("misc");}
        if(node.definitionId=="sharpen_edges" || node.definitionId=="crispen_edges" || node.definitionId=="enhance_detail") namespaces.insert(QStringLiteral("placebo"));
        if (node.definitionId == "nrdb") namespaces.insert("vszip");
        if (node.definitionId == "jet_deband" || node.definitionId == "deband_mask") {
            namespaces.insert("akarin");
            namespaces.insert("resize2");
        }
        if (node.definitionId == QStringLiteral("deband"))
            namespaces.insert(QStringLiteral("fmtc"));
        QString line = emitNode(node);
        if (node.definitionId == "temporal_median" || node.definitionId == "cnr4" ||
            (node.definitionId == "rife" && node.parameters.value("scene").toBool()))
            line.prepend(QStringLiteral("clip = _vsr_scene_detect(clip)\n"));
        if (line.isEmpty()) {
            result.errors.append(QString("节点尚无脚本映射：%1").arg(definition->name));
            continue;
        }
        QStringList shapes;
        for (const auto &entry : regions) {
            const auto region = entry.toMap();
            QStringList fields;
            for (const auto *key : {"shape", "x1", "y1", "x2", "y2", "radius", "corner"})
                fields << QString::number(region.value(key).toInt());
            shapes << "(" + fields.join(", ") + ")";
        }
        if (!shapes.isEmpty()) {
            const auto function = QString("_vsr_local_%1").arg(emitted + 1);
            line.replace("\n", "\n    ");
            line = QString("def %1(clip):\n    %2\n    return clip\nclip = _vsr_regions(clip, %1, [%3])")
                .arg(function, line, shapes.join(", "));
        }
        body << QString() << QString("# %1. %2").arg(++emitted).arg(definition->name) << line;
        if(node.definitionId!="sharpen_edges"&&node.definitionId!="crispen_edges"&&node.definitionId!="enhance_detail")body << QString("_vsr_trace.append(%1 + ' → ' + str(clip.width) + 'x' + str(clip.height) + ' · ' + clip.format.name + ' · ' + str(clip.fps_num) + '/' + str(clip.fps_den) + ' fps')").arg(pythonString(definition->name));
    }

    body << QStringLiteral("_vsr_trace.append('VS最终输出 → ' + str(clip.width) + 'x' + str(clip.height) + ' · ' + clip.format.name)\nclip = core.std.SetFrameProp(clip, prop='_VsrTrace', data='\\n'.join(_vsr_trace))");
    body << QString() << QStringLiteral("src.set_output(1)") << QStringLiteral("clip.set_output(0)");
    result.requiredNamespaces = namespaces.values();
    result.requiredNamespaces.sort(Qt::CaseInsensitive);
    body.insert(1, QStringLiteral("_vsr_trace = []"));
    body.insert(1, QString("# Required namespaces: %1").arg(result.requiredNamespaces.join(", ")));
    result.script = body.join('\n') + '\n';
    if(result.script.contains("clip = _vsr_sharpen(")) {QFile helper(":/filters/gpu-sharpen.py");if(helper.open(QIODevice::ReadOnly))result.script.prepend(QString::fromUtf8(helper.readAll())+'\n');}
    if(result.script.contains("clip = _vsr_ncnn(")){QFile helper(":/filters/ncnn-filter.py");if(helper.open(QIODevice::ReadOnly))result.script.prepend(QString::fromUtf8(helper.readAll())+'\n');}
    if (result.script.contains("clip = _vsr_regions(") || result.script.contains("clip = _vsr_crop_box(")) {
        QFile helper(":/filters/regions.py");
        if (helper.open(QIODevice::ReadOnly)) result.script.prepend(QString::fromUtf8(helper.readAll()) + '\n');
        else result.errors << QStringLiteral("缺少局部滤镜运行资源。");
    }
    result.script = networkSource(fuseSharpen(result.script),sourcePath);
    return result;
}

ScriptBuildResult VpyScriptBuilder::buildGroups(const QString &sourcePath, SourceFilter sourceFilter,
                                               const QList<FilterTimeGroup> &groups, int selectedGroup) {
    if (selectedGroup >= groups.size() && selectedGroup >= 0) {
        ScriptBuildResult invalid;
        invalid.errors << QStringLiteral("所选时间组已移除。");
        return invalid;
    }
    if(groups.size()==1 && groups.first().startSeconds==0 && groups.first().startFrame<=0 && groups.first().script.isEmpty())return build(sourcePath,sourceFilter,groups.first().graph);
    ScriptBuildResult result=build(sourcePath,sourceFilter,FilterGraph());
    if(!result.errors.isEmpty())return result;
    if(groups.isEmpty() || (groups.first().startFrame>=0?groups.first().startFrame!=0:groups.first().startSeconds!=0)){result.errors<<QStringLiteral("第一个时间组必须从 0 秒开始。");return result;}
    result.script.remove("src.set_output(1)\n");result.script.remove("clip.set_output(0)\n");
    if(std::any_of(groups.begin(),groups.end(),[](const FilterTimeGroup &group){return !group.script.isEmpty();}))
        result.script.prepend("_vsr_directory = globals().get('_vsr_directory', "+pythonString(QCoreApplication::applicationDirPath())+")\n");
    result.timeGroup = selectedGroup >= 0 && groups.size() > 1;
    result.script+="\n_vsr_parts = []\n";
    for(int i=0;i<groups.size();++i){
        if(groups[i].startSeconds<0 || groups[i].startFrame < -1){result.errors<<QStringLiteral("时间组起点无效。");return result;}
        if(i && groups[i].startFrame>=0 && groups[i-1].startFrame>=0 && groups[i].startFrame<=groups[i-1].startFrame){result.errors<<QStringLiteral("时间组起点必须按帧递增。");return result;}
        if(i && groups[i].startFrame<0 && groups[i-1].startFrame<0 && groups[i].startSeconds<=groups[i-1].startSeconds){result.errors<<QStringLiteral("时间组起点必须递增。");return result;}
        if (selectedGroup >= 0 && i != selectedGroup) continue;
        auto part=build(sourcePath,sourceFilter,groups[i].graph);
        if(!groups[i].script.isEmpty())part.script=groups[i].script;
        result.errors+=part.errors;
        for(const auto &ns:part.requiredNamespaces)if(!result.requiredNamespaces.contains(ns))result.requiredNamespaces<<ns;
        auto lines=part.script.split('\n');
        result.script+=QString("\ndef _vsr_group_%1(_vsr_segment):\n").arg(i);
        if(!groups[i].script.isEmpty()){
            for(auto &line:lines){if(line.startsWith("src = "))line="src = _vsr_segment";if(line=="src.set_output(1)" || line=="clip.set_output(0)")line.clear();}
            result.script+="    _scope = dict(globals(), _vsr_segment=_vsr_segment)\n    exec("+pythonString(lines.join('\n'))+", _scope)\n    return _scope['clip']\n";
        }else for(auto line:lines){
            if(line.startsWith("src = "))line="src = _vsr_segment";
            if(line=="src.set_output(1)")continue;
            if(line=="clip.set_output(0)")line="return clip";
            result.script+="    "+line+'\n';
        }
        const auto boundary=[](const FilterTimeGroup &g){return g.startFrame>=0?QString::number(g.startFrame):QString("(%1 * src.fps_num + src.fps_den - 1) // src.fps_den").arg(g.startSeconds);};
        const auto begin=boundary(groups[i]);
        const auto end=i+1<groups.size()?QString("min(src.num_frames, %1)").arg(boundary(groups[i+1])):QString("src.num_frames");
        if(i+1<groups.size())result.script+=QString("if (%1) >= (%2): raise ValueError('Time groups overlap after CFR frame conversion')\n").arg(begin,boundary(groups[i+1]));
        result.script+=QString("_vsr_begin, _vsr_end = %1, %2\nif _vsr_begin < _vsr_end:\n    _vsr_parts.append(_vsr_group_%3(src[_vsr_begin:_vsr_end]))\n").arg(begin,end).arg(i);
    }
    result.script+=QStringLiteral(
        "if not _vsr_parts:\n    raise ValueError('No frames in time groups')\n"
        "_vsr_first = _vsr_parts[0]\n"
        "for _vsr_part in _vsr_parts[1:]:\n"
        "    if (_vsr_part.width, _vsr_part.height, _vsr_part.format, _vsr_part.fps) != (_vsr_first.width, _vsr_first.height, _vsr_first.format, _vsr_first.fps):\n"
        "        raise ValueError('Time groups must produce the same resolution, pixel format and FPS')\n"
        "clip = core.std.Splice(_vsr_parts, mismatch=False)\nsrc.set_output(1)\nclip.set_output(0)\n");
    if (result.timeGroup)
        result.script += QStringLiteral(
            "import sys\n"
            "print('__VSR_SEGMENT__=' + str(_vsr_begin * src.fps_den / src.fps_num)"
            " + ',' + str(clip.num_frames * clip.fps_den / clip.fps_num), file=sys.stderr, flush=True)\n");
    return result;
}

QString VpyScriptBuilder::upgradeSharpen(const QString &script,const FilterGraph &graph) {
    QString result=script;
    for(const auto &node:graph.nodes()) if(node.enabled && (node.definitionId=="sharpen_edges" || node.definitionId=="crispen_edges" || node.definitionId=="enhance_detail")) {
        const auto cpu=emitNode(node,false),gpu=emitNode(node);
        result.replace(cpu,gpu);
        if(node.definitionId!="enhance_detail") {
            auto legacy=cpu;legacy.replace("_scale =", "_wide = core.std.Convolution(_blur, matrix=[1,2,1,2,4,2,1,2,1], planes=[0])\n_scale =");legacy.replace("core.std.Expr([clip, _blur],", "core.std.Expr([clip, _blur, _wide],");result.replace(legacy,gpu);
        }
    }
    if(result!=script) {QFile helper(":/filters/gpu-sharpen.py");if(helper.open(QIODevice::ReadOnly))result.prepend(QString::fromUtf8(helper.readAll())+'\n');}
    return result.contains("def _vsr_sharpen_chain(")?fuseSharpen(result):result;
}

QString VpyScriptBuilder::networkSource(const QString &script,const QString &source) {
    const QUrl url(source);if(url.scheme()!="http" && url.scheme()!="https")return script;
    QString result=script;result.replace("core.lsmas.LWLibavSource(source=", "_vsr_network_source(source=");result.replace("core.ffms2.Source(source=", "_vsr_network_source(source=");
    result.prepend("def _vsr_network_source(source, **options):\n    import vapoursynth as vs\n    return vs.core.ffms2.Source(source, cache=False, threads=options.get('threads', 0))\n\n");
    return result;
}

QString VpyScriptBuilder::pythonString(const QString &value)
{
    QString escaped;
    escaped.reserve(value.size() + 8);
    for (const QChar ch : value) {
        switch (ch.unicode()) {
        case '\\': escaped += QStringLiteral("\\\\"); break;
        case '"': escaped += QStringLiteral("\\\""); break;
        case '\n': escaped += QStringLiteral("\\n"); break;
        case '\r': escaped += QStringLiteral("\\r"); break;
        case '\t': escaped += QStringLiteral("\\t"); break;
        default: escaped += ch; break;
        }
    }
    return '"' + escaped + '"';
}

}
