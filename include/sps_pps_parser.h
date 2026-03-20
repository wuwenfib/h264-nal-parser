#pragma once
#include "nal_types.h"
#include "bit_reader.h"
#include <stdexcept>

// ─── SPS 解析器（对应 H.264 规范 7.3.2.1）────────────────────────────────────
class SPSParser {
public:
    static SPS parse(const std::vector<uint8_t>& rbsp) {
        BitReader br(rbsp.data(), rbsp.size());
        SPS sps{};

        sps.profile_idc             = static_cast<uint8_t>(br.readBits(8));
        sps.constraint_set0_flag    = br.readBit();
        sps.constraint_set1_flag    = br.readBit();
        sps.constraint_set2_flag    = br.readBit();
        sps.constraint_set3_flag    = br.readBit();
        br.readBits(4);                                // reserved_zero_4bits
        sps.level_idc               = static_cast<uint8_t>(br.readBits(8));
        sps.seq_parameter_set_id    = br.readUE();

        // High profile 及以上有额外的色度格式字段
        if (sps.profile_idc == 100 || sps.profile_idc == 110 ||
            sps.profile_idc == 122 || sps.profile_idc == 244 ||
            sps.profile_idc == 44  || sps.profile_idc == 83  ||
            sps.profile_idc == 86  || sps.profile_idc == 118 ||
            sps.profile_idc == 128)
        {
            sps.chroma_format_idc = br.readUE();
            if (sps.chroma_format_idc == 3)
                sps.separate_colour_plane_flag = br.readBit();
            sps.bit_depth_luma_minus8   = br.readUE();
            sps.bit_depth_chroma_minus8 = br.readUE();
            br.readBit(); // qpprime_y_zero_transform_bypass_flag
            bool seq_scaling_matrix_present = br.readBit();
            if (seq_scaling_matrix_present)
                parseScalingMatrix(br, sps.chroma_format_idc);
        } else {
            sps.chroma_format_idc = 1; // 默认 4:2:0
        }

        sps.log2_max_frame_num_minus4 = br.readUE();
        sps.pic_order_cnt_type        = br.readUE();

        if (sps.pic_order_cnt_type == 0) {
            sps.log2_max_pic_order_cnt_lsb_minus4 = br.readUE();
        } else if (sps.pic_order_cnt_type == 1) {
            br.readBit();   // delta_pic_order_always_zero_flag
            br.readSE();    // offset_for_non_ref_pic
            br.readSE();    // offset_for_top_to_bottom_field
            uint32_t n = br.readUE(); // num_ref_frames_in_pic_order_cnt_cycle
            for (uint32_t i = 0; i < n; ++i)
                br.readSE(); // offset_for_ref_frame[i]
        }

        sps.num_ref_frames                       = br.readUE();
        br.readBit();                              // gaps_in_frame_num_value_allowed_flag
        sps.pic_width_in_mbs_minus1              = br.readUE();
        sps.pic_height_in_map_units_minus1       = br.readUE();
        sps.frame_mbs_only_flag                  = br.readBit();

        if (!sps.frame_mbs_only_flag)
            sps.mb_adaptive_frame_field_flag = br.readBit();

        br.readBit(); // direct_8x8_inference_flag

        sps.frame_cropping_flag = br.readBit();
        if (sps.frame_cropping_flag) {
            sps.frame_crop_left_offset   = br.readUE();
            sps.frame_crop_right_offset  = br.readUE();
            sps.frame_crop_top_offset    = br.readUE();
            sps.frame_crop_bottom_offset = br.readUE();
        }

        // VUI parameters（可选，跳过）
        bool vui_parameters_present = br.readBit();
        if (vui_parameters_present)
            parseVUI(br, sps);

        return sps;
    }

private:
    // 跳过 scaling matrix（共 8 个列表，每个最多 64 个 se(v)）
    static void parseScalingMatrix(BitReader& br, uint32_t chroma_format_idc) {
        int n = (chroma_format_idc != 3) ? 8 : 12;
        for (int i = 0; i < n; ++i) {
            if (!br.readBit()) continue; // seq_scaling_list_present_flag
            int list_size = (i < 6) ? 16 : 64;
            int last_scale = 8, next_scale = 8;
            for (int j = 0; j < list_size; ++j) {
                if (next_scale != 0) {
                    int delta = br.readSE();
                    next_scale = (last_scale + delta + 256) % 256;
                }
                last_scale = (next_scale == 0) ? last_scale : next_scale;
            }
        }
    }

