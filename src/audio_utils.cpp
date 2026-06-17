#include "audio_utils.h"
#include <stdexcept>
#include <iostream>
#include <atomic>
#include <mutex>

// Глобальный счетчик активных объектов класса для управления жизненным циклом библиотеки PortAudio
static std::atomic<int> g_pa_init_ref_count{0};
// Мьютекс для синхронизации вызовов инициализации и деинициализации библиотеки
static std::mutex g_pa_mutex;

// Безопасная инициализация PortAudio с учетом многопоточности и подсчета ссылок
static void pa_init_helper() {
    std::lock_guard<std::mutex> lock(g_pa_mutex);
    if (g_pa_init_ref_count == 0) {
        PaError err = Pa_Initialize();
        if (err != paNoError) {
            throw std::runtime_error(std::string("Pa_Initialize failed: ") + Pa_GetErrorText(err));
        }
    }
    g_pa_init_ref_count++;
}

// Завершение работы с PortAudio, когда уничтожен последний объект AudioDevice
static void pa_terminate_helper() {
    std::lock_guard<std::mutex> lock(g_pa_mutex);
    g_pa_init_ref_count--;
    if (g_pa_init_ref_count == 0) {
        Pa_Terminate();
    }
}

// Конструктор сохраняет параметры аудио и увеличивает счетчик инициализации библиотеки
AudioDevice::AudioDevice(uint32_t sample_rate, uint8_t channels, uint32_t frames_per_buffer)
    : sample_rate_(sample_rate), channels_(channels), 
      frames_per_buffer_(frames_per_buffer),
      pa_record_(nullptr), pa_playback_(nullptr) 
{
    pa_init_helper();
}

// Деструктор останавливает активные потоки и уменьшает счетчик ссылок библиотеки
AudioDevice::~AudioDevice() {
    stop_recording();
    stop_playback();
    pa_terminate_helper();
}

// Настройка и запуск потока записи с микрофона (входной аудиопоток)
void AudioDevice::start_recording() {
    if (pa_record_) return;

    // Открытие стандартного устройства ввода (16-битный PCM, заданные частота и число каналов)
    PaError err = Pa_OpenDefaultStream(
        &pa_record_,
        channels_,
        0,                  // 0 входных каналов для вывода
        paInt16,            // Формат данных: 16-битный PCM
        sample_rate_,
        frames_per_buffer_, // Размер внутреннего буфера PortAudio
        nullptr, nullptr    // Режим блокирующего ввода/вывода (без callback)
    );

    if (err != paNoError) {
        throw std::runtime_error(std::string("Pa_OpenDefaultStream(RECORD) failed: ") + Pa_GetErrorText(err));
    }

    // Запуск захвата аудиоданных
    err = Pa_StartStream(pa_record_);
    if (err != paNoError) {
        Pa_CloseStream(pa_record_);
        pa_record_ = nullptr;
        throw std::runtime_error(std::string("Pa_StartStream(RECORD) failed: ") + Pa_GetErrorText(err));
    }

    std::cout << "[Audio] PortAudio recording stream started with buffer size: " << frames_per_buffer_ << std::endl;
}

// Настройка и запуск потока воспроизведения (выходной аудиопоток)
void AudioDevice::start_playback() {
    if (pa_playback_) return;

    // Открытие стандартного устройства вывода (16-битный PCM, заданные частота и число каналов)
    PaError err = Pa_OpenDefaultStream(
        &pa_playback_,
        0,                  // 0 входных каналов для ввода
        channels_,
        paInt16,            // Формат данных: 16-битный PCM
        sample_rate_,
        frames_per_buffer_, // Размер внутреннего буфера PortAudio
        nullptr, nullptr    // Режим блокирующего ввода/вывода
    );

    if (err != paNoError) {
        throw std::runtime_error(std::string("Pa_OpenDefaultStream(PLAYBACK) failed: ") + Pa_GetErrorText(err));
    }

    // Запуск воспроизведения аудиоданных
    err = Pa_StartStream(pa_playback_);
    if (err != paNoError) {
        Pa_CloseStream(pa_playback_);
        pa_playback_ = nullptr;
        throw std::runtime_error(std::string("Pa_StartStream(PLAYBACK) failed: ") + Pa_GetErrorText(err));
    }

    std::cout << "[Audio] PortAudio playback stream started with buffer size: " << frames_per_buffer_ << std::endl;
}

// Принудительная остановка и закрытие потока записи
void AudioDevice::stop_recording() {
    if (pa_record_) {
        Pa_StopStream(pa_record_);
        Pa_CloseStream(pa_record_);
        pa_record_ = nullptr;
    }
}

// Принудительная остановка и закрытие потока воспроизведения
void AudioDevice::stop_playback() {
    if (pa_playback_) {
        Pa_StopStream(pa_playback_);
        Pa_CloseStream(pa_playback_);
        pa_playback_ = nullptr;
    }
}

// Чтение захваченных сэмплов из буфера записи PortAudio
std::vector<int16_t> AudioDevice::read_audio(size_t num_samples) {
    if (!pa_record_) {
        throw std::runtime_error("Cannot read audio: recording stream not initialized.");
    }

    // Создание вектора под запрашиваемое количество сэмплов с учетом числа каналов
    std::vector<int16_t> buffer(num_samples * channels_);
    
    // Блокирующее чтение из звуковой карты
    PaError err = Pa_ReadStream(pa_record_, buffer.data(), num_samples);
    // Игнорирование ошибки переполнения буфера (overflow) во избежание аварийной остановки программы
    if (err != paNoError && err != paInputOverflowed) {
        throw std::runtime_error(std::string("Pa_ReadStream() failed: ") + Pa_GetErrorText(err));
    }

    return buffer;
}

// Запись сэмплов в буфер воспроизведения PortAudio
void AudioDevice::write_audio(const std::vector<int16_t>& samples) {
    if (!pa_playback_) {
        throw std::runtime_error("Cannot write audio: playback stream not initialized.");
    }
    if (samples.empty()) return;

    // Расчет количества кадров (семплов на один канал)
    size_t num_frames = samples.size() / channels_;
    
    // Блокирующий вывод аудиоданных в звуковую карту
    PaError err = Pa_WriteStream(pa_playback_, samples.data(), num_frames);
    // Игнорирование ошибки опустошения буфера (underflow) при временных задержках вычислений
    if (err != paNoError && err != paOutputUnderflowed) {
        throw std::runtime_error(std::string("Pa_WriteStream() failed: ") + Pa_GetErrorText(err));
    }
}