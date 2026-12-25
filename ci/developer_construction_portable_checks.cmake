if(WIN32)
    add_executable(test_developer_construction_pool "${MT2MP_SOURCE_ROOT}/test/test_developer_construction_pool.cpp"
        "${MT2MP_SOURCE_ROOT}/src/game/developer_staff/shared_state.cpp")
    target_include_directories(test_developer_construction_pool PRIVATE "${MT2MP_SOURCE_ROOT}/src/game" "${MT2MP_SOURCE_ROOT}/include")
    target_compile_features(test_developer_construction_pool PRIVATE cxx_std_20)
    if(MSVC)
        target_compile_options(test_developer_construction_pool PRIVATE /W4 /WX /utf-8 /EHsc)
    endif()
    add_test(NAME test_developer_construction_pool COMMAND test_developer_construction_pool)
endif()

# Retained native actions are dropped oldest first and never before their acknowledgement.
add_executable(test_retained_operations "${MT2MP_SOURCE_ROOT}/test/test_retained_operations.cpp")
target_include_directories(test_retained_operations PRIVATE "${MT2MP_SOURCE_ROOT}/src/game")
target_compile_features(test_retained_operations PRIVATE cxx_std_20)
add_test(NAME test_retained_operations COMMAND test_retained_operations)
