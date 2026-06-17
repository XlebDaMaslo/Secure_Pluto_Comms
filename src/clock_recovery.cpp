#include <cmath>
#include <iostream>

#include "clock_recovery.h"
#include "interpolation_with_sinc.h"

// Тактовая синхронизация по методу максимизации выходной мощности (Output Power Maximization)
std::pair<DVec, DVec> clock_recovery_OP_max(const DVec& baseband_signal,
                                             double t_now,
                                             int half_number_of_symbols,
                                             int oversampling_factor,
                                             double mu, double delta,
                                             double beta) {
    int m = oversampling_factor;       // Коэффициент передискретизации (количество отсчетов на символ)
    int l = half_number_of_symbols;    // Половина длительности импульса SRRC в символах

    // Ограничение начального индекса для предотвращения выхода за левую границу фильтра
    if (t_now < m * l / 2.0) {
        std::cout << "tnow is less than min, therefore m*l/2 is assigned" << std::endl;
        t_now = m * l / 2.0;
    }

    // Приблизительный расчет количества результирующих символов в кадре
    int n = static_cast<int>(std::round(
        static_cast<double>(baseband_signal.size()) / oversampling_factor - 2.0 * l));
    DVec xs(n, 0.0);          // Массив восстановленных отсчетов (значений символов)
    DVec tau_save(n, 0.0);    // Массив сохраненных фазовых сдвигов для анализа
    int i = 0;
    double tau = 0.0;         // Дробная часть фазового сдвига тактовой частоты (корректируется петлей)

    int sig_len = static_cast<int>(baseband_signal.size());

    // Основной цикл слежения тактовой синхронизации
    while (t_now < (sig_len - l * m / 4.0)) {
        if (i >= n) break;

        // Интерполяция значения сигнала в текущей оценке оптимальной точки отсчета
        xs[i] = interpolation_with_sinc(baseband_signal, t_now + tau,
                                         l, m, beta);

        // Интерполяция в точке со сдвигом вперед на +delta для оценки градиента
        double x_deltap = interpolation_with_sinc(baseband_signal,
                                                   t_now + tau + delta,
                                                   l, m, beta);

        // Интерполяция в точке со сдвигом назад на -delta
        double x_deltam = interpolation_with_sinc(baseband_signal,
                                                   t_now + tau - delta,
                                                   l, m, beta);

        // Разностная аппроксимация производной (оценка наклона функции мощности)
        double dx = x_deltap - x_deltam;

        // Модификация тактовой фазы по правилу градиентного спуска (петля автоподстройки)
        tau = tau + mu * dx * xs[i];

        // Шаг вперед на период одного символа
        t_now = t_now + m;

        // Сохранение текущей тактовой фазы
        tau_save[i] = tau;
        i = i + 1;
    }

    return {tau_save, xs};
}