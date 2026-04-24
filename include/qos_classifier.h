#pragma once

#include "udp_transport.h"
#include <queue>
#include <mutex>
#include <functional>
#include <vector>
#include <atomic>
#include <string>

/*
 * Три уровня приоритета (Strict Priority):
 *   HIGH   — TrafficType::Control, Voice
 *   NORMAL — TrafficType::Telemetry
 *   LOW    — TrafficType::BulkData, Background
 * Классификация: набор правил (первое совпавшее выигрывает).
 */

enum class TrafficType : uint8_t {
    Control    = 0,  // Управляющие сообщения
    Voice      = 1,  // Реальное время / голос
    Telemetry  = 2,  // Телеметрия, служебные данные
    BulkData   = 3,  // Файлы, большие данные
    Background = 4,  // Логи, некритичный трафик
};
const char* traffic_type_name(TrafficType t);


struct ClassificationRule {
    std::string name;
    std::function<bool(const PacketHeader&, const std::vector<uint8_t>&)> matches;
    TrafficType traffic_type;
};

class TrafficClassifier {
public:
    TrafficClassifier();
    void        addRule(ClassificationRule rule);
    TrafficType classify(const PacketHeader& h, const std::vector<uint8_t>& p) const;
    static QosClass trafficToQos(TrafficType t);
private:
    std::vector<ClassificationRule> rules_;
};

struct QueuedPacket {
    PacketHeader         header;
    std::vector<uint8_t> payload;
    TrafficType          type;
    QosClass             qos;
};

struct QosStats {
    std::atomic<uint64_t> enqueued{0};
    std::atomic<uint64_t> dequeued{0};
    std::atomic<uint64_t> dropped{0};
    std::atomic<uint64_t> bytes{0};
    std::atomic<uint64_t> by_class[5]{};
    std::atomic<uint64_t> drop_class[5]{};
    void print() const;
};

class QosScheduler {
public:
    explicit QosScheduler(size_t max_per_queue = 256);
    bool   enqueue(QueuedPacket pkt);
    bool   dequeue(QueuedPacket& out);
    bool   empty()      const;
    size_t total_size() const;
    const QosStats& stats() const { return stats_; }

    static int priority(TrafficType t);  // 0=HIGH, 1=NORMAL, 2=LOW (public)

private:
    std::queue<QueuedPacket> q_hi_, q_mid_, q_lo_;
    size_t max_;
    mutable std::mutex mu_;
    QosStats stats_;
};

class QosSender {
public:
    QosSender(const std::string& dest_ip, uint16_t dest_port);
    void   addRule(ClassificationRule rule);
    bool   enqueue(const PacketHeader& hdr, const std::vector<uint8_t>& payload);
    size_t flush();
    bool   sendImmediate(const PacketHeader& hdr, const std::vector<uint8_t>& payload);
    TrafficType classify(const PacketHeader& h, const std::vector<uint8_t>& p)
    {   return clf_.classify(h, p); }
    const QosStats& stats() const { return sched_.stats(); }
    void  printStats() const { sched_.stats().print(); }

private:
    std::string       dest_ip_;
    uint16_t          dest_port_;
    TrafficClassifier clf_;
    QosScheduler      sched_;
    UdpSocket         sock_hi_;
    UdpSocket         sock_mid_;
    UdpSocket         sock_lo_;
};