#pragma once
#include "nal_splitter.h"
#include "sps_pps_parser.h"
#include <unordered_map>
#include <optional>
#include <iostream>
#include <iomanip>
#include <functional>

// ─── 解析结果回调事件 ────────────────────────────────────────────────────────
struct ParseEvent {
    enum class Type { SPS, PPS, IDR, NonIDR, SEI, Other };
    Type        type;
    NalUnit     nal;
    std::optional<SPS>         sps;
    std::optional<PPS>         pps;
    std::optional<SliceHeader> slice;
};

// ─── H264Parser：顶层解析门面 ────────────────────────────────────────────────
class H264Parser {
public:
    using EventCallback = std::function<void(const ParseEvent&)>;

    // 解析 Annex B 格式的完整缓冲区
    void parseAnnexB(const uint8_t* data, size_t size,
                     EventCallback cb = nullptr)
    {
        AnnexBSplitter::split(data, size, [&](NalUnit unit) {
            processNal(std::move(unit), cb);
        });
    }

    // 解析单个 AVCC packet（如从 MP4 demux 出来的一帧）
    void parseAVCC(const uint8_t* data, size_t size,
                   int length_size = 4, EventCallback cb = nullptr)
    {
        auto units = AVCCSplitter::split(data, size, length_size);
        for (auto& u : units)
            processNal(std::move(u), cb);
    }

    // 查询当前活跃的 SPS/PPS
    const SPS* getSPS(uint32_t id = 0) const {
        auto it = sps_map_.find(id);
        return (it != sps_map_.end()) ? &it->second : nullptr;
    }
    const PPS* getPPS(uint32_t id = 0) const {
        auto it = pps_map_.find(id);
        return (it != pps_map_.end()) ? &it->second : nullptr;
    }

    // 统计信息
    struct Stats {
        int sps_count = 0, pps_count = 0;
        int idr_count = 0, non_idr_count = 0;
        int sei_count = 0, other_count = 0;
    };
    const Stats& stats() const { return stats_; }

    // 打印当前 SPS 摘要（调试用）
    void dumpSPS(std::ostream& os = std::cout) const {
        for (auto& [id, sps] : sps_map_) {
            os << "SPS[" << id << "] "
               << sps.profileName() << " L" << (int)sps.level_idc
               << "  " << sps.width() << "x" << sps.height()
               << "  ref_frames=" << sps.num_ref_frames
               << "  chroma=" << sps.chroma_format_idc
               << "\n";
        }
    }

private:
    void processNal(NalUnit unit, const EventCallback& cb) {
        ParseEvent evt;
        evt.nal = unit;

        switch (unit.header.nal_unit_type) {
            case NalUnitType::SPS: {
                evt.type = ParseEvent::Type::SPS;
                try {
                    SPS sps = SPSParser::parse(unit.rbsp);
                    sps_map_[sps.seq_parameter_set_id] = sps;
                    evt.sps = sps;
                    ++stats_.sps_count;
                } catch (const std::exception& e) {
                    std::cerr << "[H264Parser] SPS parse error: " << e.what() << "\n";
                }
                break;
            }
            case NalUnitType::PPS: {
                evt.type = ParseEvent::Type::PPS;
                try {
                    PPS pps = PPSParser::parse(unit.rbsp);
                    pps_map_[pps.pic_parameter_set_id] = pps;
                    evt.pps = pps;
                    ++stats_.pps_count;
                } catch (const std::exception& e) {
                    std::cerr << "[H264Parser] PPS parse error: " << e.what() << "\n";
                }
                break;
            }
            case NalUnitType::SliceIDR: {
                evt.type = ParseEvent::Type::IDR;
                ++stats_.idr_count;
                tryParseSlice(unit, evt, true);
                break;
            }
            case NalUnitType::SliceNonIDR: {
                evt.type = ParseEvent::Type::NonIDR;
                ++stats_.non_idr_count;
                tryParseSlice(unit, evt, false);
                break;
            }
            case NalUnitType::SEI:
                evt.type = ParseEvent::Type::SEI;
                ++stats_.sei_count;
                break;
            default:
                evt.type = ParseEvent::Type::Other;
                ++stats_.other_count;
                break;
        }

        if (cb) cb(evt);
    }

    void tryParseSlice(const NalUnit& unit, ParseEvent& evt, bool is_idr) {
        // 需要先有对应的 SPS 和 PPS 才能解析 slice header
        // （实际码流中 SPS/PPS 总在 IDR 帧之前出现）
        if (sps_map_.empty() || pps_map_.empty()) return;
        try {
            // 简化：取第一个 PPS，再找对应 SPS
            const PPS& pps = pps_map_.begin()->second;
            auto it = sps_map_.find(pps.seq_parameter_set_id);
            if (it == sps_map_.end()) return;
            evt.slice = SliceHeaderParser::parse(unit.rbsp, it->second, pps, is_idr);
        } catch (...) {}
    }

    std::unordered_map<uint32_t, SPS> sps_map_;
    std::unordered_map<uint32_t, PPS> pps_map_;
    Stats stats_;
};
