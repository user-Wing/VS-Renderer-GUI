#include "graph/FilterCatalog.h"
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QFile>

#include <QSet>
#include <QCoreApplication>
#include <QDirIterator>
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <cmath>

namespace vsr {
bool ParameterDefinition::acceptsNumbers(const QString &text) const
{
    if (text.isEmpty()) return !choices.contains("required");
    if (choices.first() == "bool") return text == "0" || text == "1";
    const auto entries = text.split(',');
    if (entries.size() > 1 && !choices.first().endsWith("[]")) return false;
    for (const auto &entry : entries) {
        bool ok = false;
        if (choices.first().startsWith("int")) entry.toInt(&ok);
        else if (!std::isfinite(entry.toDouble(&ok))) return false;
        if (!ok) return false;
    }
    return true;
}

bool FilterCatalog::supportsRegions(const QString &id)
{
    static const QSet<QString> incompatible{
        "orient", "borders", "reverse", "select_every", "freeze", "edit_frame", "loop", "field_order",
        "fields", "bob", "sar", "gray", "frame_info", "plane_stats", "scene_detect", "cambi", "deband_mask",
        "trim", "crop", "transpose", "assume_fps", "color_range", "depth", "resize", "descale", "anime4k",
        "ncnn_still", "rife", "mvtools", "qtgmc", "bwdif", "vivtc", "znedi3", "eedi3", "sangnom",
        "bm3d", "ccd", "clahe", "smdegrain", "deband",
        "sharpen_edges", "crispen_edges", "enhance_detail"
    };
    return !id.startsWith("vs.") && !incompatible.contains(id);
}

namespace {

ParameterDefinition integer(QString id, QString label, int value, int minimum, int maximum, int step = 1)
{
    return {std::move(id), std::move(label), ParameterType::Integer, value,
            static_cast<double>(minimum), static_cast<double>(maximum), static_cast<double>(step), {}};
}

ParameterDefinition real(QString id, QString label, double value, double minimum, double maximum, double step)
{
    return {std::move(id), std::move(label), ParameterType::Real, value, minimum, maximum, step, {}};
}

ParameterDefinition boolean(QString id, QString label, bool value)
{
    return {std::move(id), std::move(label), ParameterType::Boolean, value, 0, 1, 1, {}};
}

ParameterDefinition choice(QString id, QString label, QString value, QStringList choices)
{
    return {std::move(id), std::move(label), ParameterType::Choice, std::move(value), 0, 0, 0, std::move(choices)};
}

ParameterDefinition file(QString id, QString label, QString value)
{
    return {std::move(id), std::move(label), ParameterType::File, std::move(value), 0, 0, 0, {}};
}

QList<ParameterDefinition> shaderParameters(bool regional)
{
    QList<ParameterDefinition> parameters{
        choice("category", "功能分类", "全部", FilterCatalog::shaderCategories()),
        choice("mode", "着色器", "anime4k-mode-a.glsl", {"OpenNGU-AA-Medium-BestMatch-2x-SDR.glsl", "anime4k-mode-a.glsl", "anime4k-a-fast.glsl", "anime4k-1x.glsl", "anime4k-v4-a+a.glsl", "anime4k-v4-c+a.glsl", "moesr-50k.glsl", "自定义 GLSL"}),
        file("shader", "自定义 GLSL/HLSL 位置", "")};
    if (!regional) parameters.append(choice("output_mode", "输出方式", "倍率", {"倍率", "指定分辨率"}));
    parameters.append(choice("scale", "输出倍率", "2×", {"0.5×", "1×", "2×", "3×", "4×"}));
    if (!regional) {
        parameters.append(integer("width", "输出宽度", 1920, 2, 65536));
        parameters.append(integer("height", "输出高度", 1080, 2, 65536));
        parameters.append(boolean("keep_aspect", "保持宽高比", true));
        parameters.append(choice("dimension_axis", "", "width", {"width", "height"}));
    }
    parameters.append(boolean("hlsl", "以 HLSL 执行", true));
    return parameters;
}

const QList<FilterDefinition> &catalog() {
    static const QList<FilterDefinition> result = [] {
    QList<FilterDefinition> catalog = {
    {"cube_lut", "Cube 3D LUT 调色", "色彩与 LUT", "vsrsource", "从 Cube 标题、注释和文件名识别 SDR 工作色域，未标注时使用 sRGB。",
     {file("file", "Cube 文件", ""), boolean("manual_space", "手动指定工作色域", false),
      choice("space", "LUT 工作色域", "sRGB SDR", {"sRGB SDR", "Display P3 SDR"})}},
    {"color_range", "色彩范围 TV ↔ PC", "色彩与 LUT", "std",
     "线性映射转换黑白点和色度。硬限幅仅裁掉越界值。仅改标记用于修正错误标签，不改变像素。TV 为有限范围，PC 为全范围。",
     {choice("input", "输入范围", "自动", {"自动", "TV", "PC"}),
      choice("output", "输出范围", "PC", {"TV", "PC"}),
      choice("mapping", "映射算法", "线性映射", {"线性映射", "硬限幅", "仅改标记"}),
      choice("dither", "整数量化抖动", "无", {"无", "有序", "随机", "误差扩散"})}},
    {"trim", "截取 Trim", "基础操作", "std", "按闭区间保留帧。",
     {integer("first", "起始帧", 0, 0, 100000000), integer("last", "结束帧", 239, 0, 100000000)}},
    {"crop", "裁切 Crop", "基础操作", "std", "从四边裁掉像素。",
     {integer("left", "左", 0, 0, 8192, 2), integer("right", "右", 0, 0, 8192, 2),
      integer("top", "上", 0, 0, 8192, 2), integer("bottom", "下", 0, 0, 8192, 2)}},
    {"orient", "旋转与翻转", "基础操作", "std", "旋转或镜像画面。",
     {choice("mode", "变换", "Turn90", {"Turn90", "Turn180", "Turn270", "FlipHorizontal", "FlipVertical"})}},
    {"borders", "加黑边 AddBorders", "基础操作", "std", "边距需符合色度采样对齐要求。",
     {integer("left", "左", 0, 0, 8192, 2), integer("right", "右", 0, 0, 8192, 2),
      integer("top", "上", 8, 0, 8192, 2), integer("bottom", "下", 8, 0, 8192, 2)}},
    {"reverse", "倒放 Reverse", "基础操作", "std", "反转视频帧顺序，音频需单独处理。", {}},
    {"select_every", "周期抽帧 SelectEvery", "基础操作", "std", "每个周期保留一帧，偏移从零开始，须小于周期。",
     {integer("cycle", "周期", 2, 2, 10000), integer("offset", "偏移", 0, 0, 9999), boolean("adjust", "保持时长", true)}},
    {"freeze", "定格 FreezeFrames", "基础操作", "std", "用指定帧覆盖闭区间，帧号从零开始。",
     {integer("first", "起始帧", 0, 0, 100000000), integer("last", "结束帧", 1, 0, 100000000),
      integer("frame", "替换帧", 0, 0, 100000000)}},
    {"edit_frame", "重复或删除单帧", "基础操作", "std", "会改变视频时长。",
     {choice("mode", "操作", "DuplicateFrames", {"DuplicateFrames", "DeleteFrames"}), integer("frame", "帧号", 0, 0, 100000000)}},
    {"loop", "循环 Loop", "基础操作", "std", "重复播放视频，次数含原片。", {integer("times", "次数", 2, 2, 10000)}},
    {"sar", "标记像素宽高比 SAR", "基础操作", "std", "只修改像素宽高比标记。",
     {integer("num", "分子", 1, 1, 65535), integer("den", "分母", 1, 1, 65535)}},
    {"field_order", "场序标记 SetFieldBased", "基础操作", "std", "修正逐行或隔行标记。",
     {choice("order", "场序", "逐行", {"逐行", "上场优先", "下场优先"})}},
    {"fields", "拆场与编织", "基础操作", "std", "拆场生成半高双帧率画面，编织合并相邻场。",
     {choice("mode", "操作", "SeparateFields", {"SeparateFields", "DoubleWeave"}), boolean("tff", "上场优先", true)}},
    {"bob", "Bob 倍帧去隔行", "基础操作", "resize", "将每个场插值到完整高度，帧率加倍。",
     {boolean("tff", "上场优先", true), choice("kernel", "算法", "Bicubic", {"Bilinear", "Bicubic", "Spline36", "Lanczos"})}},
    {"levels", "色阶 Levels", "色彩与 LUT", "std", "按 8 位刻度调整亮度或 RGB 色阶，保留 YUV 色度。",
     {integer("low", "输入黑点", 0, 0, 254), integer("high", "输入白点", 255, 1, 255),
      real("gamma", "Gamma", 1, 0.01, 10, 0.01), integer("out_low", "输出黑点", 0, 0, 255), integer("out_high", "输出白点", 255, 0, 255)}},
    {"gray", "提取灰度", "色彩与 LUT", "std", "提取 Y 或灰度平面，RGB 按 BT.709 转换。", {}},
    {"invert", "反相 Invert", "色彩与 LUT", "std", "反转各平面像素。", {}},
    {"binarize", "二值化 Binarize", "基础操作", "std", "按各平面的默认中点划分黑白。", {}},
    {"morphology", "形态学与中值", "基础操作", "std", "扩张、收缩或中值滤波。",
     {choice("mode", "算法", "Median", {"Median", "Maximum", "Minimum", "Inflate", "Deflate"})}},
    {"edges", "边缘检测", "基础操作", "std", "提取画面边缘。",
     {choice("mode", "算法", "Sobel", {"Sobel", "Prewitt"}), real("scale", "强度", 1, 0.01, 16, 0.01)}},
    {"box_blur", "方框模糊 BoxBlur", "基础操作", "std", "调整双向模糊半径。",
     {integer("radius", "半径", 2, 1, 64), integer("passes", "遍数", 1, 1, 8)}},
    {"convolution", "卷积 Convolution", "基础操作", "std", "应用 3×3 卷积核。",
     {choice("mode", "卷积核", "高斯", {"高斯", "均值", "锐化"})}},
    {"plane_stats", "亮度统计 PlaneStats", "帧分析", "std", "写入第一平面统计值，配合帧属性叠字查看。", {}},
    {"scene_detect", "场景检测 SCDetect", "帧分析", "misc", "标记镜头切换帧。",
     {real("threshold", "阈值", 0.1, 0, 1, 0.01)}},
    {"frame_info", "帧信息叠字", "帧分析", "text", "显示帧号、帧属性、片源或核心信息，导出也会保留叠字。",
     {choice("mode", "内容", "FrameProps", {"FrameProps", "FrameNum", "ClipInfo", "CoreInfo"})}},
    {"transpose", "转置 Transpose", "基础操作", "std", "交换画面宽高。", {}},
    {"assume_fps", "指定帧率 AssumeFPS", "基础操作", "std", "只修改时间基，不插帧。",
     {integer("fpsnum", "分子", 24000, 1, 1000000), integer("fpsden", "分母", 1001, 1, 1000000)}},
    {"depth", "位深转换 Depth", "格式与缩放", "fmtc", "使用 fmtc 转换位深。",
     {choice("bits", "目标位深", "16", {"8", "10", "12", "16", "32"}), boolean("dmode_ordered", "有序抖动", false)}},
    {"resize", "尺寸缩放 Resize", "格式与缩放", "resize", "使用 VapourSynth core resizer。",
     {integer("width", "宽度", 1920, 16, 16384, 2), integer("height", "高度", 1080, 16, 16384, 2),
      choice("kernel", "算法", "Spline36", {"Point", "Bilinear", "Bicubic", "Lanczos", "Spline16", "Spline36", "Spline64"}),
      integer("taps", "Lanczos taps", 3, 2, 16), boolean("gpu_resize", "GPU 缩放（实验）", false)}},
    {"ncnn_still", "NCNN 单帧超分", "GPU 超分与着色器", "resize", "使用 VideoEnhancer NCNN 模型，仅处理单帧 RGB24；视频和实时播放器会跳过。HDR 请先转换到 SDR。",
     {choice("model", "模型", "AnimeJaNai-V2-2x-Compact-36K", {"AnimeJaNai-V2-2x-Compact-36K"}), integer("gpu", "Vulkan GPU 编号", 0, 0, 15)}},
    {"anime4k", "mpv GLSL/HLSL 着色器", "GPU 超分与着色器", "placebo",
     "按功能选择 GLSL/HLSL；GLSL 支持 VS 编码导出，原生 HLSL 放在处理链末尾用于 D3D11 预览。NIS 标明 NVIDIA 来源但并非 N 卡独占；DP4A 版本需要整数点积支持。补帧请使用 RIFE / MVTools 节点。",
     shaderParameters(false)},
    {"anime4k_region", "mpv HLSL/GLSL 着色器 框选模式", "GPU 超分与着色器", "placebo",
     "按输出倍率运行着色器，缩回 1× 后只合成到启用的作用范围。", shaderParameters(true)},
    {"remove_grain", "RemoveGrain", "降噪", "rgvs", "VCB 教程中的基础空间降噪。",
     {integer("mode", "模式", 20, 0, 28)}},
    {"bilateral", "Bilateral", "降噪", "vszip", "VSZip 双边滤波，注意纹理损失。",
     {real("sigmaS", "空间 sigma", 3.0, 0.1, 100.0, 0.1), real("sigmaR", "范围 sigma", 0.02, 0.001, 1.0, 0.001)}},
    {"nlmeans", "Reduce random noise · NLMeans", "去伪影 Artifact removal", "nlm_ispc", "非局部均值降噪。",
     {integer("d", "时域半径", 0, 0, 10), integer("wmode", "权重模式", 3, 0, 4), integer("h", "强度", 3, 0, 100)}},
    {"ttempsmooth", "Zsmooth TTempSmooth", "降噪", "zsmooth",
     "运动自适应时域平滑，适合稳定动画噪声且保细节；半径和阈值越高越慢，运动区域越可能拖影，跨镜头处建议分段使用。",
     {integer("maxr", "最大时域半径", 3, 1, 7), integer("thresh_y", "Y 运动阈值", 4, 1, 256),
      integer("thresh_c", "色度运动阈值", 5, 1, 256), integer("mdiff_y", "Y 满权重差值", 2, 0, 255),
      integer("mdiff_c", "色度满权重差值", 3, 0, 255), integer("strength", "时域权重强度", 2, 1, 8),
      boolean("fp", "运动区回补中心帧", true)}},
    {"neo_f3kdb", "Neo f3kdb", "去色带 Deband", "avs", "通过 AviSynth 兼容层运行，适合整数 YUV。",
     {integer("range", "半径", 15, 1, 31), integer("y", "Y 阈值", 64, 0, 255), integer("c", "色度阈值", 32, 0, 255),
      integer("grain", "颗粒", 0, 0, 64), integer("sample", "采样模式", 2, 1, 4), boolean("dynamic", "动态颗粒", false)}},
    {"xclean_deband", "xClean 去色带预设", "去色带 Deband", "avs", "只应用 xClean 的 Neo f3kdb 去色带步骤，颗粒随分辨率调整。适合整数 YUV。",
     {boolean("chroma", "同时处理色度", true)}},
    {"placebo_deband", "libplacebo 去色带", "去色带 Deband", "placebo", "Vulkan 迭代平滑，10/12 位先以 16 位处理再恢复。",
     {integer("iterations", "迭代次数", 2, 1, 16), real("threshold", "阈值", 4, 0, 128, 0.1),
      real("radius", "半径", 16, 1, 128, 1), real("grain", "颗粒", 0, 0, 64, 0.1), boolean("jet", "使用 VS‑Jetpack 封装", false)}},
    {"nrdb", "NRDB 保留原始噪声", "去色带 Deband", "fft3dfilter", "亮度先用 FFT3DFilter 分离噪声，VSZip 去色带后还原噪声。",
     {real("sigma", "噪声强度", 4, 0.1, 64, 0.1), integer("range", "半径", 12, 1, 31), integer("y", "亮度阈值", 64, 0, 255)}},
    {"jet_deband", "VS‑Jetpack 去色带", "去色带 Deband", "vszip", "F3K、双边多阶段或预滤波。建议阈值分别为 96、260、96。",
     {choice("mode", "算法", "f3k_deband", {"f3k_deband", "mdb_bilateral", "pfdeband"}),
      integer("range", "半径", 16, 1, 31), integer("threshold", "阈值", 96, 1, 511)}},
    {"deband_mask", "去色带细节蒙版", "去色带 Deband", "edgemasks", "用 VS‑Jetpack 检测线条和纹理，输出灰度保护蒙版。",
     {real("sigma", "模糊强度", 1, 0.1, 5, 0.1)}},
    {"cambi", "CAMBI 色带评分", "去色带 Deband", "cambi", "在 10 位副本上测量色带，原图帧属性 CAMBI 越低越好。",
     {boolean("show", "在画面显示评分", true)}},
    {"deband", "Reduce banding · VSZip", "去色带 Deband", "vszip", "API 4 去色带，可串联多次。",
     {integer("range", "范围", 12, 1, 64), integer("y", "Y 阈值", 96, 0, 255),
      integer("cb", "Cb 阈值", 48, 0, 255), integer("cr", "Cr 阈值", 48, 0, 255),
      integer("grainy", "Y grain", 0, 0, 64), integer("grainc", "C grain", 0, 0, 64),
      choice("output_depth", "输出位深", "16", {"8", "10", "12", "16"})}},
    {"deblock", "Reduce compression · Deblock", "去伪影 Artifact removal", "deblock",
     "直接削弱 H.264/MPEG 类块边界，教程称其强但通常有效；quant 与偏移越高越平滑，也越容易损失真实边缘。",
     {integer("quant", "基础强度 quant", 25, 0, 60), integer("aoffset", "边缘检测偏移", 0, -24, 24),
      integer("boffset", "去块强度偏移", 0, -24, 24)}},
    {"dering", "Reduce ringing 去振铃", "去伪影 Artifact removal", "std",
     "将超出平滑邻域包络的过冲限制回局部范围；开源 VS 原语实现，不是 madVR 私有滤镜。",
     {real("strength", "强度", 0.5, 0.0, 1.0, 0.05)}},
    {"sharpen_edges", "Sharpen edges 边缘锐化", "图像增强 Image enhancements", "placebo",
     "YUV 采用 Vulkan GPU 亮度锐化，连续锐化合并执行；Gray/RGB 保留 CPU 路径。阈值控制边缘，局部限幅抑制过冲。",
     {real("strength", "强度", 0.5, 0.0, 2.0, 0.05), real("threshold", "边缘阈值(8-bit)", 2.0, 0.0, 32.0, 0.5)}},
    {"crispen_edges", "Crispen edges 边缘清晰度", "图像增强 Image enhancements", "placebo",
     "四邻域高频增强，YUV 走 Vulkan GPU，Gray/RGB 走 CPU；保留色度并限幅，细线建议较低强度。",
     {real("strength", "强度", 0.25, 0.0, 1.0, 0.05)}},
    {"thin_edges", "Thin edges 细化暗线", "图像增强 Image enhancements", "std",
     "亮度平面的形态学最大值与原图混合，收窄暗色线条；不适合所有实拍素材。",
     {real("strength", "强度", 0.25, 0.0, 1.0, 0.05)}},
    {"enhance_detail", "Enhance detail 细节增强", "图像增强 Image enhancements", "placebo",
     "小尺度与中尺度高频增强；YUV 走 Vulkan GPU 并保留色度，Gray/RGB 走 CPU，局部限幅避免光晕。",
     {real("strength", "强度", 0.3, 0.0, 1.0, 0.05)}},
    {"cas", "CAS 锐化", "锐化", "cas", "Contrast Adaptive Sharpening。",
     {real("sharpness", "锐度", 0.5, 0.0, 1.0, 0.01)}},
    {"znedi3", "ZNEDI3 插值", "抗锯齿与插值", "znedi3",
     "CPU 优化的神经网络边缘插值，可反交错或纵向 2×；网络越大越慢，输入场序选错会造成明显抖动。",
     {choice("mode", "输出与场序", "3 - 双倍帧率，上场起始",
             {"0 - 单倍帧率，保留下场", "1 - 单倍帧率，保留上场", "2 - 双倍帧率，下场起始",
              "3 - 双倍帧率，上场起始", "4 - 纵向 2×，保留下场", "5 - 纵向 2×，保留上场"}),
      choice("nsize", "邻域", "0 - 8×6(放大推荐)",
             {"0 - 8×6(放大推荐)", "1 - 16×6", "2 - 32×6", "3 - 48×6", "4 - 8×4(锐利)", "5 - 16×4", "6 - 32×4"}),
      choice("nns", "神经元", "2 - 64", {"0 - 16", "1 - 32", "2 - 64", "3 - 128", "4 - 256"}),
      choice("qual", "预测质量", "2 - 双网络高质量", {"1 - 单网络快速", "2 - 双网络高质量"}),
      choice("pscrn", "预筛选", "2 - 新版 level 0", {"0 - 禁用(最慢)", "1 - 旧版", "2 - 新版 level 0", "3 - 新版 level 1", "4 - 新版 level 2"})}},
    {"eedi3", "EEDI3 边缘插值", "抗锯齿与插值", "eedi3m",
     "高质量边缘导向插值，比 NNEDI3 更强但慢得多；连接半径和相似度权重过高会拉出错误线条。",
     {choice("mode", "输出与场序", "3 - 双倍帧率，上场起始",
             {"0 - 单倍帧率，保留下场", "1 - 单倍帧率，保留上场", "2 - 双倍帧率，下场起始",
              "3 - 双倍帧率，上场起始", "4 - 纵向 2×，保留下场", "5 - 纵向 2×，保留上场"}),
      real("alpha", "邻域相似权重 alpha", 0.2, 0.0, 1.0, 0.01), real("beta", "垂直差异权重 beta", 0.25, 0.0, 1.0, 0.01),
      real("gamma", "方向平滑惩罚 gamma", 20.0, 0.0, 1000.0, 1.0), integer("nrad", "邻域半径", 2, 0, 3),
      integer("mdis", "最大连接距离", 20, 1, 40)}},
    {"sangnom", "SangNom 单场抗锯齿", "抗锯齿与插值", "sangnom",
     "快速且很强的单场边缘插值，适合严重锯齿；教程明确警告其破坏性，强度过高会吞掉细线与纹理。",
     {choice("order", "保留场", "1 - 上场", {"1 - 上场", "2 - 下场"}), boolean("dh", "纵向 2×", false),
      integer("aa_y", "Y 抗锯齿强度", 48, 0, 128), integer("aa_c", "色度抗锯齿强度", 0, 0, 128)}},
    {"bwdif", "Bwdif 反交错", "反交错与 IVTC", "bwdif",
     "运动自适应反交错，速度和质量均衡；双倍帧率更流畅但计算量与输出帧数也翻倍，场序必须正确。",
     {choice("field", "输出与场序", "3 - 双倍帧率，上场起始",
             {"0 - 单倍帧率，保留下场", "1 - 单倍帧率，保留上场", "2 - 双倍帧率，下场起始", "3 - 双倍帧率，上场起始"})}},
    {"vivtc", "VIVTC 逆胶片化", "反交错与 IVTC", "vivtc",
     "VFM 场匹配后由 VDecimate 删除重复帧，适合规则胶片转电视源；不含残余梳齿后处理，混合场或坏剪辑需更复杂脚本。",
     {choice("order", "源场序", "1 - 上场优先", {"0 - 下场优先", "1 - 上场优先"}),
      choice("mode", "匹配策略", "1 - 两路匹配，梳齿时试第三路",
             {"0 - 安全两路匹配", "1 - 两路匹配，梳齿时试第三路", "2 - 同场序第三路", "3 - 最多五路", "4 - 固定三路", "5 - 三路并在梳齿时扩展"}),
      integer("cthresh", "梳齿可见阈值", 9, -1, 255), integer("mi", "梳齿像素门限", 80, 0, 256),
      boolean("mchroma", "匹配时包含色度", true), integer("cycle", "每周期帧数", 5, 2, 100),
      real("dupthresh", "重复帧阈值 %", 1.1, 0.0, 100.0, 0.1)}},
    {"grain_add", "添加颗粒 Grain", "颗粒", "grain", "加入动态或静态颗粒保护细节。",
     {real("var", "强度", 0.5, 0.0, 100.0, 0.1), boolean("constant", "静态颗粒", false)}},
    };
    catalog.append(QList<FilterDefinition>{
    {"qtgmc", "QTGMC 高质量反交错", "反交错与 IVTC", "mv", "运动补偿反交错；默认帧率翻倍，需正确选择场序。Fast 更快，Slower 更细致。",
     {choice("preset", "质量档位", "Fast", {"Slower","Slow","Medium","Fast","Faster","Very Fast"}),boolean("tff", "顶场优先 TFF（关闭为 BFF）", true),boolean("half_rate", "保留原帧率", false)}},
    {"smdegrain", "SMDegrain 运动补偿降噪", "降噪", "mv", "先估计运动再联合邻帧降噪；半径越大越慢，快速运动需降低强度。",
     {integer("radius", "时域半径", 2, 1, 3),integer("threshold", "运动差异阈值", 300, 0, 2000),boolean("chroma", "同时处理色度", true)}},
    {"bm3d", "BM3D CPU 块匹配降噪", "降噪", "bm3d", "CPU 高质量空间降噪，Fast 适合预览；会转换为 16-bit YUV444 后处理。",
     {real("sigma", "降噪强度", 3, 0, 30, .5),choice("profile", "质量档位", "fast", {"fast","lc","np","high","vn"}),boolean("refine", "增加第二次精修", false)}},
    {"fft3d", "FFT3DFilter 频域降噪", "降噪", "fft3dfilter", "频域时空降噪；时间块越大越慢，适合胶片颗粒与随机噪声。",
     {real("sigma", "降噪强度", 2, 0, 30, .5),integer("temporal", "时间块帧数", 3, 1, 5)}},
    {"temporal_median", "TemporalMedian 时域中值", "降噪", "zsmooth", "按邻帧取中值去除闪动噪点；半径越高越慢，运动纹理可能拖影。",
     {integer("radius", "时域半径", 1, 1, 3)}},
    {"flux_t", "FluxSmoothT 时域平滑", "降噪", "zsmooth", "只处理满足阈值的时间方向噪声；强度按 8-bit 标度。",
     {real("threshold", "时域阈值", 7, 0, 32, 1)}},
    {"flux_st", "FluxSmoothST 时空平滑", "降噪", "zsmooth", "联合空间与时间邻域平滑，适合轻度随机噪声。",
     {real("temporal", "时域阈值", 7, 0, 32, 1), real("spatial", "空域阈值", 7, 0, 32, 1)}},
    {"smart_median", "SmartMedian 自适应中值", "降噪", "zsmooth", "超过差异阈值才替换中值，减少细节损失。",
     {integer("radius", "空间半径", 1, 1, 3), real("threshold", "差异阈值", 8, 0, 64, 1)}},
    {"iq_mean", "InterQuartileMean 四分位均值", "降噪", "zsmooth", "去除邻域极端值再求平均，适合孤立噪点。",
     {integer("radius", "空间半径", 1, 1, 3)}},
    {"degrain_median", "DegrainMedian 去颗粒中值", "降噪", "zsmooth", "时空中值去颗粒；较高限制值会损失纹理。",
     {real("limit", "修改限制", 4, 0, 32, 1), integer("mode", "邻域模式", 0, 0, 5)}},
    {"cnr4", "Cnr4 色度降噪", "降噪", "zsmooth", "亮度保留，降低色度平面的时域噪声；控制半径和色度强度。",
     {integer("radius", "时域半径", 1, 1, 5), integer("strength", "色度强度", 8, 1, 64)}},
    {"ccd", "CCD 色度清理", "降噪", "zsmooth", "RGB 色差降噪，输入先转换 RGB，输出回到 16-bit YUV。",
     {real("threshold", "颜色差异阈值", 4, 0, 32, 0.5), integer("radius", "时域半径", 0, 0, 2)}},
    {"dct_filter", "DCTFilter 频域平滑", "降噪", "zsmooth", "保留低频、削弱高频；减少噪声也会降低锐度。",
     {real("high", "高频保留系数", 0.5, 0, 1, 0.05)}},
    {"temporal_soften", "TemporalSoften 时域柔化", "降噪", "zsmooth", "受阈值限制的邻帧平均，阈值按 8-bit 标度。",
     {integer("radius", "时域半径", 1, 1, 3), real("threshold", "差异阈值", 4, 0, 32, 1)}},
    {"vertical_cleaner", "VerticalCleaner 纵向清理", "降噪", "zsmooth", "纵向邻域清理噪点，细水平线素材应谨慎。",
     {choice("mode", "清理模式", "1 - 中值", {"1 - 中值", "2 - 放松中值"})}},
    {"clahe", "CLAHE 局部对比增强", "图像增强 Image enhancements", "vszip", "限制直方图均衡；提高暗部局部对比，可能放大噪声，使用 8-bit 亮度处理。",
     {integer("limit", "对比限制", 2, 1, 16), integer("tiles", "分块数", 8, 2, 32)}},
    {"descale", "Descale 反缩放", "格式与缩放", "descale", "反推曾被缩放的原始分辨率，适合动画线条恢复；必须选择原先的缩放核。仅处理亮度。",
     {integer("width", "原始宽度", 1280, 16, 16384, 2), integer("height", "原始高度", 720, 16, 16384, 2),
      choice("kernel", "原始缩放核", "Debicubic", {"Debilinear", "Debicubic", "Delanczos", "Despline36"})}},
    {"mvtools", "MVTools 2× 实时补帧", "补帧", "mv", "CPU 运动补偿：原始帧直通，仅按需计算中间帧。大块、pel=1、不分析色度更快；小块、半像素及重叠可减少块状伪影但更慢。遮挡和快速运动可能扭曲。",
     {choice("block", "运动块大小", "16", {"8", "16", "32"}),
      choice("pel", "运动精度(1 更快，2 半像素)", "1", {"1", "2"}),
      boolean("overlap", "半块重叠(更平滑、更慢)", false),
      boolean("chroma", "色度参与运动搜索(更慢)", false),
      integer("searchparam", "运动搜索范围", 2, 1, 8),
      boolean("blend", "镜头切换时混合(关闭则保持原帧)", false),
      choice("inference_scale", "计算分辨率(仅影响中间帧)", "1 - 原始", {"1 - 原始", "2 - 半宽半高", "4 - 四分之一宽高"})}},
    {"rife", "RIFE 4.26 / Heavy 补帧", "GPU 补帧", "rife", "NCNN Vulkan 补帧，原始时间点绕过推理及 RGB 往返。降低推理分辨率能明显加速，但中间帧细节较软；原始帧保持原分辨率。Heavy 更慢；能否实时取决于分辨率与 GPU。",
     {choice("model", "模型", "4.26", {"4.26", "4.26 Heavy"}), integer("factor", "补帧倍数", 2, 2, 4),
      integer("gpu", "Vulkan GPU 编号", 0, 0, 15), integer("threads", "GPU 工作线程", 1, 1, 4), boolean("scene", "镜头切换检测", true),
      choice("inference_scale", "推理分辨率(仅影响中间帧)", "1 - 原始", {"1 - 原始", "2 - 半宽半高", "4 - 四分之一宽高"})}},
    });
    QFile extensions(QDir(QCoreApplication::applicationDirPath()).filePath("tools/vapoursynth/catalog.json"));
    if (extensions.open(QIODevice::ReadOnly)) {
        const QRegularExpression identifier("^[A-Za-z_][A-Za-z0-9_]*$");
        for (const auto &entry : QJsonDocument::fromJson(extensions.readAll()).array()) {
            const auto item = entry.toObject();
            const auto ns = item["ns"].toString(), fn = item["fn"].toString();
            if (!identifier.match(ns).hasMatch() || !identifier.match(fn).hasMatch()) continue;
            FilterDefinition filter{"vs." + ns + "." + fn, item["name"].toString(), item["category"].toString(),
                                    ns, item["description"].toString(), {}};
            filter.pluginFile = item["file"].toString();
            filter.inputFormat = item["format"].toString();
            filter.scriptFunction = item["script"].toBool();
            for (const auto &value : item["params"].toArray()) {
                const auto param = value.toObject();
                const auto key = param["id"].toString(), type = param["type"].toString();
                if (!identifier.match(key).hasMatch()) continue;
                const auto label = param["label"].toString();
                auto initial = param["default"].toString();
                if (type == "vnode") {
                    QStringList options{"当前画面", "原始画面", "当前亮度"};
                    if (initial.isEmpty()) options.prepend("插件默认");
                    filter.parameters.append(choice(key, label, options.first() == "插件默认" ? options.first() : "原始画面", options));
                } else if (type == "file") {
                    filter.parameters.append(file(key, label, initial));
                } else {
                    QStringList hints{type};
                    if (param["required"].toBool()) hints.append("required");
                    filter.parameters.append({key, label, type == "data" ? ParameterType::Text : ParameterType::Numbers,
                                              initial, 0, 0, 0, hints, param["samples"].toVariant().toStringList()});
                }
            }
            // Keep the original id and signature for presets that used the raw interface.
            const auto merge = item["merge"].toString();
            const auto owner = merge.isEmpty() ? item["modeOf"].toString() : merge;
            if (!owner.isEmpty()) {
                for (auto &primary : catalog) {
                    if (primary.id != owner) continue;
                    filter.listed = false;
                    if (!merge.isEmpty()) {
                        const auto handled = item["handled"].toVariant().toStringList();
                        primary.firstExtra = primary.parameters.size();
                        for (const auto &p : filter.parameters) {
                            if (!handled.contains(p.id)) {
                                primary.parameters.append(p);
                                continue;
                            }
                            for (auto &original : primary.parameters) {
                                if (original.id != p.id || (original.type != ParameterType::Integer && original.type != ParameterType::Real)) continue;
                                for (const auto &sample : p.samples) {
                                    bool ok = false;
                                    const auto v = sample.section('|', 0, 0).toDouble(&ok);
                                    if (ok && v >= original.minimum && v <= original.maximum &&
                                        (original.type != ParameterType::Integer || v == std::trunc(v)))
                                        original.samples.append(sample);
                                }
                            }
                        }
                    } else {
                        if (primary.modes.isEmpty()) primary.modes.append(primary.id);
                        primary.modes.append(filter.id);
                    }
                    break;
                }
            }
            catalog.append(filter);
        }
        for (const auto &primary : std::as_const(catalog)) {
            if (!primary.listed || primary.modes.isEmpty()) continue;
            for (auto &mode : catalog)
                if (primary.modes.contains(mode.id)) mode.modes = primary.modes;
        }
    }
    QFile ncnnModels(QDir(QCoreApplication::applicationDirPath()).filePath("tools/ncnn/models.json"));
    if(ncnnModels.open(QIODevice::ReadOnly))for(auto &definition:catalog)if(definition.id=="ncnn_still")for(auto &parameter:definition.parameters)if(parameter.id=="model"){
        parameter.choices.clear();for(const auto &item:QJsonDocument::fromJson(ncnnModels.readAll()).array())parameter.choices.append(item.toObject().value("name").toString());
    }
    const QDir shaders(QDir(QCoreApplication::applicationDirPath()).filePath("shaders"));
    QDirIterator files(shaders.path(),{"*.glsl","*.hook","*.hlsl"},QDir::Files,QDirIterator::Subdirectories);QStringList choices;
    while(files.hasNext())choices.append(shaders.relativeFilePath(files.next()));
    if(QFileInfo::exists(shaders.filePath("mpv-shaders.7z"))){QFile manifest(shaders.filePath("mpv-shaders/manifest.json"));if(manifest.open(QIODevice::ReadOnly))for(const auto &entry:QJsonDocument::fromJson(manifest.readAll()).object().value("files").toArray()){const auto item=entry.toObject();const auto name="mpv-shaders/"+item.value("path").toString();if(item.value("shader").toBool() && !choices.contains(name))choices.append(name);}}
    choices.sort(Qt::CaseInsensitive);
    for(auto &definition:catalog)if(FilterCatalog::isShader(definition.id))for(auto &parameter:definition.parameters)if(parameter.id=="mode") {
        parameter.choices.removeAll("自定义 GLSL");
        for(const auto &name:choices)if(!parameter.choices.contains(name))parameter.choices.append(name);
        parameter.choices.append("自定义 GLSL");
    }
    return catalog;
    }();
    return result;
}

}

const QList<FilterDefinition> &FilterCatalog::all()
{
    return catalog();
}

const FilterDefinition *FilterCatalog::find(const QString &id)
{
    for (const auto &definition : catalog()) {
        if (definition.id == id)
            return &definition;
    }
    return nullptr;
}

QStringList FilterCatalog::categories()
{
    QStringList result;
    QSet<QString> seen;
    for (const auto &definition : catalog()) {
        if (definition.listed && !seen.contains(definition.category)) {
            seen.insert(definition.category);
            result.append(definition.category);
        }
    }
    return result;
}

QStringList FilterCatalog::shaderCategories()
{
    return {"全部", "超分", "缩小", "基础锐化", "线条增强与抗锯齿", "降噪与修复", "去色带", "色度重建", "色彩与 LUT", "几何与画面效果", "其他", "自定义 GLSL"};
}

QString FilterCatalog::shaderCategory(const QString &path)
{
    if(path=="自定义 GLSL")return path;
    const auto name=QFileInfo(path).fileName().toLower();const auto lower=path.toLower();
    const auto matches=[&](const QString &pattern){return QRegularExpression(pattern).match(name).hasMatch();};
    if(lower.contains("/chroma/") || matches("chroma|cfl|krig|bilateral"))return "色度重建";
    if(matches("downscale|downsampling|acme-0.5|dpid"))return "缩小";
    if(matches("deband|f3kdb|gradfun"))return "去色带";
    if(lower.contains("/lut/") || lower.contains("/color/") || lower.contains("/eq/") || matches("vibrance|vibrancy|scurve|contrast|blift|bdim|gamma|tone|saturation|color|colour"))return "色彩与 LUT";
    if(lower.contains("/aa/") || lower.contains("/warpsharp/") || matches("warpsharp|warpline|fxaa|smaa|cmaa|dlaa|faaa|axaa|thin|darken"))return "线条增强与抗锯齿";
    if(lower.contains("/canvas/") || lower.contains("/mirror/") || lower.contains("/plane/") || matches("lensfix|hyperview|stretch|nls-next|rotate|zoom|mirror|un360|seascape|grain|noise|pixellate|plane_|canvas"))return "几何与画面效果";
    if(matches("jpeg444|jpeg420"))return "降噪与修复";
    if(matches("openngu|upscale|artcnn|cunny"))return "超分";
    if(lower.contains("/deint/") || lower.contains("/dehaasn/") || matches("denoise|nlmeans|restore|deblur|deint|dehaasn|gaussianblur|guided.*smth|clamp|highlight|fixer|pixelclipper"))return "降噪与修复";
    if(matches("upscale|superres|fsrcnn|artcnn|cunny|acnet|ravu|nnedi|anime4k|ani4k|espcn|esrgan|raisr|nvscaler|fsr|sgsr|gsr|superxbr|hqx|mmpx|omniscale|tsubaup|w2x|_x[234]|magickernel|magic_kernel"))return "超分";
    if(lower.contains("/usm/") || matches("sharpen|unsharp|cas|guided.*enh"))return "基础锐化";
    return "其他";
}

QString FilterCatalog::shaderHardwareLabel(const QString &path)
{
    const auto name=QFileInfo(path).fileName().toLower();
    if(name.startsWith("nvscaler") || name.startsWith("nvsharpen"))return "NVIDIA NIS · 非 N 卡独占";
    if(path.contains("/dp4a/",Qt::CaseInsensitive) || name.endsWith("-q.glsl") || name.endsWith("_q.glsl"))return "需要 DP4A";
    return {};
}

}
