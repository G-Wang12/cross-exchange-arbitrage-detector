#include "cxarb/replay/pcap_reader.hpp"

#if defined(CXARB_HAS_LIBPCAP)

#include <pcap.h>

#include <chrono>
#include <cstring>
#include <thread>

#include "cxarb/replay/udp_extract.hpp"

namespace cxarb::replay {

namespace {

std::uint64_t pcap_ts_to_ns(const timeval& tv) noexcept {
    return static_cast<std::uint64_t>(tv.tv_sec) * 1'000'000'000ULL +
           static_cast<std::uint64_t>(tv.tv_usec) * 1'000ULL;
}

void copy_error(char* dest, std::size_t dest_len, const char* src) noexcept {
    if (dest_len == 0) {
        return;
    }
    if (src == nullptr) {
        dest[0] = '\0';
        return;
    }
    std::strncpy(dest, src, dest_len - 1);
    dest[dest_len - 1] = '\0';
}

bool port_matches(std::uint16_t filter, std::uint16_t src, std::uint16_t dst) noexcept {
    if (filter == 0) {
        return true;
    }
    return src == filter || dst == filter;
}

void sleep_until_realtime(std::uint64_t first_capture_ns, std::uint64_t packet_capture_ns,
                          const std::chrono::steady_clock::time_point& replay_start) noexcept {
    if (packet_capture_ns < first_capture_ns) {
        return;
    }
    const auto offset = std::chrono::nanoseconds(packet_capture_ns - first_capture_ns);
    const auto target = replay_start + offset;
    const auto now = std::chrono::steady_clock::now();
    if (target > now) {
        std::this_thread::sleep_until(target);
    }
}

}  // namespace

PcapReader::~PcapReader() { close(); }

PcapReaderError PcapReader::open(const PcapReplayConfig& config) noexcept {
    close();
    stats_ = {};
    config_ = config;
    datalink_ = 0;
    last_error_[0] = '\0';

    if (config_.path == nullptr || config_.path[0] == '\0') {
        copy_error(last_error_, sizeof(last_error_), "pcap path is empty");
        return PcapReaderError::NotConfigured;
    }

    char errbuf[PCAP_ERRBUF_SIZE]{};
    auto* raw = pcap_open_offline(config_.path, errbuf);
    if (raw == nullptr) {
        copy_error(last_error_, sizeof(last_error_), errbuf);
        return PcapReaderError::OpenFailed;
    }

    handle_ = raw;
    datalink_ = pcap_datalink(static_cast<pcap_t*>(handle_));
    return PcapReaderError::Ok;
}

void PcapReader::close() noexcept {
    if (handle_ != nullptr) {
        pcap_close(static_cast<pcap_t*>(handle_));
        handle_ = nullptr;
    }
}

PcapReaderError PcapReader::replay(PacketHandler handler, void* user_data) noexcept {
    if (handle_ == nullptr) {
        copy_error(last_error_, sizeof(last_error_), "reader is not open");
        return PcapReaderError::NotConfigured;
    }
    if (handler == nullptr) {
        copy_error(last_error_, sizeof(last_error_), "handler is null");
        return PcapReaderError::NotConfigured;
    }

    stats_ = {};
    auto* pcap = static_cast<pcap_t*>(handle_);

    bool have_first_ts = false;
    std::uint64_t first_capture_ns = 0;
    const auto replay_start = std::chrono::steady_clock::now();

    while (true) {
        pcap_pkthdr* header = nullptr;
        const u_char* data = nullptr;
        const int status = pcap_next_ex(pcap, &header, &data);
        if (status == 0 || status == -2) {
            break;  // EOF or break loop
        }
        if (status < 0) {
            const char* err = pcap_geterr(pcap);
            if (err != nullptr && err[0] != '\0') {
                copy_error(last_error_, sizeof(last_error_), err);
                return PcapReaderError::ReplayFailed;
            }
            break;  // EOF: some libpcap builds return -1 with an empty error string
        }

        ++stats_.frames_total;

        const auto* frame = reinterpret_cast<const std::uint8_t*>(data);
        const std::size_t frame_len = header->caplen;
        const auto extracted = extract_udp_payload(frame, frame_len, datalink_);
        if (extracted.status != UdpExtractStatus::Ok) {
            ++stats_.frames_parse_skip;
            continue;
        }

        ++stats_.frames_udp;

        if (!port_matches(config_.udp_port_filter, extracted.src_port, extracted.dst_port)) {
            ++stats_.frames_filtered;
            continue;
        }

        const std::uint64_t capture_ns = pcap_ts_to_ns(header->ts);
        if (config_.mode == ReplayMode::Realtime) {
            if (!have_first_ts) {
                first_capture_ns = capture_ns;
                have_first_ts = true;
            } else {
                sleep_until_realtime(first_capture_ns, capture_ns, replay_start);
            }
        }

        UdpPacketView view{};
        view.payload = extracted.payload;
        view.payload_len = extracted.payload_len;
        view.src_port = extracted.src_port;
        view.dst_port = extracted.dst_port;
        view.capture_ns = capture_ns;
        view.wire_len = header->len;

        handler(user_data, view);
        ++stats_.frames_delivered;

        if (config_.max_packets != 0 && stats_.frames_delivered >= config_.max_packets) {
            break;
        }
    }

    return PcapReaderError::Ok;
}

const char* to_string(PcapReaderError error) noexcept {
    switch (error) {
        case PcapReaderError::Ok:
            return "ok";
        case PcapReaderError::NotConfigured:
            return "not configured";
        case PcapReaderError::OpenFailed:
            return "open failed";
        case PcapReaderError::ReplayFailed:
            return "replay failed";
    }
    return "unknown";
}

}  // namespace cxarb::replay

#endif  // CXARB_HAS_LIBPCAP
