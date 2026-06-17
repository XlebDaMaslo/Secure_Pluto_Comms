cmake_minimum_required(VERSION 3.14)

project(Secure_Pluto_Comms CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ON  -> Связь работает по сети UDP между компьютерами (устройства не нужны)
# OFF -> Связь работает через реальную плату ADALM-PLUTO (требуется libiio)
option(MOCK_SDR_VIA_UDP "Use UDP network simulation instead of PlutoSDR hardware" OFF)

# ON  -> Дополнительно собирается графический интерфейс pluto_chat_gui на Qt 6 Widgets
# OFF -> Собирается только консольное приложение pluto_chat
option(BUILD_QT_GUI "Build Qt6 graphical interface pluto_chat_gui" ON)



find_package(PkgConfig REQUIRED)
find_package(Threads REQUIRED)
pkg_check_modules(FFTW3 REQUIRED fftw3)
find_package(OpenSSL REQUIRED)
pkg_check_modules(PORTAUDIO REQUIRED portaudio-2.0)
pkg_check_modules(OPUS REQUIRED opus)

if(NOT MOCK_SDR_VIA_UDP)
    pkg_check_modules(LIBIIO libiio)
    if(NOT LIBIIO_FOUND)
        message(FATAL_ERROR "libiio not found — cannot build for hardware target. "
                            "Please install libiio or set MOCK_SDR_VIA_UDP to ON.")
    endif()
endif()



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


    src/crypto_utils.cpp
    src/audio_utils.cpp
    src/audio_codec.cpp
    src/transport_qos.cpp
)

target_include_directories(pluto_dsp PUBLIC
    ${CMAKE_SOURCE_DIR}/include
    ${FFTW3_INCLUDE_DIRS}
    ${OPENSSL_INCLUDE_DIR}
    ${PORTAUDIO_INCLUDE_DIRS}
    ${OPUS_INCLUDE_DIRS}
)

target_link_libraries(pluto_dsp PUBLIC
    ${FFTW3_LIBRARIES}
    OpenSSL::SSL
    OpenSSL::Crypto
    ${PORTAUDIO_LIBRARIES}
    ${OPUS_LIBRARIES}
)

# libm есть на Linux/macOS, но на MSVC отдельной библиотеки m нет
if(UNIX)
    target_link_libraries(pluto_dsp PUBLIC m)
endif()

target_link_directories(pluto_dsp PUBLIC
    ${FFTW3_LIBRARY_DIRS}
    ${PORTAUDIO_LIBRARY_DIRS}
    ${OPUS_LIBRARY_DIRS}
)

if(MOCK_SDR_VIA_UDP)
    message(STATUS "Configuring radio backend in UDP-MOCK mode (No SDR hardware required)")

    set(PLUTO_RADIO_SOURCES
        src/my_radio_udp.cpp   # Сетевая заглушка инициализации
        src/operation_udp.cpp  # Сетевая заглушка приема/передачи
    )
else()
    message(STATUS "Configuring radio backend for REAL SDR HARDWARE")

    set(PLUTO_RADIO_SOURCES
        src/my_radio.cpp
        src/operation_tx.cpp
        src/operation_rx.cpp
    )
endif()



add_executable(pluto_chat
    src/main.cpp
    ${PLUTO_RADIO_SOURCES}
)

target_include_directories(pluto_chat PRIVATE
    ${CMAKE_SOURCE_DIR}/include
)

target_link_libraries(pluto_chat PRIVATE
    pluto_dsp
    Threads::Threads
)

if(NOT MOCK_SDR_VIA_UDP)
    target_include_directories(pluto_chat PRIVATE
        ${LIBIIO_INCLUDE_DIRS}
    )

    target_link_libraries(pluto_chat PRIVATE
        ${LIBIIO_LIBRARIES}
    )

    target_link_directories(pluto_chat PRIVATE
        ${LIBIIO_LIBRARY_DIRS}
    )
endif()



if(BUILD_QT_GUI)
    message(STATUS "Configuring Qt GUI target pluto_chat_gui")

    find_package(Qt6 REQUIRED COMPONENTS Widgets)

    set(CMAKE_AUTOMOC ON)
    set(CMAKE_AUTOUIC ON)
    set(CMAKE_AUTORCC ON)

    add_executable(pluto_chat_gui
        src/main_gui.cpp

        include/radio_gui_controller.h
        src/radio_gui_controller.cpp

        include/radio_main_window.h
        src/radio_main_window.cpp

        ${PLUTO_RADIO_SOURCES}
    )

    target_include_directories(pluto_chat_gui PRIVATE
        ${CMAKE_SOURCE_DIR}/include
    )

    target_link_libraries(pluto_chat_gui PRIVATE
        pluto_dsp
        Qt6::Widgets
        Threads::Threads
    )

    if(NOT MOCK_SDR_VIA_UDP)
        target_include_directories(pluto_chat_gui PRIVATE
            ${LIBIIO_INCLUDE_DIRS}
        )

        target_link_libraries(pluto_chat_gui PRIVATE
            ${LIBIIO_LIBRARIES}
        )

        target_link_directories(pluto_chat_gui PRIVATE
            ${LIBIIO_LIBRARY_DIRS}
        )
    endif()
endif()