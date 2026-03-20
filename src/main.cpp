#include "h264_parser.h"
#include <fstream>
#include <vector>
#include <iostream>
#include <iomanip>

int main(int argc, char* argv[]) {
    if (argc < 2) {
        std::cerr << "Usage: h264_parser <input.264>\n"
                  << "       h264_parser <input.264> --verbose\n";
        return 1;
    }

    const bool verbose = (argc >= 3 && std::string(argv[2]) == "--verbose");

    // 读取文件
    std::ifstream file(argv[1], std::ios::binary);
    if (!file) {
        std::cerr << "Error: cannot open " << argv[1] << "\n";
        return 1;
    }
    std::vector<uint8_t> data(
        (std::istreambuf_iterator<char>(file)),
        std::istreambuf_iterator<char>());

    std::cout << "File size: " << data.size() << " bytes\n\n";

    H264Parser parser;
    int frame_idx = 0;

    parser.parseAnnexB(data.data(), data.size(),
        [&](const ParseEvent& evt) {
            switch (evt.type) {
                case ParseEvent::Type::SPS:
                    std::cout << "[SPS] offset=0x"
                              << std::hex << evt.nal.offset << std::dec << "\n";
                    if (evt.sps) {
                        const SPS& s = *evt.sps;
                        std::cout << "      Profile: " << s.profileName()
                                  << "  Level: " << (int)s.level_idc
                                  << "\n      Resolution: " << s.width()
                                  << "x" << s.height()
                                  << "\n      Ref frames: " << s.num_ref_frames
                                  << "  ChromaFmt: " << s.chroma_format_idc
                                  << "\n";
                    }
                    break;

                case ParseEvent::Type::PPS:
                    std::cout << "[PPS] offset=0x"
                              << std::hex << evt.nal.offset << std::dec;
                    if (evt.pps)
                        std::cout << "  entropy="
                                  << (evt.pps->entropy_coding_mode_flag
                                      ? "CABAC" : "CAVLC");
                    std::cout << "\n";
                    break;

                case ParseEvent::Type::IDR:
                    std::cout << "[IDR] frame=" << frame_idx++;
                    if (evt.slice)
                        std::cout << "  frame_num=" << evt.slice->frame_num
                                  << "  poc=" << evt.slice->pic_order_cnt_lsb;
                    std::cout << "\n";
                    break;

                case ParseEvent::Type::NonIDR:
                    if (verbose && evt.slice) {
                        std::string ftype =
                            evt.slice->isIFrame() ? "I" :
                            evt.slice->isPFrame() ? "P" :
                            evt.slice->isBFrame() ? "B" : "?";
                        std::cout << "[" << ftype << "]  frame="
                                  << frame_idx++
                                  << "  frame_num=" << evt.slice->frame_num
                                  << "  poc=" << evt.slice->pic_order_cnt_lsb
                                  << "\n";
                    } else {
                        ++frame_idx;
                    }
                    break;

                default: break;
            }
        });

    std::cout << "\n── Summary ─────────────────────────\n";
    parser.dumpSPS();
    const auto& s = parser.stats();
    std::cout << "SPS=" << s.sps_count
              << "  PPS=" << s.pps_count
              << "  IDR=" << s.idr_count
              << "  NonIDR=" << s.non_idr_count
              << "  SEI=" << s.sei_count
              << "  Total frames=" << frame_idx
              << "\n";
    return 0;
}
