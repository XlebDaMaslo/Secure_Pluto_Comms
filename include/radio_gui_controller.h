#pragma once

#include "my_radio.h"
#include "audio_utils.h"
#include "audio_codec.h"
#include "crypto_utils.h"
#include "transport_qos.h"
#include "jitter_buffer.h"

#include <QObject>
#include <QString>

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <queue>
#include <string>
#include <thread>

class RadioGuiController : public QObject {
    Q_OBJECT

public:
    explicit RadioGuiController(QObject* parent = nullptr);
    ~RadioGuiController() override;

    bool isConnected() const { return connected_.load(); }
    bool isTextChatActive() const { return text_chat_active_.load(); }
    bool isVoiceActive() const { return voice_active_.load(); }

public slots:
    void connectRadio(const QString& uri, const QString& userName, const QString& aesKeyHex);
    void disconnectRadio();

    void startTextChat();
    void stopTextChat();
    void sendTextMessage(const QString& message);

    void startVoice();
    void stopVoice();

signals:
    void connectedChanged(bool connected);
    void textChatChanged(bool active);
    void voiceChanged(bool active);

    void chatMessage(QString author, QString text);
    void localMicLevelChanged(int levelPercent);
    void remoteVoiceLevelChanged(int levelPercent);
    void statusMessage(QString message);
    void errorMessage(QString message);

private:
    static constexpr int AUDIO_SAMPLE_RATE = 8000;
    static constexpr int AUDIO_FRAME_SIZE = 160; // 20 ms at 8 kHz

    void startRxThreadIfNeeded();
    void stopRxThread();
    void startTextTxThreadIfNeeded();
    void stopTextTxThread();
    void stopVoiceThreads();

    void rxLoop();
    void textTxLoop();
    void voiceTxLoop();
    void voicePlaybackLoop();

    void configureRadioDefaults(MyRadio& radio);
    int pcmLevelPercent(const std::vector<int16_t>& pcm) const;
    std::string effectiveKeyOrGenerate(const QString& keyHex);

private:
    std::unique_ptr<MyRadio> radio_;
    std::string aes_key_hex_;

    std::atomic<bool> connected_{false};
    std::atomic<bool> text_chat_active_{false};
    std::atomic<bool> voice_active_{false};

    std::atomic<bool> rx_stop_{false};
    std::atomic<bool> text_tx_stop_{false};
    std::atomic<bool> voice_tx_stop_{false};
    std::atomic<bool> voice_playback_stop_{false};

    std::thread rx_thread_;
    std::thread text_tx_thread_;
    std::thread voice_tx_thread_;
    std::thread voice_playback_thread_;

    std::mutex radio_tx_mutex_;

    std::mutex text_queue_mutex_;
    std::condition_variable text_queue_cv_;
    std::queue<std::string> outgoing_text_queue_;

    JitterBuffer jitter_buffer_{4};
};
