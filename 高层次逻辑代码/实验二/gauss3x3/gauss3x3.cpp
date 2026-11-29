// =====================================================================
// gauss3x3.cpp -- 任务二：3x3 高斯平滑（窗口 + 行缓存，II=1）
// ---------------------------------------------------------------------
// 算法：1/16 归一化高斯核
//         1 2 1
//         2 4 2      / 16
//         1 2 1
// 数据组织（本设计自主实现，不用模板类）：
//   lb0 / lb1   两个行缓存（BRAM，深度 = 整行 H_TOTAL），按列寻址，
//               lb0[c] = 上一行同列像素，lb1[c] = 上上行同列像素；
//   w0 / w1 / w2 三组列移位寄存器（每组 3 个像素 = 寄存器的窗口），
//               窗口中心 = w1[1]，即"上 1 行、左 1 列"的像素。
// 同步：vs/hs/de 打包在像素字里随行缓存一起走，输出侧直接取 w1[1]
//       的同步位 —— 数据与同步天然对齐，不需要外部标定延迟。
// 流水：整个 while 循环 II=1，1 像素/拍，与像素时钟同速。
// =====================================================================
#include "video_types.h"
#include <hls_stream.h>

void gauss3x3(hls::stream<pix_t> &src, hls::stream<pix_t> &dst)
{
#pragma HLS INTERFACE ap_ctrl_none port=return

    // 两个行缓存：整行（含消隐）寻址，行首由 hs 上升沿复位列指针
    static pix_t lb0[H_TOTAL];
    static pix_t lb1[H_TOTAL];
#pragma HLS DEPENDENCE variable=lb0 inter false
#pragma HLS DEPENDENCE variable=lb1 inter false

    // 三组列移位寄存器（每行 3 个像素），必须完全拆成寄存器才能 II=1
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

        // 消隐像素的数据按 0 处理 -> 等效边界补 0（与 CPU 参考一致）
        ap_uint<8> px = s[PX_DE] ? (ap_uint<8>)s(7, 0) : (ap_uint<8>)0;

        pix_t cl  = lb0[c];                       // 上一行同列
        pix_t cl2 = lb1[c];                       // 上上行同列
        ap_uint<8> p1 = cl[PX_DE]  ? (ap_uint<8>)cl(7, 0)  : (ap_uint<8>)0;
        ap_uint<8> p2 = cl2[PX_DE] ? (ap_uint<8>)cl2(7, 0) : (ap_uint<8>)0;

        // ---- 列移位：窗口右移一格（w[0] 是当前列，w[2] 是左二列）----
        w0[2] = w0[1]; w0[1] = w0[0];
        w1[2] = w1[1]; w1[1] = w1[0];
        w2[2] = w2[1]; w2[1] = w2[0];
        // 新列进窗口：当前行 / 上一行 / 上上行
        w0[0] = (pix_t)(s & 0xF00) | (pix_t)px;
        w1[0] = (pix_t)(cl & 0xF00) | (pix_t)p1;
        w2[0] = (pix_t)(cl2 & 0xF00) | (pix_t)p2;

        // ---- 行缓存后移：lb1 <- lb0，lb0 <- 当前像素 ----
        lb1[c] = cl;
        lb0[c] = (pix_t)(s & 0xF00) | (pix_t)px;

        col = c + 1;

        // ---- 3x3 卷积（窗口中心 = w1[1]）----
        ap_uint<8> c00 = w2[2](7, 0), c01 = w2[1](7, 0), c02 = w2[0](7, 0);
        ap_uint<8> c10 = w1[2](7, 0), c11 = w1[1](7, 0), c12 = w1[0](7, 0);
        ap_uint<8> c20 = w0[2](7, 0), c21 = w0[1](7, 0), c22 = w0[0](7, 0);

        ap_uint<12> sum = (ap_uint<12>)c00 + (ap_uint<12>)c02
                        + (ap_uint<12>)c20 + (ap_uint<12>)c22
                        + ((ap_uint<12>)c01 << 1) + ((ap_uint<12>)c10 << 1)
                        + ((ap_uint<12>)c12 << 1) + ((ap_uint<12>)c21 << 1)
                        + ((ap_uint<12>)c11 << 2);
        ap_uint<12> g = (sum + 8) >> 4;             // 四舍五入

        // ---- 输出：数据取卷积结果，同步取窗口中心的同步位 ----
        pix_t o;
        o[PX_VS] = w1[1][PX_VS];
        o[PX_HS] = w1[1][PX_HS];
        o[PX_DE] = w1[1][PX_DE];
        o(7, 0)  = (ap_uint<8>)g;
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
