set(LSDB_STUB_DIR "${CMAKE_CURRENT_BINARY_DIR}/lsdb_stubs")
if(NOT EXISTS "${LSDB_STUB_DIR}/CMakeLists.txt")
  execute_process(COMMAND vita-libs-gen -c "${CMAKE_CURRENT_SOURCE_DIR}/SceLsdb.yml" "${LSDB_STUB_DIR}"
    RESULT_VARIABLE LSDB_GEN_RESULT)
  if(NOT LSDB_GEN_RESULT EQUAL 0)
    message(FATAL_ERROR "Cannot generate SceLsdb stubs")
  endif()
endif()
add_subdirectory("${LSDB_STUB_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/lsdb_stubs_build" EXCLUDE_FROM_ALL)

add_executable(bginstaller
  main.c
  native_ui.cpp
  native_queue.cpp
  native_extract.cpp
  local_queue.cpp
  native_progress.cpp
  ../../src/core/local_install.c
  ../../src/core/background_zip.c
  ../../third_party/miniz/miniz_tinfl.c
  ../../src/core/install_queue.c
  ../../src/core/source_proof.c
  ../../legacy/sha1.c
  ../../third_party/liveareaplus/src/metrics.c
)

target_compile_options(bginstaller PRIVATE -Wall -O2)
target_compile_definitions(bginstaller PRIVATE MINIZ_NO_MALLOC MINIZ_NO_STDIO NDEBUG MINIZ_LITTLE_ENDIAN=1 MINIZ_USE_UNALIGNED_LOADS_AND_STORES=0)
target_include_directories(bginstaller PRIVATE "${CMAKE_SOURCE_DIR}/third_party/miniz")
target_include_directories(bginstaller PRIVATE "${CMAKE_SOURCE_DIR}/third_party/liveareaplus/include")
target_include_directories(bginstaller PRIVATE "${CMAKE_SOURCE_DIR}/src" "${CMAKE_SOURCE_DIR}/paf" "${CMAKE_SOURCE_DIR}/paf/include" "${CMAKE_SOURCE_DIR}/paf/sdk_wrapper")
target_link_options(bginstaller PRIVATE -Wl,-q -nostdlib)

target_link_libraries(bginstaller
  SceLibKernel_stub
  SceKernelModulemgr_stub
  SceKernelThreadMgr_stub
  SceIofilemgr_stub
  SceSysmodule_stub
  SceAppMgr_stub
  SceDriverUser_stub
  SceNet_stub_weak
  SceNotificationUtil_stub_weak
  taihen_stub
  SceShellSvc_stub
  ScePaf_stub
  SceCommonGuiDialog_stub_weak
  SceLsdb_stub
  ScePromoterUtil_stub_weak
  gcc
)

vita_create_self(bginstaller.suprx bginstaller CONFIG exports.yml UNSAFE)

if(FM_SHARED_DATA_SERVICE)
  target_compile_definitions(bginstaller PRIVATE FM_SHARED_DATA_SERVICE)
  target_sources(bginstaller PRIVATE "${FM_LP_SOURCE_DIR}/src/vita/data_worker.cpp" "${FM_LP_SOURCE_DIR}/src/vita/data_queue_io.c" "${FM_LP_SOURCE_DIR}/src/vita/tls_platform.c" "${FM_LP_SOURCE_DIR}/src/vita/data_runtime.c")
  target_link_options(bginstaller PRIVATE -Wl,--undefined=__aeabi_uidiv -Wl,--undefined=__aeabi_uidivmod)
  target_include_directories(bginstaller PRIVATE "${FM_LP_SOURCE_DIR}/include" "${FM_LP_SOURCE_DIR}/src/vita" "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(bginstaller lp_tls SceRtc_stub SceProcessmgr_stub)
endif()
