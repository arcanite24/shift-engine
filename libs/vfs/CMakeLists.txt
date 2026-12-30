add_library(shift_vfs STATIC
  src/vfs.cpp
  src/directory_mount.cpp
  src/vfs_disc2_mount.cpp
  src/codecs.cpp
  src/positioned_reader.cpp
  src/archive_extent_cache.cpp
  src/title_update_mount.cpp)
set_target_properties(shift_vfs PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(shift_vfs PUBLIC include)
target_link_libraries(shift_vfs PUBLIC fh1data shift_core)
if(MSVC)
  target_compile_options(shift_vfs PRIVATE $<$<COMPILE_LANGUAGE:C,CXX>:/W4>)
else()
  target_compile_options(shift_vfs PRIVATE -Wall -Wextra)
  find_package(Threads REQUIRED)
  target_link_libraries(shift_vfs PUBLIC Threads::Threads)
endif()
