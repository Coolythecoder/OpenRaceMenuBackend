# Inspect the artifact without loading game code into a test process.
execute_process(COMMAND "${DUMPBIN}" /nologo /exports /dependents "${DLL}"
    COMMAND_ERROR_IS_FATAL ANY OUTPUT_VARIABLE report)
foreach(symbol IN ITEMS SKSEPlugin_Load SKSEPlugin_Version ORM_GetInterface_v1 ORM_BridgeReady_v1 ORM_Exchange_v1 ORM_ImportSKEE_v1 ORM_GetPreviewAPI)
    if(NOT report MATCHES "[ \t]${symbol}([ \r\n]|$)")
        message(FATAL_ERROR "Missing SKSE export ${symbol} in ${DLL}")
    endif()
endforeach()
string(TOLOWER "${report}" lower)
if(lower MATCHES "(skee64|openracemenu|commonlibsse|spdlog|fmt|msvcp[0-9]+|vcruntime[0-9_]+)\\.dll")
    message(FATAL_ERROR "Unexpected external runtime dependency in ${DLL}\n${report}")
endif()
