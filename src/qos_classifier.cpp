#include "qos_classifier.h"
#include <iostream>
#include <iomanip>

const char* traffic_type_name(TrafficType t) {
    switch(t) {
        case TrafficType::Control:    return "Control";
        case TrafficType::Voice:      return "Voice";
        case TrafficType::Telemetry:  return "Telemetry";
        case TrafficType::BulkData:   return "BulkData";
        case TrafficType::Background: return "Background";
        default:                      return "Unknown";
    }
}


TrafficClassifier::TrafficClassifier()
{
    // bearer=0 → управляющий канал
    rules_.push_back({"bearer0_control",
        [](const PacketHeader& h, const std::vector<uint8_t>&) { return h.bearer == 0; },
        TrafficType::Control});
    // bearer=1 → голос/RT
    rules_.push_back({"bearer1_voice",
        [](const PacketHeader& h, const std::vector<uint8_t>&) { return h.bearer == 1; },
        TrafficType::Voice});
    // маленький пакет (≤32 байт, bearer≠0) → телеметрия
    rules_.push_back({"small_telemetry",
        [](const PacketHeader& h, const std::vector<uint8_t>&) {
            return h.length <= 32 && h.bearer > 1; },
        TrafficType::Telemetry});
    // большой пакет (≥1024 байт) → BulkData
    rules_.push_back({"large_bulk",
        [](const PacketHeader& h, const std::vector<uint8_t>&) { return h.length >= 1024; },
        TrafficType::BulkData});
}

void TrafficClassifier::addRule(ClassificationRule rule)
{
    // Пользовательские правила в начало (наивысший приоритет)
    rules_.insert(rules_.begin(), std::move(rule));
}

TrafficType TrafficClassifier::classify(const PacketHeader& h,
                                        const std::vector<uint8_t>& p) const
{
    for (const auto& r : rules_)
        if (r.matches(h, p)) return r.traffic_type;
    return TrafficType::Background;
}

QosClass TrafficClassifier::trafficToQos(TrafficType t)
{
    switch(t) {
        case TrafficType::Control:    return QosClass::CS7; // DSCP 56
        case TrafficType::Voice:      return QosClass::EF; // DSCP 46
        case TrafficType::Telemetry:  return QosClass::AF31; // DSCP 26
        case TrafficType::BulkData:   return QosClass::AF11; // DSCP 10
        case TrafficType::Background: return QosClass::BestEffort; // DSCP 0
        default:                      return QosClass::BestEffort;
    }
}


QosScheduler::QosScheduler(size_t max_per_queue) : max_(max_per_queue) {}

int QosScheduler::priority(TrafficType t)
{
    switch(t) {
        case TrafficType::Control:
        case TrafficType::Voice:      return 0;  // HIGH
        case TrafficType::Telemetry:  return 1;  // NORMAL
        default:                      return 2;  // LOW
    }
}

bool QosScheduler::enqueue(QueuedPacket pkt)
{
    std::lock_guard<std::mutex> lk(mu_);
    int p = priority(pkt.type);
    auto& q = (p==0)?q_hi_:(p==1)?q_mid_:q_lo_;
    if (q.size() >= max_) {
        stats_.dropped++;
        stats_.drop_class[static_cast<int>(pkt.type)]++;
        return false;
    }
    stats_.enqueued++;
    stats_.bytes += pkt.payload.size();
    stats_.by_class[static_cast<int>(pkt.type)]++;
    q.push(std::move(pkt));
    return true;
}

bool QosScheduler::dequeue(QueuedPacket& out)
{
    std::lock_guard<std::mutex> lk(mu_);
    auto pop=[&](std::queue<QueuedPacket>& q)->bool{
        if(q.empty()) return false;
        out=std::move(q.front()); q.pop();
        stats_.dequeued++; return true;
    };
    return pop(q_hi_) || pop(q_mid_) || pop(q_lo_);
}

bool QosScheduler::empty() const
{
    std::lock_guard<std::mutex> lk(mu_);
    return q_hi_.empty() && q_mid_.empty() && q_lo_.empty();
}

size_t QosScheduler::total_size() const
{
    std::lock_guard<std::mutex> lk(mu_);
    return q_hi_.size() + q_mid_.size() + q_lo_.size();
}


QosSender::QosSender(const std::string& ip, uint16_t port)
    : dest_ip_(ip), dest_port_(port), sched_(512)
    , sock_hi_ (0, QosClass::CS7)        // Control/Voice  → TOS 0xE0
    , sock_mid_(0, QosClass::AF31)       // Telemetry      → TOS 0x68
    , sock_lo_ (0, QosClass::BestEffort) // Bulk/BG        → TOS 0x00
{}

void QosSender::addRule(ClassificationRule rule) { clf_.addRule(std::move(rule)); }

bool QosSender::enqueue(const PacketHeader& hdr, const std::vector<uint8_t>& payload)
{
    TrafficType t = clf_.classify(hdr, payload);
    QueuedPacket p;
    p.header       = hdr;
    p.header.magic = PACKET_MAGIC;
    p.header.length= static_cast<uint16_t>(payload.size());
    p.header.qos_class = static_cast<uint8_t>(TrafficClassifier::trafficToQos(t));
    p.payload = payload;
    p.type    = t;
    p.qos     = TrafficClassifier::trafficToQos(t);
    return sched_.enqueue(std::move(p));
}

size_t QosSender::flush()
{
    size_t n=0; QueuedPacket pkt;
    while(sched_.dequeue(pkt)){
        int p = QosScheduler::priority(pkt.type);
        UdpSocket& s = (p==0)?sock_hi_:(p==1)?sock_mid_:sock_lo_;
        try {
            s.send(dest_ip_, dest_port_, pkt.header,
                   pkt.payload.data(), pkt.payload.size());
            ++n;
        } catch(const std::exception& e){
            std::cerr<<"[QosSender] send err: "<<e.what()<<"\n";
        }
    }
    return n;
}

bool QosSender::sendImmediate(const PacketHeader& hdr, const std::vector<uint8_t>& payload)
{
    if (!enqueue(hdr, payload)) return false;
    flush();
    return true;
}