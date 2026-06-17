#ifndef FRAME_GENERATOR_TX_H
#define FRAME_GENERATOR_TX_H

#include "dsp_utils.h"
#include <string>
#include <tuple>

// Структура, содержащая подготовленные для отправки данные и параметры кадра
struct TxFrameResult {
    CVec symbol_frames;     // Сформированная последовательность комплексных символов
    int single_frame_length; // Полная длина одного кадра в символах
    CVec header;             // Использованная преамбула (заголовок)
    int data_length_with_id; // Размер одного кадра с учетом идентификатора
};

/**
 * Генератор передаваемых кадров: разбивает сообщение на фрагменты, 
 * добавляет преамбулы и выполняет маппинг в символы модуляции.
 * 
 * @param data_length Базовый размер полезной нагрузки.
 * @param text_message Исходное сообщение для передачи.
 * @param header_type Тип заголовка (например, "barker13").
 * @param modulation_type Метод модуляции (например, "QAM4_2").
 * @param info Флаг вывода отладочной информации в консоль.
 * @return TxFrameResult с данными, готовыми для генерации радиосигнала.
 */
TxFrameResult frame_generator_TX(int data_length,
                                  const std::string& text_message,
                                  const std::string& header_type,
                                  const std::string& modulation_type,
                                  bool info);

#endif