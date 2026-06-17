#include <iostream>

#include "barker_generator.h"

// Генерация комплексной последовательности Баркера для синхронизации кадров
CVec barker_generator(const std::string& barker_type, const std::string& modulation_type) {
    CVec header;

    // Генерация 13-символьного кода Баркера (Re и Im инициализируются одинаково)
    if (barker_type == "barker13") {
        double br[] = {1, 1, 1, 1, 1, -1, -1, 1, 1, -1, 1, -1, 1};
        double bi[] = {1, 1, 1, 1, 1, -1, -1, 1, 1, -1, 1, -1, 1};
        for (int i = 0; i < 13; ++i) {
            header.push_back(Complex(br[i], bi[i]));
        }
    // Генерация 11-символьного кода Баркера
    } else if (barker_type == "barker11") {
        double br[] = {1, 1, 1, -1, -1, -1, 1, -1, -1, 1, -1};
        double bi[] = {1, 1, 1, -1, -1, -1, 1, -1, -1, 1, -1};
        for (int i = 0; i < 11; ++i) {
            header.push_back(Complex(br[i], bi[i]));
        }
    // Генерация 7-символьного кода Баркера
    } else if (barker_type == "barker7") {
        double br[] = {1, 1, 1, -1, -1, 1, -1};
        double bi[] = {1, 1, 1, -1, -1, 1, -1};
        for (int i = 0; i < 7; ++i) {
            header.push_back(Complex(br[i], bi[i]));
        }
    } else {
        std::cerr << "Input header" << std::endl;
    }

    // Масштабирование амплитуды заголовка под выбранный тип модуляции для выравнивания уровней сигналов
    if (modulation_type == "QAM4_2") {
        // Для QAM4_2 амплитуда умножается на 3.0 (соответствует внешним точкам созвездия)
        for (auto& h : header) {
            h *= 3.0;
        }
    } else if (modulation_type == "4PAM") {
        // Для 4PAM мнимая часть обнуляется, реальная часть умножается на 3.0
        for (auto& h : header) {
            h = Complex(h.real() * 3.0, 0.0);
        }
    } else {
        // Значение по умолчанию для других видов модуляции
        for (auto& h : header) {
            h *= 1.1;
        }
    }

    return header;
}