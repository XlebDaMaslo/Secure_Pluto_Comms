#ifndef GENERATE_FILTER_H
#define GENERATE_FILTER_H

#include "dsp_utils.h"
#include <string>

/**
 * Расчет коэффициентов FIR-фильтра (КИХ).
 * 
 * @param fs Частота дискретизации.
 * @param filter_type Тип фильтра: "lp" (ФНЧ) или "bp" (ПФ).
 * @param center_freq Центральная частота (для полосового фильтра).
 * @param bandwidth Полоса пропускания.
 * @param transition_width Ширина переходной полосы.
 * @param number_of_taps Количество коэффициентов (отводов) фильтра.
 * @return Вектор коэффициентов фильтра.
 */
DVec generate_filter(double fs, const std::string& filter_type,
                     double center_freq, double bandwidth,
                     double transition_width, int number_of_taps);

// Возвращает предопределенные коэффициенты 201-отводного ФНЧ, оптимизированного для петли Костаса
DVec get_costas_lp_taps();

#endif