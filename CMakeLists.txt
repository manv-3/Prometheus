cmake_minimum_required(VERSION 3.20)
project(prometheus VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(PROMETHEUS_BUILD_TESTS "Build GoogleTest unit tests" ON)

if(MSVC)
    add_compile_options(/W4 /permissive- /utf-8)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Quick Qml)
qt_standard_project_setup()

set(PROMETHEUS_INCLUDE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/include)

# ---------------------------------------------------------------------------
# Module: prometheus_platform_windows (Win32 telemetry & context monitors)
# ---------------------------------------------------------------------------
if(WIN32)
    add_library(prometheus_platform_windows STATIC
        src/platform/windows/CpuMonitor.cpp
        src/platform/windows/MemoryMonitor.cpp
        src/platform/windows/GpuMonitor.cpp
        src/platform/windows/SelfMonitor.cpp
        src/platform/windows/SystemContextMonitor.cpp
    )
    target_include_directories(prometheus_platform_windows PUBLIC ${PROMETHEUS_INCLUDE_DIR})
    target_link_libraries(prometheus_platform_windows PRIVATE pdh psapi shell32 user32)
endif()

# ---------------------------------------------------------------------------
# Module: prometheus_sensory (Perception Engine interface & workers)
# ---------------------------------------------------------------------------
add_library(prometheus_sensory STATIC
    src/sensory/SyntheticProvider.cpp
    src/sensory/SensorWorker.cpp
    src/sensory/RealSensorProvider.cpp
)
target_include_directories(prometheus_sensory PUBLIC ${PROMETHEUS_INCLUDE_DIR})
target_link_libraries(prometheus_sensory PUBLIC $<$<BOOL:${WIN32}>:prometheus_platform_windows>)

# ---------------------------------------------------------------------------
# Module: prometheus_biology (Pure C++20 Physiology & Slow Morphology)
# ---------------------------------------------------------------------------
add_library(prometheus_biology STATIC
    src/biology/BiologyEngine.cpp
)
target_include_directories(prometheus_biology PUBLIC ${PROMETHEUS_INCLUDE_DIR})

# ---------------------------------------------------------------------------
# Module: prometheus_brain (Pure C++20 Ecological Classifier & Utility Arbiter)
# ---------------------------------------------------------------------------
add_library(prometheus_brain STATIC
    src/brain/EmaFilter.cpp
    src/brain/EcologicalClassifier.cpp
    src/brain/BehaviourArbiter.cpp
)
target_include_directories(prometheus_brain PUBLIC ${PROMETHEUS_INCLUDE_DIR})

# ---------------------------------------------------------------------------
# Module: prometheus_metabolism (Resource Management, Stealth & HardLimits)
# ---------------------------------------------------------------------------
add_library(prometheus_metabolism STATIC
    src/metabolism/Metabolism.cpp
)
target_include_directories(prometheus_metabolism PUBLIC ${PROMETHEUS_INCLUDE_DIR})

# ---------------------------------------------------------------------------
# Module: prometheus_body (Procedural MorphologyRig & Bounded ParticleSystem)
# ---------------------------------------------------------------------------
add_library(prometheus_body STATIC
    src/body/ParticleSystem.cpp
    src/body/MorphologyRig.cpp
)
target_include_directories(prometheus_body PUBLIC ${PROMETHEUS_INCLUDE_DIR})

# ---------------------------------------------------------------------------
# Module: prometheus_memory (EvolutionEngine & SQLite Schema v2 persistence)
# ---------------------------------------------------------------------------
add_library(prometheus_memory STATIC
    src/memory/EvolutionEngine.cpp
    src/memory/MemoryManager.cpp
)
target_include_directories(prometheus_memory PUBLIC ${PROMETHEUS_INCLUDE_DIR})
find_package(SQLite3 QUIET)
if(SQLite3_FOUND)
    target_link_libraries(prometheus_memory PRIVATE SQLite::SQLite3)
else()
    target_include_directories(prometheus_memory PRIVATE "E:/qt6/Tools/mingw1310_64/opt/include")
    target_link_directories(prometheus_memory PRIVATE "E:/qt6/Tools/mingw1310_64/opt/lib")
    target_link_libraries(prometheus_memory PRIVATE sqlite3)
endif()

# ---------------------------------------------------------------------------
# Module: prometheus_core (Runtime Coordinator, Scheduler & SimulationThread)
# ---------------------------------------------------------------------------
add_library(prometheus_core STATIC
    src/core/RuntimeCoordinator.cpp
    src/core/SimulationThread.cpp
    src/core/RuntimeScheduler.cpp
)
target_include_directories(prometheus_core PUBLIC ${PROMETHEUS_INCLUDE_DIR})
target_link_libraries(prometheus_core PUBLIC
    Qt6::Core
    prometheus_sensory
    prometheus_biology
    prometheus_brain
    prometheus_metabolism
    prometheus_body
    prometheus_memory
)

# ---------------------------------------------------------------------------
# Module: prometheus_ui (ViewModel, LocomotionEngine & QSGGeometryNode Item)
# ---------------------------------------------------------------------------
add_library(prometheus_ui STATIC
    src/ui/OrganismViewModel.cpp
    src/ui/LocomotionEngine.cpp
    src/ui/OrganismBodyItem.cpp
    include/prometheus/ui/OrganismViewModel.hpp
    include/prometheus/ui/LocomotionEngine.hpp
    include/prometheus/ui/OrganismBodyItem.hpp
)
target_include_directories(prometheus_ui PUBLIC ${PROMETHEUS_INCLUDE_DIR})
set_target_properties(prometheus_ui PROPERTIES AUTOMOC ON)
target_link_libraries(prometheus_ui PUBLIC prometheus_core Qt6::Core Qt6::Quick Qt6::Qml)

# ---------------------------------------------------------------------------
# Executable: prometheus_app
# ---------------------------------------------------------------------------
qt_add_executable(prometheus_app WIN32
    src/app/main.cpp
)
qt_add_qml_module(prometheus_app
    URI Prometheus
    VERSION 1.0
    QML_FILES
        resources/qml/Main.qml
        resources/qml/ArchetypePanel.qml
)
target_include_directories(prometheus_app PRIVATE ${PROMETHEUS_INCLUDE_DIR})

if(MSVC)
    target_link_libraries(prometheus_app PRIVATE
        prometheus_core
        prometheus_biology
        prometheus_brain
        prometheus_metabolism
        prometheus_body
        prometheus_memory
        prometheus_sensory
        $<$<BOOL:${WIN32}>:prometheus_platform_windows>
        /WHOLEARCHIVE:prometheus_ui
        Qt6::Core
        Qt6::Quick
        Qt6::Qml
    )
else()
    target_link_libraries(prometheus_app PRIVATE
        prometheus_core
        prometheus_biology
        prometheus_brain
        prometheus_metabolism
        prometheus_body
        prometheus_memory
        prometheus_sensory
        $<$<BOOL:${WIN32}>:prometheus_platform_windows>
        -Wl,--whole-archive
        prometheus_ui
        -Wl,--no-whole-archive
        Qt6::Core
        Qt6::Quick
        Qt6::Qml
    )
endif()

# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------
if(PROMETHEUS_BUILD_TESTS)
    enable_testing()

    include(FetchContent)
    FetchContent_Declare(
        googletest
        GIT_REPOSITORY https://github.com/google/googletest.git
        GIT_TAG        v1.15.2
    )
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)

    add_subdirectory(tests)
endif()
