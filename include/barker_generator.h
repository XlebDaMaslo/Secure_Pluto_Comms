#ifndef BARKER_GENERATOR_H
#define BARKER_GENERATOR_H

#include "dsp_utils.h"
#include <string>

/**
 * Генератор преамбулы (заголовка) кадра на основе последовательности Баркера.
 * Используется для временной синхронизации приемника с началом пакета.
 * 
 * @param barker_type Тип последовательности: "barker13", "barker11" или "barker7".
 * @param modulation_type Тип модуляции ("QAM4_2", "4PAM" и др.) для масштабирования амплитуды символов.
 * @return Вектор комплексных символов (преамбула).
 */
CVec barker_generator(const std::string& barker_type, const std::string& modulation_type);

#endif