# Writes ${OUT}: a header with MGTT_SHADER_FINGERPRINT, an MD5 over Aurora's shader and pipeline sources
# (lib/gx, lib/gfx, lib/webgpu). The executable clears the persistent shader caches only when this changes,
# so rebuilds that leave the shader generator alone keep the players' compiled pipelines.
file(GLOB_RECURSE files "${AURORA_DIR}/lib/gx/*.cpp" "${AURORA_DIR}/lib/gx/*.hpp" "${AURORA_DIR}/lib/gfx/*.cpp"
     "${AURORA_DIR}/lib/gfx/*.hpp" "${AURORA_DIR}/lib/webgpu/*.cpp" "${AURORA_DIR}/lib/webgpu/*.hpp")
list(SORT files)
set(all "")
foreach(f IN LISTS files)
  file(MD5 "${f}" h)
  file(RELATIVE_PATH rel "${AURORA_DIR}" "${f}")
  string(APPEND all "${rel}:${h};")
endforeach()
string(MD5 fp "${all}")
set(content "#pragma once\n#define MGTT_SHADER_FINGERPRINT \"${fp}\"\n")
if(EXISTS "${OUT}")
  file(READ "${OUT}" old)
  if(old STREQUAL content)
    return()
  endif()
endif()
file(WRITE "${OUT}" "${content}")
