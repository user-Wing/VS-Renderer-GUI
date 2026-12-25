# VapourSynth 插件覆盖清单

对应本地 1.2.6，核对 [VSRepo dd6708f](https://github.com/vapoursynth/vsrepo/tree/dd6708f3bfd28495358db99360d411d012d3b00c/local) 的 259 个包。按功能包归类，PyPI 兼容构建也计入相应条目。模块、依赖和权重不等于独立滤镜。下方另列扩展节点，包含 VSRepo 以外的包。

| 状态 | 包数 |
|---|---:|
| 仓库版为 API 3，未接入 | 78 |
| 本次接入 | 62 |
| 随包已有 | 37 |
| 脚本或轮子未独立接入 | 31 |
| 专用输入输出或非视频节点 | 15 |
| 构建或依赖未部署 | 13 |
| 独立权重或依赖未接入 | 11 |
| 尚未通过独立视频节点验证 | 7 |
| 由 VS‑Jetpack 提供模块 | 4 |
| 只接入去色带步骤 | 1 |

## 仓库逐项核对

| 包 | 命名空间或模块 | 类型 | 状态 |
|---|---|---|---|
| abrz | abrz | VSPlugin | 本次接入 |
| acrop | acrop | VSPlugin | 仓库版为 API 3，未接入 |
| adjust | adjust | PyScript | 随包已有 |
| akarin | akarin | VSPlugin | 随包已有 |
| anime4kcpp | anime4kcpp | VSPlugin | 本次接入 |
| area | area | VSPlugin | 仓库版为 API 3，未接入 |
| areafilter | areafilter | VSPlugin | 本次接入 |
| ares | ares | VSPlugin | 专用输入输出或非视频节点 |
| artyfox | artyfox | VSPlugin | 本次接入 |
| asharp | asharp | VSPlugin | 仓库版为 API 3，未接入 |
| assrender | assrender | VSPlugin | 仓库版为 API 3，未接入 |
| astdr | ASTDR | PyScript | 脚本或轮子未独立接入 |
| atomchtools | atomchtools | PyScript | 脚本或轮子未独立接入 |
| atools | atools | VSPlugin | 专用输入输出或非视频节点 |
| atwt | atwt | VSPlugin | 本次接入 |
| average | average | VSPlugin | 仓库版为 API 3，未接入 |
| avisource | avisource | VSPlugin | 专用输入输出或非视频节点 |
| avsr | avsr | VSPlugin | 专用输入输出或非视频节点 |
| avsw | avsw | VSPlugin | 尚未通过独立视频节点验证 |
| awarp | awarp | VSPlugin | 本次接入 |
| bezier | bezier | VSPlugin | 仓库版为 API 3，未接入 |
| bifrost | bifrost | VSPlugin | 本次接入 |
| bilateral | bilateral | VSPlugin | 仓库版为 API 3，未接入 |
| bilateralgpu | bilateralgpu | VSPlugin | 仓库版为 API 3，未接入 |
| bilateralgpu_rtc | bilateralgpu_rtc | VSPlugin | 仓库版为 API 3，未接入 |
| bm3d | bm3d | VSPlugin | 随包已有 |
| bm3dcpu | bm3dcpu | VSPlugin | 仓库版为 API 3，未接入 |
| bm3dcuda | bm3dcuda | VSPlugin | 仓库版为 API 3，未接入 |
| bm3dcuda_rtc | bm3dcuda_rtc | VSPlugin | 仓库版为 API 3，未接入 |
| bm3dhip | bm3dhip | VSPlugin | 仓库版为 API 3，未接入 |
| bm3dsycl | bm3dsycl | VSPlugin | 构建或依赖未部署 |
| bm3dsycl_runtimes | bm3dsycl_runtimes | VSPlugin | 独立权重或依赖未接入 |
| bore | bore | VSPlugin | 构建或依赖未部署 |
| bs | bs | VSPlugin | 随包已有 |
| butteraugli | butteraugli | VSPlugin | 仓库版为 API 3，未接入 |
| bwdif | bwdif | VSPlugin | 随包已有 |
| cambi | cambi | VSPlugin | 随包已有 |
| cas | cas | VSPlugin | 随包已有 |
| checkmate | checkmate | VSPlugin | 本次接入 |
| chromanr | chromanr | VSPlugin | 本次接入 |
| chromanrcuda | chromanrcuda | VSPlugin | 本次接入 |
| cnr2 | cnr2 | VSPlugin | 仓库版为 API 3，未接入 |
| colorbars | colorbars | VSPlugin | 专用输入输出或非视频节点 |
| colorfade | colorfade | PyScript | 脚本或轮子未独立接入 |
| ctmf | ctmf | VSPlugin | 仓库版为 API 3，未接入 |
| curve | curve | VSPlugin | 仓库版为 API 3，未接入 |
| cv_ccl | cv_ccl | VSPlugin | 本次接入 |
| cv_hfs | cv_hfs | VSPlugin | 本次接入 |
| cv_inpaint | cv_inpaint | VSPlugin | 本次接入 |
| d2v | d2v | VSPlugin | 专用输入输出或非视频节点 |
| damb | damb | VSPlugin | 仓库版为 API 3，未接入 |
| dctf | dctf | VSPlugin | 本次接入 |
| deblock | deblock | VSPlugin | 随包已有 |
| decross | decross | VSPlugin | 本次接入 |
| dedot | dedot | VSPlugin | 本次接入 |
| delogo | delogo | VSPlugin | 仓库版为 API 3，未接入 |
| delogohd | delogohd | VSPlugin | 仓库版为 API 3，未接入 |
| depan | depan | VSPlugin | 仓库版为 API 3，未接入 |
| descale | descale | VSPlugin | 随包已有 |
| descale_script | descale | PyScript | 随包已有 |
| descratch | descratch | VSPlugin | 本次接入 |
| destripe | destripe | PyScript | 脚本或轮子未独立接入 |
| dfmderainbow | dfmderainbow | PyScript | 脚本或轮子未独立接入 |
| dfttest | dfttest | VSPlugin | 仓库版为 API 3，未接入 |
| dfttest2 | dfttest2_script | PyScript | 本次接入 |
| dfttest2_cpu | dfttest2_cpu | VSPlugin | 本次接入 |
| dfttest2_cuda | dfttest2_cuda | VSPlugin | 构建或依赖未部署 |
| dfttest2_cuda_runtime | dfttest2_cuda_runtime | VSPlugin | 独立权重或依赖未接入 |
| dghdrtosdr | dghdrtosdr | VSPlugin | 本次接入 |
| dgm | dgm | VSPlugin | 仓库版为 API 3，未接入 |
| dgmvc | DGMVC | VSPlugin | 专用输入输出或非视频节点 |
| dmetrics | dmetrics | VSPlugin | 本次接入 |
| dotkill | dotkill | VSPlugin | 本次接入 |
| dovi_library | dovi_library | VSPlugin | 独立权重或依赖未接入 |
| dpid | dpid | VSPlugin | 仓库版为 API 3，未接入 |
| draw | draw | VSPlugin | 仓库版为 API 3，未接入 |
| edgefixer | edgefixer | VSPlugin | 本次接入 |
| edgemasks | edgemasks | VSPlugin | 随包已有 |
| edi_rpow2 | edi_rpow2 | PyScript | 脚本或轮子未独立接入 |
| eedi2 | eedi2 | VSPlugin | 仓库版为 API 3，未接入 |
| eedi3 | eedi3 | VSPlugin | 本次接入 |
| eedi3m | eedi3m | VSPlugin | 随包已有 |
| eedi3vk | eedi3vk | VSPlugin | 本次接入 |
| ehist | ehist | VSPlugin | 本次接入 |
| fb | fb | VSPlugin | 本次接入 |
| felbaker | fel | VSPlugin | 尚未通过独立视频节点验证 |
| ffms2 | ffms2 | VSPlugin | 随包已有 |
| fft3dfilter | fft3dfilter | VSPlugin | 随包已有 |
| fftspectrum | fftspectrum | VSPlugin | 仓库版为 API 3，未接入 |
| fftspectrum_rs | fftspectrum_rs | VSPlugin | 本次接入 |
| fftw3_library | fftw3_library | VSPlugin | 随包已有 |
| fh | fh | VSPlugin | 仓库版为 API 3，未接入 |
| flux | flux | VSPlugin | 仓库版为 API 3，未接入 |
| fmtc | fmtc | VSPlugin | 随包已有 |
| focus2 | focus2 | VSPlugin | 仓库版为 API 3，未接入 |
| fpng | fpng | VSPlugin | 尚未通过独立视频节点验证 |
| frc | frc | VSPlugin | 构建或依赖未部署 |
| frfun7 | frfun7 | VSPlugin | 仓库版为 API 3，未接入 |
| ftf | ftf | VSPlugin | 仓库版为 API 3，未接入 |
| fvsfunc | fvsfunc | PyScript | 本次接入 |
| gifski | gifski | VSPlugin | 专用输入输出或非视频节点 |
| grain | grain | VSPlugin | 随包已有 |
| grwrld | grwrld | VSPlugin | 本次接入 |
| havsfunc | havsfunc | PyScript | 随包已有 |
| hist | hist | VSPlugin | 仓库版为 API 3，未接入 |
| hqdn3d | hqdn3d | VSPlugin | 仓库版为 API 3，未接入 |
| hysteresis | hysteresis | VSPlugin | 本次接入 |
| iccc | iccc | VSPlugin | 本次接入 |
| imwri | imwri | VSPlugin | 专用输入输出或非视频节点 |
| insaneaa | insaneaa | PyScript | 脚本或轮子未独立接入 |
| it | it | VSPlugin | 仓库版为 API 3，未接入 |
| jinc | jinc | VSPlugin | 仓库版为 API 3，未接入 |
| julek | julek | VSPlugin | 本次接入 |
| kagefunc | kagefunc | PyScript | 本次接入 |
| knlm | knlm | VSPlugin | 本次接入 |
| lghost | lghost | VSPlugin | 仓库版为 API 3，未接入 |
| libp2p | libp2p | VSPlugin | 专用输入输出或非视频节点 |
| limitedsharpen2 | limitedsharpen2 | PyScript | 脚本或轮子未独立接入 |
| llvmexpr | llvmexpr | VSPlugin | 尚未通过独立视频节点验证 |
| lostfunc | lostfunc | PyScript | 本次接入 |
| lsmas | lsmas | VSPlugin | 随包已有 |
| manipmv | manipmv | VSPlugin | 尚未通过独立视频节点验证 |
| matchhist | matchhist | VSPlugin | 仓库版为 API 3，未接入 |
| mcdenoise | MCDenoise | PyScript | 脚本或轮子未独立接入 |
| median | median | VSPlugin | 仓库版为 API 3，未接入 |
| migx | migx | VSPlugin | 构建或依赖未部署 |
| minideen | minideen | VSPlugin | 仓库版为 API 3，未接入 |
| misc | misc | VSPlugin | 随包已有 |
| motionmask | motionmask | VSPlugin | 仓库版为 API 3，未接入 |
| mpls | mpls | VSPlugin | 专用输入输出或非视频节点 |
| msmoosh | msmoosh | VSPlugin | 仓库版为 API 3，未接入 |
| mtcm | mtcm | VSPlugin | 本次接入 |
| muvsfunc | muvsfunc | PyScript | 本次接入 |
| mv | mv | VSPlugin | 随包已有 |
| mvc | mvc | VSPlugin | 专用输入输出或非视频节点 |
| mvmulti | mvmulti | PyScript | 脚本或轮子未独立接入 |
| mvsf | mvsf | VSPlugin | 仓库版为 API 3，未接入 |
| mvsfunc | mvsfunc | PyScript | 随包已有 |
| ncnn | ncnn | VSPlugin | 构建或依赖未部署 |
| neo_dfttest | neo_dfttest | VSPlugin | 仓库版为 API 3，未接入 |
| neo_f3kdb | neo_f3kdb | VSPlugin | 随包已有 |
| neo_fft3d | neo_fft3d | VSPlugin | 本次接入 |
| neo_minideen | neo_minideen | VSPlugin | 本次接入 |
| neo_tmedian | neo_tmedian | VSPlugin | 本次接入 |
| neo_vd | neo_vd | VSPlugin | 本次接入 |
| nlm_cuda | nlm_cuda | VSPlugin | 仓库版为 API 3，未接入 |
| nlm_ispc | nlm_ispc | VSPlugin | 随包已有 |
| nnedi3 | nnedi3 | VSPlugin | 仓库版为 API 3，未接入 |
| nnedi3_resample | nnedi3_resample | PyScript | 随包已有 |
| nnedi3_rpow2 | nnedi3_rpow2 | PyScript | 脚本或轮子未独立接入 |
| nnedi3_weights | nnedi3_weights | VSPlugin | 随包已有 |
| nnedi3cl | nnedi3cl | VSPlugin | 仓库版为 API 3，未接入 |
| noise | noise | VSPlugin | 本次接入 |
| noisegen | noisegen | VSPlugin | 仓库版为 API 3，未接入 |
| nrdb | nrdb | PyScript | 随包已有 |
| ocd | ocd | VSPlugin | 构建或依赖未部署 |
| ocr | ocr | VSPlugin | 专用输入输出或非视频节点 |
| ort | ort | VSPlugin | 构建或依赖未部署 |
| ov | ov | VSPlugin | 构建或依赖未部署 |
| oyster | Oyster | PyScript | 脚本或轮子未独立接入 |
| placebo | placebo | VSPlugin | 随包已有 |
| plum | Plum | PyScript | 脚本或轮子未独立接入 |
| pp7 | pp7 | VSPlugin | 仓库版为 API 3，未接入 |
| psm | psm | VSPlugin | 本次接入 |
| pvsfunc | pvsfunc | PyWheel | 脚本或轮子未独立接入 |
| qr | qr | VSPlugin | 专用输入输出或非视频节点 |
| rainbowsmooth | RainbowSmooth | PyScript | 脚本或轮子未独立接入 |
| rcnv | rcnv | VSPlugin | 仓库版为 API 3，未接入 |
| rcnv_models | rcnv | VSPlugin | 独立权重或依赖未接入 |
| rdfl | rdfl | VSPlugin | 仓库版为 API 3，未接入 |
| recon | recon | VSPlugin | 本次接入 |
| remap | remap | VSPlugin | 仓库版为 API 3，未接入 |
| removedirt | removedirt | VSPlugin | 本次接入 |
| resamplehq | resamplehq | PyScript | 脚本或轮子未独立接入 |
| resize2 | resize2 | VSPlugin | 随包已有 |
| retinex | retinex | VSPlugin | 仓库版为 API 3，未接入 |
| rgsf | rgsf | VSPlugin | 仓库版为 API 3，未接入 |
| rgvs | rgvs | VSPlugin | 随包已有 |
| rsnv | rsnv | VSPlugin | 仓库版为 API 3，未接入 |
| rsnv_models | rsnv_models | VSPlugin | 独立权重或依赖未接入 |
| sangnom | sangnom | VSPlugin | 随包已有 |
| scxvid | scxvid | VSPlugin | 本次接入 |
| smoothuv | smoothuv | VSPlugin | 仓库版为 API 3，未接入 |
| srmdnv | srmdnv | VSPlugin | 仓库版为 API 3，未接入 |
| srmdnv_models | srmdnv_models | VSPlugin | 独立权重或依赖未接入 |
| ssimulacra2 | ssimulacra2 | VSPlugin | 本次接入 |
| ssiq | ssiq | VSPlugin | 仓库版为 API 3，未接入 |
| stgfunc | stgfunc | PyWheel | 脚本或轮子未独立接入 |
| sub | sub | VSPlugin | 本次接入 |
| tbilateral | tbilateral | VSPlugin | 仓库版为 API 3，未接入 |
| tcanny | tcanny | VSPlugin | 本次接入 |
| tcax | tcax | VSPlugin | 仓库版为 API 3，未接入 |
| tcm | tcm | VSPlugin | 仓库版为 API 3，未接入 |
| tcomb | tcomb | VSPlugin | 仓库版为 API 3，未接入 |
| tcpclip | tcpclip | PyScript | 脚本或轮子未独立接入 |
| tdm | tdm | VSPlugin | 仓库版为 API 3，未接入 |
| tedgemask | tedgemask | VSPlugin | 仓库版为 API 3，未接入 |
| timecube | timecube | VSPlugin | 本次接入 |
| tivtc | tivtc | VSPlugin | 本次接入 |
| tla | tla | VSPlugin | 构建或依赖未部署 |
| tmc | tmc | VSPlugin | 仓库版为 API 3，未接入 |
| tmedian | tmedian | VSPlugin | 仓库版为 API 3，未接入 |
| tnlm | tnlm | VSPlugin | 构建或依赖未部署 |
| tonemap | tonemap | VSPlugin | 仓库版为 API 3，未接入 |
| trans | trans | VSPlugin | 构建或依赖未部署 |
| trt | trt | VSPlugin | 构建或依赖未部署 |
| ttmpsm | ttmpsm | VSPlugin | 本次接入 |
| vcm | vcm | VSPlugin | 仓库版为 API 3，未接入 |
| vfrtocfr | vfrtocfr | VSPlugin | 仓库版为 API 3，未接入 |
| vfx | vfx | VSPlugin | 仓库版为 API 3，未接入 |
| video_input_source | video_input_source | VSPlugin | 专用输入输出或非视频节点 |
| vine | Vine | PyScript | 脚本或轮子未独立接入 |
| vivtc | vivtc | VSPlugin | 随包已有 |
| vmaf | vmaf | VSPlugin | 本次接入 |
| vsaa | vsaa | PyWheel | 由 VS‑Jetpack 提供模块 |
| vsbasicvsrpp | vsbasicvsrpp | PyWheel | 脚本或轮子未独立接入 |
| vsddcolor | vsddcolor | PyWheel | 脚本或轮子未独立接入 |
| vsdehalo | vsdehalo | PyWheel | 本次接入 |
| vsdpir | vsdpir | PyWheel | 脚本或轮子未独立接入 |
| vsexprtools | vsexprtools | PyWheel | 由 VS‑Jetpack 提供模块 |
| vsfieldkit | vsfieldkit | PyWheel | 脚本或轮子未独立接入 |
| vsfm | vsfm | VSPlugin | 仓库版为 API 3，未接入 |
| vsgrlir | vsgrlir | PyWheel | 脚本或轮子未独立接入 |
| vship_amd | vship_amd | VSPlugin | 尚未通过独立视频节点验证 |
| vship_nvidia | vship_nvidia | VSPlugin | 本次接入 |
| vsjetpack | vsjetpack | PyWheel | 随包已有 |
| vskernels | vskernels | PyWheel | 由 VS‑Jetpack 提供模块 |
| vsmask | vsmask | PyWheel | 脚本或轮子未独立接入 |
| vsmidas | vsmidas | PyWheel | 脚本或轮子未独立接入 |
| vsmlrt_contrib_models | vsmlrt_contrib_models | VSPlugin | 独立权重或依赖未接入 |
| vsmlrt_ext_models | vsmlrt_ext_models | VSPlugin | 独立权重或依赖未接入 |
| vsmlrt_hip_migx_runtime | vsmlrt_hip_migx_runtime | VSPlugin | 独立权重或依赖未接入 |
| vsmlrt_models | vsmlrt_models | VSPlugin | 独立权重或依赖未接入 |
| vsmlrt_script | vsmlrt_script | PyScript | 脚本或轮子未独立接入 |
| vsrgtools | vsrgtools | PyWheel | 本次接入 |
| vsrife | vsrife | PyWheel | 脚本或轮子未独立接入 |
| vsscale | vsscale | PyWheel | 由 VS‑Jetpack 提供模块 |
| vsswinir | vsswinir | PyWheel | 脚本或轮子未独立接入 |
| vstaambk | vsTAAmbk | PyScript | 脚本或轮子未独立接入 |
| vsutil | vsutil | PyWheel | 随包已有 |
| vszip | vszip | VSPlugin | 随包已有 |
| w2xnvk | w2xnvk | VSPlugin | 仓库版为 API 3，未接入 |
| w2xnvk_models | w2xnvk_models | VSPlugin | 独立权重或依赖未接入 |
| warp | warp | VSPlugin | 仓库版为 API 3，未接入 |
| warpsf | warpsf | VSPlugin | 仓库版为 API 3，未接入 |
| webp | webp | VSPlugin | 尚未通过独立视频节点验证 |
| wnnm | wnnm | VSPlugin | 仓库版为 API 3，未接入 |
| wss | wss | PyScript | 脚本或轮子未独立接入 |
| wwxd | wwxd | VSPlugin | 仓库版为 API 3，未接入 |
| xaa | xaa | PyScript | 本次接入 |
| xclean | xclean | PyScript | 只接入去色带步骤 |
| xvs | xvs | PyScript | 本次接入 |
| xyvsf | xyvsf | VSPlugin | 仓库版为 API 3，未接入 |
| yadifmod | yadifmod | VSPlugin | 仓库版为 API 3，未接入 |
| zbilateral | zbilateral | VSPlugin | 本次接入 |
| zboxblur | zboxblur | VSPlugin | 本次接入 |
| znedi3 | znedi3 | VSPlugin | 随包已有 |
| zscene | zscene | VSPlugin | 本次接入 |
| zsmooth | zsmooth | VSPlugin | 随包已有 |

## 插件接口与入口

246 个接口中，27 个并入现有工具，65 个通过「实现模式」选择，154 个新增列表入口。旧预设仍可按原接口载入。下表按分类列出入口，特殊输入格式表示调用原始接口时的转换，合并后的专用工具使用自身的格式处理。

| 分类 | 列表入口 | 函数 | 特殊输入格式 |
|---|---|---|---|
| GPU 超分与着色器 | 动画超分 · anime4kcpp | anime4kcpp.ACUpscale |  |
| 去伪影 Artifact removal | Bifrost · bifrost | bifrost.Bifrost |  |
| 去伪影 Artifact removal | BlockDiff · bifrost | bifrost.BlockDiff |  |
| 去伪影 Artifact removal | Checkmate · checkmate | checkmate.Checkmate |  |
| 去伪影 Artifact removal | Checkmate · checkmate | vszip.Checkmate |  |
| 去伪影 Artifact removal | Reduce compression · Deblock | deblock.Deblock |  |
| 去伪影 Artifact removal | DotKillS · dotkill | dotkill.DotKillS |  |
| 去伪影 Artifact removal | DotKillT · dotkill | dotkill.DotKillT |  |
| 去伪影 Artifact removal | DotKillZ · dotkill | dotkill.DotKillZ |  |
| 去伪影 Artifact removal | MosquitoNR · vszip | vszip.MosquitoNR |  |
| 去伪影 Artifact removal | RestoreMotionBlocks · removedirt | removedirt.RestoreMotionBlocks |  |
| 去伪影 Artifact removal | SCSelect · removedirt | removedirt.SCSelect |  |
| 去伪影 Artifact removal | TemporalRepair · zsmooth | zsmooth.TemporalRepair |  |
| 去伪影 Artifact removal | dehalo_alpha · vsdehalo | vsdehalo.dehalo_alpha |  |
| 去伪影 Artifact removal | fine_dehalo · vsdehalo | vsdehalo.fine_dehalo |  |
| 去伪影 Artifact removal | 去交叉色 · decross | decross.DeCross |  |
| 去伪影 Artifact removal | 去划痕 · descratch | descratch.DeScratch |  |
| 去伪影 Artifact removal | 去点状干扰 · dedot | dedot.Dedot |  |
| 去伪影 Artifact removal | 细节修复 · rgvs | rgvs.Repair |  |
| 去伪影 Artifact removal | 细节修复 · rgvs | zsmooth.Repair |  |
| 去伪影 Artifact removal | Reduce random noise · NLMeans | knlmvk.KNLMeans |  |
| 去伪影 Artifact removal | Reduce random noise · NLMeans | avs.KNLMeansCL |  |
| 去伪影 Artifact removal | Reduce random noise · NLMeans | knlm.KNLMeansCL |  |
| 去伪影 Artifact removal | Reduce random noise · NLMeans | nlm_ispc.NLMeans |  |
| 去伪影 Artifact removal | Reduce random noise · NLMeans | vszipcl.NLMeans |  |
| 去伪影 Artifact removal | Reduce random noise · NLMeans | vszipcu.NLMeans |  |
| 去色带 Deband | libplacebo 去色带 | placebo.Deband |  |
| 去色带 Deband | Reduce banding · VSZip | vszip.Deband |  |
| 去色带 Deband | Reduce banding · VSZip | vszipcl.Deband |  |
| 去色带 Deband | Reduce banding · VSZip | vszipcu.Deband |  |
| 去色带 Deband | CAMBI 色带评分 | akarin.Cambi |  |
| 反交错与 IVTC | Bwdif 反交错 | bwdif.Bwdif |  |
| 反交错与 IVTC | IT · zit | zit.IT |  |
| 反交错与 IVTC | VDecimate · vivtc | vivtc.VDecimate |  |
| 反交错与 IVTC | VFM · vivtc | vivtc.VFM |  |
| 反交错与 IVTC | 去重复帧 · tivtc | tivtc.TDecimate |  |
| 反交错与 IVTC | 场平均 · artyfox | artyfox.AverageFields |  |
| 反交错与 IVTC | 梳齿检测 · iscombed | iscombed.IsCombed |  |
| 反交错与 IVTC | 隔行化 · interlace | interlace.Interlace |  |
| 图像增强 Image enhancements | Compress · vszip | vszip.Compress |  |
| 图像增强 Image enhancements | ExtractFrequency · atwt | atwt.ExtractFrequency |  |
| 图像增强 Image enhancements | Reconstruct · recon | recon.Reconstruct | GRAYS |
| 图像增强 Image enhancements | ReplaceFrequency · atwt | atwt.ReplaceFrequency |  |
| 图像增强 Image enhancements | 限制差异 · vszip | vszip.LimitFilter |  |
| 图像增强 Image enhancements | CLAHE 局部对比增强 | ehist.CLAHE |  |
| 图像增强 Image enhancements | CLAHE 局部对比增强 | vszip.CLAHE |  |
| 基础操作 | AWarp · awarp | awarp.AWarp |  |
| 基础操作 | AverageFrames · misc | misc.AverageFrames |  |
| 基础操作 | Mean · artyfox | artyfox.Mean |  |
| 基础操作 | neo_vd · avs | avs.neo_vd |  |
| 基础操作 | 替换指定帧 · julek | julek.RFS |  |
| 基础操作 | 替换指定帧 · julek | vszip.RFS |  |
| 基础操作 | 方框模糊 BoxBlur | vszip.BoxBlur |  |
| 基础操作 | 方框模糊 BoxBlur | vsrgtools.box_blur |  |
| 字幕与文字 | 叠字 · akarin | akarin.Text |  |
| 字幕与文字 | 图形字幕 · sub | sub.ImageFile |  |
| 字幕与文字 | 字幕 · sub | sub.Subtitle |  |
| 字幕与文字 | 字幕文件 · sub | sub.TextFile |  |
| 帧分析 | 场景检测 SCDetect | misc.SCDetect |  |
| 帧分析 | BUTTERAUGLI · vship | vship.BUTTERAUGLI |  |
| 帧分析 | BUTTERAUGLI · vship | julek.Butteraugli | RGBS |
| 帧分析 | CVVDP · vship | vship.CVVDP |  |
| 帧分析 | DMetrics · dmetrics | dmetrics.DMetrics |  |
| 帧分析 | Metric · artyfox | artyfox.Metric | GRAYS |
| 帧分析 | Metric · artyfox | vmaf.Metric |  |
| 帧分析 | SSIMULACRA · julek | julek.SSIMULACRA | RGBS |
| 帧分析 | SSIMULACRA2 · ssimulacra2 | ssimulacra2.SSIMULACRA2 | RGBS |
| 帧分析 | SSIMULACRA2 · ssimulacra2 | vship.SSIMULACRA2 |  |
| 帧分析 | SSIMULACRA2 · ssimulacra2 | vszip.SSIMULACRA2 |  |
| 帧分析 | Scxvid · scxvid | scxvid.Scxvid |  |
| 帧分析 | XPSNR · vszip | vszip.XPSNR |  |
| 帧分析 | 场景检测 SCDetect | scd.Detect |  |
| 帧分析 | 差异可视化 · julek | julek.VisualizeDiffs |  |
| 帧分析 | 平面均值 · psm | psm.PlaneAverage |  |
| 帧分析 | 平面均值 · psm | vszip.PlaneAverage |  |
| 帧分析 | 平面极值 · psm | psm.PlaneMinMax |  |
| 帧分析 | 平面极值 · psm | vszip.PlaneMinMax |  |
| 帧分析 | 频谱图 · fftspectrum_rs | fftspectrum_rs.FFTSpectrum | RGBS |
| 帧分析 | 导入场景切点 · Zscene | zscene.ReadScenes |  |
| 抗锯齿与插值 | EEDI3 边缘插值 | eedi3m.EEDI3 |  |
| 抗锯齿与插值 | EEDI3 边缘插值 | eedi3vk.EEDI3 | RGBS |
| 抗锯齿与插值 | EEDI3 边缘插值 | eedi3vk2.EEDI3 |  |
| 抗锯齿与插值 | EEDI3 边缘插值 | vszip.EEDI3 |  |
| 抗锯齿与插值 | EEDI3 边缘插值 | vszipcl.EEDI3 |  |
| 抗锯齿与插值 | EEDI3 边缘插值 | vszipcu.EEDI3 |  |
| 抗锯齿与插值 | EEDI3H · vszip | vszip.EEDI3H |  |
| 抗锯齿与插值 | EEDI3H · vszip | vszipcl.EEDI3H |  |
| 抗锯齿与插值 | EEDI3H · vszip | vszipcu.EEDI3H |  |
| 抗锯齿与插值 | ZNEDI3 插值 | nnedi3vk.NNEDI3 |  |
| 抗锯齿与插值 | ZNEDI3 插值 | sneedif.NNEDI3 |  |
| 抗锯齿与插值 | ZNEDI3 插值 | vszipcu.NNEDI3 |  |
| 抗锯齿与插值 | SangNom 单场抗锯齿 | sangnom.SangNom |  |
| 抗锯齿与插值 | EEDI3 边缘插值 | eedi3.eedi3 |  |
| 抗锯齿与插值 | maa · fvsfunc | fvsfunc.maa |  |
| 抗锯齿与插值 | maa · fvsfunc | muvsfunc.maa |  |
| 抗锯齿与插值 | santiag · havsfunc | havsfunc.santiag |  |
| 抗锯齿与插值 | ZNEDI3 插值 | znedi3.nnedi3 |  |
| 格式与缩放 | Bicubic · resize2 | resize2.Bicubic |  |
| 格式与缩放 | Bilinear · resize2 | resize2.Bilinear |  |
| 格式与缩放 | Debicubic · descale | descale.Debicubic | RGBS |
| 格式与缩放 | Debilinear · descale | descale.Debilinear | RGBS |
| 格式与缩放 | Delanczos · descale | descale.Delanczos | RGBS |
| 格式与缩放 | Depoint · descale | descale.Depoint | RGBS |
| 格式与缩放 | Descale 反缩放 | artyfox.Descale | RGBS |
| 格式与缩放 | Despline16 · descale | descale.Despline16 | RGBS |
| 格式与缩放 | Despline36 · descale | descale.Despline36 | RGBS |
| 格式与缩放 | Despline64 · descale | descale.Despline64 | RGBS |
| 格式与缩放 | Lanczos · resize2 | resize2.Lanczos |  |
| 格式与缩放 | Point · resize2 | resize2.Point |  |
| 格式与缩放 | Reference · edgefixer | edgefixer.Reference |  |
| 格式与缩放 | Resample · placebo | placebo.Resample |  |
| 格式与缩放 | Spline16 · resize2 | resize2.Spline16 |  |
| 格式与缩放 | Spline36 · resize2 | resize2.Spline36 |  |
| 格式与缩放 | Spline64 · resize2 | resize2.Spline64 |  |
| 格式与缩放 | Resample · placebo | fmtc.resample |  |
| 格式与缩放 | 填补边缘 · fb | fb.FillBorders |  |
| 格式与缩放 | 自动裁边 · acrop | acrop.AutoCrop |  |
| 格式与缩放 | 裁边检测 · acrop | acrop.CropValues |  |
| 格式与缩放 | 边缘修复 · edgefixer | edgefixer.Continuity |  |
| 格式与缩放 | 位深转换 Depth | fmtc.bitdepth |  |
| 格式与缩放 | 位深转换 Depth | artyfox.BitDepth |  |
| 色彩与 LUT | get_y · vstools | vstools.get_y |  |
| 色彩与 LUT | AGM · julek | julek.AGM |  |
| 色彩与 LUT | ColorMap · julek | julek.ColorMap | GRAY8 |
| 色彩与 LUT | ColorMap · julek | vszip.ColorMap | GRAY8 |
| 色彩与 LUT | Limiter · vszip | vszip.Limiter |  |
| 色彩与 LUT | Luma · muvsfunc | muvsfunc.Luma |  |
| 色彩与 LUT | Playback · iccc | iccc.Playback | RGBS |
| 色彩与 LUT | histluma · fmtc | fmtc.histluma |  |
| 色彩与 LUT | Limiter · vszip | vstools.limiter |  |
| 色彩与 LUT | matrix2020cl · fmtc | fmtc.matrix2020cl | YUV444P16 |
| 色彩与 LUT | transfer · fmtc | fmtc.transfer | GRAY8 |
| 色彩与 LUT | Cube 3D LUT 调色 | timecube.Cube | RGBS |
| 色彩与 LUT | 白平衡 · grwrld | grwrld.grayworld | RGBS |
| 色彩与 LUT | 直方图均衡 · ehist | ehist.EqualizeHist |  |
| 色彩与 LUT | 自动增益 · julek | julek.AutoGain |  |
| 色彩与 LUT | 色彩调整 · adjust | adjust.Tweak |  |
| 色彩与 LUT | HDR 转 SDR · DG | dghdrtosdr.DGHDRtoSDR | YUV420P16 |
| 边缘与蒙版 | AnimeMask · muvsfunc | muvsfunc.AnimeMask |  |
| 边缘与蒙版 | AnimeMask2 · muvsfunc | muvsfunc.AnimeMask2 |  |
| 边缘与蒙版 | AreaFilter · areafilter | areafilter.AreaFilter |  |
| 边缘与蒙版 | CombMaskMT · vszip | vszip.CombMaskMT |  |
| 边缘与蒙版 | Cross · edgemasks | edgemasks.Cross |  |
| 边缘与蒙版 | ExKirsch · edgemasks | edgemasks.ExKirsch |  |
| 边缘与蒙版 | ExPrewitt · edgemasks | edgemasks.ExPrewitt |  |
| 边缘与蒙版 | ExSobel · edgemasks | edgemasks.ExSobel |  |
| 边缘与蒙版 | ExcludeCCLAbove · cv_ccl | cv_ccl.ExcludeCCLAbove | GRAY8 |
| 边缘与蒙版 | ExcludeCCLUnder · cv_ccl | cv_ccl.ExcludeCCLUnder | GRAY8 |
| 边缘与蒙版 | FDoG · edgemasks | edgemasks.FDoG |  |
| 边缘与蒙版 | GetCCLStats · cv_ccl | cv_ccl.GetCCLStats | GRAY8 |
| 边缘与蒙版 | HFS · cv_hfs | cv_hfs.HFS | RGB24 |
| 边缘与蒙版 | InpaintFSR · cv_inpaint | cv_inpaint.InpaintFSR | GRAY8 |
| 边缘与蒙版 | InpaintNS · cv_inpaint | cv_inpaint.InpaintNS | GRAY8 |
| 边缘与蒙版 | InpaintTelea · cv_inpaint | cv_inpaint.InpaintTelea | GRAY8 |
| 边缘与蒙版 | Kirsch · edgemasks | edgemasks.Kirsch |  |
| 边缘与蒙版 | Kroon · edgemasks | edgemasks.Kroon |  |
| 边缘与蒙版 | MTCombMask · mtcm | mtcm.MTCombMask |  |
| 边缘与蒙版 | Prewitt · edgemasks | edgemasks.Prewitt |  |
| 边缘与蒙版 | RScharr · edgemasks | edgemasks.RScharr |  |
| 边缘与蒙版 | RelFilter · areafilter | areafilter.RelFilter |  |
| 边缘与蒙版 | Robinson3 · edgemasks | edgemasks.Robinson3 |  |
| 边缘与蒙版 | Robinson5 · edgemasks | edgemasks.Robinson5 |  |
| 边缘与蒙版 | Scharr · edgemasks | edgemasks.Scharr |  |
| 边缘与蒙版 | Sobel · edgemasks | edgemasks.Sobel |  |
| 边缘与蒙版 | TCanny · tcanny | tcanny.TCanny |  |
| 边缘与蒙版 | Tritical · edgemasks | edgemasks.Tritical |  |
| 边缘与蒙版 | detail_mask · vsmasktools | vsmasktools.detail_mask |  |
| 边缘与蒙版 | Kirsch · edgemasks | kagefunc.kirsch |  |
| 边缘与蒙版 | retinex · vsmasktools | vsmasktools.retinex |  |
| 边缘与蒙版 | 梳齿蒙版 · vszip | vszip.CombMask |  |
| 边缘与蒙版 | 滞后蒙版 · hysteresis | hysteresis.Hysteresis |  |
| 边缘与蒙版 | 滞后蒙版 · hysteresis | misc.Hysteresis |  |
| 边缘与蒙版 | 自适应二值 · abrz | abrz.AdaptiveBinarize |  |
| 边缘与蒙版 | 自适应二值 · abrz | vszip.AdaptiveBinarize |  |
| 边缘与蒙版 | 自适应颗粒蒙版 · vszip | vszip.AdaptiveGrainMask |  |
| 锐化 | 反锐化掩模 · artyfox | artyfox.UnsharpMask |  |
| 锐化 | CAS 锐化 | cas.CAS |  |
| 锐化 | FastLineDarkenMOD · havsfunc | havsfunc.FastLineDarkenMOD |  |
| 锐化 | LSFmod · havsfunc | havsfunc.LSFmod |  |
| 锐化 | NonlinUSM · xvs | xvs.NonlinUSM |  |
| 锐化 | SharpenDetail · xvs | xvs.SharpenDetail |  |
| 锐化 | xsUSM · xvs | xvs.xsUSM |  |
| 降噪 | DFTTest · vszipcu | vszipcu.DFTTest |  |
| 降噪 | DeSpot · lostfunc | lostfunc.DeSpot |  |
| 降噪 | VerticalCleaner 纵向清理 | rgvs.VerticalCleaner |  |
| 降噪 | Zsmooth TTempSmooth | ttmpsm.TTempSmooth |  |
| 降噪 | Zsmooth TTempSmooth | zsmooth.TTempSmooth |  |
| 降噪 | BM3D CPU 块匹配降噪 | bm3dvk.BM3D | RGBS |
| 降噪 | BM3D CPU 块匹配降噪 | bm3dvk2.BM3D | RGBS |
| 降噪 | BM3D CPU 块匹配降噪 | vszipcu.BM3D | RGBS |
| 降噪 | BM3Dv2 · bm3dvk | bm3dvk.BM3Dv2 | RGBS |
| 降噪 | BM3Dv2 · bm3dvk | vszipcu.BM3Dv2 | RGBS |
| 降噪 | BackwardClense · rgvs | rgvs.BackwardClense |  |
| 降噪 | BackwardClense · rgvs | zsmooth.BackwardClense |  |
| 降噪 | Basic · bm3d | bm3d.Basic | YUV444P16 |
| 降噪 | Clense · rgvs | rgvs.Clense |  |
| 降噪 | Clense · rgvs | zsmooth.Clense |  |
| 降噪 | FFT3DFilter 频域降噪 | fft3dfilter.FFT3DFilter |  |
| 降噪 | Final · bm3d | bm3d.Final | YUV444P16 |
| 降噪 | FluxSmoothST 时空平滑 | zsmooth.FluxSmoothST |  |
| 降噪 | FluxSmoothT 时域平滑 | zsmooth.FluxSmoothT |  |
| 降噪 | ForwardClense · rgvs | rgvs.ForwardClense |  |
| 降噪 | ForwardClense · rgvs | zsmooth.ForwardClense |  |
| 降噪 | GaussBlur · vszipcl | vszipcl.GaussBlur |  |
| 降噪 | GaussBlur · vszipcl | vszipcu.GaussBlur |  |
| 降噪 | InterQuartileMean 四分位均值 | zsmooth.InterQuartileMean |  |
| 降噪 | MedianBlur · artyfox | artyfox.MedianBlur |  |
| 降噪 | RGB2OPP · bm3d | bm3d.RGB2OPP | RGBS |
| 降噪 | SPresso · xvs | xvs.SPresso |  |
| 降噪 | SmartMedian 自适应中值 | zsmooth.SmartMedian |  |
| 降噪 | TemporalMedian 时域中值 | zsmooth.TemporalMedian |  |
| 降噪 | TemporalSoften 时域柔化 | zsmooth.TemporalSoften |  |
| 降噪 | VerticalCleaner 纵向清理 | zsmooth.VerticalCleaner |  |
| 降噪 | WNNM · vszip | vszip.WNNM | RGBS |
| 降噪 | GaussBlur · vszipcl | vsrgtools.gauss_blur |  |
| 降噪 | MedianBlur · artyfox | vsrgtools.median_blur |  |
| 降噪 | min_blur · vsrgtools | vsrgtools.min_blur |  |
| 降噪 | minideen · avs | avs.minideen |  |
| 降噪 | FFT3DFilter 频域降噪 | avs.neo_fft3d |  |
| 降噪 | neo_minideen · avs | avs.neo_minideen |  |
| 降噪 | neo_tmedian · avs | avs.neo_tmedian |  |
| 降噪 | 中值滤波 · zsmooth | zsmooth.Median |  |
| 降噪 | Bilateral | vszip.Bilateral |  |
| 降噪 | Bilateral | vszipcl.Bilateral |  |
| 降噪 | Bilateral | vszipcu.Bilateral |  |
| 降噪 | Bilateral | zbilateral.Bilateral |  |
| 降噪 | 模糊 · xaa | xaa.Blur |  |
| 降噪 | 模糊 · xaa | zboxblur.Blur |  |
| 降噪 | 色度降噪 · chromanr | chromanr.CNR |  |
| 降噪 | 色度降噪 · chromanr | chromanrcuda.CNR | YUV444PS |
| 降噪 | DCTFilter 频域平滑 | dctf.DCTFilter |  |
| 降噪 | DCTFilter 频域平滑 | oxidctf.DCTFilter |  |
| 降噪 | DCTFilter 频域平滑 | zsmooth.DCTFilter |  |
| 降噪 | DegrainMedian 去颗粒中值 | zsmooth.DegrainMedian |  |
| 降噪 | SMDegrain 运动补偿降噪 | havsfunc.SMDegrain |  |
| 降噪 | TemporalDegrain · fvsfunc | fvsfunc.TemporalDegrain |  |
| 降噪 | prefilter_to_full_range · vsdenoise | vsdenoise.prefilter_to_full_range |  |
| 降噪 | RemoveGrain | rgvs.RemoveGrain |  |
| 降噪 | RemoveGrain | zsmooth.RemoveGrain |  |
| 降噪 | DFTTest · vszipcu | dfttest2_cpu.DFTTest |  |
| 颗粒 | BilateralDither · vszip | vszip.BilateralDither |  |
| 颗粒 | FGrain · vszipcu | vszipcu.FGrain | GRAYS |
| 颗粒 | grain · chkdr | chkdr.grain | RGBS |
| 颗粒 | 抖动 · vszip | vszip.Dither |  |
| 颗粒 | 添加颗粒 Grain | grain.Add |  |
| 颗粒 | 添加颗粒 Grain | noise.Add |  |
