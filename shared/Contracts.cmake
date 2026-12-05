target_sources(${COMPONENT_LIB} PRIVATE "${CMAKE_CURRENT_LIST_DIR}/Contracts.cpp")
set(BH_CONTRACT_SEMANTIC "enforce" CACHE STRING "GCC contract evaluation semantic")
set_property(CACHE BH_CONTRACT_SEMANTIC PROPERTY STRINGS enforce ignore observe quick_enforce)
target_compile_definitions(${COMPONENT_LIB} PRIVATE
    BH_CONTRACT_HANDLER_ENABLED=$<NOT:$<STREQUAL:${BH_CONTRACT_SEMANTIC},ignore>>
)
target_compile_options(${COMPONENT_LIB} PRIVATE
    $<$<COMPILE_LANGUAGE:CXX>:-freflection>
    $<$<COMPILE_LANGUAGE:CXX>:-fcontracts>
    $<$<COMPILE_LANGUAGE:CXX>:-fcontract-evaluation-semantic=${BH_CONTRACT_SEMANTIC}>
)
