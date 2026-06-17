#include "pulse_shape.h"
#include <cmath>

// Расчет импульсной характеристики фильтра КИХ с формой спектра «корень из приподнятого косинуса» (SRRC)
DVec srrc(int syms, double beta, int P, double t_off) {
    // Защита от деления на ноль при нулевом коэффициенте сглаживания спектра
    if (beta == 0.0) {
        beta = 1e-8;
    }

    // Расчет полной длины импульса SRRC в отсчетах
    int length_SRRC = P * syms * 2;
    
    // Границы интервала вычислений (добавка 1e-8 предотвращает сингулярность в центральной точке)
    double start = static_cast<double>(-length_SRRC / 2) + 1e-8 + t_off;
    double stop = static_cast<double>(length_SRRC / 2) + 1e-8 + t_off;

    // Заполнение вектора временных индексов k от start до stop с шагом 1.0
    DVec k;
    for (double v = start; v <= stop + 0.5; v += 1.0) {
        k.push_back(v);
    }

    DVec s(k.size());
    // Расчет коэффициентов фильтра по математической формуле импульса SRRC
    for (size_t i = 0; i < k.size(); ++i) {
        double kv = k[i];
        double denom = M_PI * (1.0 - 16.0 * std::pow(beta * kv / P, 2.0));
        double numer = (4.0 * beta / std::sqrt(static_cast<double>(P))) *
                       (std::cos((1.0 + beta) * M_PI * kv / P) +
                        std::sin((1.0 - beta) * M_PI * kv / P) /
                            (4.0 * beta * kv / P));
        s[i] = numer / denom;
    }
    return s;
}