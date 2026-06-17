#include "radio_gui_controller.h"

#include "operation_tx.h"
#include "operation_rx.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <exception>
#include <iostream>
#include <stdexcept>

// Анонимное пространство имен для хранения аппаратных констант трансивера SDR
namespace {
constexpr long long MHZ = 1000000LL;
constexpr long long TX_LO_FREQUENCY = 1000LL * MHZ; // Частота передачи: 1 ГГц
constexpr long long RX_LO_FREQUENCY = 900LL * MHZ;  // Частота приема: 900 МГц
constexpr long long SDR_SAMPLING_RATE = 2LL * MHZ;  // Скорость дискретизации: 2 MSPS
constexpr long long SDR_BANDWIDTH = 2LL * MHZ;      // Полоса пропускания фильтра: 2 МГц
constexpr double TX_GAIN = 0.0;                    // Усиление передатчика: 0 дБ
constexpr int TX_SAMPLE_SIZE = (1 << 16);          // Размер буфера TX: 65536 отсчетов
constexpr int RX_SAMPLE_SIZE = (1 << 16);          // Размер буфера RX: 65536 отсчетов
const std::string RX_GAIN_TYPE = "slow_attack";    // Режим АРУ приемника: медленная адаптация
}

RadioGuiController::RadioGuiController(QObject* parent) : QObject(parent) {}

RadioGuiController::~RadioGuiController() {
    disconnectRadio();
}

// Проверка валидности пользовательского ключа или генерация случайного AES-128
std::string RadioGuiController::effectiveKeyOrGenerate(const QString& keyHex) {
    std::string key = keyHex.trimmed().toStdString();
    if (key.empty()) {
        key = AesGcm128::generate_key_hex();
        emit statusMessage(QString("Сгенерирован AES-128 ключ: %1").arg(QString::fromStdString(key)));
    }
    if (key.size() != 32 && key.size() != 48 && key.size() != 64) {
        throw std::invalid_argument("AES key must contain 32, 48 or 64 hex characters");
    }
    AesGcm128 test(key); // Тестовая проверка корректности структуры ключа
    return key;
}

// Запись дефолтных физических параметров в объект радиостанции
void RadioGuiController::configureRadioDefaults(MyRadio& radio) {
    radio.set_tx_lo(TX_LO_FREQUENCY);
    radio.set_rx_lo(RX_LO_FREQUENCY);
    radio.set_sample_rate(SDR_SAMPLING_RATE);
    radio.set_rx_rf_bandwidth(SDR_BANDWIDTH);
    radio.set_tx_rf_bandwidth(SDR_BANDWIDTH);
    radio.set_tx_hardwaregain_chan0(TX_GAIN);
    radio.set_gain_control_mode_chan0(RX_GAIN_TYPE);
    radio.set_rx_buffer_size(RX_SAMPLE_SIZE);
    radio.set_tx_length(TX_SAMPLE_SIZE);
}

// Инициализация приемопередатчика и запуск базовых потоков приема и отправки текста
void RadioGuiController::connectRadio(const QString& uri, const QString& userName, const QString& aesKeyHex) {
    if (connected_.load()) {
        emit statusMessage("SDR уже подключен");
        return;
    }

    try {
        aes_key_hex_ = effectiveKeyOrGenerate(aesKeyHex);
        auto radio = std::make_unique<MyRadio>(uri.trimmed().toStdString(), userName.trimmed().toStdString());
        configureRadioDefaults(*radio);
        radio_ = std::move(radio);

        connected_.store(true);
        rx_stop_.store(false);
        text_tx_stop_.store(false);
        
        // Запуск фоновых системных потоков
        startRxThreadIfNeeded();
        startTextTxThreadIfNeeded();

        emit connectedChanged(true);
        emit statusMessage("SDR подключен. Можно запускать текстовый чат и/или голос.");
    } catch (const std::exception& e) {
        emit errorMessage(QString("Ошибка подключения: %1").arg(e.what()));
    }
}

// Остановка фоновых процессов и освобождение контекста приемопередатчика
void RadioGuiController::disconnectRadio() {
    if (!connected_.load() && !radio_) return;

    stopTextChat();
    stopVoice();
    stopTextTxThread();
    stopRxThread();

    radio_.reset();
    aes_key_hex_.clear();
    connected_.store(false);
    emit connectedChanged(false);
    emit statusMessage("SDR отключен");
}

