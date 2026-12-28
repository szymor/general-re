# Writes the commit of the source into a header. Runs at every build, but touches the file only when the commit changes.
# A plus sign marks a build with changes that are not committed. GENERAL_COMMIT names the commit where there is no Git.
if(NOT COMMIT)
  execute_process(COMMAND git -C ${SOURCE} rev-parse --short=7 HEAD
    OUTPUT_VARIABLE COMMIT OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET RESULT_VARIABLE failed)
  if(failed)
    set(COMMIT "unknown")
  else()
    execute_process(COMMAND git -C ${SOURCE} status --porcelain --untracked-files=no OUTPUT_VARIABLE changes ERROR_QUIET)
    if(changes)
      string(APPEND COMMIT "+")
    endif()
  endif()
endif()
file(CONFIGURE OUTPUT ${OUTPUT} CONTENT "#pragma once\n#define GENERAL_COMMIT \"${COMMIT}\"\n" @ONLY)
