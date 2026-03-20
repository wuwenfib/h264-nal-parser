#pragma once
#include <cstdint>
#include <cstddef>
#include <stdexcept>
#include <span>

// 位读取器：H.264 所有语法元素都基于此
// H.264 码流是大端字节序，按 bit 顺序从高位到低位读取
class BitReader {
public:
    BitReader(const uint8_t* data, size_t size)
        : data_(data), size_(size), byte_pos_(0), bit_pos_(0) {}

    explicit BitReader(std::span<const uint8_t> buf)
        : BitReader(buf.data(), buf.size()) {}

    // 读取 1 bit
    uint32_t readBit() {
        if (byte_pos_ >= size_)
            throw std::out_of_range("BitReader: buffer exhausted");

        uint32_t bit = (data_[byte_pos_] >> (7 - bit_pos_)) & 1;
        if (++bit_pos_ == 8) { bit_pos_ = 0; ++byte_pos_; }
        return bit;
    }

    // 读取 n bits（n <= 32）
    uint32_t readBits(int n) {
        uint32_t val = 0;
        for (int i = 0; i < n; ++i)
            val = (val << 1) | readBit();
        return val;
    }

    // 无符号指数哥伦布编码（ue(v)）
    // 编码规则：写 M 个 0，再写 1，再写 M bit 的 INFO
    // 解码值 = 2^M - 1 + INFO
    uint32_t readUE() {
        int leading_zeros = 0;
        while (readBit() == 0) {
            ++leading_zeros;
            if (leading_zeros > 31)
                throw std::runtime_error("BitReader: invalid ue(v), too many leading zeros");
        }
        uint32_t info = (leading_zeros > 0) ? readBits(leading_zeros) : 0;
        return (1u << leading_zeros) - 1 + info;
    }

    // 有符号指数哥伦布编码（se(v)）
    // 映射：0→0, 1→1, 2→-1, 3→2, 4→-2, ...
    int32_t readSE() {
        uint32_t code = readUE();
        if (code == 0) return 0;
        int32_t val = static_cast<int32_t>((code + 1) >> 1);
        return (code & 1) ? val : -val;
    }

    // 对齐到字节边界（跳过剩余 bit）
    void byteAlign() {
        if (bit_pos_ != 0) { bit_pos_ = 0; ++byte_pos_; }
    }

    size_t bitsRemaining() const {
        return (size_ - byte_pos_) * 8 - bit_pos_;
    }

    bool empty() const { return bitsRemaining() == 0; }

private:
    const uint8_t* data_;
    size_t         size_;
    size_t         byte_pos_;
    int            bit_pos_;  // 0-7，当前字节内的 bit 偏移
};
