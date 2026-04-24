# PlutoChat-Secure

[🇬🇧 English](README.md) | [🇷🇺 Русский](readme/README.ru.md)

**PlutoChat-Secure** is a C++ Software Defined Radio (SDR) application that enables secure, real-time text communication between two **ADALM-PLUTO (PlutoSDR)** devices. 

The project implements a complete digital communication physical layer (PHY) from scratch, including synchronization and 3GPP-standardized security protocols (**128-EEA2** and **128-EIA2**).

## 🚀 Features

### 📡 Digital Signal Processing (DSP)
- **Modulation**: QAM4_2 (Quadrature Amplitude Modulation).
- **Pulse Shaping**: Root-Raised Cosine (SRRC) filters.
- **Synchronization**:
    - **Frequency**: Coarse frequency correction via FFT spectral analysis.
    - **Phase**: Costas Loop for carrier phase recovery.
    - **Timing**: Sinc-interpolation based Clock Recovery with Output Power Maximization.
- **Framing**: Barker Code (13-bit) correlation for frame synchronization and header detection.

### 🔐 Security (3GPP Standards)
- **128-EEA2**: AES-128 in Counter Mode (CTR) for payload encryption.
- **128-EIA2**: AES-CMAC (Cipher-based Message Authentication Code) for integrity protection.
- **Hex Encoding**: Secure binary-to-text conversion to ensure compatibility with the modulation alphabet.

### 💻 Hardware Interaction
- Uses **libiio** for low-latency communication with the ADALM-PLUTO.
- Supports both **Full Configuration** (manual tuning) and **Simplified** (plug-and-play) modes.
- Multi-threaded architecture for simultaneous Transmission (TX) and Reception (RX).

---

## 🛠 Prerequisites

### Hardware
- 2x **ADALM-PLUTO** SDR (or one in loopback mode for testing).
- Antennas tuned for the chosen frequency (default: 900MHz - 1GHz).

### Software Dependencies
- **CMake** (v3.14+)
- **FFTW3** (for spectral analysis)
- **OpenSSL** (for AES-CTR and AES-CMAC)
- **libiio** (for PlutoSDR communication)
- **pthreads** (for multi-threading)

**Installation (Ubuntu/Debian):**
```bash
sudo apt update
sudo apt install build-essential cmake libfftw3-dev libssl-dev libiio-dev libad9361-dev libiio-utils
```

---

## 🏗 Build Instructions

1. Clone the repository:
   ```bash
   git clone https://github.com/yourusername/pluto_chat.git
   cd pluto_chat
   ```

2. Create a build directory and compile:
   ```bash
   mkdir build && cd build
   cmake ..
   make
   ```

---

## 🚦 Usage

### 1. Hardware Setup
- Connect your PlutoSDR via USB.
- Configure your network adapter to IP `192.168.2.10` (Pluto is at `192.168.2.1` by default).

### 2. Running the Chat
The application supports two modes:

#### **Simplified Mode (Default)**
Uses pre-configured frequencies (Tx: 1000MHz, Rx: 900MHz) and sample rates.
```bash
./pluto_chat
```

#### **Full Menu Mode**
Allows manual tuning of Gain, Frequencies, Sample Rates, and Buffer sizes.
```bash
./pluto_chat --full
```

---

## 📖 Technical Implementation Detail

### Encryption Pipeline (TX)
1. **Plaintext** → `128-EIA2` (Generates 4-byte MAC).
2. **MAC + Plaintext** → `128-EEA2` (Encrypts everything using AES-CTR).
3. **Encrypted Bytes** → `Hex String` (Converts to A-F, 0-9).
4. **Hex String** → `QAM Modulator` → `PlutoSDR`.

### Decryption Pipeline (RX)
1. **PlutoSDR** → `Costas/Clock Recovery` → `Demodulator`.
2. **Hex String** → `Hex-to-Bytes`.
3. **Encrypted Bytes** → `128-EEA2` (Decryption).
4. **Decrypted Bytes** → Separate MAC and Payload → `128-EIA2` Verification.
5. **Success**: Display Text | **Fail**: "INTEGRITY FAILURE".

---

## 📁 Project Structure

- `src/` - Implementation files (`.cpp`).
- `include/` - Header files (`.h`).
- `tests/` - Unit tests for DSP and Crypto validation.
- `CMakeLists.txt` - Build configuration.

---