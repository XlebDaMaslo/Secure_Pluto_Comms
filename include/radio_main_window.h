#pragma once

#include "radio_gui_controller.h"

#include <QMainWindow>

class QLabel;
class QLineEdit;
class QPushButton;
class QPlainTextEdit;
class QProgressBar;

class RadioMainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit RadioMainWindow(QWidget* parent = nullptr);
    ~RadioMainWindow() override = default;

private slots:
    void onConnectedChanged(bool connected);
    void onTextChatChanged(bool active);
    void onVoiceChanged(bool active);
    void appendChatMessage(const QString& author, const QString& text);
    void appendStatus(const QString& text);
    void appendError(const QString& text);
    void sendCurrentText();

private:
    void buildUi();
    void updateButtons();

private:
    RadioGuiController* controller_ = nullptr;

    QLineEdit* uri_edit_ = nullptr;
    QLineEdit* name_edit_ = nullptr;
    QLineEdit* key_edit_ = nullptr;

    QPushButton* connect_button_ = nullptr;
    QPushButton* text_button_ = nullptr;
    QPushButton* voice_button_ = nullptr;

    QPlainTextEdit* chat_view_ = nullptr;
    QLineEdit* message_edit_ = nullptr;
    QPushButton* send_button_ = nullptr;

    QProgressBar* mic_level_ = nullptr;
    QProgressBar* peer_level_ = nullptr;
    QLabel* status_label_ = nullptr;
};
