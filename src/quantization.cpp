#include "quantization.h"
#include <cmath>
#include <algorithm>

// Квантование (округление) принятых зашумленных символов до ближайших идеальных точек созвездия (из алфавита)
std::pair<CVec, CVec> quantalph_distance(const CVec& symbol_array,
                                          const DVec& alphabet) {
    // Нахождение минимального и максимального уровней модулирующего алфавита (например, 1.0 и 3.0)
    double min_alphabet = *std::min_element(alphabet.begin(), alphabet.end());
    double max_alphabet = *std::max_element(alphabet.begin(), alphabet.end());

    if (symbol_array.empty()) {
        return {{}, {}};
    }

    // Компаратор для нахождения крайних точек распределения комплексных символов
    auto comp = [](const Complex& a, const Complex& b) {
        if (a.real() != b.real()) {
            return a.real() < b.real();
        }
        return a.imag() < b.imag();
    };

    auto min_it = std::min_element(symbol_array.begin(), symbol_array.end(), comp);
    auto max_it = std::max_element(symbol_array.begin(), symbol_array.end(), comp);

    // Вычисление динамического размаха созвездия и расчет порогового значения для классификации колец
    double distance = std::abs(*min_it) + std::abs(*max_it);
    double threshold = distance / 4.0;

    int N = static_cast<int>(symbol_array.size());
    CVec quantized_symbols(N);
    CVec threshold_array(N);

    // Генерация опорной окружности порогового уровня (используется для визуализации созвездия)
    for (int i = 0; i < N; ++i) {
        double angle = 2.0 * M_PI * static_cast<double>(i) / N;
        threshold_array[i] = threshold * Complex(std::cos(angle), std::sin(angle));
    }

    // Пороговое распределение символов по двум энергетическим уровням алфавита
    for (int i = 0; i < N; ++i) {
        // Определение квадранта (знаков вещественной и мнимой частей) принятого символа
        double sign_real = (symbol_array[i].real() >= 0) ? 1.0 : -1.0;
        double sign_imag = (symbol_array[i].imag() >= 0) ? 1.0 : -1.0;
        if (symbol_array[i].real() == 0.0) sign_real = 0.0;
        if (symbol_array[i].imag() == 0.0) sign_imag = 0.0;

        // Если модуль вектора меньше порога — приведение к внутреннему созвездию (min_alphabet)
        if (std::abs(symbol_array[i]) < threshold) {
            quantized_symbols[i] = Complex(sign_real * min_alphabet,
                                           sign_imag * min_alphabet);
        // Если больше порога — приведение к внешнему созвездию (max_alphabet)
        } else {
            quantized_symbols[i] = Complex(sign_real * max_alphabet,
                                           sign_imag * max_alphabet);
        }
    }

    return {quantized_symbols, threshold_array};
}