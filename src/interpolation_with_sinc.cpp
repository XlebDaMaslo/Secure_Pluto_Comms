#include "interpolation_with_sinc.h"
#include "pulse_shape.h"
#include <cmath>
#include <algorithm>

// Интерполяция значения сигнала в произвольный (дробный) момент времени t с использованием импульса SRRC
double interpolation_with_sinc(const DVec& sampledData, double t,
                                int oneSidedLength, int osFactor,
                                double beta) {
    int nOfLobes = oneSidedLength; // Количество боковых лепестков sinc-функции для интерполяции
    int P = osFactor;              // Коэффициент передискретизации
    int l = P * nOfLobes;          // Половина общего размера окна интерполяции в отсчетах

    int tnow = static_cast<int>(std::floor(t)); // Целочисленная базовая временная точка
    double tau = t - std::floor(t);             // Дробное отклонение времени (сдвиг фазы такта)

    // Генерация отсчетов импульса SRRC, сдвинутого по фазе на величину дробного отклонения tau
    DVec s_tau = srrc(l, beta, 1, tau);
    int N = static_cast<int>(s_tau.size());

    // Расчет границ скользящего окна ввода вокруг базовой временной точки
    int start_idx = tnow - l;
    int end_idx = tnow + l + 1;

    // Ограничение границ скользящего окна пределами массива входных отсчетов
    int data_len = static_cast<int>(sampledData.size());
    if (start_idx < 0) start_idx = 0;
    if (end_idx > data_len) end_idx = data_len;

    int M = end_idx - start_idx;
    if (M <= 0) return 0.0;

    // Вычисление одиночного отсчета свертки на пересечении сигнального окна и сдвинутого импульса SRRC
    int idx = (2 * l) + 2;
    double sum = 0.0;

    for (int k = 0; k < M; ++k) {
        int j = idx - k;
        if (j >= 0 && j < N) {
            sum += sampledData[start_idx + k] * s_tau[j];
        }
    }

    return sum;
}