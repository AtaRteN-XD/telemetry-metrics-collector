cmake_minimum_required(VERSION 3.16)
project(telemetry-metrics-collector VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Ядро: парсинг, SLIP-кадрирование, статистика, учёт потерь, CLI.
# Не зависит ни от winsock, ни от windows.h.
add_library(tmc_core STATIC
    src/core/packet.cpp
    src/core/slip.cpp
    src/core/stats.cpp
    src/core/csv_writer.cpp
    src/pipeline.cpp
    src/cli.cpp
)
target_include_directories(tmc_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_include_directories(tmc_core PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)

# Приёмник: адаптеры (UDP + serial) и main.
add_executable(tmc
    src/main.cpp
    src/adapters/udp_receiver.cpp
    src/adapters/serial_receiver.cpp
)
target_include_directories(tmc PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(tmc PRIVATE tmc_core ws2_32)

if(MSVC)
    target_compile_options(tmc_core PRIVATE /W4 /utf-8)
    target_compile_options(tmc PRIVATE /W4 /utf-8)
else()
    # MinGW: GCC-флаги, ws2_32 линкуется строкой выше
    target_compile_options(tmc_core PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(tmc PRIVATE -Wall -Wextra -Wpedantic)
endif()

include(CTest)

add_executable(smoke_test tests/smoke_test.cpp)
target_include_directories(smoke_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(smoke_test PRIVATE tmc_core)
if(MSVC)
    target_compile_options(smoke_test PRIVATE /W4 /utf-8)
else()
    target_compile_options(smoke_test PRIVATE -Wall -Wextra -Wpedantic)
endif()
add_test(NAME smoke COMMAND smoke_test)

# Юнит-тест SLIP-кадрирования: граничные случаи кадрирования без железа.
add_executable(slip_test tests/slip_test.cpp)
target_include_directories(slip_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(slip_test PRIVATE tmc_core)
if(MSVC)
    target_compile_options(slip_test PRIVATE /W4 /utf-8)
else()
    target_compile_options(slip_test PRIVATE -Wall -Wextra -Wpedantic)
endif()
add_test(NAME slip COMMAND slip_test)
