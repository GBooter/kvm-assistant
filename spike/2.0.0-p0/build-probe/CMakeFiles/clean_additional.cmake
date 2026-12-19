# Additional clean files
cmake_minimum_required(VERSION 3.16)

if("${CONFIG}" STREQUAL "" OR "${CONFIG}" STREQUAL "")
  file(REMOVE_RECURSE
  "CMakeFiles/p0_minimal_autogen.dir/AutogenUsed.txt"
  "CMakeFiles/p0_minimal_autogen.dir/ParseCache.txt"
  "CMakeFiles/spice_probe_autogen.dir/AutogenUsed.txt"
  "CMakeFiles/spice_probe_autogen.dir/ParseCache.txt"
  "p0_minimal_autogen"
  "spice_probe_autogen"
  )
endif()
