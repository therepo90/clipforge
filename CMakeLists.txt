cmake_minimum_required(VERSION 3.28)

project(sillyclipforge VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

# Prebuilt binaries in deps/ (scripts/deps.sh); the presets point CMAKE_PREFIX_PATH and FFMPEG_ROOT there.
find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Concurrent Multimedia Network Test)
find_package(FFmpeg REQUIRED COMPONENTS avformat avcodec avutil swscale swresample)

qt_standard_project_setup()
enable_testing()

if(MSVC)
    add_compile_options(/W4 /permissive- /utf-8)
    # Release keeps symbols (.pdb next to the exe) so crash and hang dumps in ~/SillyClipforge/logs/dumps show stacks.
    add_compile_options($<$<CONFIG:Release>:/Zi>)
    add_link_options($<$<CONFIG:Release>:/DEBUG> $<$<CONFIG:Release>:/OPT:REF> $<$<CONFIG:Release>:/OPT:ICF>)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# Core: project model and media access. No widgets, so tests run without a display.
add_library(clipforge_core STATIC
    src/core/AppLog.cpp
    src/core/AudioEnvelope.cpp
    src/core/Callouts.cpp
    src/core/Compositor.cpp
    src/core/EditingDimensions.cpp
    src/core/EditHistory.cpp
    src/core/HangDetector.cpp
    src/core/Playback.cpp
    src/core/ProjectFile.cpp
    src/core/Snapping.cpp
    src/core/Timecode.cpp
    src/core/Timeline.cpp
    src/core/TimelineEditor.cpp
    src/media/AudioDecoder.cpp
    src/media/AudioEffects.cpp
    src/media/AudioMixer.cpp
    src/media/AudioOutput.cpp
    src/media/Exporter.cpp
    src/media/FfmpegLog.cpp
    src/media/FrameDecoder.cpp
    src/media/FrameRenderer.cpp
    src/media/MediaProbe.cpp
    src/media/ProducePresets.cpp
    src/media/ThumbnailCache.cpp
    src/media/WaveformCache.cpp
)
target_include_directories(clipforge_core PUBLIC src)
# Qt Gui only for QImage; nothing in core needs a display. Multimedia only for the audio sink.
target_link_libraries(clipforge_core PUBLIC Qt6::Core Qt6::Gui Qt6::Concurrent Qt6::Multimedia
    PRIVATE FFmpeg::avformat FFmpeg::avcodec FFmpeg::avutil FFmpeg::swscale FFmpeg::swresample)

# Automation: the MCP protocol, the tool list and the local pipe between clipforge-mcp and the app (ADR 0011).
add_library(clipforge_automation STATIC
    src/automation/AutomationServer.cpp
    src/automation/AutomationTools.cpp
    src/automation/ClaudeDesktopConfig.cpp
    src/automation/McpServer.cpp
    src/automation/PipeConnection.cpp
)
target_include_directories(clipforge_automation PUBLIC src)
target_link_libraries(clipforge_automation PUBLIC clipforge_core Qt6::Core Qt6::Network)

add_library(clipforge_ui STATIC
    src/ui/AudioPanel.cpp
    src/ui/AutomationController.cpp
    src/ui/CalloutsPanel.cpp
    src/ui/ClaudeSetupDialog.cpp
    src/ui/ClipBinPanel.cpp
    src/ui/EditingDimensionsDialog.cpp
    src/ui/FrameView.cpp
    src/ui/LibraryPanel.cpp
    src/ui/Icons.cpp
    src/ui/MainWindow.cpp
    src/ui/MediaTileList.cpp
    src/ui/PreviewPanel.cpp
    src/ui/ProduceDialog.cpp
    src/ui/ShortcutsDialog.cpp
    src/ui/Theme.cpp
    src/ui/TimelinePanel.cpp
    src/ui/TimelineView.cpp
    src/ui/Workspace.cpp
    src/ui/ToolPanel.cpp
)
target_link_libraries(clipforge_ui PUBLIC clipforge_core clipforge_automation Qt6::Widgets)

# The .exe's icon in Explorer comes from assets/sillyclipforge.ico, written by sillyclipforge-icon-export from the icon
# drawn in code (Icons::appIcon).
set(CLIPFORGE_APP_SOURCES src/app/main.cpp src/app/CrashGuard.cpp)
if(WIN32)
    list(APPEND CLIPFORGE_APP_SOURCES src/app/sillyclipforge.rc)
endif()
qt_add_executable(SillyClipforge WIN32 MACOSX_BUNDLE ${CLIPFORGE_APP_SOURCES})

qt_add_executable(sillyclipforge-icon-export src/app/IconExport.main.cpp)
target_link_libraries(sillyclipforge-icon-export PRIVATE clipforge_ui)
target_link_libraries(SillyClipforge PRIVATE clipforge_ui FFmpeg::avutil)
if(WIN32)
    # CrashGuard: minidumps and process status.
    target_link_libraries(SillyClipforge PRIVATE dbghelp psapi)
endif()
target_compile_definitions(SillyClipforge PRIVATE CLIPFORGE_VERSION="${PROJECT_VERSION}")

# The MCP server agents start over stdio; next to SillyClipforge.exe, whose deployed Qt DLLs it uses.
qt_add_executable(sillyclipforge-mcp src/app/Mcp.main.cpp)
target_link_libraries(sillyclipforge-mcp PRIVATE clipforge_automation)
add_dependencies(sillyclipforge-mcp SillyClipforge)

