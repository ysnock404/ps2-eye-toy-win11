cmake_minimum_required(VERSION 3.21)

project(EyeToyWinUSB
    VERSION 0.1.0
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(OpenCV REQUIRED COMPONENTS core imgcodecs imgproc highgui)

if(POLICY CMP0144)
    cmake_policy(SET CMP0144 NEW)
endif()
find_package(libusb CONFIG QUIET)
if(NOT TARGET libusb::libusb)
    find_package(libusb-1.0 CONFIG QUIET)
endif()
if(TARGET libusb::libusb)
    set(EYETOY_LIBUSB_TARGET libusb::libusb)
elseif(TARGET libusb::libusb-1.0)
    set(EYETOY_LIBUSB_TARGET libusb::libusb-1.0)
elseif(TARGET libusb-1.0::libusb-1.0)
    set(EYETOY_LIBUSB_TARGET libusb-1.0::libusb-1.0)
else()
    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
        pkg_check_modules(LIBUSB QUIET IMPORTED_TARGET libusb-1.0)
    endif()

    if(TARGET PkgConfig::LIBUSB)
        set(EYETOY_LIBUSB_TARGET PkgConfig::LIBUSB)
    else()
        find_path(LIBUSB_INCLUDE_DIR
            NAMES libusb-1.0/libusb.h libusb.h
            HINTS
                "${LIBUSB_ROOT}"
                "${LIBUSB_DIR}"
                "$ENV{LIBUSB_ROOT}"
                "$ENV{LIBUSB_DIR}"
            PATH_SUFFIXES include)
        find_library(LIBUSB_LIBRARY
            NAMES libusb-1.0 usb-1.0
            HINTS
                "${LIBUSB_ROOT}"
                "${LIBUSB_DIR}"
                "$ENV{LIBUSB_ROOT}"
                "$ENV{LIBUSB_DIR}"
            PATH_SUFFIXES
                lib lib64
                MS64 dll
                VS2022/MS64/dll
                VS2019/MS64/dll
                VS2017/MS64/dll
                VS2015/MS64/dll
                VS2013/MS64/dll)

        if(NOT LIBUSB_INCLUDE_DIR OR NOT LIBUSB_LIBRARY)
            message(FATAL_ERROR
                "libusb-1.0 was not found. Use vcpkg, pkg-config, or set "
                "LIBUSB_ROOT to a libusb install containing include/ and lib/.")
        endif()

        add_library(libusb_manual UNKNOWN IMPORTED)
        set_target_properties(libusb_manual PROPERTIES
            IMPORTED_LOCATION "${LIBUSB_LIBRARY}"
            INTERFACE_INCLUDE_DIRECTORIES "${LIBUSB_INCLUDE_DIR}")
        set(EYETOY_LIBUSB_TARGET libusb_manual)
    endif()
endif()

add_executable(eyetoy_winusb
    src/main.cpp
    src/usb_device.cpp
    src/eyetoy_init.cpp
    src/eyetoy_stream.cpp
    src/frame_decoder.cpp
    src/ipu_mpeg_converter.cpp
    src/mpeg_ts_streamer.cpp)

add_executable(obs_virtualcam_writer
    src/obs_virtualcam_writer.cpp)

target_include_directories(eyetoy_winusb
    PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
        ${OpenCV_INCLUDE_DIRS})

target_link_libraries(eyetoy_winusb
    PRIVATE
        ${EYETOY_LIBUSB_TARGET}
        ${OpenCV_LIBS})

if(MSVC)
    target_compile_options(eyetoy_winusb PRIVATE /W4 /permissive-)
    target_compile_definitions(eyetoy_winusb PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
    target_compile_options(obs_virtualcam_writer PRIVATE /W4 /permissive-)
    target_compile_definitions(obs_virtualcam_writer PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(eyetoy_winusb PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(obs_virtualcam_writer PRIVATE -Wall -Wextra -Wpedantic)
endif()

install(TARGETS eyetoy_winusb obs_virtualcam_writer RUNTIME DESTINATION bin)
