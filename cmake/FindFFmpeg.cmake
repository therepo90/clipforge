# Finds a prebuilt shared FFmpeg (headers + import libraries + DLLs) under FFMPEG_ROOT and defines
# FFmpeg::<component> imported targets plus FFmpeg_BIN_DIR (where the DLLs are, for copying next to executables).
#
#   find_package(FFmpeg REQUIRED COMPONENTS avformat avcodec avutil)

set(FFMPEG_ROOT "" CACHE PATH "Root of a prebuilt shared FFmpeg (contains include/, lib/, bin/)")

find_path(FFmpeg_INCLUDE_DIR libavutil/avutil.h HINTS "${FFMPEG_ROOT}/include")
find_path(FFmpeg_BIN_DIR NAMES ffmpeg.exe ffmpeg HINTS "${FFMPEG_ROOT}/bin" NO_DEFAULT_PATH)

foreach(component IN LISTS FFmpeg_FIND_COMPONENTS)
    find_library(FFmpeg_${component}_LIBRARY ${component} HINTS "${FFMPEG_ROOT}/lib")
    if(FFmpeg_INCLUDE_DIR AND FFmpeg_${component}_LIBRARY)
        set(FFmpeg_${component}_FOUND TRUE)
        if(NOT TARGET FFmpeg::${component})
            # The import library is all the linker needs; the DLL is found at run time.
            add_library(FFmpeg::${component} UNKNOWN IMPORTED)
            set_target_properties(FFmpeg::${component} PROPERTIES
                IMPORTED_LOCATION "${FFmpeg_${component}_LIBRARY}"
                INTERFACE_INCLUDE_DIRECTORIES "${FFmpeg_INCLUDE_DIR}")
        endif()
    endif()
endforeach()

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(FFmpeg REQUIRED_VARS FFmpeg_INCLUDE_DIR HANDLE_COMPONENTS)
