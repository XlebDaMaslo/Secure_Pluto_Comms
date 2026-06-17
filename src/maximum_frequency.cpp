#include "maximum_frequency.h"
#include <cmath>
#include <algorithm>

// Определение доминирующей частоты (частоты с максимальной амплитудой спектра)
double maximum_frequency(const CVec& rx_nth_power, double fs) {
    int N = static_cast<int>(rx_nth_power.size());

    // Вычисление быстрого преобразования Фурье (БПФ)
    CVec spectrum = fft(rx_nth_power);

    // Центрирование спектра (перенос нулевой частоты в центр)
    CVec shifted = fftshift(spectrum);

    // Вычисление модуля спектра для получения оценки спектральной плотности мощности
    DVec psd(N);
    for (int i = 0; i < N; ++i) {
        psd[i] = std::abs(shifted[i]);
    }

    // Построение оси частот от -fs/2 до fs/2 с шагом fs/N
    DVec f = arange(-fs / 2.0, fs / 2.0, fs / N);

    // Выравнивание длин массивов при возможных неточностях округления чисел с плавающей запятой
    if (static_cast<int>(f.size()) > N) {
        f.resize(N);
    }

    // Поиск индекса максимального пика мощности в спектре
    int max_idx = 0;
    double max_val = psd[0];
    for (int i = 1; i < N; ++i) {
        if (psd[i] > max_val) {
            max_val = psd[i];
            max_idx = i;
        }
    }

    // Возврат частоты, соответствующей найденному пику
    if (max_idx < static_cast<int>(f.size())) {
        return f[max_idx];
    }
    return 0.0;
}