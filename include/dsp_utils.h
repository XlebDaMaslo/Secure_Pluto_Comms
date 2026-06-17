#ifndef DSP_UTILS_H
#define DSP_UTILS_H

#include <complex>
#include <vector>

// Базовые типы для обработки сигналов
using Complex = std::complex<double>;
using CVec = std::vector<Complex>; // Вектор комплексных чисел
using DVec = std::vector<double>;  // Вектор вещественных чисел

// Режимы свертки: FULL (полная длина) или SAME (усеченная до размера входного вектора)
enum class ConvMode { FULL, SAME };

// Операции свертки
DVec convolve(const DVec& a, const DVec& b, ConvMode mode = ConvMode::FULL);
CVec convolve_complex(const CVec& a, const CVec& b, ConvMode mode = ConvMode::FULL);

// Вычисление взаимной корреляции (аналог numpy.correlate)
DVec correlate(const DVec& a, const DVec& b, ConvMode mode = ConvMode::FULL);

// Быстрое преобразование Фурье и обратное (через библиотеку FFTW3)
CVec fft(const CVec& x);
CVec ifft(const CVec& x);

// БПФ для вещественного вектора
CVec fft_real(const DVec& x);

// Циклический сдвиг спектра для переноса нулевой частоты в центр (аналог fftshift)
CVec fftshift(const CVec& x);

// Генерация массива с линейным распределением значений
DVec linspace(double start, double stop, int num, bool endpoint = true);

// Генерация диапазона чисел с заданным шагом
DVec arange(double start, double stop, double step);

#endif