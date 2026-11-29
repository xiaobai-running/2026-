// =====================================================================
// rgb2gray.cpp -- 任务一：RGB888 -> 8bit 灰度（逐像素点操作）
// ---------------------------------------------------------------------
// 算法：BT.601 整数移位版  Y = (66R + 129G + 25B + 128) >> 8
//       (0.299/0.587/0.114 的 8 位定点近似，误差 < 1LSB)
// 结构：纯组合乘加 + 输出寄存器，1 像素/拍，II=1（点操作天然达成）
// 同步：vs/hs/de 与像素打包在一起直通，延迟约 1 拍，无需任何补偿
// =====================================================================
#include "video_types.h"
#include <hls_stream.h>

void rgb2gray(hls::stream<rgb_t> &src, hls::stream<pix_t> &dst)
{
#pragma HLS INTERFACE ap_ctrl_none port=return

    for (;;) {
#pragma HLS PIPELINE II=1
        rgb_t s = src.read();

        ap_uint<8>  r = s(23, 16);
        ap_uint<8>  g = s(15, 8);
        ap_uint<8>  b = s(7, 0);

        // 66*255 + 129*255 + 25*255 + 128 < 2^16，16 位足够
        ap_uint<16> acc = (ap_uint<16>)66 * r + (ap_uint<16>)129 * g
                        + (ap_uint<16>)25 * b + (ap_uint<16>)128;
        ap_uint<16> y16 = acc >> 8;
        ap_uint<8>  y   = (y16 > 255) ? (ap_uint<8>)255 : (ap_uint<8>)y16;

        pix_t o;
        o[PX_VS] = s[RGB_VS];
        o[PX_HS] = s[RGB_HS];
        o[PX_DE] = s[RGB_DE];
        o(7, 0)  = y;

#ifndef __SYNTHESIS__
        o[PX_LAST] = s[RGB_LAST];   // 仅 C 仿真用于结束循环；综合时该位恒 0
#else
        o[PX_LAST] = 0;
#endif
        dst.write(o);

#ifndef __SYNTHESIS__
        if (s[RGB_LAST]) break;
#endif
    }
}
