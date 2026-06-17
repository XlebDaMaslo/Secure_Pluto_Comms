#ifndef CLOCK_RECOVERY_H
#define CLOCK_RECOVERY_H

#include "dsp_utils.h"
#include <utility>

/**
 * Алгоритм тактовой синхронизации методом максимизации выходной мощности сигнала (Output Power Maximization).
 * Подбирает фазу стробирования (tau), при которой энергия принимаемых символов максимальна.
 * 
 * @param baseband_signal Входной комплексный сигнал основной полосы.
 * @param t_now Начальная временная точка.
 * @param half_number_of_symbols Длина окна SRRC-фильтра (в символах).
 * @param oversampling_factor Коэффициент передискретизации (отсчетов на символ).
 * @param mu Коэффициент скорости адаптации петли (step size).
 * @param delta Шаг разностного приближения производной.
 * @param beta Коэффициент roll-off фильтра SRRC.
 * @return Пара: {массив фазовых сдвигов tau, массив восстановленных отсчетов символов xs}.
 */
std::pair<DVec, DVec> clock_recovery_OP_max(const DVec& baseband_signal,
                                             double t_now,
                                             int half_number_of_symbols,
                                             int oversampling_factor,
                                             double mu, double delta,
                                             double beta);

#endif