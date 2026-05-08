cmake_minimum_required(VERSION 3.14)
project(pluto_chat CXX)

find_package(Qt6 REQUIRED COMPONENTS Core Widgets)
set(CMAKE_AUTOMOC ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ── Зависимости ───────────────────────────────────────────────────────────────

find_package(PkgConfig REQUIRED)
pkg_check_modules(FFTW3 REQUIRED fftw3)

find_package(OpenSSL REQUIRED)
if(NOT OpenSSL_FOUND)
    message(FATAL_ERROR
        "OpenSSL не найден.\n"
        "Установите: sudo apt install libssl-dev")
endif()
message(STATUS "OpenSSL ${OPENSSL_VERSION} found: ${OPENSSL_INCLUDE_DIR}")

pkg_check_modules(LIBIIO libiio)

# ── DSP статическая библиотека ────────────────────────────────────────────────

add_library(pluto_dsp STATIC
    src/dsp_utils.cpp
    src/pulse_shape.cpp
    src/oversample.cpp
    src/barker_generator.cpp
    src/symbol_conversion.cpp
    src/maximum_frequency.cpp
    src/interpolation_with_sinc.cpp
    src/generate_filter.cpp
    src/quantization.cpp
    src/symbol_correlation.cpp
    src/costas_loop.cpp
    src/clock_recovery.cpp
    src/frame_generator_tx.cpp
    src/signal_generator_tx.cpp
    src/frame_generator_rx.cpp
    src/message_handler.cpp
)

target_include_directories(pluto_dsp PUBLIC
    ${CMAKE_SOURCE_DIR}/include
    ${FFTW3_INCLUDE_DIRS}
)

target_link_libraries(pluto_dsp PUBLIC
    ${FFTW3_LIBRARIES}
    m
)

target_link_directories(pluto_dsp PUBLIC
    ${FFTW3_LIBRARY_DIRS}
)

add_library(pluto_security STATIC
    src/security.cpp
    src/secure_message.cpp
    src/operation_tx_secure.cpp
)

target_include_directories(pluto_security PUBLIC
    ${CMAKE_SOURCE_DIR}/include
    ${OPENSSL_INCLUDE_DIR}
)

target_link_libraries(pluto_security PUBLIC
    OpenSSL::SSL
    OpenSSL::Crypto
)

# ── Библиотека транспорта (UDP + QoS) ────────────────────────────────────────
#
#   src/udp_transport.cpp       — UDP-сокет с DSCP/TOS маркировкой (без root)
#   src/qos_classifier.cpp      — классификатор трафика + планировщик очередей
#   src/secure_udp_channel.cpp  — фасад EEA2+EIA2+UDP+QoS

add_library(pluto_transport STATIC
    src/udp_transport.cpp
    src/qos_classifier.cpp
    src/secure_udp_channel.cpp
)

target_include_directories(pluto_transport PUBLIC
    ${CMAKE_SOURCE_DIR}/include
)

target_link_libraries(pluto_transport PUBLIC
    pluto_security
    pthread
)

# ── Основной исполняемый файл ─────────────────────────────────────────────────

if(LIBIIO_FOUND)
    add_executable(pluto_chat
        src/main.cpp
        src/my_radio.cpp
        src/operation_tx.cpp
        src/operation_rx.cpp
    )

    target_include_directories(pluto_chat PRIVATE
        ${LIBIIO_INCLUDE_DIRS}
    )

    target_link_libraries(pluto_chat PRIVATE
        pluto_dsp
        pluto_transport        # ← транзитивно тянет pluto_security + OpenSSL
        ${LIBIIO_LIBRARIES}
        pthread
        Qt6::Core
        Qt6::Widgets
    )

    target_link_directories(pluto_chat PRIVATE
        ${LIBIIO_LIBRARY_DIRS}
    )
else()
    message(WARNING "libiio not found — skipping pluto_chat target.")
endif()

# ── Тесты ─────────────────────────────────────────────────────────────────────

enable_testing()

# Основной тест DSP
add_executable(pluto_test
    tests/test.cpp
)

target_link_libraries(pluto_test PRIVATE
    pluto_dsp
    pthread
)

add_test(NAME PlutoTest COMMAND pluto_test)

# Тест алгоритмов EEA2 / EIA2
add_executable(security_test
    tests/security_test.cpp
)

target_include_directories(security_test PRIVATE
    ${CMAKE_SOURCE_DIR}/include
)

target_link_libraries(security_test PRIVATE
    pluto_security
    pthread
)

add_test(NAME SecurityTest COMMAND security_test)

# Тест UDP-транспорта и QoS
add_executable(udp_qos_test
    tests/udp_qos_test.cpp
)

target_include_directories(udp_qos_test PRIVATE
    ${CMAKE_SOURCE_DIR}/include
)

target_link_libraries(udp_qos_test PRIVATE
    pluto_transport
    pthread
)

add_test(NAME UdpQosTest COMMAND udp_qos_test)