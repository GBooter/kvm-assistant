# Additional clean files
cmake_minimum_required(VERSION 3.16)

if("${CONFIG}" STREQUAL "" OR "${CONFIG}" STREQUAL "Debug")
  file(REMOVE_RECURSE
  "CMakeFiles/spice-qt-spike_autogen.dir/AutogenUsed.txt"
  "CMakeFiles/spice-qt-spike_autogen.dir/ParseCache.txt"
  "spice-qt-spike_autogen"
  )
endif()
