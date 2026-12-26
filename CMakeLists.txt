cmake_minimum_required(VERSION 3.25)

project(VSRenderer VERSION 1.2.7 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set_property(SOURCE src/app/MainWindow.cpp src/app/MainWindowTimeGroups.cpp tests/TestAnalysis.cpp
    APPEND PROPERTY OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/app/RendererPage.ui")
set(CMAKE_AUTORCC ON)

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Widgets Network Concurrent Svg)

# Source frames and HDR side data use the same FFmpeg ABI as Native.
set(VSR_FFMPEG_ROOT "${CMAKE_SOURCE_DIR}/.deps/fff-player/third_party/ffmpeg" CACHE PATH
    "FFmpeg shared SDK matching the Native runtime")
if(WIN32)
    add_library(vsr_thumbnail SHARED src/shell/ThumbnailProvider.cpp)
    add_executable(vsr_thumbnail_worker src/shell/ThumbnailWorker.cpp)
    set_target_properties(vsr_thumbnail_worker PROPERTIES OUTPUT_NAME "vsr-thumbnail-worker" AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    target_include_directories(vsr_thumbnail_worker PRIVATE src "${VSR_FFMPEG_ROOT}/include")
    target_link_libraries(vsr_thumbnail_worker PRIVATE ole32 uuid gdi32 shlwapi)
    add_dependencies(vsr_thumbnail vsr_thumbnail_worker)
    set_target_properties(vsr_thumbnail PROPERTIES PREFIX "" OUTPUT_NAME "vsr-thumbnail" AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    target_include_directories(vsr_thumbnail PRIVATE "${VSR_FFMPEG_ROOT}/include")
    target_link_libraries(vsr_thumbnail PRIVATE ole32 uuid gdi32 shlwapi)
    if(MINGW)
        target_link_options(vsr_thumbnail PRIVATE -static)
        target_link_options(vsr_thumbnail_worker PRIVATE -static -municode)
    endif()
    foreach(required include/libavformat/avformat.h include/libavcodec/avcodec.h include/libavutil/frame.h
            lib/x64/avformat-63.lib lib/x64/avcodec-63.lib lib/x64/avutil-61.lib)
        if(NOT EXISTS "${VSR_FFMPEG_ROOT}/${required}")
            message(FATAL_ERROR "Missing FFmpeg SDK file: ${VSR_FFMPEG_ROOT}/${required}. Set VSR_FFMPEG_ROOT to the SDK used by Native.")
        endif()
    endforeach()
    add_library(vsr_native_source SHARED src/backend/NativeVsSource.cpp src/backend/NativeVsCube.cpp)
    set_target_properties(vsr_native_source PROPERTIES PREFIX "" OUTPUT_NAME "vsr-source"
        AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    target_include_directories(vsr_native_source PRIVATE third_party/vapoursynth/include
        "${VSR_FFMPEG_ROOT}/include")
    target_link_libraries(vsr_native_source PRIVATE
        "${VSR_FFMPEG_ROOT}/lib/x64/avfilter-12.lib"
        "${VSR_FFMPEG_ROOT}/lib/x64/avformat-63.lib"
        "${VSR_FFMPEG_ROOT}/lib/x64/avcodec-63.lib"
        "${VSR_FFMPEG_ROOT}/lib/x64/avutil-61.lib")
endif()
qt_add_library(vsr_agent STATIC src/agent/AgentSession.cpp src/agent/AgentSession.h
    src/agent/AgentInput.cpp src/agent/AgentInput.h
    src/agent/AgentModelCapabilities.cpp src/agent/AgentModelCapabilities.h
    src/agent/AgentLocalFiles.cpp src/agent/AgentLocalFiles.h
    src/agent/AgentLocalProcess.cpp src/agent/AgentLocalProcess.h
    src/agent/AgentLocalImages.cpp src/agent/AgentLocalImages.h
    src/agent/AgentImageMessages.cpp src/agent/AgentImageMessages.h
    src/agent/AgentContext.cpp src/agent/AgentContext.h
    src/agent/AgentInstructions.cpp src/agent/AgentInstructions.h
    src/agent/AgentMcp.cpp src/agent/AgentMcp.h
    src/agent/AgentNodeRuntime.cpp src/agent/AgentNodeRuntime.h
    src/agent/AgentTaskQueue.cpp src/agent/AgentTaskQueue.h
    src/agent/AgentProvider.cpp src/agent/AgentProvider.h
    src/agent/AgentToolLibrary.cpp src/agent/AgentToolLibrary.h)
target_include_directories(vsr_agent PUBLIC src)
target_link_libraries(vsr_agent PUBLIC Qt6::Core Qt6::Network Qt6::Concurrent Qt6::Gui)
if(WIN32)
    target_link_libraries(vsr_agent PRIVATE crypt32)
endif()
qt_add_library(vsr_optional_runtime STATIC src/runtime/OptionalRuntime.cpp src/runtime/OptionalRuntime.h)
target_include_directories(vsr_optional_runtime PUBLIC src)
target_link_libraries(vsr_optional_runtime PUBLIC Qt6::Core)

# VS Cap is an independent tray application: no 3FP/VS or media runtime dependency.
qt_add_executable(VSCap WIN32 src/cap/main.cpp src/cap/DesktopCapture.cpp src/cap/DesktopCapture.h src/cap/UiAccess.cpp src/cap/UiAccess.h src/image/ImageHdrSurface.cpp src/image/ImageHdrSurface.h)
set_target_properties(VSCap PROPERTIES OUTPUT_NAME "vs-cap")
target_include_directories(VSCap PRIVATE src)
target_link_libraries(VSCap PRIVATE vsr_optional_runtime Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Concurrent user32 advapi32 shell32 dwmapi d3d11 dxgi d3dcompiler)
target_compile_definitions(VSCap PRIVATE VSR_VERSION="${PROJECT_VERSION}")
option(VSR_BUILD_WGC_BRIDGE "Build Windows Graphics Capture bridge using MSVC and Windows SDK" ON)
if(WIN32 AND VSR_BUILD_WGC_BRIDGE)
    add_custom_command(OUTPUT "${CMAKE_BINARY_DIR}/vsr-wgc.dll"
        COMMAND powershell -NoProfile -ExecutionPolicy Bypass -File "${CMAKE_SOURCE_DIR}/tools/build-wgc.ps1"
            -Source "${CMAKE_SOURCE_DIR}/src/cap/WgcBridge.cpp" -Output "${CMAKE_BINARY_DIR}/vsr-wgc.dll"
        DEPENDS src/cap/WgcBridge.cpp src/cap/WgcBridge.h tools/build-wgc.ps1 VERBATIM)
    add_custom_target(vsr_wgc_bridge DEPENDS "${CMAKE_BINARY_DIR}/vsr-wgc.dll")
    add_dependencies(VSCap vsr_wgc_bridge)
endif()

qt_add_library(vsr_bluray STATIC src/bluray/BlurayCatalog.cpp src/bluray/BlurayCatalog.h
    src/bluray/BlurayWidget.cpp src/bluray/BlurayWidget.h)
target_include_directories(vsr_bluray PUBLIC src)
target_link_libraries(vsr_bluray PUBLIC vsr_optional_runtime Qt6::Widgets Qt6::Concurrent)
qt_add_library(vsr_components STATIC src/update/ComponentDownloads.cpp src/update/ComponentDownloads.h src/update/PortableUpdater.cpp src/update/PortableUpdater.h)
target_sources(vsr_components PRIVATE src/update/SinglePlayerUpdater.cpp src/update/SinglePlayerUpdater.h)
target_include_directories(vsr_components PUBLIC src)
target_link_libraries(vsr_components PUBLIC Qt6::Widgets Qt6::Network Qt6::Concurrent)
target_compile_definitions(vsr_components PRIVATE VSR_VERSION="${PROJECT_VERSION}")
if(WIN32)
    target_link_libraries(vsr_components PUBLIC version)
endif()
qt_add_library(vsr_shaders STATIC src/render/ShaderPackage.cpp src/render/ShaderPackage.h)
target_include_directories(vsr_shaders PUBLIC src)
target_link_libraries(vsr_shaders PUBLIC Qt6::Core PRIVATE d3dcompiler dxguid)

add_executable(vsr_shader_precompile tools/precompile-shaders.cpp)
target_link_libraries(vsr_shader_precompile PRIVATE vsr_shaders)

qt_add_executable(VSExportWorker src/backend/export-worker.cpp src/backend/ExportPipeline.cpp src/backend/ExportPipeline.h)
set_target_properties(VSExportWorker PROPERTIES OUTPUT_NAME "vs-export-worker")
target_include_directories(VSExportWorker PRIVATE src)
target_link_libraries(VSExportWorker PRIVATE Qt6::Core)

include(tools/color-runtime.cmake)
include(tools/planar-shader.cmake)
add_library(vsr_image_zlib STATIC
    third_party/image-zlib/adler32.c third_party/image-zlib/crc32.c
    third_party/image-zlib/inflate.c third_party/image-zlib/inffast.c
    third_party/image-zlib/inftrees.c third_party/image-zlib/zutil.c
    third_party/image-zlib/deflate.c third_party/image-zlib/trees.c)
target_include_directories(vsr_image_zlib PUBLIC third_party/image-zlib)
qt_add_library(vsr_image_core STATIC src/image/ImageDocument.cpp src/image/ImageDocument.h
    src/image/ImagePsd.cpp src/image/ImagePsd.h)
target_include_directories(vsr_image_core PUBLIC src)
target_link_libraries(vsr_image_core PUBLIC Qt6::Core Qt6::Gui Qt6::Widgets PRIVATE vsr_image_zlib)
qt_add_library(vsr_image_editor STATIC
    src/image/ImageEditorTools.cpp src/image/ImageEditorTools.h
    src/image/ImageEditorCanvas.cpp src/image/ImageEditorCanvas.h
    src/image/ImageAdjustments.cpp src/image/ImageAdjustments.h
    src/image/ImageHdrSurface.cpp src/image/ImageHdrSurface.h
    src/image/ImageEditorWindow.cpp src/image/ImageEditorWindow.h)
target_link_libraries(vsr_image_editor PUBLIC vsr_image_core)
if(WIN32)
    target_link_libraries(vsr_image_editor PRIVATE d3d11 dxgi d3dcompiler)
endif()
if(MINGW)
    # These icon-only resources need no C++ include paths or definitions.
    set(CMAKE_RC_COMPILE_OBJECT "<CMAKE_RC_COMPILER> -O coff <SOURCE> <OBJECT>")
endif()

qt_add_executable(VSRenderer WIN32
    assets/icons/icons.qrc
    assets/startup.qrc
    src/backend/StartupWarmup.cpp
    src/backend/StartupWarmup.h
    src/ui/MultiCompareView.cpp
    src/ui/MultiCompareView.h
    src/ui/AnalysisExport.cpp
    src/ui/AnalysisPage.cpp
    src/ui/AnalysisPage.h
    src/ui/BitstreamAnalysis.cpp src/ui/BitstreamAnalysisView.cpp src/ui/BitstreamAnalysisPlugins.cpp src/ui/BitstreamAnalysis.h
    src/graph/PresetStore.cpp
    src/ui/PresetDialog.cpp
    src/ui/PresetCommunityDialog.cpp
    src/ui/PresetCommunityDialog.h
    src/ui/CommunityPage.cpp src/ui/CommunityPage.h src/ui/AListDownloadPage.cpp src/ui/AListDownloadPage.h
    src/ui/CommunityMarkdownEditor.cpp src/ui/CommunityMarkdownEditor.h
    src/ui/CommunityWebView.cpp src/ui/CommunityWebView.h
    src/main.cpp
    src/app/MainWindowPresets.cpp src/app/MainWindowRoutes.cpp src/app/MainWindowPreviewActions.cpp
    src/app/MainWindowAgent.cpp src/app/AgentVideoFrames.cpp src/app/AgentVideoFrames.h src/ui/AgentPage.cpp src/ui/AgentPage.h
    src/app/MainWindowAgentFeatures.cpp src/app/MainWindowAgentInteractions.cpp
    src/ui/AgentPageDialogs.cpp
    src/ui/AgentComposer.cpp src/ui/AgentComposer.h
    src/ui/AgentChoicePopup.cpp src/ui/AgentChoicePopup.h
    src/ui/AgentMarkdownView.cpp src/ui/AgentMarkdownView.h
    src/ui/AgentProviderDialog.cpp src/ui/AgentProviderDialog.h
    src/ui/AgentInstructionsDialog.cpp src/ui/AgentInstructionsDialog.h
    src/ui/AgentMcpDialog.cpp src/ui/AgentMcpDialog.h
    src/ui/AgentTaskDialog.cpp src/ui/AgentTaskDialog.h
    src/app/MainWindowTimeGroups.cpp
    src/player/PlayerMenu.cpp
    src/player/PlayerResources.cpp
    src/player/PlayerLanguage.cpp
    src/app/MainWindow.cpp
    src/ui/FfmpegVersionsPage.cpp
    src/app/RendererPage.ui
    src/app/MainWindow.h
    src/app/Style.cpp
    src/app/Style.h
    src/backend/ThreeFpApi.cpp
    src/backend/ThreeFpApi.h
    src/backend/ThreeFpPlayer.cpp
    src/backend/ThreeFpPlayer.h
    src/backend/FrameTimeline.h
    src/backend/ExportPipeline.cpp
    src/backend/ExportPipeline.h
    src/backend/VapourSynthFrameServer.cpp
    src/backend/VapourSynthFrameServer.h
    src/graph/FilterCatalog.cpp
    src/graph/FilterCatalog.h
    src/graph/FilterGraph.cpp
    src/graph/FilterGraph.h
    src/graph/VpyScriptBuilder.cpp
    src/graph/VpyScriptBuilder.h
    src/ui/CollapsibleSection.cpp
    src/ui/CollapsibleSection.h
    src/ui/PreparedFiles.cpp
    src/ui/PreparedFiles.h
    src/ui/ExportWindow.cpp
    src/ui/ExportWindow.h
    src/ui/CompareView.cpp
    src/ui/CompareView.h
    src/ui/ParameterEditor.cpp
    src/ui/ParameterEditor.h
    src/ui/PreviewPane.cpp
    src/ui/PreviewPane.h
)

target_include_directories(VSRenderer PRIVATE src third_party/vapoursynth/include)
target_link_libraries(VSRenderer PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Network vsr_agent vsr_bluray vsr_components pdh psapi dxgi crypt32)
target_compile_definitions(VSRenderer PRIVATE VSR_VERSION="${PROJECT_VERSION}")

if(WIN32)
    set(VSR_WEBVIEW2_SDK "" CACHE PATH "Root of the Microsoft.Web.WebView2 NuGet package")
    set(webview2_sdk "${VSR_WEBVIEW2_SDK}")
    if(NOT webview2_sdk)
        set(webview2_sdk "$ENV{USERPROFILE}/.nuget/packages/microsoft.web.webview2/1.0.3719.77")
    endif()
    if(EXISTS "${webview2_sdk}/build/native/include/WebView2.h" AND
       EXISTS "${webview2_sdk}/runtimes/win-x64/native/WebView2Loader.dll")
        target_include_directories(VSRenderer SYSTEM PRIVATE "${webview2_sdk}/build/native/include")
        target_compile_definitions(VSRenderer PRIVATE VSR_WEBVIEW2)
        target_link_libraries(VSRenderer PRIVATE ole32)
        set_property(TARGET VSRenderer APPEND PROPERTY LINK_DEPENDS
            "${CMAKE_CURRENT_SOURCE_DIR}/assets/community-markdown/index.html"
            "${CMAKE_CURRENT_SOURCE_DIR}/assets/community-markdown/editor.html"
            "${CMAKE_CURRENT_SOURCE_DIR}/assets/community-markdown/editor.css"
            "${CMAKE_CURRENT_SOURCE_DIR}/assets/community-markdown/editor.js"
            "${CMAKE_CURRENT_SOURCE_DIR}/assets/community-markdown/document.css"
            "${CMAKE_CURRENT_SOURCE_DIR}/assets/community-markdown/enhancements.js"
            "${CMAKE_CURRENT_SOURCE_DIR}/assets/community-markdown/document.js")
        add_custom_command(TARGET VSRenderer POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                "${webview2_sdk}/runtimes/win-x64/native/WebView2Loader.dll"
                "$<TARGET_FILE_DIR:VSRenderer>/WebView2Loader.dll"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${webview2_sdk}/LICENSE.txt"
                "$<TARGET_FILE_DIR:VSRenderer>/WebView2-LICENSE.txt"
            COMMAND "${CMAKE_COMMAND}" -E copy_directory
                "${CMAKE_CURRENT_SOURCE_DIR}/assets/community-markdown"
                "$<TARGET_FILE_DIR:VSRenderer>/tools/vditor"
            VERBATIM)
    else()
        message(STATUS "WebView2 SDK absent: community webpages will use the system-browser fallback")
    endif()
    configure_file(assets/icons/renderer.rc "${CMAKE_CURRENT_BINARY_DIR}/renderer-icons.rc" @ONLY)
    set_source_files_properties("${CMAKE_CURRENT_BINARY_DIR}/renderer-icons.rc" PROPERTIES OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/icons/renderer.ico")
    target_sources(VSRenderer PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/renderer-icons.rc")
    option(VSR_STAGE_VS_RUNTIME "Stage local Python/VS runtime after linking" ON)
    if(VSR_STAGE_VS_RUNTIME)
    add_custom_command(TARGET VSRenderer POST_BUILD
        COMMAND powershell -NoProfile -ExecutionPolicy Bypass
            -File "${CMAKE_SOURCE_DIR}/tools/stage-vapoursynth-runtime.ps1"
            -OutputDirectory "$<TARGET_FILE_DIR:VSRenderer>/tools/vapoursynth"
        COMMENT "Staging bundled Python and VapourSynth runtime"
        VERBATIM
    )
    endif()
endif()

if(MSVC)
    target_compile_options(VSRenderer PRIVATE /W4 /permissive-)
else()
    target_compile_options(VSRenderer PRIVATE -Wall -Wextra -Wpedantic)
endif()

qt_add_executable(VSPlayer WIN32
    assets/icons/icons.qrc
    assets/startup.qrc assets/player-guide.qrc
    src/player/PlayerMenu.cpp src/player/PlayerMenu.h
    src/player/PlayerImageTools.cpp src/player/PlayerImageTools.h
    src/player/PlayerImageResample.cpp assets/image-tools.qrc
    src/player/main.cpp src/player/PlayerWindow.cpp src/player/PlayerControls.cpp src/player/PlayerInfo.cpp src/player/PlayerFailure.cpp
    src/player/PlayerWindow.h
    src/player/PlayerAudioMetadata.cpp src/player/PlayerAudioMetadata.h
    src/player/PlayerDiscMenu.cpp src/player/PlayerDiscMenu.h
    src/ui/FfmpegVersionsPage.cpp
    src/player/PlayerSettings.cpp src/player/PlayerColor.cpp src/player/PlayerMenus.cpp src/player/PlayerPlaylist.cpp src/player/PlayerAudio.cpp src/player/PlayerMediaMatching.cpp
    src/player/PlayerNetworkInput.cpp src/player/PlayerNetworkInput.h
    src/player/PlayerProfiles.cpp src/player/PlayerCache.cpp src/player/PlayerLanguage.cpp src/player/PlayerAssociations.cpp src/player/PlayerLoop.cpp src/player/PlayerThumbnails.cpp
    src/player/PlayerAiSubtitles.cpp src/player/PlayerAiSubtitles.h
    src/player/PlayerResources.cpp src/player/PlayerResources.h src/player/PlayerDecodeBuffer.cpp
    src/player/PlayerSubtitles.cpp src/player/PlayerSubtitles.h
    src/backend/LavPlayback.cpp src/backend/LavPlayback.h
    src/backend/ThreeFpApi.cpp src/backend/ThreeFpPlayer.cpp src/backend/VapourSynthFrameServer.cpp
    src/graph/FilterCatalog.cpp src/graph/FilterGraph.cpp src/graph/VpyScriptBuilder.cpp src/graph/PresetStore.cpp
    src/ui/PreviewPane.cpp
)
set_target_properties(VSPlayer PROPERTIES OUTPUT_NAME "vs-player")
foreach(program VSRenderer VSPlayer)
    if(TARGET vsr_planar_shader)
        add_dependencies(${program} vsr_planar_shader)
        add_custom_command(TARGET ${program} POST_BUILD
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/stage-planar-shader.py"
                --source "$<TARGET_FILE:vsr_planar_shader>"
                --output "$<TARGET_FILE_DIR:${program}>/tools/vapoursynth/Lib/site-packages/vapoursynth/plugins/vsrplacebo.dll"
                --color "${CMAKE_BINARY_DIR}/color" VERBATIM)
    endif()
endforeach()
foreach(ai_asset asr_worker.py qwen3_ort.py README.md UPSTREAM-LICENSE.txt ai-subtitles.example.json)
    configure_file("assets/ai-subtitles/${ai_asset}" "tools/ai-subtitles/${ai_asset}" COPYONLY)
endforeach()
set(bridge_dll "${CMAKE_SOURCE_DIR}/plugins/3fui-export-bridge/bin/Release/net10.0-windows10.0.17763.0/VsrExportBridge.3fui.dll")
if(EXISTS "${bridge_dll}")
    configure_file("${bridge_dll}" "tools/3fui-export/VsrExportBridge.3fui.dll" COPYONLY)
endif()
foreach(program VSRenderer VSPlayer)
    target_link_libraries(${program} PRIVATE vsr_components)
    add_custom_command(TARGET ${program} POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:Qt6::Concurrent>" "$<TARGET_FILE_DIR:${program}>"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:${program}>/tools/bd-download"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${CMAKE_SOURCE_DIR}/tools/download-bd.py" "$<TARGET_FILE_DIR:${program}>/tools/bd-download"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:${program}>/tools/update"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${CMAKE_SOURCE_DIR}/tools/apply-components.ps1" "$<TARGET_FILE_DIR:${program}>/tools/update"
        VERBATIM)
endforeach()
if(TARGET vsr_native_source)
    add_dependencies(VSRenderer vsr_native_source)
    add_dependencies(VSPlayer vsr_native_source)
endif()
if(TARGET vsr_color)
    add_dependencies(VSRenderer vsr_color)
    add_dependencies(VSPlayer vsr_color)
endif()
if(WIN32)
    add_executable(killvsp WIN32 tools/killvsp.c)
    set_target_properties(killvsp PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    if(MINGW)
        target_link_options(killvsp PRIVATE -municode)
    endif()
    configure_file(assets/icons/player.rc "${CMAKE_CURRENT_BINARY_DIR}/player-icons.rc" @ONLY)
    set_source_files_properties("${CMAKE_CURRENT_BINARY_DIR}/player-icons.rc" PROPERTIES OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/icons/player.ico;${CMAKE_CURRENT_SOURCE_DIR}/assets/icons/video.ico;${CMAKE_CURRENT_SOURCE_DIR}/assets/icons/image.ico")
    target_sources(VSPlayer PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/player-icons.rc")
endif()
include(tools/image-runtime.cmake)
include(tools/jxl-runtime.cmake)
target_link_libraries(VSCap PRIVATE vsr_jxl)
target_sources(vsr_image_core PRIVATE src/image/ImageHdr.cpp src/image/ImageHdr.h)
qt_add_library(vsr_image_decoder STATIC src/player/PlayerImage.cpp src/player/PlayerImage.h src/player/PlayerPng.cpp src/player/PlayerPng.h)
target_include_directories(vsr_image_decoder PUBLIC src)
target_link_libraries(vsr_image_decoder PUBLIC Qt6::Core Qt6::Gui PRIVATE avif vsr_turbojpeg vsr_image_core libdeflate_static vsr_jxl vsr_optional_runtime)
target_link_libraries(vsr_image_editor PRIVATE vsr_image_decoder)
include(tools/awj-runtime.cmake)
target_sources(VSPlayer PRIVATE src/player/PhotoCraftEditor.cpp src/player/PhotoCraftEditor.h)
include(tools/photocraft-runtime.cmake)
target_link_libraries(VSPlayer PRIVATE avif vsr_image_decoder vsr_image_core vsr_bluray)

target_include_directories(VSPlayer PRIVATE src third_party/vapoursynth/include)
target_link_libraries(VSPlayer PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Network ole32 oleaut32 strmiids uuid dxgi psapi pdh gdi32 shell32 dwmapi)
target_compile_definitions(VSPlayer PRIVATE VSR_VERSION="${PROJECT_VERSION}")

if(NOT EXISTS "${CMAKE_CURRENT_BINARY_DIR}/shaders/mpv-shaders.7z")
    foreach(program VSRenderer VSPlayer)
        add_custom_command(TARGET ${program} POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_directory
                "${CMAKE_SOURCE_DIR}/assets/mpv-shaders/bloc97--Anime4K" "$<TARGET_FILE_DIR:${program}>/shaders/mpv-shaders/bloc97--Anime4K"
            VERBATIM)
    endforeach()
endif()

# Player-only edition uses the same UI and native player core, with separate
# settings/association policy and a reduced preset surface.
get_target_property(VSR_PLAYER_LITE_SOURCES VSPlayer SOURCES)
list(FILTER VSR_PLAYER_LITE_SOURCES EXCLUDE REGEX "src/backend/(VapourSynthFrameServer|LavPlayback)\\.cpp|src/player/PlayerDiscMenu\\.cpp")
qt_add_executable(VSPlayerLite WIN32 ${VSR_PLAYER_LITE_SOURCES}
    src/backend/VapourSynthFrameServer.h src/player/PlayerLiteBackends.cpp
    src/player/PlayerDiscMenuNative.cpp)
set_target_properties(VSPlayerLite PROPERTIES
    OUTPUT_NAME "vs-player"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lite")
foreach(program VSPlayer VSPlayerLite)
    add_dependencies(${program} vsr_thumbnail)
    if(TARGET killvsp)
        add_dependencies(${program} killvsp)
    endif()
endforeach()
add_custom_command(TARGET VSPlayerLite POST_BUILD COMMAND "${CMAKE_COMMAND}" -E copy_if_different
    "$<TARGET_FILE:vsr_thumbnail>" "$<TARGET_FILE_DIR:VSPlayerLite>/vsr-thumbnail.dll")
add_custom_command(TARGET VSPlayerLite POST_BUILD COMMAND "${CMAKE_COMMAND}" -E copy_if_different
    "$<TARGET_FILE:vsr_thumbnail_worker>" "$<TARGET_FILE_DIR:VSPlayerLite>/vsr-thumbnail-worker.exe")
target_include_directories(VSPlayerLite PRIVATE src third_party/vapoursynth/include)
target_link_libraries(VSPlayerLite PRIVATE vsr_components avif vsr_image_decoder
    vsr_image_core vsr_bluray Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Network
    ole32 oleaut32 strmiids uuid dxgi psapi pdh gdi32 shell32)
target_compile_definitions(VSPlayerLite PRIVATE
    VSR_VERSION="${PROJECT_VERSION}" VSR_LITE_PLAYER=1)
if(MINGW)
    target_compile_options(VSPlayerLite PRIVATE -Os -ffunction-sections -fdata-sections)
    target_link_options(VSPlayerLite PRIVATE -Wl,--gc-sections)
endif()

if(Python3_EXECUTABLE AND EXISTS "${CMAKE_SOURCE_DIR}/.deps/color/ucrt64/bin/glslc.exe")
    foreach(program VSRenderer VSPlayer VSPlayerLite)
        add_custom_command(TARGET ${program} POST_BUILD
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/stage-shader-tools.py"
                --output "$<TARGET_FILE_DIR:${program}>" VERBATIM)
    endforeach()
endif()

include(CTest)
if(BUILD_TESTING)
    find_package(Qt6 6.8 REQUIRED COMPONENTS Test Network)
    add_executable(vsr_jog_display_probe tests/JogDisplayProbe.cpp)
    target_link_libraries(vsr_jog_display_probe PRIVATE d3d11 dxgi)
    qt_add_executable(vsr_shader_tests tests/TestShaderPackage.cpp)
    target_include_directories(vsr_shader_tests PRIVATE src)
    target_link_libraries(vsr_shader_tests PRIVATE vsr_shaders Qt6::Core Qt6::Test d3d11)
    add_test(NAME native-shader-packages COMMAND vsr_shader_tests)
    qt_add_executable(vsr_anime_fusion_tests tests/TestAnime4KFusion.cpp)
    target_include_directories(vsr_anime_fusion_tests PRIVATE src)
    target_link_libraries(vsr_anime_fusion_tests PRIVATE Qt6::Core Qt6::Test d3d11 d3dcompiler dxgi)
    add_test(NAME anime4k-fusion-correctness COMMAND vsr_anime_fusion_tests)
    add_executable(vsr_update_probe WIN32 tests/UpdateProbe.cpp)
    target_link_libraries(vsr_update_probe PRIVATE user32)
    if(MINGW)
        target_link_options(vsr_update_probe PRIVATE -municode)
    endif()
    qt_add_executable(vsr_cap_tests tests/TestCap.cpp src/cap/DesktopCapture.cpp)
    target_include_directories(vsr_cap_tests PRIVATE src)
    target_link_libraries(vsr_cap_tests PRIVATE Qt6::Widgets Qt6::Test d3d11 dxgi vsr_jxl)
    add_test(NAME cap-precision COMMAND vsr_cap_tests -o cap-precision-results.txt,txt)
    qt_add_executable(vsr_screenshot_color_tests tests/TestScreenshotColor.cpp src/cap/DesktopCapture.cpp src/image/ImageHdrSurface.cpp)
    target_include_directories(vsr_screenshot_color_tests PRIVATE src)
    target_link_libraries(vsr_screenshot_color_tests PRIVATE Qt6::Widgets Qt6::Test vsr_jxl d3d11 dxgi d3dcompiler)
    add_test(NAME screenshot-color-decisions COMMAND vsr_screenshot_color_tests -o screenshot-color-results.txt,txt)

    qt_add_executable(vsr_cap_workflow_tests tests/TestCapWorkflow.cpp src/cap/DesktopCapture.cpp src/cap/UiAccess.cpp src/image/ImageHdrSurface.cpp)
    target_include_directories(vsr_cap_workflow_tests PRIVATE src)
    target_compile_definitions(vsr_cap_workflow_tests PRIVATE VSR_VERSION="${PROJECT_VERSION}")
    target_link_libraries(vsr_cap_workflow_tests PRIVATE vsr_optional_runtime Qt6::Widgets Qt6::Test Qt6::Concurrent d3d11 dxgi d3dcompiler dwmapi advapi32 shell32 user32 vsr_jxl)
    add_test(NAME cap-workflow COMMAND vsr_cap_workflow_tests -o cap-workflow-results.txt,txt)
    set(VSR_NATIVE_SOURCE_ROOT "${CMAKE_SOURCE_DIR}/.deps/fff-123" CACHE PATH
        "Patched Native source tree used by native regression tests")
    if(EXISTS "${VSR_NATIVE_SOURCE_ROOT}/FFF.Native/3FP/Core/AvifIlocShim.cpp")
        qt_add_executable(vsr_avif_iloc_tests tests/TestAvifIloc.cpp)
        target_include_directories(vsr_avif_iloc_tests PRIVATE "${VSR_NATIVE_SOURCE_ROOT}/FFF.Native")
        target_link_libraries(vsr_avif_iloc_tests PRIVATE Qt6::Test)
        add_test(NAME native-avif-budget COMMAND vsr_avif_iloc_tests)
    endif()
    qt_add_executable(vsr_bluray_tests tests/TestBluray.cpp)
    set_target_properties(vsr_bluray_tests PROPERTIES OUTPUT_NAME "vsr-bluray-tests")
    target_link_libraries(vsr_bluray_tests PRIVATE vsr_bluray Qt6::Test)
    add_test(NAME bluray-metadata COMMAND vsr_bluray_tests)
    qt_add_executable(vsr_image_tests tests/TestImageDocument.cpp)
    target_link_libraries(vsr_image_tests PRIVATE vsr_image_core Qt6::Test)
    add_test(NAME image-document-core COMMAND vsr_image_tests)
    qt_add_executable(vsr_image_layer_tests tests/TestImageLayerOperations.cpp)
    target_link_libraries(vsr_image_layer_tests PRIVATE vsr_image_core Qt6::Test)
    add_test(NAME image-layer-operations COMMAND vsr_image_layer_tests)
    qt_add_executable(vsr_image_psd_tests tests/TestImagePsd.cpp)
    target_link_libraries(vsr_image_psd_tests PRIVATE vsr_image_core Qt6::Test)
    add_test(NAME image-psd-layers COMMAND vsr_image_psd_tests)
    qt_add_executable(vsr_image_adjustments_tests tests/TestImageAdjustments.cpp)
    target_link_libraries(vsr_image_adjustments_tests PRIVATE vsr_image_editor Qt6::Test)
    add_test(NAME image-adjustments-hdr COMMAND vsr_image_adjustments_tests)
    qt_add_executable(vsr_image_editor_advanced_tests tests/TestImageEditorAdvanced.cpp)
    target_link_libraries(vsr_image_editor_advanced_tests PRIVATE vsr_image_editor Qt6::Test)
    add_test(NAME image-editor-advanced-tools COMMAND vsr_image_editor_advanced_tests)
    qt_add_executable(vsr_image_editor_layout_tests tests/TestImageEditorLayout.cpp)
    target_link_libraries(vsr_image_editor_layout_tests PRIVATE vsr_image_editor Qt6::Test)
    add_test(NAME image-editor-layout COMMAND vsr_image_editor_layout_tests)
    qt_add_executable(vsr_image_editor_interaction_tests tests/TestImageEditorInteraction.cpp)
    target_link_libraries(vsr_image_editor_interaction_tests PRIVATE vsr_image_editor Qt6::Test)
    add_test(NAME image-editor-interaction COMMAND vsr_image_editor_interaction_tests)
    qt_add_executable(vsr_image_editor_tests tests/TestImageEditor.cpp
        src/player/PhotoCraftEditor.cpp src/player/PhotoCraftEditor.h
        src/player/PlayerImageTools.cpp src/player/PlayerImageTools.h src/player/PlayerImageResample.cpp
        src/ui/PreviewPane.cpp src/ui/PreviewPane.h assets/image-tools.qrc
        src/backend/ThreeFpApi.cpp src/graph/FilterCatalog.cpp)
    target_link_libraries(vsr_image_editor_tests PRIVATE vsr_image_editor Qt6::Test Qt6::Network shell32)
    add_test(NAME image-editor-tools COMMAND vsr_image_editor_tests)
    qt_add_executable(vsr_photocraft_tests tests/TestPhotoCraft.cpp
        src/player/PhotoCraftEditor.cpp src/player/PhotoCraftEditor.h
        src/player/PlayerImageTools.cpp src/player/PlayerImageTools.h src/player/PlayerImageResample.cpp
        src/ui/PreviewPane.cpp src/ui/PreviewPane.h assets/image-tools.qrc
        src/backend/ThreeFpApi.cpp src/graph/FilterCatalog.cpp)
    target_link_libraries(vsr_photocraft_tests PRIVATE vsr_image_decoder vsr_image_core Qt6::Widgets Qt6::Test Qt6::Network shell32)
    add_test(NAME photocraft-native-editor COMMAND vsr_photocraft_tests)
    qt_add_executable(vsr_graph_tests
        assets/startup.qrc
        tests/TestVpyScript.cpp
        src/graph/PresetStore.cpp
        src/graph/FilterCatalog.cpp
        src/graph/FilterCatalog.h
        src/graph/FilterGraph.cpp
        src/graph/FilterGraph.h
        src/graph/VpyScriptBuilder.cpp
        src/graph/VpyScriptBuilder.h
    )
    target_include_directories(vsr_graph_tests PRIVATE src)
    target_link_libraries(vsr_graph_tests PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME graph-and-vpy COMMAND vsr_graph_tests)

    qt_add_executable(vsr_parameter_tests assets/startup.qrc tests/TestParameterEditor.cpp src/ui/ParameterEditor.cpp src/ui/ParameterEditor.h src/graph/FilterCatalog.cpp src/graph/FilterGraph.cpp src/app/Style.cpp)
    target_include_directories(vsr_parameter_tests PRIVATE src)
    target_link_libraries(vsr_parameter_tests PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Test)
    add_test(NAME shader-parameters COMMAND vsr_parameter_tests)

    qt_add_executable(vsr_color_tests tests/TestColor.cpp assets/startup.qrc src/backend/ThreeFpApi.cpp
        src/backend/ThreeFpPlayer.cpp src/backend/VapourSynthFrameServer.cpp)
    target_include_directories(vsr_color_tests PRIVATE src third_party/vapoursynth/include)
    target_include_directories(vsr_color_tests PRIVATE "${VSR_FFMPEG_ROOT}/include")
    target_link_libraries(vsr_color_tests PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Test
        "${VSR_FFMPEG_ROOT}/lib/x64/avutil-61.lib")
    if(TARGET vsr_color)
        add_dependencies(vsr_color_tests vsr_color)
    endif()
    if(TARGET vsr_native_source)
        add_dependencies(vsr_color_tests vsr_native_source)
    endif()
    add_test(NAME d3d11-color-management COMMAND vsr_color_tests -o color-test-results.txt,txt)

    qt_add_executable(vsr_frame_bridge_tests
        assets/startup.qrc
        src/backend/StartupWarmup.cpp
        src/backend/StartupWarmup.h
        tests/TestFrameBridge.cpp
        src/graph/VpyScriptBuilder.cpp src/graph/FilterGraph.cpp src/graph/FilterCatalog.cpp
        src/ui/MultiCompareView.cpp src/ui/MultiCompareView.h
        src/ui/CompareView.cpp
        src/ui/CompareView.h
        src/backend/ThreeFpApi.cpp
        src/backend/ThreeFpApi.h
        src/backend/ThreeFpPlayer.cpp
        src/backend/ThreeFpPlayer.h
        src/backend/VapourSynthFrameServer.cpp
        src/backend/VapourSynthFrameServer.h
        src/ui/PreviewPane.cpp
        src/ui/PreviewPane.h
    )
    target_include_directories(vsr_frame_bridge_tests PRIVATE src third_party/vapoursynth/include)
    target_link_libraries(vsr_frame_bridge_tests PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Test)
    add_test(NAME vapoursynth-to-3fp-frame-bridge COMMAND vsr_frame_bridge_tests)

    qt_add_executable(vsr_preview_tests
        tests/TestPreviewPane.cpp
        src/ui/MultiCompareView.cpp src/ui/MultiCompareView.h
        src/ui/CompareView.cpp
        src/ui/CompareView.h
        src/ui/PreviewPane.cpp
        src/ui/PreviewPane.h
    )
    target_include_directories(vsr_preview_tests PRIVATE src)
    target_link_libraries(vsr_preview_tests PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Test)
    add_test(NAME preview-zoom-and-pan COMMAND vsr_preview_tests)

    qt_add_executable(vsr_export_tests
        tests/TestExportPipeline.cpp
        src/app/Style.cpp
        src/app/Style.h
        src/ui/PreparedFiles.cpp
        src/ui/PreparedFiles.h
        src/ui/ExportWindow.cpp
        src/ui/ExportWindow.h
        src/backend/ExportPipeline.cpp
        src/backend/ExportPipeline.h
    )
    add_dependencies(vsr_export_tests VSExportWorker)
    target_include_directories(vsr_export_tests PRIVATE src)
    target_link_libraries(vsr_export_tests PRIVATE Qt6::Core Qt6::Widgets Qt6::Test)
    add_test(NAME export-command-compatibility COMMAND vsr_export_tests -o export-test-results.txt,txt)
    target_link_libraries(vsr_export_tests PRIVATE Qt6::Network)

    get_target_property(analysis_test_sources VSRenderer SOURCES)
    list(FILTER analysis_test_sources EXCLUDE REGEX "src/main.cpp|VSRenderer_autogen")
    qt_add_executable(vsr_analysis_tests tests/TestAnalysis.cpp ${analysis_test_sources})
    set_property(TARGET vsr_analysis_tests PROPERTY AUTOUIC_SEARCH_PATHS "${CMAKE_CURRENT_SOURCE_DIR}/src/app")
    target_include_directories(vsr_analysis_tests PRIVATE src third_party/vapoursynth/include)
    target_link_libraries(vsr_analysis_tests PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Test Qt6::Network vsr_agent vsr_bluray vsr_components pdh psapi dxgi crypt32)
    target_compile_definitions(vsr_analysis_tests PRIVATE VSR_VERSION="${PROJECT_VERSION}")
    add_test(NAME direct-video-comparison COMMAND vsr_analysis_tests -o analysis-test-results.txt,txt)

    qt_add_executable(vsr_agent_tests tests/TestAgent.cpp)
    target_link_libraries(vsr_agent_tests PRIVATE vsr_agent Qt6::Test)
    add_test(NAME agent-protocol COMMAND vsr_agent_tests -o agent-protocol-results.txt,txt)
    qt_add_executable(vsr_agent_tool_tests tests/TestAgentToolLibrary.cpp)
    target_link_libraries(vsr_agent_tool_tests PRIVATE vsr_agent Qt6::Test)
    add_test(NAME agent-tool-library COMMAND vsr_agent_tool_tests)
    qt_add_executable(vsr_agent_instruction_tests tests/TestAgentInstructions.cpp)
    target_link_libraries(vsr_agent_instruction_tests PRIVATE vsr_agent Qt6::Test)
    add_test(NAME agent-instructions COMMAND vsr_agent_instruction_tests)
    qt_add_executable(vsr_agent_mcp_tests tests/TestAgentMcp.cpp src/ui/AgentMcpDialog.cpp src/ui/AgentMcpDialog.h)
    target_link_libraries(vsr_agent_mcp_tests PRIVATE vsr_agent Qt6::Widgets Qt6::Test)
    add_test(NAME agent-mcp COMMAND vsr_agent_mcp_tests)
    qt_add_executable(vsr_agent_advanced_tests tests/TestAgentAdvanced.cpp)
    target_link_libraries(vsr_agent_advanced_tests PRIVATE vsr_agent Qt6::Test)
    add_test(NAME agent-context-and-tasks COMMAND vsr_agent_advanced_tests)
    qt_add_executable(vsr_agent_input_tests tests/TestAgentInput.cpp)
    target_link_libraries(vsr_agent_input_tests PRIVATE vsr_agent Qt6::Test)
    add_test(NAME agent-input COMMAND vsr_agent_input_tests)
    qt_add_executable(vsr_agent_model_tests tests/TestAgentModelCapabilities.cpp)
    target_link_libraries(vsr_agent_model_tests PRIVATE vsr_agent Qt6::Test)
    add_test(NAME agent-model-capabilities COMMAND vsr_agent_model_tests)
    qt_add_executable(vsr_agent_ui_tests tests/TestAgentUi.cpp src/app/Style.cpp
        src/ui/AgentPage.cpp src/ui/AgentPage.h src/ui/AgentPageDialogs.cpp
        src/ui/AgentComposer.cpp src/ui/AgentComposer.h
        src/ui/AgentChoicePopup.cpp src/ui/AgentChoicePopup.h
        src/ui/AgentMarkdownView.cpp src/ui/AgentMarkdownView.h
        src/ui/AgentProviderDialog.cpp src/ui/AgentProviderDialog.h)
    target_link_libraries(vsr_agent_ui_tests PRIVATE vsr_agent Qt6::Widgets Qt6::Test)
    add_test(NAME agent-ui COMMAND vsr_agent_ui_tests)
    qt_add_executable(vsr_agent_dialog_ui_tests tests/TestAgentDialogUi.cpp src/app/Style.cpp
        src/ui/AgentProviderDialog.cpp src/ui/AgentProviderDialog.h
        src/ui/AgentTaskDialog.cpp src/ui/AgentTaskDialog.h
        src/ui/AgentMarkdownView.cpp src/ui/AgentMarkdownView.h)
    target_link_libraries(vsr_agent_dialog_ui_tests PRIVATE vsr_agent Qt6::Widgets Qt6::Test)
    add_test(NAME agent-dialog-ui COMMAND vsr_agent_dialog_ui_tests -o agent-dialog-ui-results.txt,txt)
    qt_add_executable(vsr_agent_transcript_tests tests/TestAgentTranscript.cpp
        src/ui/AgentMarkdownView.cpp src/ui/AgentMarkdownView.h src/app/Style.cpp)
    target_link_libraries(vsr_agent_transcript_tests PRIVATE vsr_agent Qt6::Widgets Qt6::Test)
    add_test(NAME agent-transcript COMMAND vsr_agent_transcript_tests -o agent-transcript-results.txt,txt)
    qt_add_executable(vsr_agent_access_tests tests/TestAgentAccess.cpp)
    target_link_libraries(vsr_agent_access_tests PRIVATE vsr_agent Qt6::Test)
    add_test(NAME agent-access COMMAND vsr_agent_access_tests -o agent-access-results.txt,txt)
    qt_add_executable(vsr_agent_local_files_tests tests/TestAgentLocalFiles.cpp)
    target_link_libraries(vsr_agent_local_files_tests PRIVATE vsr_agent Qt6::Test)
    add_test(NAME agent-local-files COMMAND vsr_agent_local_files_tests -o agent-local-files-results.txt,txt)
    qt_add_executable(vsr_agent_local_process_tests tests/TestAgentLocalProcess.cpp)
    target_link_libraries(vsr_agent_local_process_tests PRIVATE vsr_agent Qt6::Test)
    add_test(NAME agent-local-process COMMAND vsr_agent_local_process_tests -o agent-local-process-results.txt,txt)
    qt_add_executable(vsr_agent_image_messages_tests tests/TestAgentImageMessages.cpp)
    target_link_libraries(vsr_agent_image_messages_tests PRIVATE vsr_agent Qt6::Test)
    add_test(NAME agent-image-messages COMMAND vsr_agent_image_messages_tests -o agent-image-messages-results.txt,txt)
    qt_add_executable(vsr_agent_local_images_tests tests/TestAgentLocalImages.cpp)
    target_link_libraries(vsr_agent_local_images_tests PRIVATE vsr_agent Qt6::Test)
    add_test(NAME agent-local-images COMMAND vsr_agent_local_images_tests -o agent-local-images-results.txt,txt)
    qt_add_executable(vsr_agent_video_frame_tests tests/TestAgentVideoFrames.cpp src/app/AgentVideoFrames.cpp src/backend/VapourSynthFrameServer.cpp)
    target_include_directories(vsr_agent_video_frame_tests PRIVATE src third_party/vapoursynth/include)
    target_link_libraries(vsr_agent_video_frame_tests PRIVATE vsr_agent Qt6::Test)
    add_test(NAME agent-video-frames COMMAND vsr_agent_video_frame_tests -o agent-video-frame-results.txt,txt)
    qt_add_executable(vsr_agent_integration_tests tests/TestAgentIntegration.cpp ${analysis_test_sources})
    target_include_directories(vsr_agent_integration_tests PRIVATE src third_party/vapoursynth/include)
    target_link_libraries(vsr_agent_integration_tests PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Test Qt6::Network vsr_agent vsr_bluray vsr_components pdh psapi dxgi crypt32)
    target_compile_definitions(vsr_agent_integration_tests PRIVATE VSR_VERSION="${PROJECT_VERSION}")
    add_test(NAME agent-software-integration COMMAND vsr_agent_integration_tests -o agent-integration-results.txt,txt)

    get_target_property(player_test_sources VSPlayer SOURCES)
    list(FILTER player_test_sources EXCLUDE REGEX "src/player/main.cpp|VSPlayer_autogen")
    qt_add_executable(vsr_player_tests tests/TestPlayer.cpp ${player_test_sources})
    add_dependencies(vsr_player_tests VSPlayer)
    target_include_directories(vsr_player_tests PRIVATE src third_party/vapoursynth/include)
    target_link_libraries(vsr_player_tests PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Test Qt6::Network ole32 oleaut32 strmiids uuid dxgi psapi pdh gdi32 shell32)
    target_link_libraries(vsr_player_tests PRIVATE avif vsr_turbojpeg vsr_image_editor vsr_bluray)
    target_link_libraries(vsr_player_tests PRIVATE vsr_components)
    target_compile_definitions(vsr_player_tests PRIVATE VSR_VERSION="${PROJECT_VERSION}")
    add_test(NAME vs-player-playback COMMAND vsr_player_tests -o player-test-results.txt,txt)
    get_target_property(lite_test_sources VSPlayerLite SOURCES)
    list(FILTER lite_test_sources EXCLUDE REGEX "src/player/main.cpp|VSPlayerLite_autogen")
    qt_add_executable(vsr_player_lite_tests tests/TestPlayerLite.cpp ${lite_test_sources})
    target_include_directories(vsr_player_lite_tests PRIVATE src third_party/vapoursynth/include)
    add_dependencies(vsr_player_tests vsr_jog_display_probe)
    add_dependencies(vsr_player_lite_tests vsr_jog_display_probe)
    target_link_libraries(vsr_player_lite_tests PRIVATE vsr_components avif vsr_image_decoder
        vsr_image_core vsr_bluray Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Network Qt6::Test
        ole32 oleaut32 strmiids uuid dxgi psapi pdh gdi32 shell32)
    target_compile_definitions(vsr_player_lite_tests PRIVATE VSR_VERSION="${PROJECT_VERSION}" VSR_LITE_PLAYER=1)
    add_test(NAME lite-native-playback COMMAND vsr_player_lite_tests -o player-lite-results.txt,txt)
    add_test(NAME player-language-packs COMMAND "${CMAKE_BINARY_DIR}/tools/vapoursynth/python.exe" "${CMAKE_SOURCE_DIR}/tools/check-player-languages.py")

    qt_add_executable(vsr_update_tests tests/TestUpdates.cpp src/app/Style.cpp)
    target_include_directories(vsr_update_tests PRIVATE src)
    target_link_libraries(vsr_update_tests PRIVATE Qt6::Core Qt6::Widgets Qt6::Network Qt6::Test)
    target_link_libraries(vsr_update_tests PRIVATE vsr_components vsr_optional_runtime)
    add_dependencies(vsr_update_tests vsr_update_probe)
    target_compile_definitions(vsr_update_tests PRIVATE VSR_VERSION="${PROJECT_VERSION}")
    add_test(NAME portable-full-update COMMAND vsr_update_tests -o update-test-results.txt,txt)

    if(WIN32)
        set_tests_properties(agent-protocol agent-tool-library agent-software-integration agent-instructions agent-mcp agent-context-and-tasks agent-input agent-model-capabilities agent-ui agent-dialog-ui agent-transcript agent-access agent-local-files agent-local-process agent-image-messages agent-local-images portable-full-update vs-player-playback direct-video-comparison graph-and-vpy vapoursynth-to-3fp-frame-bridge preview-zoom-and-pan export-command-compatibility
            PROPERTIES ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")
    endif()
endif()

foreach(player VSPlayer VSPlayerLite vsr_player_tests vsr_player_lite_tests)
    if(TARGET ${player})
        target_link_libraries(${player} PRIVATE Qt6::Svg)
    endif()
endforeach()

foreach(program VSRenderer VSPlayer VSPlayerLite vsr_graph_tests vsr_parameter_tests vsr_analysis_tests vsr_agent_integration_tests vsr_player_tests vsr_player_lite_tests)
    if(TARGET ${program})
        target_link_libraries(${program} PRIVATE vsr_shaders)
    endif()
endforeach()

add_dependencies(VSRenderer VSExportWorker)

if(BUILD_TESTING)
    add_executable(vsr_audio_path_tests tests/TestAudioPathPolicy.cpp)
    add_executable(vsr_shell_thumbnail_probe tests/ThumbnailProbe.cpp)
    set_target_properties(vsr_shell_thumbnail_probe PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    target_link_libraries(vsr_shell_thumbnail_probe PRIVATE ole32 shell32 shlwapi uuid gdi32)
    if(MINGW)
        target_link_options(vsr_shell_thumbnail_probe PRIVATE -static -municode)
    endif()
    add_dependencies(vsr_shell_thumbnail_probe vsr_thumbnail)
    add_test(NAME shell-thumbnail-decoding COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test-shell-thumbnails.py"
        $<TARGET_FILE:vsr_shell_thumbnail_probe> $<TARGET_FILE:vsr_thumbnail> "${CMAKE_BINARY_DIR}/ffmpeg.exe")
    target_include_directories(vsr_audio_path_tests PRIVATE src)
    add_test(NAME audio-path-policy COMMAND vsr_audio_path_tests)
    add_executable(vsr_export_pipe_fixture tests/ExportPipeFixture.cpp)
    add_test(NAME detached-export-worker COMMAND "${CMAKE_BINARY_DIR}/tools/vapoursynth/python.exe" "${CMAKE_SOURCE_DIR}/tests/test-detached-worker.py" $<TARGET_FILE:VSExportWorker> $<TARGET_FILE:vsr_export_pipe_fixture>)
    add_test(NAME detached-export-gui-survival COMMAND "${CMAKE_BINARY_DIR}/tools/vapoursynth/python.exe" "${CMAKE_SOURCE_DIR}/tests/test-gui-worker-survival.py" $<TARGET_FILE:vsr_export_tests> $<TARGET_FILE:VSExportWorker> $<TARGET_FILE:vsr_export_pipe_fixture>)
    qt_add_executable(vsr_thumbnail_tests tests/TestTimelineThumbnail.cpp)
    target_include_directories(vsr_thumbnail_tests PRIVATE src)
    target_link_libraries(vsr_thumbnail_tests PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Test)
    add_test(NAME timeline-thumbnail-correctness COMMAND vsr_thumbnail_tests)
    if(WIN32)
        set_tests_properties(agent-video-frames detached-export-worker detached-export-gui-survival anime4k-fusion-correctness timeline-thumbnail-correctness
            PROPERTIES ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>"
            ENVIRONMENT "QT_QPA_PLATFORM_PLUGIN_PATH=$<TARGET_FILE_DIR:Qt6::Core>/../plugins/platforms")
    endif()
endif()