void RadioGuiController::startTextChat() {
    if (!connected_.load()) {
        emit errorMessage("Сначала подключите SDR");
        return;
    }
    text_chat_active_.store(true);
    emit textChatChanged(true);
    emit statusMessage("Текстовый чат запущен");
}

void RadioGuiController::stopTextChat() {
    if (!text_chat_active_.exchange(false)) return;
    emit textChatChanged(false);
    emit statusMessage("Текстовый чат остановлен");
}

// Помещение исходящего сообщения в очередь отправки текста
void RadioGuiController::sendTextMessage(const QString& message) {
    const QString trimmed = message.trimmed();
    if (trimmed.isEmpty()) return;

    if (!connected_.load() || !text_chat_active_.load()) {
        emit errorMessage("Текстовый чат не запущен");
        return;
    }

    {
        std::lock_guard<std::mutex> lock(text_queue_mutex_);
        outgoing_text_queue_.push(trimmed.toStdString());
    }
    text_queue_cv_.notify_one(); // Пробуждение отправляющего потока textTxLoop
    emit chatMessage("Вы", trimmed);
}

// Запуск аудиопотоков записи и воспроизведения звука
void RadioGuiController::startVoice() {
    if (!connected_.load()) {
        emit errorMessage("Сначала подключите SDR");
        return;
    }
    if (voice_active_.exchange(true)) return;

    jitter_buffer_.clear();
    voice_tx_stop_.store(false);
    voice_playback_stop_.store(false);

    voice_tx_thread_ = std::thread(&RadioGuiController::voiceTxLoop, this);
    voice_playback_thread_ = std::thread(&RadioGuiController::voicePlaybackLoop, this);

    emit voiceChanged(true);
    emit statusMessage("Голосовой канал запущен");
}

// Сигнализация о завершении работы и остановка голосовых потоков
void RadioGuiController::stopVoice() {
    if (!voice_active_.exchange(false)) return;
    stopVoiceThreads();
    emit voiceChanged(false);
    emit localMicLevelChanged(0);
    emit remoteVoiceLevelChanged(0);
    emit statusMessage("Голосовой канал остановлен");
}

void RadioGuiController::startRxThreadIfNeeded() {
    if (rx_thread_.joinable()) return;
    rx_stop_.store(false);
    rx_thread_ = std::thread(&RadioGuiController::rxLoop, this);
}

void RadioGuiController::stopRxThread() {
    rx_stop_.store(true);
    if (rx_thread_.joinable()) rx_thread_.join();
}

void RadioGuiController::startTextTxThreadIfNeeded() {
    if (text_tx_thread_.joinable()) return;
    text_tx_stop_.store(false);
    text_tx_thread_ = std::thread(&RadioGuiController::textTxLoop, this);
}

void RadioGuiController::stopTextTxThread() {
    text_tx_stop_.store(true);
    text_queue_cv_.notify_all();
    if (text_tx_thread_.joinable()) text_tx_thread_.join();

    std::lock_guard<std::mutex> lock(text_queue_mutex_);
    std::queue<std::string> empty;
    outgoing_text_queue_.swap(empty);
}

void RadioGuiController::stopVoiceThreads() {
    voice_tx_stop_.store(true);
    voice_playback_stop_.store(true);

    if (voice_tx_thread_.joinable()) voice_tx_thread_.join();
    if (voice_playback_thread_.joinable()) voice_playback_thread_.join();
    jitter_buffer_.clear();
}

