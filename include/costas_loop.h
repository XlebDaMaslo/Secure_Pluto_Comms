#ifndef COSTAS_LOOP_H
#define COSTAS_LOOP_H

#include "dsp_utils.h"

// Структура, содержащая результаты работы петли Костаса для дальнейшей обработки
struct CostasLoopResult {
    DVec carrier_estimation;      // Оценка сигнала несущей
    DVec theta;                   // Оценка фазы несущей по времени
    CVec complex_exp_estimation;  // Комплексные экспоненты для компенсации частотного сдвига
};

/**
 * Цифровая петля Костаса для фазовой автоподстройки частоты (ФАПЧ) QAM-сигналов.
 * Использует дискриминатор 4-го порядка для коррекции частотного и фазового сдвига несущей.
 * 
 * @param rx Входной комплексный I/Q сигнал.
 * @param fs Частота дискретизации.
 * @param mu Коэффициент петлевого фильтра (скорость адаптации).
 * @param estimated_frequency Начальная грубая оценка частоты несущей.
 * @param theta_init Начальное фазовое смещение.
 * @return CostasLoopResult с векторами оценки частоты и фазы.
 */
CostasLoopResult costas_loop_QAM(const CVec& rx, double fs, double mu,
                                  double estimated_frequency,
                                  double theta_init);

#endif