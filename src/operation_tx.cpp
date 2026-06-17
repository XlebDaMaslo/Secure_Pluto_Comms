#include "operation_tx.h"
#include "frame_generator_tx.h"
#include "signal_generator_tx.h"
#include <iostream>

// Полный тракт формирования и отправки радиосигнала (кодирование, модуляция, фильтрация, передача)
void operation_TX(MyRadio& my_SDR, const std::string& msg, bool plotGraphs, bool info) {
    // Вычисление точной длины буфера кадра в отсчетах для интервала передачи 20 мс
    // (например, при частоте дискретизации Fs = 2 МГц: 2 000 000 * 0.02 = 40 000 комплексных отсчетов)
    double sampling_rate = static_cast<double>(my_SDR.sample_rate());
    int buffer_length_TX = static_cast<int>(sampling_rate * 0.02);

    // Параметры формирования спектра импульса SRRC
    int OVERSAMPLING_RATE = 16;     // Количество отсчетов на один символ
    int HALF_NO_OF_SYMBOLS = 6;     // Длина полуфильтра в символах
    double ROLLOFF_FACTOR = 0.75;   // Коэффициент сглаживания спектра (roll-off)
    int DATA_LENGTH = 80;

    // Фрагментация текста, добавление кодов Баркера-13 и маппинг байт в созвездие QAM4_2
    auto [my_frames, single_frame_length, my_header, data_len_with_id] =
        frame_generator_TX(DATA_LENGTH, msg, "barker13", "QAM4_2", false);

    // Интерполяция символов нулями и свертка с фильтром SRRC для получения непрерывного сигнала
    CVec my_signal = signal_generator(my_frames, buffer_length_TX,
                                       OVERSAMPLING_RATE, HALF_NO_OF_SYMBOLS,
                                       ROLLOFF_FACTOR, 1);

    // Принудительное усечение длины сигнала под размер буфера передачи
    if (static_cast<int>(my_signal.size()) > buffer_length_TX) {
        my_signal.resize(buffer_length_TX);
    }

    if (info) {
        std::cout << "Appended Symbol Frames Length = " << my_frames.size() << std::endl;
        std::cout << "Message Character Length = " << msg.size() << std::endl;
        std::cout << "Signal length = " << my_signal.size() << std::endl;
    }

    // Загрузка сформированного кадра отсчетов в ЦАП устройства SDR
    my_SDR.transmit_samples(my_signal);
}