// Рабочий цикл приемника: демодуляция, расшифрование и распределение пакетов по типу (текст/голос)
void RadioGuiController::rxLoop() {
    try {
        TransportQoS transport;
        AesGcm128 crypto(aes_key_hex_);

        uint16_t seq_offset = 0;
        uint16_t last_raw_seq = 0;
        bool first_voice_rx = true;
        uint64_t decrypt_failures = 0;
        uint64_t parse_failures = 0;

        while (!rx_stop_.load()) {
            if (!radio_) {
                std::this_thread::sleep_for(std::chrono::milliseconds(20));
                continue;
            }

            // Чтение и демодуляция сигналов физического уровня
            std::string rx_bin = operation_RX(*radio_, false);
            if (rx_bin.empty()) continue;

            // Расшифрование
            std::string rx_raw;
            try {
                rx_raw = crypto.decrypt(rx_bin);
            } catch (const std::exception& e) {
                ++decrypt_failures;
                if (decrypt_failures % 20 == 1) {
                    emit statusMessage(QString("Предупреждение RX: ошибка дешифрования (%1): %2")
                                           .arg(decrypt_failures).arg(e.what()));
                }
                continue;
            }

            // Демультиплексирование транспортного кадра QoS
            try {
                TransportPacket pkt = transport.parse_packet(rx_raw);

                if (pkt.type == PacketType::TEXT) {
                    if (text_chat_active_.load()) {
                        emit chatMessage("Собеседник", QString::fromUtf8(pkt.payload.data(), int(pkt.payload.size())));
                    }
                } else if (pkt.type == PacketType::VOICE) {
                    if (!voice_active_.load()) continue;

                    bool restart_detected = false;
                    if (first_voice_rx) {
                        last_raw_seq = pkt.seq_num;
                        first_voice_rx = false;
                        restart_detected = true;
                    } else {
                        // Определение разрыва последовательности номеров пакетов
                        int16_t jump = static_cast<int16_t>(pkt.seq_num - last_raw_seq);
                        if (jump < -10 || jump > 50) {
                            restart_detected = true;
                            seq_offset = static_cast<uint16_t>((last_raw_seq + seq_offset + 1) - pkt.seq_num);
                        }
                    }

                    if (restart_detected) jitter_buffer_.clear();
                    last_raw_seq = pkt.seq_num;
                    pkt.seq_num = static_cast<uint16_t>(pkt.seq_num + seq_offset);
                    
                    // Помещение сэмпла в буфер джиттера
                    jitter_buffer_.insert(pkt.seq_num, pkt.payload);
                }
            } catch (const std::exception& e) {
                ++parse_failures;
                if (parse_failures % 20 == 1) {
                    emit statusMessage(QString("Предупреждение RX: ошибка транспортного пакета (%1): %2")
                                           .arg(parse_failures).arg(e.what()));
                }
            }
        }
    } catch (const std::exception& e) {
        emit errorMessage(QString("Критическая ошибка RX: %1").arg(e.what()));
    }
}

// Поток отправки текстовых сообщений из очереди с шифрованием и модуляцией TX
void RadioGuiController::textTxLoop() {
    try {
        TransportQoS transport;
        AesGcm128 crypto(aes_key_hex_);

        while (!text_tx_stop_.load()) {
            std::string text;
            {
                // Ожидание появления сообщений в очереди (сигнал условной переменной)
                std::unique_lock<std::mutex> lock(text_queue_mutex_);
                text_queue_cv_.wait(lock, [&] {
                    return text_tx_stop_.load() || !outgoing_text_queue_.empty();
                });
                if (text_tx_stop_.load()) break;
                text = outgoing_text_queue_.front();
                outgoing_text_queue_.pop();
            }

            if (!text_chat_active_.load() || !radio_) continue;

            // Форматирование, криптографическая и сигнальная упаковка
            std::string formatted_msg = radio_->user_name() + ": " + text;
            const std::string pkt = transport.build_packet(PacketType::TEXT, formatted_msg);
            const std::string encrypted = crypto.encrypt(pkt);
            {
                std::lock_guard<std::mutex> tx_lock(radio_tx_mutex_);
                operation_TX(*radio_, encrypted, false, false);
            }
        }
    } catch (const std::exception& e) {
        emit errorMessage(QString("Ошибка TX текста: %1").arg(e.what()));
    }
}

// Фоновый поток непрерывной записи с микрофона, сжатия Opus, шифрования и отправки на SDR
void RadioGuiController::voiceTxLoop() {
    try {
        AudioDevice audio(AUDIO_SAMPLE_RATE, 1, AUDIO_FRAME_SIZE);
        audio.start_recording();
        VoiceCodec codec(AUDIO_SAMPLE_RATE);
        TransportQoS transport;
        AesGcm128 crypto(aes_key_hex_);

        while (!voice_tx_stop_.load()) {
            // Чтение аудиоотсчетов
            auto pcm = audio.read_audio(AUDIO_FRAME_SIZE);
            emit localMicLevelChanged(pcmLevelPercent(pcm)); // Обновление индикатора микрофона на форме

            if (!voice_active_.load() || !radio_) continue;

            // Кодирование, упаковка, шифрование и отправка в эфир
            std::string encoded = codec.encode(pcm);
            std::string pkt = transport.build_packet(PacketType::VOICE, encoded);
            std::string encrypted = crypto.encrypt(pkt);

            std::lock_guard<std::mutex> tx_lock(radio_tx_mutex_);
            operation_TX(*radio_, encrypted, false, false);
        }
    } catch (const std::exception& e) {
        emit errorMessage(QString("Ошибка TX голоса: %1").arg(e.what()));
        voice_active_.store(false);
        emit voiceChanged(false);
    }
}

