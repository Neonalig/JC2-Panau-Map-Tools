find_package(Python3 3.10 REQUIRED COMPONENTS Interpreter)
set(map_data "${CMAKE_CURRENT_LIST_DIR}/../data")
set(catalog "${CMAKE_CURRENT_BINARY_DIR}/settlements.csv")
add_custom_command(OUTPUT "${catalog}"
    COMMAND "${Python3_EXECUTABLE}" "${map_data}/catalog.py" "${catalog}"
    DEPENDS "${map_data}/catalog.py"
        "${map_data}/JC2MapViewer/ResourceItemHandler.xml"
        "${map_data}/JC2MapViewer/SaveBitStorage.xml"
        "${map_data}/JC2MapViewer/TriggerSaveHandler.xml"
        "${map_data}/JC2MapViewer/Settlements.xml"
    VERBATIM)
add_custom_target(CompletionData DEPENDS "${catalog}")
add_dependencies(JC2PanauMapTools CompletionData)
install(FILES "${catalog}" "${map_data}/NOTICE.txt" "${map_data}/JC2MapViewer/License.txt"
    DESTINATION JC2PanauMapTools)

if(BUILD_TESTING)
    add_executable(CompletionTests tests/CompletionTests.cpp src/Radar.cpp)
    target_include_directories(CompletionTests PRIVATE "${JC2_COMPOSITION_SDK}")
    add_dependencies(CompletionTests CompletionData)
    target_compile_features(CompletionTests PRIVATE cxx_std_20)
    target_compile_definitions(CompletionTests PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
    target_compile_options(CompletionTests PRIVATE /W4 /WX /permissive-)
    add_test(NAME SettlementCompletion COMMAND CompletionTests "${catalog}")
endif()

if(BUILD_TESTING)
    add_executable(GpsArrowTests tests/GpsArrowTests.cpp src/GpsArrows.cpp)
    target_compile_features(GpsArrowTests PRIVATE cxx_std_20)
    target_compile_options(GpsArrowTests PRIVATE /W4 /WX /permissive-)
    add_test(NAME GpsArrows COMMAND GpsArrowTests)
endif()
