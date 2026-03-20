#pragma once
#include "nal_types.h"
#include <vector>
#include <span>
#include <functional>
#include <stdexcept>

// ─── RBSP 解码：去除 emulation prevention bytes ──────────────────────────────
// H.264 码流中 00 00 03 xx 序列里的 03 是防竞争字节，需要去掉
// 规则：遇到 00 00 03，且第4字节是 00/01/02/03 时，删除 03
inline std::vector<uint8_t> removeEmulationPreventionBytes(
    const uint8_t* data, size_t size)
{
    std::vector<uint8_t> rbsp;
    rbsp.reserve(size);

    for (size_t i = 0; i < size; ++i) {
        // 检测 00 00 03 模式
        if (i + 2 < size &&
            data[i] == 0x00 && data[i+1] == 0x00 && data[i+2] == 0x03)
        {
            rbsp.push_back(0x00);
            rbsp.push_back(0x00);
            i += 2; // 跳过 03
        } else {
            rbsp.push_back(data[i]);
        }
    }
    return rbsp;
}

// ─── Annex B 格式切分器（.264 裸流、MPEG-TS 中使用）─────────────────────────
// 格式：[00 00 00 01] NAL_HEADER RBSP ... [00 00 00 01] NAL_HEADER ...
//    或：[00 00 01]   NAL_HEADER RBSP ...（短起始码）
class AnnexBSplitter {
public:
    using NalCallback = std::function<void(NalUnit)>;

    // 从完整缓冲区中切分所有 NAL unit
    static std::vector<NalUnit> split(const uint8_t* data, size_t size) {
        std::vector<NalUnit> units;
        split(data, size, [&](NalUnit u){ units.push_back(std::move(u)); });
        return units;
    }

    static std::vector<NalUnit> split(std::span<const uint8_t> buf) {
        return split(buf.data(), buf.size());
    }

    // 流式切分（低内存占用）
    static void split(const uint8_t* data, size_t size, NalCallback cb) {
        // 找到所有起始码位置
        std::vector<size_t> starts;
        std::vector<int>    sc_len; // 起始码长度（3 或 4）

        for (size_t i = 0; i + 3 <= size; ) {
            if (i + 4 <= size &&
                data[i]==0 && data[i+1]==0 && data[i+2]==0 && data[i+3]==1)
            {
                starts.push_back(i);
                sc_len.push_back(4);
                i += 4;
            } else if (data[i]==0 && data[i+1]==0 && data[i+2]==1) {
                starts.push_back(i);
                sc_len.push_back(3);
                i += 3;
            } else {
                ++i;
            }
        }

        // 按起始码位置切出每个 NAL unit 的 payload
        for (size_t k = 0; k < starts.size(); ++k) {
            size_t nal_start = starts[k] + sc_len[k]; // 跳过起始码，指向 NAL header
            size_t nal_end   = (k + 1 < starts.size()) ? starts[k+1] : size;

            // 去掉末尾可能的 00 填充字节
            while (nal_end > nal_start && data[nal_end - 1] == 0x00)
                --nal_end;

            if (nal_end <= nal_start) continue;

            NalHeader hdr = NalHeader::parse(data[nal_start]);
            if (hdr.forbidden_zero_bit) continue; // 跳过损坏的 NAL

            NalUnit unit;
            unit.header = hdr;
            unit.offset = starts[k];
            unit.rbsp   = removeEmulationPreventionBytes(
                              data + nal_start + 1,   // 跳过 NAL header 字节
                              nal_end - nal_start - 1);
            cb(std::move(unit));
        }
    }
};

// ─── AVCC 格式切分器（MP4/MOV 封装中使用）───────────────────────────────────
// 格式：[4字节大端长度][NAL_HEADER RBSP][4字节大端长度][NAL_HEADER RBSP]...
// 注意：length_size 通常是 4，但可以是 1/2/4（从 avcC box 的 lengthSizeMinusOne 读取）
class AVCCSplitter {
public:
    static std::vector<NalUnit> split(
        const uint8_t* data, size_t size, int length_size = 4)
    {
        std::vector<NalUnit> units;
        size_t pos = 0;

        while (pos + length_size <= size) {
            // 读取 NAL 长度（大端）
            uint32_t nal_size = 0;
            for (int i = 0; i < length_size; ++i)
                nal_size = (nal_size << 8) | data[pos + i];
            pos += length_size;

            if (pos + nal_size > size)
                throw std::runtime_error("AVCCSplitter: nal_size exceeds buffer");
            if (nal_size == 0) { ++pos; continue; }

            NalHeader hdr = NalHeader::parse(data[pos]);

            NalUnit unit;
            unit.header = hdr;
            unit.offset = pos - length_size;
            unit.rbsp   = removeEmulationPreventionBytes(
                              data + pos + 1, nal_size - 1);
            units.push_back(std::move(unit));
            pos += nal_size;
        }
        return units;
    }
};