    // 解析 VUI（Video Usability Information），提取帧率信息
    static void parseVUI(BitReader& br, SPS& /*sps*/) {
        bool aspect_ratio_info_present = br.readBit();
        if (aspect_ratio_info_present) {
            uint8_t aspect_ratio_idc = static_cast<uint8_t>(br.readBits(8));
            if (aspect_ratio_idc == 255) { // Extended_SAR
                br.readBits(16); // sar_width
                br.readBits(16); // sar_height
            }
        }
        if (br.readBit()) br.readBit(); // overscan
        if (br.readBit()) {             // video_signal_type
            br.readBits(3);
            br.readBit();
            if (br.readBit()) br.readBits(24); // colour_description
        }
        if (br.readBit()) { br.readUE(); br.readUE(); } // chroma_loc
        if (br.readBit()) {             // timing_info_present ← 帧率在这里
            /*uint32_t num_units = */ br.readBits(32);
            /*uint32_t time_scale = */ br.readBits(32);
            /*bool fixed_frame_rate = */ br.readBit();
            // fps ≈ time_scale / (2 * num_units_in_tick)
        }
        // 其余 VUI 字段略（hrd_parameters 等较复杂）
    }
};

// ─── PPS 解析器（对应 H.264 规范 7.3.2.2）────────────────────────────────────
class PPSParser {
public:
    static PPS parse(const std::vector<uint8_t>& rbsp) {
        BitReader br(rbsp.data(), rbsp.size());
        PPS pps{};

        pps.pic_parameter_set_id  = br.readUE();
        pps.seq_parameter_set_id  = br.readUE();
        pps.entropy_coding_mode_flag                          = br.readBit();
        pps.bottom_field_pic_order_in_frame_present_flag      = br.readBit();
        pps.num_slice_groups_minus1                           = br.readUE();

        // FMO（Flexible Macroblock Ordering），实际中几乎不用
        if (pps.num_slice_groups_minus1 > 0) {
            uint32_t map_type = br.readUE();
            if (map_type == 0) {
                for (uint32_t i = 0; i <= pps.num_slice_groups_minus1; ++i)
                    br.readUE(); // run_length_minus1
            } else if (map_type == 2) {
                for (uint32_t i = 0; i < pps.num_slice_groups_minus1; ++i) {
                    br.readUE(); br.readUE(); // top_left, bottom_right
                }
            } else if (map_type == 3 || map_type == 4 || map_type == 5) {
                br.readBit(); br.readUE(); // direction, size
            } else if (map_type == 6) {
                uint32_t pic_size = br.readUE() + 1;
                int bits = 0; uint32_t tmp = pps.num_slice_groups_minus1;
                while (tmp > 0) { ++bits; tmp >>= 1; }
                for (uint32_t i = 0; i < pic_size; ++i)
                    br.readBits(bits);
            }
            br.readUE(); // slice_group_change_rate_minus1（type 3/4/5）
        }

        pps.num_ref_idx_l0_default_active_minus1 = br.readUE();
        pps.num_ref_idx_l1_default_active_minus1 = br.readUE();
        pps.weighted_pred_flag                   = br.readBit();
        pps.weighted_bipred_idc                  = static_cast<uint8_t>(br.readBits(2));
        pps.pic_init_qp_minus26                  = br.readSE();
        pps.pic_init_qs_minus26                  = br.readSE();
        pps.chroma_qp_index_offset               = br.readSE();
        pps.deblocking_filter_control_present_flag = br.readBit();
        pps.constrained_intra_pred_flag            = br.readBit();
        pps.redundant_pic_cnt_present_flag         = br.readBit();

        return pps;
    }
};

// ─── Slice Header 解析器（简化版，依赖 SPS/PPS）──────────────────────────────
class SliceHeaderParser {
public:
    static SliceHeader parse(const std::vector<uint8_t>& rbsp,
                             const SPS& sps, const PPS& pps,
                             bool is_idr)
    {
        BitReader br(rbsp.data(), rbsp.size());
        SliceHeader sh{};

        sh.first_mb_in_slice = br.readUE();
        sh.slice_type        = static_cast<SliceType>(br.readUE());
        sh.pic_parameter_set_id = br.readUE();

        if (sps.separate_colour_plane_flag)
            br.readBits(2); // colour_plane_id

        int frame_num_bits = sps.log2_max_frame_num_minus4 + 4;
        sh.frame_num = br.readBits(frame_num_bits);

        if (!sps.frame_mbs_only_flag) {
            sh.field_pic_flag = br.readBit();
            if (sh.field_pic_flag)
                sh.bottom_field_flag = br.readBit();
        }

        if (is_idr)
            sh.idr_pic_id = br.readUE();

        if (sps.pic_order_cnt_type == 0) {
            int poc_bits = sps.log2_max_pic_order_cnt_lsb_minus4 + 4;
            sh.pic_order_cnt_lsb = br.readBits(poc_bits);
        }

        // 剩余字段（ref_pic_list_reordering 等）略
        return sh;
    }
};
