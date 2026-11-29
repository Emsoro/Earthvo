# Incremental copy of local runtime models next to the executable.
# robocopy exit codes 0-7 mean success; 8+ means a real failure.
if(NOT DEFINED SRC OR NOT DEFINED DST)
    message(FATAL_ERROR "copy_models.cmake requires -DSRC=... -DDST=...")
endif()

file(MAKE_DIRECTORY "${DST}")
execute_process(
    COMMAND robocopy "${SRC}" "${DST}" /E /XO /NFL /NDL /NJH /NJS /NC /NS /NP
    RESULT_VARIABLE rc
)
if(rc GREATER 7)
    message(FATAL_ERROR "robocopy models failed with code ${rc}")
endif()
