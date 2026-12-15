get_filename_component(HUD_CALENDAR_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
add_executable(test_hud_calendar_thread
    "${HUD_CALENDAR_ROOT}/test/test_hud_calendar_thread.cpp"
    "${HUD_CALENDAR_ROOT}/src/game/hud_calendar.cpp"
    "${HUD_CALENDAR_ROOT}/src/game/hud_time_reader.cpp")
target_compile_features(test_hud_calendar_thread PRIVATE cxx_std_20)
target_include_directories(test_hud_calendar_thread PRIVATE "${HUD_CALENDAR_ROOT}/src/game")
if(MSVC)
    target_compile_options(test_hud_calendar_thread PRIVATE /W4 /WX /permissive- /EHsc)
endif()
add_test(NAME hud_calendar_thread COMMAND test_hud_calendar_thread)
