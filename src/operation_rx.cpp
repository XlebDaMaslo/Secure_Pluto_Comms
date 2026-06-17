#include "operation_rx.h"
#include "pulse_shape.h"
#include "maximum_frequency.h"
#include "costas_loop.h"
#include "clock_recovery.h"
#include "quantization.h"
#include "symbol_correlation.h"
#include "frame_generator_rx.h"
#include "message_handler.h"
#include "dsp_utils.h"
#include <cmath>
#include <algorithm>
#include <iostream>

// Полный тракт обработки принимаемого радиосигнала (демодуляция, синхронизация, декодирование)
std::string operation_RX(MyRadio& my_SDR, bool plot_graphs) {
    // Пороговый уровень корреляции и параметры структуры физического кадра
    double TRIGGER = 80.0;
    int HEADER_LENGTH = 13;
    int FRAME_LENGTH_SYMBOLS = 337;  // 13 (преамбула) + 81 (BinaryFrame) * 4 (символа/байт) = 337

    // Конфигурация опорного импульса SRRC
    int OVERSAMPLING_RATE = 16;
    int HALF_NO_OF_SYMBOLS = 6;
    double ROLLOFF_FACTOR = 0.75;

    double sampling_rate = static_cast<double>(my_SDR.sample_rate());
    double Ts = 1.0 / sampling_rate;

    // Генерация опорного импульса фильтра для согласованной фильтрации
    DVec pulse = srrc(HALF_NO_OF_SYMBOLS, ROLLOFF_FACTOR, OVERSAMPLING_RATE);

    // Считывание квадратурных отсчетов из буфера SDR
    CVec rx = my_SDR.receive_samples();
    int N = static_cast<int>(rx.size());

    if (N == 0) {
        return "";
    }

    //  ДЕТЕКТОР ЭНЕРГИИ (SQUELCH)
    double sum_squared = 0.0;
    for (int i = 0; i < N; ++i) {
        double r = rx[i].real();
        double im = rx[i].imag();
        sum_squared += (r * r + im * im);
    }
    double mean_squared = sum_squared / N;
    double rms_val = std::sqrt(mean_squared);

    // Расчет средней мощности сигнала в децибелах относительно полной шкалы (dBFS)
    double dbfs = -100.0;
    if (rms_val > 1e-10) {
        dbfs = 20.0 * std::log10(rms_val);
    }

    const double SQUELCH_THRESHOLD = -35.0; // Порог шумоподавителя в dBFS

    // Отсечка эфирного шума (если уровень сигнала ниже порога, обработка кадра прекращается)
    if (dbfs < SQUELCH_THRESHOLD) {
        return "";
    }

    // ГРУБАЯ НАСТРОЙКА ЧАСТОТЫ (COARSE FREQUENCY CORRECTION)
    // Возведение сигнала в 4-ю степень для устранения модуляции QPSK/QAM и выделения частоты несущей
    CVec r4th(N);
    for (int i = 0; i < N; ++i) {
        Complex r = rx[i];
        Complex r2 = r * r;
        r4th[i] = r2 * r2;
    }

    // Поиск пика в спектре 4-й степени сигнала и деление найденной частоты на 4
    double coarse_frequency = maximum_frequency(r4th, sampling_rate) / 4.0;

    DVec t(N);
    for (int i = 0; i < N; ++i) {
        t[i] = i * Ts;
    }

    // Перенос спектра вниз на величину найденного грубого частотного сдвига
    CVec coarse_baseband(N);
    for (int i = 0; i < N; ++i) {
        Complex demod = std::exp(Complex(0.0, -2.0 * M_PI * coarse_frequency * t[i]));
        coarse_baseband[i] = rx[i] * demod;
    }

    // Сдвиг спектра на промежуточную частоту fc для корректной работы дискриминатора петли Костаса
    double fc = 2e6;
    CVec shifted_before_CL(N);
    for (int i = 0; i < N; ++i) {
        Complex shift = std::exp(Complex(0.0, 2.0 * M_PI * fc * t[i]));
        shifted_before_CL[i] = coarse_baseband[i] * shift;
    }

    // ФАЗОВАЯ АВТОПОДСТРОЙКА (ПЕТЛЯ КОСТАСА)
    // Точная компенсация фазовых и частотных набегов
    auto costas_result = costas_loop_QAM(shifted_before_CL, sampling_rate, 0.2, fc, M_PI / 6.0);

    // Выделение комплексного базового сигнала (Baseband)
    CVec baseband_signal(N);
    for (int i = 0; i < N; ++i) {
        baseband_signal[i] = costas_result.complex_exp_estimation[i] * shifted_before_CL[i];
    }

    // СОГЛАСОВАННАЯ ФИЛЬТРАЦИЯ (MATCHED FILTERING)
    // Раздельная фильтрация квадратурных каналов I и Q для максимизации отношения сигнал/шум
    DVec baseband_real(N), baseband_imag(N);
    for (int i = 0; i < N; ++i) {
        baseband_real[i] = baseband_signal[i].real();
        baseband_imag[i] = baseband_signal[i].imag();
    }

    DVec filtered_real = convolve(baseband_real, pulse, ConvMode::SAME);
    DVec filtered_imag = convolve(baseband_imag, pulse, ConvMode::SAME);

    double max_pulse = *std::max_element(pulse.begin(), pulse.end());

    int filt_len = static_cast<int>(filtered_real.size());
    CVec matched_filtered(filt_len);
    for (int i = 0; i < filt_len; ++i) {
        matched_filtered[i] = Complex(filtered_real[i] * max_pulse,
                                       filtered_imag[i] * max_pulse);
    }

    // ТАКТОВАЯ СИНХРОНИЗАЦИЯ (CLOCK RECOVERY)
    // Определение оптимальных моментов стробирования символов и децимирование (понижение частоты до 1 отсчета на символ)
    double tnow = 2.0 * HALF_NO_OF_SYMBOLS * OVERSAMPLING_RATE;

    DVec mf_real(filt_len), mf_imag(filt_len);
    for (int i = 0; i < filt_len; ++i) {
        mf_real[i] = matched_filtered[i].real();
        mf_imag[i] = matched_filtered[i].imag();
    }

    auto [tau1, downsampled_real] = clock_recovery_OP_max(
        mf_real, tnow, HALF_NO_OF_SYMBOLS, OVERSAMPLING_RATE,
        0.6, 2.0, ROLLOFF_FACTOR);

    auto [tau2, downsampled_imag] = clock_recovery_OP_max(
        mf_imag, tnow, HALF_NO_OF_SYMBOLS, OVERSAMPLING_RATE,
        0.6, 2.0, ROLLOFF_FACTOR);

    // Сборка вещественного и мнимого каналов обратно в комплексный децимированный сигнал
    int ds_len = std::min(static_cast<int>(downsampled_real.size()),
                          static_cast<int>(downsampled_imag.size()));
    CVec downsampled_signal(ds_len);
    for (int i = 0; i < ds_len; ++i) {
        downsampled_signal[i] = Complex(downsampled_real[i], downsampled_imag[i]);
    }

    // КВАНТОВАНИЕ (QUANTIZATION)
    // Приведение амплитуд отсчетов к идеальным уровням созвездия {1.0, 3.0}
    DVec alphabet = {1.0, 3.0};
    auto [quantized_symbols, threshold] = quantalph_distance(downsampled_signal, alphabet);

    // ПОИСК ГРАНИЦ КАДРА (CORRELATION)
    // Корреляция квантованной последовательности с кодом Баркера для локализации начала пакета
    auto [correlation_indices, correlation_values] = symbol_correlation(
        quantized_symbols, "QAM4_2", TRIGGER, HEADER_LENGTH);

    // СБОРКА И ДЕКОДИРОВАНИЕ ПАКЕТОВ (MESSAGE GENERATION)
    try {
        std::string received_message = frame_generator_RX(
            quantized_symbols, correlation_indices, correlation_values,
            FRAME_LENGTH_SYMBOLS, "barker13", "QAM4_2");

        return received_message; 
    } catch (...) {
        return "";
    }
}