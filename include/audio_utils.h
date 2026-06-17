#ifndef AUDIO_UTILS_H
#define AUDIO_UTILS_H

#include <portaudio.h>
#include <vector>
#include <cstdint>
#include <string>

// Интерфейс для работы со звуковой картой через PortAudio
class AudioDevice {
public:
    // Инициализация устройства с заданными параметрами захвата/воспроизведения
    AudioDevice(uint32_t sample_rate, uint8_t channels, uint32_t frames_per_buffer = 160);
    ~AudioDevice();

    void start_recording(); // Открытие и запуск потока ввода (микрофон)
    void start_playback();  // Открытие и запуск потока вывода (динамики)
    void stop_recording();  // Остановка и закрытие потока ввода
    void stop_playback();   // Остановка и закрытие потока вывода

    std::vector<int16_t> read_audio(size_t num_samples);   // Чтение PCM-данных из аппаратного буфера
    void write_audio(const std::vector<int16_t>& samples); // Запись PCM-данных в аппаратный буфер

private:
    uint32_t sample_rate_;
    uint8_t channels_;
    uint32_t frames_per_buffer_; // Размер порции данных (кадра) для обработки
    PaStream* pa_record_;        // Указатель на поток записи PortAudio
    PaStream* pa_playback_;      // Указатель на поток воспроизведения PortAudio
};

#endif // AUDIO_UTILS_H