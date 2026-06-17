#include "signal_generator_tx.h"
#include "pulse_shape.h"
#include "oversample.h"
#include <cmath>
#include <algorithm>

// Формирование комплексного радиосигнала на основе последовательности символов
CVec signal_generator(const CVec& symbol_frames,
                      int buffer_len_TX,
                      int oversampling_rate,
                      int half_number_of_symbols,
                      double beta,
                      int signal_or_symbols) {
    int P = oversampling_rate;

    // Разделение комплексных символов на независимые I (вещественные) и Q (мнимые) каналы
    int num_symbols = static_cast<int>(symbol_frames.size());
    DVec real_parts(num_symbols), imag_parts(num_symbols);
    for (int i = 0; i < num_symbols; ++i) {
        real_parts[i] = symbol_frames[i].real();
        imag_parts[i] = symbol_frames[i].imag();
    }

    // Повышение частоты дискретизации (Upsampling) методом вставки нулей между символами
    DVec oversampled_real = oversample(real_parts, P);
    DVec oversampled_imag = oversample(imag_parts, P);

    // Подготовка буфера передачи фиксированной длины, заполненного тишиной
    CVec my_signal(buffer_len_TX, Complex(0.0, 0.0));

    if (signal_or_symbols) {
        // Генерация импульсной характеристики фильтра SRRC
        DVec pulse = srrc(half_number_of_symbols, beta, P);

        // Формирование спектра сигнала методом свертки (Matched Filtering/Pulse Shaping)
        DVec signal_real = convolve(oversampled_real, pulse, ConvMode::FULL);
        DVec signal_imag = convolve(oversampled_imag, pulse, ConvMode::FULL);

        // Запись отфильтрованного сигнала в начало буфера кадра (остальное пространство остается нулевым)
        int sig_len = static_cast<int>(signal_real.size());
        int copy_len = std::min(sig_len, buffer_len_TX);
        for (int i = 0; i < copy_len; ++i) {
            my_signal[i] = Complex(signal_real[i], signal_imag[i]);
        }
    } else {
        // Режим прямой передачи (без фильтрации): вывод сырых передискретизированных символов
        int sig_len = static_cast<int>(oversampled_real.size());
        int copy_len = std::min(sig_len, buffer_len_TX);
        for (int i = 0; i < copy_len; ++i) {
            my_signal[i] = Complex(oversampled_real[i], oversampled_imag[i]);
        }
    }

    return my_signal;
}