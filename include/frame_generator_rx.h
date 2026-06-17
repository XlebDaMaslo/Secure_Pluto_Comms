#ifndef FRAME_GENERATOR_RX_H
#define FRAME_GENERATOR_RX_H

#include "dsp_utils.h"
#include <string>

/**
 * Восстановление сообщения из потока квантованных символов.
 * Использует позиции пиков корреляции для локализации кадров данных,
 * проводит демодуляцию символов и сборку сообщения из фрагментов.
 * 
 * @param quantized_symbols Вектор квантованных символов (после фильтрации и синхронизации).
 * @param correlation_indices Вектор индексов, где обнаружены начала кадров (преамбулы).
 * @param correlation_values Значения корреляции в точках синхронизации (для фазовой коррекции).
 * @param single_frame_length Длина кадра в символах.
 * @param header Тип заголовка (преамбулы).
 * @param modulation_type Метод модуляции для выбора алгоритма демодуляции.
 * @return Восстановленная строка сообщения.
 */
std::string frame_generator_RX(const CVec& quantized_symbols,
                                const CVec& correlation_indices,
                                const CVec& correlation_values,
                                int single_frame_length,
                                const std::string& header,
                                const std::string& modulation_type);

#endif