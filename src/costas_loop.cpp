#include <cmath>
#include <algorithm>

#include "costas_loop.h"

// Петля Костаса для фазовой автоподстройки и компенсации остаточного сдвига частоты QAM-сигнала
CostasLoopResult costas_loop_QAM(const CVec& rx, double fs, double mu,
                                  double estimated_frequency,
                                  double theta_init) {
    double f0 = estimated_frequency;    // Грубая оценка частоты несущей
    double Ts = 1.0 / fs;               // Интервал дискретизации
    int N = static_cast<int>(rx.size());
    double time_total = N * Ts;

    // Генерация шкалы времени для вычисления фазовых набегов
    DVec t = arange(0.0, time_total, Ts);
    int t_len = static_cast<int>(t.size());
    if (t_len > N) t.resize(N);
    t_len = static_cast<int>(t.size());

    // Массив для сохранения мгновенных значений скорректированной фазы
    DVec theta(t_len, 0.0);
    theta[0] = theta_init;

    DVec carrier_estimation(N, 0.0);
    CVec complex_exp_estimation(N, Complex(0.0, 0.0)); // Сводный массив компенсирующих комплексных экспонент

    // Цикл по всем отсчетам сигнала
    for (int k = 0; k < t_len - 1; ++k) {
        // Текущая полная фаза: сумма фазы опорной частоты и корректирующей фазы петли
        double total_phase = 2.0 * M_PI * f0 * t[k] + theta[k];
        complex_exp_estimation[k] = std::exp(Complex(0.0, -total_phase));

        // Демодуляция (поворот фазы входного отсчета на компенсирующий угол)
        Complex y = rx[k] * complex_exp_estimation[k];

        double y_I = y.real(); // Реальная (In-phase) компонента
        double y_Q = y.imag(); // Мнимая (Quadrature) компонента

        // Дискриминатор фазовой ошибки 4-го порядка для созвездий QAM/QPSK.
        // Выдает 0, когда вектор находится точно на координатных осях или диагоналях созвездия
        double error = y_I * y_Q * (y_I * y_I - y_Q * y_Q);

        // Обновление фазовой поправки для следующего шага
        theta[k + 1] = theta[k] + mu * error;

        // Вещественная оценка несущей
        carrier_estimation[k] = std::cos(total_phase);
    }

    // Обработка последнего отсчета кадра
    if (t_len > 0) {
        double total_phase_last = 2.0 * M_PI * f0 * t[t_len - 1] + theta[t_len - 1];
        complex_exp_estimation[t_len - 1] = std::exp(Complex(0.0, -total_phase_last));
        carrier_estimation[t_len - 1] = std::cos(total_phase_last);
    }

    return {carrier_estimation, theta, complex_exp_estimation};
}