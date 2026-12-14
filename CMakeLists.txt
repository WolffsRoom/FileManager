cmake_minimum_required(VERSION 3.14)

# File Manager: FMVita's capabilities on the system's native UI framework (ScePaf).
#
# Standard hard-float VitaSDK: ScePaf takes float arguments in VFP registers (a
# softfp build crashed in transition::DoReverse with -100.0f read as a pointer).
if(NOT DEFINED ENV{VITASDK})
  message(FATAL_ERROR "VITASDK not set. Use scripts/build.sh (runs the softfp Docker image).")
endif()
set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "Vita toolchain")

project(FileManager C CXX ASM)
include("$ENV{VITASDK}/share/vita.cmake" REQUIRED)

option(FM_NATIVE_PROFILE "Use the native system-application profile" ON)
set(FM_NATIVE_MEMORY_KIB "0x14000" CACHE STRING "Total native budget in KiB")
set(FM_NATIVE_PHY_KIB "0x4000" CACHE STRING "Physical subset of native budget in KiB")
set(VITA_APP_NAME "File Manager")
set(VITA_TITLEID  "FILEMGR01")
set(VITA_VERSION  "01.06")
set(VITA_CONTENT_ID "EP9000-${VITA_TITLEID}_00-0000000000000000")

find_package(Python3 REQUIRED COMPONENTS Interpreter)

# Flags ----------------------------------------------------------------------
set(COMMON_FLAGS "-O2 -mword-relocations -Wall -Wno-unknown-pragmas -Wno-unused-variable -Wno-unused-function -Wno-sign-compare -Wno-format-truncation")
set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -std=gnu11 ${COMMON_FLAGS}")
# -fshort-wchar: paf::wstring is UTF-16 on the system side.
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -std=gnu++11 ${COMMON_FLAGS} -fshort-wchar -include limits -fno-rtti -fno-exceptions -fno-threadsafe-statics -Wno-reorder -Wno-class-memaccess")
set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -Wl,-q -Wl,--no-wchar-size-warning -Wl,--wrap=sceIoOpen -Wl,--wrap=sceIoRead -Wl,--wrap=sceIoWrite -Wl,--wrap=sceIoClose")
set(VITA_MAKE_FSELF_FLAGS "${VITA_MAKE_FSELF_FLAGS} -a 0x2808000000000000")
set(VITA_MKSFOEX_FLAGS "${VITA_MKSFOEX_FLAGS} -d PARENTAL_LEVEL=1 -d ATTRIBUTE=33408 -d ATTRIBUTE_MINOR=16")
# Classify this utility as a downloadable non-game application (gdc). gda is
# reserved for system applications, not a homebrew installed on ux0. Keep the stable content ID
# used by our package signer for future updates of FILEMGR01.
set(VITA_MKSFOEX_FLAGS "${VITA_MKSFOEX_FLAGS} -s CATEGORY=gdc -s CONTENT_ID=${VITA_CONTENT_ID}")
# Localized title shown by the LiveArea (content_manager style) and the system.
# The spaces are U+00A0: vita.cmake splits these flags on ASCII spaces.
# TITLE_07 = Portuguese, TITLE_17 = Portuguese (Brazil).
set(VITA_MKSFOEX_FLAGS "${VITA_MKSFOEX_FLAGS} -s TITLE_07=Gerenciador de arquivos -s TITLE_17=Gerenciador de arquivos")

# ScePaf stubs ---------------------------------------------------------------
# Generated from paf/nids/ScePaf.yml. That file omits the C/C++ runtime symbols
# (memset, new, __cxa_*) so they resolve to newlib/libstdc++: crt0 calls them
# before ScePaf is loaded.
set(PAF_STUB_DIR "${CMAKE_BINARY_DIR}/paf_stubs")
if(NOT EXISTS "${PAF_STUB_DIR}/CMakeLists.txt")
  execute_process(
    COMMAND vita-libs-gen -c "${CMAKE_SOURCE_DIR}/paf/nids/ScePaf.yml" "${CMAKE_SOURCE_DIR}/paf/nids/SceCommonGuiDialog.yml" "${PAF_STUB_DIR}"
    RESULT_VARIABLE PAF_GEN_RESULT)
  if(NOT PAF_GEN_RESULT EQUAL 0)
    message(FATAL_ERROR "vita-libs-gen failed: ${PAF_GEN_RESULT}")
  endif()
