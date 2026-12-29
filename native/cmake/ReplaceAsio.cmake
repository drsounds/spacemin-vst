# Puts the files of Steinberg's ASIO SDK under the GPL in the place of the older ones that iPlug2 has, with the
# corrections that RtAudio, which uses them, had made to those.

set(asio_target ${IPLUG2_DIR}/Dependencies/IPlug/RTAudio/include)
set(asio_note "// Changed for Spacemin, 2026-12-29: see native/cmake/ReplaceAsio.cmake.\n")

function(spacemin_asio_file file)
  get_filename_component(name ${file} NAME)
  if(NOT EXISTS ${asio_target}/${name})
    message(FATAL_ERROR "iPlug2 no longer has ${name}: look at its ASIO files again")
  endif()
  file(READ "${asio_SOURCE_DIR}/${file}" text)
  # Pairs of what is there and what it becomes.
  set(changes ${ARGN})
  if(changes)
    set(text "${asio_note}${text}")
  endif()
  while(changes)
    list(POP_FRONT changes old new)
    string(FIND "${text}" "${old}" found)
    if(found EQUAL -1)
      message(FATAL_ERROR "The ASIO SDK's ${name} no longer has: ${old}")
    endif()
    string(REPLACE "${old}" "${new}" text "${text}")
  endwhile()
  file(CONFIGURE OUTPUT "${asio_target}/${name}" CONTENT "${text}" @ONLY)
endfunction()

foreach(file common/asio.h common/asiodrvr.h common/asiosys.h common/iasiodrv.h
        host/asiodrivers.cpp host/asiodrivers.h host/ginclude.h host/pc/asiolist.h)
  spacemin_asio_file(${file})
endforeach()
# RtAudio makes an AsioDrivers of its own, and then there is none here.
spacemin_asio_file(common/asio.cpp
  "asioDrivers->removeCurrentDriver()" "if (asioDrivers) asioDrivers->removeCurrentDriver()")
# Its texts are char, also in a program that is Unicode otherwise.
spacemin_asio_file(host/pc/asiolist.cpp
  "#include <windows.h>" "#undef UNICODE\n#undef _UNICODE\n#include <windows.h>"
  "delete lpdrv" "delete[] lpdrv")
