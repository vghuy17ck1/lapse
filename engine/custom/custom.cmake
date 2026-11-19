# Included at the end of CMakeLists.txt. Adds this fork's sources to the lapse
# target and its test to ctest.

target_sources(lapse PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}/custom.cpp
    ${CMAKE_CURRENT_LIST_DIR}/sign_cues.cpp
    ${CMAKE_CURRENT_LIST_DIR}/edge_fix.cpp)

if(BASH_EXECUTABLE)
    add_test(NAME custom
        COMMAND "${BASH_EXECUTABLE}"
                "${CMAKE_CURRENT_LIST_DIR}/test-custom.sh"
                "$<TARGET_FILE:lapse>")
endif()