endif()
add_subdirectory("${PAF_STUB_DIR}" "${CMAKE_BINARY_DIR}/paf_stubs_build" EXCLUDE_FROM_ALL)

# VitaShell's PFS bridge, used to expose protected application data.
add_subdirectory(modules/kernel)
add_subdirectory(modules/user)
add_subdirectory(modules/usbdevice)
option(FM_SHARED_DATA_SERVICE "Experimental shared resident data downloads" OFF)
set(FM_LP_SOURCE_DIR "${CMAKE_SOURCE_DIR}/../LiveAreaPlus/worktree" CACHE PATH "LiveAreaPlus source for shared data transport")
if(FM_SHARED_DATA_SERVICE)
  set(LP_RESIDENT_TRANSPORT_ONLY ON CACHE BOOL "" FORCE)
  set(LP_HOST_TESTS OFF CACHE BOOL "" FORCE)
  set(LP_VITA_PLUGIN OFF CACHE BOOL "" FORCE)
  set(LP_CAPTURE_ONLY OFF CACHE BOOL "" FORCE)
  set(LP_MBEDTLS_TRANSPORT ON CACHE BOOL "" FORCE)
  set(LP_TLS_TRANSPORT OFF CACHE BOOL "" FORCE)
  add_subdirectory("${FM_LP_SOURCE_DIR}" "${CMAKE_BINARY_DIR}/shared-data-lp" EXCLUDE_FROM_ALL)
endif()
add_subdirectory(modules/bginstaller)
add_subdirectory(modules/livearea)

