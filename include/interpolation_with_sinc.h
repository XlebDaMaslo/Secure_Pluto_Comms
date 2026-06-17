#ifndef INTERPOLATION_WITH_SINC_H
#define INTERPOLATION_WITH_SINC_H

#include "dsp_utils.h"

/**
 * Выполнение интерполяции дискретного сигнала в произвольной временной точке t.
 * Использует метод свертки с импульсом SRRC (Square-Root Raised Cosine).
 * 
 * @param sampledData Входной массив дискретных отсчетов сигнала.
 * @param t Целевая временная точка (дробная).
 * @param oneSidedLength Половина ширины окна фильтра (в символах).
 * @param osFactor Коэффициент передискретизации (число отсчетов на символ).
 * @param beta Коэффициент сглаживания (roll-off factor).
 * @return Интерполированное значение сигнала в точке t.
 */
double interpolation_with_sinc(const DVec& sampledData, double t,
                                int oneSidedLength, int osFactor,
                                double beta = 0.0);

#endif