set(CLIPFORGE_QT_BIN_DIR "${QT6_INSTALL_PREFIX}/${QT6_INSTALL_BINS}")

if(WIN32)
    # Make the build directory runnable: Qt DLLs and plugins via windeployqt, FFmpeg DLLs copied.
    file(GLOB CLIPFORGE_FFMPEG_DLLS "${FFmpeg_BIN_DIR}/*.dll")
    add_custom_command(TARGET SillyClipforge POST_BUILD
        COMMAND "${CLIPFORGE_QT_BIN_DIR}/windeployqt.exe" --no-translations --no-compiler-runtime
            --no-system-d3d-compiler --no-opengl-sw --verbose 0 "$<TARGET_FILE:SillyClipforge>"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CLIPFORGE_FFMPEG_DLLS} "$<TARGET_FILE_DIR:SillyClipforge>"
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/assets/library" "$<TARGET_FILE_DIR:SillyClipforge>/library"
        VERBATIM
    )
endif()

# A test lives next to the code it tests: Thing.cpp -> Thing.test.cpp.
function(clipforge_add_test name source)
    qt_add_executable(${name} ${source} src/testing/NoErrorDialogs.cpp)
    target_link_libraries(${name} PRIVATE clipforge_core Qt6::Test)
    # Away from clipforge.exe: the Qt copied next to the app has only the plugins the app needs, and a test
    # picking those up instead of deps/ fails (and used to show a dialog on the desktop).
    set_target_properties(${name} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tests")
    target_compile_definitions(${name} PRIVATE
        CLIPFORGE_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/src/media/fixtures")
    add_test(NAME ${name} COMMAND ${name})
    # Tests find the Qt and FFmpeg DLLs through PATH instead of copies next to each test.
    set_tests_properties(${name} PROPERTIES ENVIRONMENT_MODIFICATION
        "PATH=path_list_prepend:${CLIPFORGE_QT_BIN_DIR};PATH=path_list_prepend:${FFmpeg_BIN_DIR}")
endfunction()

# Window-level tests on Qt's offscreen platform: real widgets and key handling, no display needed.
function(clipforge_add_ui_test name source)
    clipforge_add_test(${name} ${source})
    target_link_libraries(${name} PRIVATE clipforge_ui)
    set_property(TEST ${name} APPEND PROPERTY ENVIRONMENT_MODIFICATION
        "QT_QPA_PLATFORM=set:offscreen"
        "QT_PLUGIN_PATH=set:${QT6_INSTALL_PREFIX}/${QT6_INSTALL_PLUGINS}")
endfunction()

clipforge_add_ui_test(MainWindowIntegrationTest src/ui/MainWindow.integration.test.cpp)
# Needs a QGuiApplication for text rendering, so it runs like the window test.
clipforge_add_ui_test(ExporterTest src/media/Exporter.test.cpp)
clipforge_add_ui_test(CompositorTest src/core/Compositor.test.cpp)
clipforge_add_test(CalloutsTest src/core/Callouts.test.cpp)
clipforge_add_test(AudioEnvelopeTest src/core/AudioEnvelope.test.cpp)
clipforge_add_test(AppLogTest src/core/AppLog.test.cpp)
clipforge_add_test(HangDetectorTest src/core/HangDetector.test.cpp)
clipforge_add_test(EditingDimensionsTest src/core/EditingDimensions.test.cpp)
clipforge_add_test(ProducePresetsTest src/media/ProducePresets.test.cpp)
clipforge_add_test(McpServerTest src/automation/McpServer.test.cpp)
target_link_libraries(McpServerTest PRIVATE clipforge_automation)
clipforge_add_test(AutomationServerTest src/automation/AutomationServer.test.cpp)
target_link_libraries(AutomationServerTest PRIVATE clipforge_automation)
clipforge_add_test(ClaudeDesktopConfigTest src/automation/ClaudeDesktopConfig.test.cpp)
target_link_libraries(ClaudeDesktopConfigTest PRIVATE clipforge_automation)
clipforge_add_test(TimecodeTest src/core/Timecode.test.cpp)
clipforge_add_test(TimelineTest src/core/Timeline.test.cpp)
clipforge_add_test(TimelineEditorTest src/core/TimelineEditor.test.cpp)
clipforge_add_test(SnappingTest src/core/Snapping.test.cpp)
clipforge_add_test(PlaybackTest src/core/Playback.test.cpp)
clipforge_add_test(ProjectFileTest src/core/ProjectFile.test.cpp)
clipforge_add_test(MediaProbeTest src/media/MediaProbe.test.cpp)
clipforge_add_test(FrameDecoderTest src/media/FrameDecoder.test.cpp)
clipforge_add_test(FrameRendererTest src/media/FrameRenderer.test.cpp)
clipforge_add_test(AudioDecoderTest src/media/AudioDecoder.test.cpp)
clipforge_add_test(AudioMixerTest src/media/AudioMixer.test.cpp)
clipforge_add_test(AudioEffectsTest src/media/AudioEffects.test.cpp)
clipforge_add_test(WaveformCacheTest src/media/WaveformCache.test.cpp)
clipforge_add_test(ThumbnailCacheTest src/media/ThumbnailCache.test.cpp)
