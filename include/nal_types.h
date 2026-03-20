#pragma once
#include <cstdint>
#include <vector>
#include <string>
#include <span>

// ─── NAL Unit 类型（RFC 3984 / ITU-T H.264 表 7-1）───────────────────────────
enum class NalUnitType : uint8_t {
    Unspecified          = 0,
    SliceNonIDR          = 1,   // P帧/B帧 slice
    SlicePartitionA      = 2,
    SlicePartitionB      = 3,
    SlicePartitionC      = 4,
    SliceIDR             = 5,   // IDR帧（关键帧）
    SEI                  = 6,   // 补充增强信息
    SPS                  = 7,   // 序列参数集 ★
    PPS                  = 8,   // 图像参数集 ★
    AccessUnitDelimiter  = 9,
    EndOfSequence        = 10,
    EndOfStream          = 11,
    FillerData           = 12,
    SPSExtension         = 13,
    PrefixNAL            = 14,
    SubsetSPS            = 15,
    Reserved16           = 16,
    Reserved17           = 17,
    Reserved18           = 18,
    SliceAuxiliary       = 19,
    SliceExtension       = 20,
};

inline std::string nalTypeName(NalUnitType t) {
    switch (t) {
        case NalUnitType::SliceNonIDR:         return "Slice(NonIDR)";
        case NalUnitType::SliceIDR:            return "IDR";
        case NalUnitType::SEI:                 return "SEI";
        case NalUnitType::SPS:                 return "SPS";
        case NalUnitType::PPS:                 return "PPS";
        case NalUnitType::AccessUnitDelimiter: return "AUD";
        case NalUnitType::EndOfSequence:       return "EndOfSeq";
        case NalUnitType::EndOfStream:         return "EndOfStream";
        default:                               return "Unknown(" + std::to_string((int)t) + ")";
    }
}

// ─── NAL Unit header（1 字节）────────────────────────────────────────────────
// forbidden_zero_bit(1) | nal_ref_idc(2) | nal_unit_type(5)
struct NalHeader {
    bool        forbidden_zero_bit; // 必须为 0，否则码流损坏
    uint8_t     nal_ref_idc;        // 0=非参考帧, 1-3=参考帧优先级
    NalUnitType nal_unit_type;

    static NalHeader parse(uint8_t byte) {
        return {
            .forbidden_zero_bit = (byte >> 7) != 0,
            .nal_ref_idc        = static_cast<uint8_t>((byte >> 5) & 0x3),
            .nal_unit_type      = static_cast<NalUnitType>(byte & 0x1F),
        };
    }
};

// ─── 裸 NAL Unit（切分后的结果）─────────────────────────────────────────────
struct NalUnit {
    NalHeader              header;
    std::vector<uint8_t>   rbsp;    // RBSP 数据（已去除 emulation prevention bytes）
    size_t                 offset;  // 在原始码流中的字节偏移（含 start code）
};

// ─── SPS：序列参数集（H.264 7.3.2.1）────────────────────────────────────────
struct SPS {
    uint8_t  profile_idc;           // 66=Baseline, 77=Main, 100=High
    bool     constraint_set0_flag;
    bool     constraint_set1_flag;
    bool     constraint_set2_flag;
    bool     constraint_set3_flag;
    uint8_t  level_idc;             // e.g. 31 = Level 3.1
    uint32_t seq_parameter_set_id;  // 0-31

    uint32_t chroma_format_idc;     // 1=4:2:0（最常见）
    bool     separate_colour_plane_flag;
    uint32_t bit_depth_luma_minus8;
    uint32_t bit_depth_chroma_minus8;

    uint32_t log2_max_frame_num_minus4;
    uint32_t pic_order_cnt_type;
    uint32_t log2_max_pic_order_cnt_lsb_minus4; // poc_type==0 时有效
    uint32_t num_ref_frames;

    // 分辨率相关
    uint32_t pic_width_in_mbs_minus1;
    uint32_t pic_height_in_map_units_minus1;
    bool     frame_mbs_only_flag;
    bool     mb_adaptive_frame_field_flag;

    // 裁剪
    bool     frame_cropping_flag;
    uint32_t frame_crop_left_offset;
    uint32_t frame_crop_right_offset;
    uint32_t frame_crop_top_offset;
    uint32_t frame_crop_bottom_offset;

    // 计算出的实际分辨率
    uint32_t width() const {
        uint32_t w = (pic_width_in_mbs_minus1 + 1) * 16;
        w -= (frame_crop_left_offset + frame_crop_right_offset) * 2;
        return w;
    }
    uint32_t height() const {
        uint32_t h = (pic_height_in_map_units_minus1 + 1) * 16;
        if (!frame_mbs_only_flag) h *= 2;
        h -= (frame_crop_top_offset + frame_crop_bottom_offset) * 2;
        return h;
    }

    std::string profileName() const {
        switch (profile_idc) {
            case 66:  return "Baseline";
            case 77:  return "Main";
            case 88:  return "Extended";
            case 100: return "High";
            case 110: return "High 10";
            case 122: return "High 4:2:2";
            case 244: return "High 4:4:4";
            default:  return "Unknown(" + std::to_string(profile_idc) + ")";
        }
    }
};

// ─── PPS：图像参数集（H.264 7.3.2.2）────────────────────────────────────────
struct PPS {
    uint32_t pic_parameter_set_id;
    uint32_t seq_parameter_set_id;
    bool     entropy_coding_mode_flag;  // 0=CAVLC, 1=CABAC
    bool     bottom_field_pic_order_in_frame_present_flag;
    uint32_t num_slice_groups_minus1;
    uint32_t num_ref_idx_l0_default_active_minus1;
    uint32_t num_ref_idx_l1_default_active_minus1;
    bool     weighted_pred_flag;
    uint8_t  weighted_bipred_idc;
    int32_t  pic_init_qp_minus26;
    int32_t  pic_init_qs_minus26;
    int32_t  chroma_qp_index_offset;
    bool     deblocking_filter_control_present_flag;
    bool     constrained_intra_pred_flag;
    bool     redundant_pic_cnt_present_flag;
};

// ─── Slice Header（简化版，仅解析关键字段）──────────────────────────────────
enum class SliceType : uint32_t {
    P = 0, B = 1, I = 2, SP = 3, SI = 4,
    P2 = 5, B2 = 6, I2 = 7, SP2 = 8, SI2 = 9,
};

struct SliceHeader {
    uint32_t  first_mb_in_slice;
    SliceType slice_type;
    uint32_t  pic_parameter_set_id;
    uint32_t  frame_num;
    bool      field_pic_flag;
    bool      bottom_field_flag;
    uint32_t  idr_pic_id;           // IDR 帧时有效
    uint32_t  pic_order_cnt_lsb;

    bool isIFrame() const {
        return slice_type == SliceType::I || slice_type == SliceType::I2;
    }
    bool isPFrame() const {
        return slice_type == SliceType::P || slice_type == SliceType::P2;
    }
    bool isBFrame() const {
        return slice_type == SliceType::B || slice_type == SliceType::B2;
    }
};
