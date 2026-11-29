// =====================================================================
// sharpen3x3.cpp -- 任务三：3x3 锐化（非锐化掩模 unsharp mask）
// ---------------------------------------------------------------------
// 算法：sharp = 原像素 + (原像素 - 平滑) = 2*中心 - 高斯平滑(3x3)
//       即"两级处理（灰度->平滑->锐化）"的一次窗口内实现：
//       同一个 9 抽头窗口既给出平滑值，又给出中心像素，
//       省掉第二套行缓存和"再一级"的整行延迟。
// 对照：拉普拉斯核 [0 -1 0; -1 5 -1; 0 -1 0]（单级、5 倍中心减四邻），
//       二者都能增强边缘，但 unsharp 的增强强度可调、且与平滑核解耦。
// 限幅：负值截 0、>255 截 255 —— 不做限幅画面必花。
// =====================================================================
#include "video_types.h"
#include <hls_stream.h>

void sharpen3x3(hls::stream<pix_t> &src, hls::stream<pix_t> &dst)
{
#pragma HLS INTERFACE ap_ctrl_none port=return

    static pix_t lb0[H_TOTAL];
    static pix_t lb1[H_TOTAL];
#pragma HLS DEPENDENCE variable=lb0 inter false
#pragma HLS DEPENDENCE variable=lb1 inter false

    pix_t w0[3] = {0, 0, 0};      // 必须显式初始化：C 仿真下未初始化的局部
    pix_t w1[3] = {0, 0, 0};      // 数组是随机值，会让首个像素的 de 判定不确定
    pix_t w2[3] = {0, 0, 0};
#pragma HLS ARRAY_PARTITION variable=w0 complete
#pragma HLS ARRAY_PARTITION variable=w1 complete
#pragma HLS ARRAY_PARTITION variable=w2 complete

    ap_uint<12> col = 0;
    bool hs_d = false;

    for (;;) {
#pragma HLS PIPELINE II=1
        pix_t s = src.read();

        bool newline = (bool)s[PX_HS] && !hs_d;
        hs_d = (bool)s[PX_HS];
        ap_uint<12> c = newline ? (ap_uint<12>)0 : col;

        ap_uint<8> px = s[PX_DE] ? (ap_uint<8>)s(7, 0) : (ap_uint<8>)0;

        pix_t cl  = lb0[c];
        pix_t cl2 = lb1[c];
        ap_uint<8> p1 = cl[PX_DE]  ? (ap_uint<8>)cl(7, 0)  : (ap_uint<8>)0;
        ap_uint<8> p2 = cl2[PX_DE] ? (ap_uint<8>)cl2(7, 0) : (ap_uint<8>)0;

        w0[2] = w0[1]; w0[1] = w0[0];
        w1[2] = w1[1]; w1[1] = w1[0];
        w2[2] = w2[1]; w2[1] = w2[0];
        w0[0] = (pix_t)(s & 0xF00) | (pix_t)px;
        w1[0] = (pix_t)(cl & 0xF00) | (pix_t)p1;
        w2[0] = (pix_t)(cl2 & 0xF00) | (pix_t)p2;

        lb1[c] = cl;
        lb0[c] = (pix_t)(s & 0xF00) | (pix_t)px;

        col = c + 1;

        // ---- 3x3 高斯平滑（同任务二）----
        ap_uint<8> c01 = w2[1](7, 0), c10 = w1[2](7, 0), c12 = w1[0](7, 0);
        ap_uint<8> c21 = w0[1](7, 0), c00 = w2[2](7, 0), c02 = w2[0](7, 0);
        ap_uint<8> c20 = w0[2](7, 0), c22 = w0[0](7, 0);
        ap_uint<8> cen = w1[1](7, 0);

        ap_uint<12> sum = (ap_uint<12>)c00 + (ap_uint<12>)c02
                        + (ap_uint<12>)c20 + (ap_uint<12>)c22
                        + ((ap_uint<12>)c01 << 1) + ((ap_uint<12>)c10 << 1)
                        + ((ap_uint<12>)c12 << 1) + ((ap_uint<12>)c21 << 1)
                        + ((ap_uint<12>)cen << 2);
        ap_uint<12> smooth = (sum + 8) >> 4;

        // ---- unsharp: 2*center - smooth，并限幅到 0..255 ----
        ap_int<12> sharp = (ap_int<12>)((ap_uint<12>)cen << 1) - (ap_int<12>)smooth;
        ap_uint<8> out;
        if (sharp < 0)            out = 0;
        else if (sharp > 255)     out = 255;
        else                      out = (ap_uint<8>)sharp;

        pix_t o;
        o[PX_VS] = w1[1][PX_VS];
        o[PX_HS] = w1[1][PX_HS];
        o[PX_DE] = w1[1][PX_DE];
        o(7, 0)  = out;
#ifndef __SYNTHESIS__
        o[PX_LAST] = s[PX_LAST];
#else
        o[PX_LAST] = 0;
#endif
        dst.write(o);

#ifndef __SYNTHESIS__
        if (s[PX_LAST]) break;
#endif
    }
}