# Resource -------------------------------------------------------------------
file(GLOB RCO_INPUTS CONFIGURE_DEPENDS resource/*.xml resource/locale/*.xml resource/texture/* resource/ui/*.png)
set(RCO_FILE "${CMAKE_BINARY_DIR}/file_manager_plugin.rco")
set(RCO_HEADER "${CMAKE_BINARY_DIR}/generated/file_manager_plugin.h")
add_custom_command(
  OUTPUT ${RCO_FILE} ${RCO_HEADER}
  COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/generated"
  COMMAND ${Python3_EXECUTABLE} "${CMAKE_SOURCE_DIR}/tools/rcoc.py" compile
          "${CMAKE_SOURCE_DIR}/resource/file_manager_plugin.xml" -o "${RCO_FILE}" -x "${RCO_HEADER}"
  DEPENDS ${RCO_INPUTS} tools/rcoc.py tools/rco_schema.json
  COMMENT "Compiling file_manager_plugin.rco")
add_custom_target(file_manager_rco DEPENDS ${RCO_FILE} ${RCO_HEADER})

# Application ----------------------------------------------------------------
function(fm_add_taglib)
  # Keep libstdc++ wchar/exception ABI isolated from ScePaf's UTF-16 UI ABI.
  set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -fno-short-wchar -fexceptions -frtti")
  set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
  set(BUILD_BINDINGS OFF CACHE BOOL "" FORCE)
  set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
  set(BUILD_SHARED_LIBS OFF)
  set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
  set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
  foreach(t SHORT INT LONGLONG WCHAR_T FLOAT DOUBLE)
    unset(SIZEOF_${t} CACHE)
    unset(HAVE_SIZEOF_${t} CACHE)
  endforeach()
  foreach(h SYS_TYPES_H STDINT_H STDDEF_H)
    unset(HAVE_${h} CACHE)
  endforeach()
  add_subdirectory(third_party/taglib "${CMAKE_BINARY_DIR}/taglib" EXCLUDE_FROM_ALL)
endfunction()
fm_add_taglib()
add_executable(FileManager
  src/paf_runtime.cpp
  src/main.cpp
  src/app_lifecycle.cpp
  src/budgeted_image.cpp
  src/event.cpp
  src/dialog.cpp
  src/option_menu.cpp
  src/browser_menu.cpp
  src/settings.cpp
  src/settings_menu.cpp
  src/install_diagnostic.cpp
  src/livearea_plus.cpp
  src/preview_menu.cpp
  src/video_player.cpp
  third_party/ftpvita/ftpvita.c
  src/ftp.cpp
  src/ftp_menu.cpp
  src/text_view.cpp
  src/diagnostic_view.cpp
  src/core/vita_dump.c
  src/info_menu.cpp
  src/notice_menu.cpp
  src/music_menu.cpp
  src/audio_tags_menu.cpp
  src/qr_menu.cpp
  src/core/qr_preprocess.c
  src/usb.cpp
  src/usb_menu.cpp
  third_party/quirc_src/lib/quirc.c
  third_party/quirc_src/lib/decode.c
  third_party/quirc_src/lib/identify.c
  third_party/quirc_src/lib/version_db.c
  src/core/music.c
  src/core/music_at9.c
  src/core/at9_stream.c
  src/core/gif.c
  src/core/archive_ops.c
  src/core/archive_temp.c
  src/core/archive_charset.c
  src/core/media_export.c
  legacy/audio/player.c
  legacy/audio/mp3player.c
  legacy/audio/mp3xing.c
  legacy/audio/id3.c
  legacy/audio/oggplayer.c
  legacy/audio/vita_audio.c
  legacy/libmad/bit.c
  legacy/libmad/decoder.c
  legacy/libmad/fixed.c
  legacy/libmad/frame.c
  legacy/libmad/huffman.c
  legacy/libmad/layer12.c
  legacy/libmad/layer3.c
  legacy/libmad/stream.c
  legacy/libmad/synth.c
  legacy/libmad/timer.c
  src/core/bubble.c
  src/core/vpk_assets.c
  src/core/install.c
  src/core/update_version.c
  src/core/install_queue.c
  src/core/source_proof.c
  src/core/bgdl_client.cpp
  legacy/sha1.c
  src/text_input.cpp
  src/format.cpp
  src/core/fs.cpp
  src/core/pfs.c
  src/core/psarc.c
  src/core/fileops.c
	  src/core/download.c
  legacy/strnatcmp.c
)
set_source_files_properties(src/core/audio_tags.cpp PROPERTIES COMPILE_OPTIONS "-fno-short-wchar;-fexceptions;-frtti" COMPILE_DEFINITIONS "FM_TAGS_VITA;TAGLIB_STATIC")
add_library(fm_audio_tags STATIC src/core/audio_tags.cpp)
target_include_directories(fm_audio_tags PRIVATE src third_party/taglib/taglib third_party/taglib/taglib/toolkit third_party/taglib/taglib/mpeg/id3v2 third_party/taglib/taglib/riff third_party/taglib/taglib/ogg third_party/taglib/taglib/flac "${CMAKE_BINARY_DIR}/taglib")
target_link_libraries(fm_audio_tags PUBLIC tag)
target_link_libraries(FileManager fm_audio_tags)
add_dependencies(FileManager file_manager_rco)
add_dependencies(FileManager fm-livearea.suprx-self kernel.skprx-self user.suprx-self vitashell_user_stubs usbdevice.skprx-self bginstaller.suprx-self)

# FMVita's audio engine and libmad are older C: keep GCC 15's stricter defaults as warnings.
file(GLOB LEGACY_AUDIO_SOURCES legacy/audio/*.c legacy/libmad/*.c)
set_source_files_properties(${LEGACY_AUDIO_SOURCES} PROPERTIES COMPILE_OPTIONS
  "-Wno-error=implicit-function-declaration;-Wno-error=incompatible-pointer-types;-Wno-error=int-conversion;-Wno-implicit-function-declaration;-Wno-incompatible-pointer-types;-Wno-int-conversion;-Wno-pointer-sign;-std=gnu99")

target_include_directories(FileManager PRIVATE
  src
  ${CMAKE_SOURCE_DIR}
  ${CMAKE_SOURCE_DIR}/third_party/quirc_src/lib
  ${CMAKE_SOURCE_DIR}/third_party/netstream/include
  ${CMAKE_SOURCE_DIR}/third_party/liveareaplus/include
  "${CMAKE_BINARY_DIR}/generated"
  paf
  paf/sdk_wrapper
  paf/include
	modules/kernel
	modules/user
)

# Pinned plugin bytes are supplied by the paired LiveAreaPlus build. An ordinary
# development build remains usable without it; installation then reports absent.
set(FM_LIVEAREAPLUS_BINARY "" CACHE FILEPATH "Verified LiveAreaPlus artifact to bundle")
set(FM_LIVEAREAPLUS_PROBE_BINARY "" CACHE FILEPATH "Optional read-only LiveAreaPlus diagnostic")
set(FM_LP_SHA256 "")
set(FM_LP_PROBE_SHA256 "")
set(FM_LP_VPK_FILES "")
if(FM_LIVEAREAPLUS_BINARY)
  if(NOT EXISTS "${FM_LIVEAREAPLUS_BINARY}")
    message(FATAL_ERROR "LiveAreaPlus artifact does not exist")
  endif()
  file(SHA256 "${FM_LIVEAREAPLUS_BINARY}" FM_LP_SHA256)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${FM_LIVEAREAPLUS_BINARY}")
  list(APPEND FM_LP_VPK_FILES "${FM_LIVEAREAPLUS_BINARY}" module/liveareaplus.suprx)
endif()
if(FM_LIVEAREAPLUS_PROBE_BINARY)
  if(NOT EXISTS "${FM_LIVEAREAPLUS_PROBE_BINARY}")
    message(FATAL_ERROR "LiveAreaPlus diagnostic does not exist")
  endif()
  file(SHA256 "${FM_LIVEAREAPLUS_PROBE_BINARY}" FM_LP_PROBE_SHA256)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${FM_LIVEAREAPLUS_PROBE_BINARY}")
  list(APPEND FM_LP_VPK_FILES "${FM_LIVEAREAPLUS_PROBE_BINARY}" module/liveareaplus-probe.suprx)
endif()
file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/generated")
file(WRITE "${CMAKE_BINARY_DIR}/generated/liveareaplus_artifact.h"
  "#define FM_LP_SHA256 \"${FM_LP_SHA256}\"\n#define FM_LP_PROBE_SHA256 \"${FM_LP_PROBE_SHA256}\"\n#define FM_LP_VERSION \"0.2.0-test\"\n")
target_sources(FileManager PRIVATE
  third_party/liveareaplus/src/profile.c
  third_party/liveareaplus/src/identity.c
  third_party/liveareaplus/src/release.c
  third_party/liveareaplus/src/job.c
  third_party/liveareaplus/src/transfer.c
  third_party/liveareaplus/src/migration.c)
target_sources(FileManager PRIVATE third_party/liveareaplus/src/protocol.c)
target_sources(FileManager PRIVATE third_party/liveareaplus/src/audit_request.c)

target_link_options(FileManager PRIVATE "-Wl,-T,${CMAKE_CURRENT_SOURCE_DIR}/scripts/vita-module-gap.ld")
target_link_options(FileManager PRIVATE "-Wl,--wrap=__archive_mktemp")
target_link_options(FileManager PRIVATE "-Wl,--wrap=nl_langinfo")
set(FM_VERIFIED_CURL "${CMAKE_SOURCE_DIR}/third_party/curl-mbedtls/lib/libcurl.a")
if(NOT EXISTS "${FM_VERIFIED_CURL}")
  message(FATAL_ERROR "The pinned verified curl/Mbed TLS transport is missing")
endif()
set(FM_TLS_VERSION_HEADER "${CMAKE_SOURCE_DIR}/third_party/curl-mbedtls/include/mbedtls/build_info.h")
file(STRINGS "${FM_TLS_VERSION_HEADER}" FM_TLS_HEADER_VERSION REGEX "^#define MBEDTLS_VERSION_STRING +\"3\\.6\\.8\"$")
if(NOT FM_TLS_HEADER_VERSION)
  message(FATAL_ERROR "Rebuild the pinned curl/Mbed TLS prefix: expected matching Mbed TLS 3.6.8 headers")
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${FM_TLS_VERSION_HEADER}")
target_include_directories(FileManager BEFORE PRIVATE "${CMAKE_SOURCE_DIR}/third_party/curl-mbedtls/include")
set_property(TARGET FileManager APPEND PROPERTY LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/scripts/vita-module-gap.ld")
target_link_libraries(FileManager
  ScePaf_stub
  SceCommonGuiDialog_stub
  SceSysmodule_stub
  SceLibKernel_stub
  SceKernelThreadMgr_stub
  SceAppUtil_stub
  SceAppMgr_stub
  ScePower_stub
  SceCommonDialog_stub
  SceCtrl_stub
  SceTouch_stub
  SceIofilemgr_stub
  SceGxm_stub
  SceDisplay_stub
  SceMotion_stub
  SceAudio_stub

  SceRtc_stub
  SceAvPlayer_stub
  ${CMAKE_SOURCE_DIR}/third_party/netstream/lib/libSceAvPlayerWebMAF_stub.a
  SceFios2_stub
  SceMusicExport_stub
  SceVideoExport_stub
  SceCamera_stub
  SceMtpIfDriver_stub
  SceUsbstorVStorDriver_stub
  taihen_stub
  SceVshBridge_stub
  archive
  vorbisfile
  vorbis
  ogg
  png
  zstd
  lzma
  bz2
  ${FM_VERIFIED_CURL}
  ${CMAKE_SOURCE_DIR}/third_party/curl-mbedtls/lib/libmbedtls.a
  ${CMAKE_SOURCE_DIR}/third_party/curl-mbedtls/lib/libmbedx509.a
  ${CMAKE_SOURCE_DIR}/third_party/curl-mbedtls/lib/libmbedcrypto.a
  crypto
  pthread
  expat
  z
  ScePromoterUtil_stub
  SceNet_stub
  SceNetCtl_stub
	  SceHttp_stub
	  SceSsl_stub
  SceKernelModulemgr_stub
  taihen_stub
  ${CMAKE_BINARY_DIR}/modules/user/libVitaShellUser_stub_weak.a
  c
  m
)

target_compile_options(FileManager PRIVATE -include ${CMAKE_SOURCE_DIR}/src/app_lifecycle.h)
if(FM_NATIVE_PROFILE)
  target_compile_definitions(FileManager PRIVATE FM_NATIVE_PROFILE=1)
  target_link_options(FileManager PRIVATE -Wl,--wrap=sceKernelCreateThread)
  set(VITA_MAKE_FSELF_FLAGS "${VITA_MAKE_FSELF_FLAGS} -pm ${FM_NATIVE_PHY_KIB}")
  vita_create_self(eboot.bin FileManager UNSAFE ATTRIBUTE 0x0E MEMSIZE ${FM_NATIVE_MEMORY_KIB})
else()
  target_compile_definitions(FileManager PRIVATE FM_NATIVE_PROFILE=0)
  vita_create_self(eboot.bin FileManager UNSAFE)
endif()
set(FM_BUILD_INFO "${CMAKE_BINARY_DIR}/build-info.txt")
file(GLOB_RECURSE FM_THEME_ASSETS CONFIGURE_DEPENDS RELATIVE "${CMAKE_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/resource/themes/*.png")
set(FM_THEME_VPK_FILES)
set(FM_THEME_BUILD_INPUTS)
foreach(asset IN LISTS FM_THEME_ASSETS)
  list(APPEND FM_THEME_VPK_FILES "${CMAKE_SOURCE_DIR}/${asset}" "${asset}")
  list(APPEND FM_THEME_BUILD_INPUTS "${CMAKE_SOURCE_DIR}/${asset}")
endforeach()
set(FM_BUILD_INPUTS "${CMAKE_BINARY_DIR}/eboot.bin" "${RCO_FILE}"
  "${CMAKE_BINARY_DIR}/modules/livearea/fm-livearea.suprx"
  "${CMAKE_SOURCE_DIR}/resource/sce_sys/homebrew_update.ini"
  "${CMAKE_SOURCE_DIR}/resource/sce_sys/liveareaplus.ini"
  "${CMAKE_BINARY_DIR}/modules/kernel/kernel.skprx" "${CMAKE_BINARY_DIR}/modules/user/user.suprx"
  "${CMAKE_BINARY_DIR}/modules/usbdevice/usbdevice.skprx" "${CMAKE_BINARY_DIR}/modules/bginstaller/bginstaller.suprx"
  "${CMAKE_SOURCE_DIR}/resources/umass.skprx" "${CMAKE_SOURCE_DIR}/module/libSceAvPlayerPSVitaRGBA8888.suprx"
  "${CMAKE_SOURCE_DIR}/legacy/resources/head.bin" "${CMAKE_SOURCE_DIR}/assets/icon0.png"
  "${CMAKE_SOURCE_DIR}/assets/pic0.png" "${CMAKE_SOURCE_DIR}/assets/gate.png" "${CMAKE_SOURCE_DIR}/assets/labg.png"
    "${CMAKE_SOURCE_DIR}/resource/sce_sys/livearea/contents/template.xml"
    "${CMAKE_SOURCE_DIR}/third_party/miniz/LICENSE"
    "${CMAKE_SOURCE_DIR}/third_party/cacert/mozilla-ca.pem")
list(APPEND FM_BUILD_INPUTS ${FM_THEME_BUILD_INPUTS})
add_custom_command(OUTPUT "${FM_BUILD_INFO}"
  COMMAND ${Python3_EXECUTABLE} "${CMAKE_SOURCE_DIR}/tools/write_build_info.py" "${VITA_VERSION}" "${FM_BUILD_INFO}" ${FM_BUILD_INPUTS}
  DEPENDS ${FM_BUILD_INPUTS} "${CMAKE_SOURCE_DIR}/tools/write_build_info.py" VERBATIM)
add_custom_target(file_manager_build_info DEPENDS "${FM_BUILD_INFO}")
vita_create_vpk(FileManager.vpk ${VITA_TITLEID} eboot.bin
  VERSION ${VITA_VERSION}
  NAME ${VITA_APP_NAME}
  FILE
    ${FM_THEME_VPK_FILES}
    ${FM_LP_VPK_FILES}
    third_party/cacert/mozilla-ca.pem resource/cacert.pem
    third_party/cacert/LICENSE-MPL-2.0.txt resource/licenses/mozilla-ca.txt
    third_party/ftpvita/LICENSE resource/licenses/ftpvita.txt
    third_party/taglib/COPYING.LGPL resource/licenses/taglib-lgpl.txt
    third_party/taglib/COPYING.MPL resource/licenses/taglib-mpl.txt
    third_party/curl-mbedtls/share/licenses/curl.txt resource/licenses/curl.txt
    third_party/curl-mbedtls/share/licenses/Mbed-TLS.txt resource/licenses/mbedtls.txt
    ${FM_BUILD_INFO} resource/build-info.txt
    ${CMAKE_BINARY_DIR}/modules/livearea/fm-livearea.suprx module/fm-livearea.suprx
    resource/sce_sys/homebrew_update.ini sce_sys/homebrew_update.ini
    resource/sce_sys/liveareaplus.ini sce_sys/liveareaplus.ini
      third_party/miniz/LICENSE resource/licenses/miniz.txt
      third_party/libatrac9/LICENSE resource/licenses/libatrac9.txt
    resource/ui/vinyl.png resource/ui/vinyl.png
    resource/ui/musical.png resource/ui/musical.png
    ${RCO_FILE} resource/file_manager_plugin.rco
	${CMAKE_BINARY_DIR}/modules/kernel/kernel.skprx module/kernel.skprx
	${CMAKE_BINARY_DIR}/modules/user/user.suprx module/user.suprx
	${CMAKE_BINARY_DIR}/modules/usbdevice/usbdevice.skprx module/usbdevice.skprx
	${CMAKE_BINARY_DIR}/modules/bginstaller/bginstaller.suprx module/bginstaller_v9.suprx
	resources/umass.skprx module/umass.skprx
	module/libSceAvPlayerPSVitaRGBA8888.suprx module/libSceAvPlayerPSVitaRGBA8888.suprx
    legacy/resources/head.bin resource/head.bin
    assets/icon0.png sce_sys/icon0.png
    assets/pic0.png sce_sys/pic0.png
    assets/gate.png sce_sys/livearea/contents/gate.png
    assets/labg.png sce_sys/livearea/contents/labg.png
    resource/sce_sys/livearea/contents/template.xml sce_sys/livearea/contents/template.xml
)
add_dependencies(FileManager.vpk-vpk file_manager_build_info)

# Pinned MIT ATRAC9 decoder. No native kernel codec/reset dependency.
file(GLOB FM_AT9_SOURCES CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/third_party/libatrac9/src/*.c")
add_library(fm_atrac9 STATIC ${FM_AT9_SOURCES})
target_include_directories(fm_atrac9 PUBLIC "${CMAKE_SOURCE_DIR}/third_party/libatrac9/src")
target_compile_options(fm_atrac9 PRIVATE -O2)
target_link_libraries(FileManager fm_atrac9)
