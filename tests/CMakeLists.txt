include(GoogleTest)

# ---- Sensory tests ----
add_executable(prometheus_sensory_tests
    sensory/test_synthetic_provider.cpp
)
target_link_libraries(prometheus_sensory_tests PRIVATE
    prometheus_sensory
    GTest::gtest
    GTest::gtest_main
)
gtest_discover_tests(prometheus_sensory_tests)

# ---- Biology tests ----
add_executable(prometheus_biology_tests
    biology/test_biology_engine.cpp
)
target_link_libraries(prometheus_biology_tests PRIVATE
    prometheus_biology
    GTest::gtest
    GTest::gtest_main
)
gtest_discover_tests(prometheus_biology_tests)

# ---- Brain tests ----
add_executable(prometheus_brain_tests
    brain/test_ema_filter.cpp
    brain/test_ecological_classifier.cpp
    brain/test_behaviour_arbiter.cpp
)
target_link_libraries(prometheus_brain_tests PRIVATE
    prometheus_brain
    GTest::gtest
    GTest::gtest_main
)
gtest_discover_tests(prometheus_brain_tests)

# ---- Body & MorphologyRig tests ----
add_executable(prometheus_body_tests
    body/test_particle_system.cpp
)
target_link_libraries(prometheus_body_tests PRIVATE
    prometheus_body
    GTest::gtest
    GTest::gtest_main
)
gtest_discover_tests(prometheus_body_tests)

# ---- Metabolism tests ----
add_executable(prometheus_metabolism_tests
    metabolism/test_metabolism.cpp
)
target_link_libraries(prometheus_metabolism_tests PRIVATE
    prometheus_metabolism
    GTest::gtest
    GTest::gtest_main
)
gtest_discover_tests(prometheus_metabolism_tests)

# ---- Memory & Evolution tests ----
add_executable(prometheus_memory_tests
    memory/test_memory_manager.cpp
)
target_link_libraries(prometheus_memory_tests PRIVATE
    prometheus_memory
    prometheus_biology
    prometheus_brain
    prometheus_metabolism
    GTest::gtest
    GTest::gtest_main
)
if(SQLite3_FOUND)
    target_link_libraries(prometheus_memory_tests PRIVATE SQLite::SQLite3)
else()
    target_include_directories(prometheus_memory_tests PRIVATE "E:/qt6/Tools/mingw1310_64/opt/include")
    target_link_directories(prometheus_memory_tests PRIVATE "E:/qt6/Tools/mingw1310_64/opt/lib")
    target_link_libraries(prometheus_memory_tests PRIVATE sqlite3)
endif()
gtest_discover_tests(prometheus_memory_tests)

# ---- UI / ViewModel / Locomotion tests ----
find_package(Qt6 REQUIRED COMPONENTS Test)
add_executable(prometheus_ui_tests
    ui/test_organism_viewmodel.cpp
    ui/test_locomotion_engine.cpp
)
target_link_libraries(prometheus_ui_tests PRIVATE
    prometheus_ui
    Qt6::Test
    GTest::gtest
    GTest::gtest_main
)
gtest_discover_tests(prometheus_ui_tests)
