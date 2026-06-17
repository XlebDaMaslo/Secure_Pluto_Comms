#ifndef JITTER_BUFFER_H
#define JITTER_BUFFER_H

#include <mutex>
#include <map>
#include <string>
#include <cstdint>

/**
 * Буфер джиттера (Jitter Buffer) для сглаживания вариаций задержки пакетов в сети.
 * Обеспечивает упорядоченную выдачу аудиокадров при поступлении с разным временем задержки.
 */
class JitterBuffer {
public:
    // target_delay: целевое количество кадров для накопления перед началом воспроизведения
    explicit JitterBuffer(size_t target_delay = 4)
        : target_delay_(target_delay), next_seq_(0), initialized_(false) {}

    // Вставка полученного пакета в буфер
    void insert(uint16_t seq_num, const std::string& payload) {
        std::lock_guard<std::mutex> lock(mutex_);
        
        // Сброс при критическом переполнении
        if (buffer_.size() > target_delay_ * 3) {
            buffer_.clear();
            initialized_ = false;
        }

        buffer_[seq_num] = payload;
    }

    // Извлечение следующего ожидаемого пакета
    bool pop(uint16_t& out_seq, std::string& out_payload) {
        std::lock_guard<std::mutex> lock(mutex_);

        if (buffer_.empty()) {
            if (initialized_) {
                out_seq = next_seq_++;
            }
            return false;
        }

        // Первичное накопление для достижения target_delay
        if (!initialized_) {
            if (buffer_.size() < target_delay_) {
                return false;
            }
            next_seq_ = buffer_.begin()->first;
            initialized_ = true;
        }

        auto it = buffer_.find(next_seq_);
        if (it != buffer_.end()) {
            out_seq = it->first;
            out_payload = it->second;
            buffer_.erase(it);
            next_seq_++;
            return true;
        } else {
            // Кадр отсутствует (потерян или задержан): эмуляция пропуска для работы алгоритмов PLC
            out_seq = next_seq_++;
            
            // Удаление устаревших пакетов, которые пришли слишком поздно
            while (!buffer_.empty()) {
                uint16_t first_seq = buffer_.begin()->first;
                uint16_t diff = next_seq_ - first_seq;
                if (diff > 0 && diff < 32768) {
                    buffer_.erase(buffer_.begin());
                } else {
                    break;
                }
            }
            return false;
        }
    }

    // Очистка содержимого буфера
    void reset() {
        std::lock_guard<std::mutex> lock(mutex_);
        buffer_.clear();
        initialized_ = false;
    }

    // Полный сброс буфера и счетчика последовательности
    void clear() {
        std::lock_guard<std::mutex> lock(mutex_);
        buffer_.clear();
        initialized_ = false;
        next_seq_ = 0; 
    }

private:
    size_t target_delay_;            // Целевая задержка (в кадрах)
    std::mutex mutex_;               // Защита многопоточного доступа
    std::map<uint16_t, std::string> buffer_; // Хранилище кадров, отсортированное по seq_num
    uint16_t next_seq_;              // Номер следующего ожидаемого пакета
    bool initialized_;               // Флаг готовности буфера к выдаче данных
};

#endif // JITTER_BUFFER_H