// Фоновый поток непрерывного воспроизведения звука с обработкой потерь (FEC/PLC)
void RadioGuiController::voicePlaybackLoop() {
    try {
        AudioDevice audio(AUDIO_SAMPLE_RATE, 1, AUDIO_FRAME_SIZE);
        audio.start_playback();
        VoiceCodec codec(AUDIO_SAMPLE_RATE);

        uint16_t expected_seq = 0;
        bool first_packet_played = false;
        int silence_frames_count = 0;

        auto play = [&](const std::vector<int16_t>& pcm) {
            emit remoteVoiceLevelChanged(pcmLevelPercent(pcm)); // Обновление индикатора динамика на форме
            audio.write_audio(pcm);
        };

        while (!voice_playback_stop_.load()) {
            uint16_t seq = 0;
            std::string payload;
            
            // Выборка упорядоченного аудиокадра из буфера джиттера
            bool has_packet = jitter_buffer_.pop(seq, payload);

            if (has_packet) {
                silence_frames_count = 0;
                if (first_packet_played) {
                    int16_t diff = static_cast<int16_t>(seq - expected_seq);
                    if (diff < -50 || diff > 50) {
                        expected_seq = seq;
                        diff = 0;
                    }

                    // Определение цепочки задержек/потерь и вызов декодирования
                    if (diff <= 0) {
                        play(codec.decode(payload, AUDIO_FRAME_SIZE, false));
                    } else if (diff == 1) {
                        play(codec.decode(payload, AUDIO_FRAME_SIZE, true)); // Восстановление по упреждающей избыточности FEC
                        play(codec.decode(payload, AUDIO_FRAME_SIZE, false));
                    } else if (diff > 1 && diff <= 5) {
                        for (int i = 0; i < diff - 1; ++i) {
                            play(codec.decode("", AUDIO_FRAME_SIZE, false)); // Интерполяция пропущенных кадров PLC
                        }
                        play(codec.decode(payload, AUDIO_FRAME_SIZE, true));
                        play(codec.decode(payload, AUDIO_FRAME_SIZE, false));
                    } else {
                        play(codec.decode(payload, AUDIO_FRAME_SIZE, false));
                    }
                    expected_seq = static_cast<uint16_t>(seq + 1);
                } else {
                    play(codec.decode(payload, AUDIO_FRAME_SIZE, false));
                    expected_seq = static_cast<uint16_t>(seq + 1);
                    first_packet_played = true;
                }
            } else {
                // Пакет отсутствует вовремя: заполнение пропусков тихим интерполированным кадром (PLC)
                if (first_packet_played) {
                    play(codec.decode("", AUDIO_FRAME_SIZE, false));
                    ++expected_seq;
                    ++silence_frames_count;
                    if (silence_frames_count > 100) {
                        first_packet_played = false;
                        silence_frames_count = 0;
                        emit remoteVoiceLevelChanged(0);
                    }
                } else {
                    emit remoteVoiceLevelChanged(0);
                    std::this_thread::sleep_for(std::chrono::milliseconds(20));
                }
            }
        }
    } catch (const std::exception& e) {
        emit errorMessage(QString("Ошибка воспроизведения голоса: %1").arg(e.what()));
        voice_active_.store(false);
        emit voiceChanged(false);
    }
}

// Расчет среднеквадратичного уровня громкости звуковой дорожки для анимации QProgressBar
int RadioGuiController::pcmLevelPercent(const std::vector<int16_t>& pcm) const {
    if (pcm.empty()) return 0;
    long double sum_sq = 0.0L;
    for (int16_t s : pcm) {
        long double v = static_cast<long double>(s) / 32768.0L;
        sum_sq += v * v;
    }
    long double rms = std::sqrt(sum_sq / static_cast<long double>(pcm.size()));

    // Масштабирование чувствительности микрофона
    int percent = static_cast<int>(std::round(rms * 300.0L));
    return std::clamp(percent, 0, 100);
}