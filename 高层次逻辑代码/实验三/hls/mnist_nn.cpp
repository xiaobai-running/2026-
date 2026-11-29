// =====================================================================
// mnist_nn.cpp -- 实验三：手写数字识别推理核（HLS 实现）
// ---------------------------------------------------------------------
// 网络：784 -> 32(ReLU) -> 10，全定点整数运算
//   权重 int8（尺度 2^-p1 / 2^-p2，由训练脚本导出）
//   隐层激活 int16（h_q = h * 2^6）
//   累加 int32，重量化只用"加舍入常数 + 算术右移"
// 接口：纯字节流（ap_ctrl_none）
//   每 784 个输入字节 = 一张 28x28 图（行优先，像素 0..255）
//   算完输出 1 个 32 位字：{score[19:4], 4'd0, digit[3:0]}
//   其中 score 是获胜类别的 y_q（int16 补码），上位机可用来观察置信度
// 并行度：第一层 16 个 MAC/拍，第二层 32 个 MAC/拍
//   实测（Vitis HLS 2022.2 / xc7a35tfgg484-2 / 20ns 约束）：
//     DSP 40（< 板载 60 的预算）、BRAM_18K 16、FF 2712、LUT 2961
//     每张图 2667 拍 ≈ 53.3 us @50MHz，远小于串口传一帧的 8.6 ms
//   DSP 只花 40 是因为第一层的 8x8 乘法被 HLS 打包进同一个 DSP48
//   （16 个 MAC 只占 8 个 DSP），第二层是 16x16 乘法，1 个 MAC 占 1 个 DSP。
// =====================================================================
#include <ap_int.h>
#include <hls_stream.h>
#include "weights.h"

#define PAR 16                      // 第一层并行度

// NSAMP = 处理多少张图后退出；编译期常量 0 表示"永不退出"（上板用）
//   -DNSAMP=10000 : C 仿真跑完整测试集（tb 默认值，两者必须一致）
//   -DNSAMP=20    : C/RTL 协同仿真抽样（xsim 跑 10000 张要十几小时）
//   -DNSAMP=0     : 上板综合，for(;;) 死循环，条件被常量折叠掉
#ifndef NSAMP
#define NSAMP 10000
#endif

void mnist_nn(hls::stream<ap_uint<8> > &src, hls::stream<ap_uint<32> > &dst)
{
#pragma HLS INTERFACE ap_ctrl_none port=return

    ap_uint<8> xbuf[NN_IN];
#pragma HLS ARRAY_PARTITION variable=xbuf dim=1 cyclic factor=PAR

    ap_int<16> hq[NN_H];
#pragma HLS ARRAY_PARTITION variable=hq complete

    ap_int<32> acc2[NN_OUT];
#pragma HLS ARRAY_PARTITION variable=acc2 complete

#ifndef __SYNTHESIS__
    int done_cnt = 0;
#else
    int done_cnt = 0;   // 上板时 NSAMP=0，此计数器会被综合工具自动裁掉
#endif

    for (;;) {        // ---------------- 1) 接收一张图（784 字节） ----------------
        for (int i = 0; i < NN_IN; i++) {
#pragma HLS PIPELINE II=1
            xbuf[i] = src.read();
        }

        // ---------------- 2) 第一层：32 个隐层神经元 ----------------
        for (int h = 0; h < NN_H; h++) {
            ap_int<32> acc = 0;
            for (int i = 0; i < NN_IN / PAR; i++) {
#pragma HLS PIPELINE II=1
                for (int p = 0; p < PAR; p++) {
#pragma HLS UNROLL
                    acc += (ap_int<16>)W1q[h][i * PAR + p]
                         * (ap_int<16>)xbuf[i * PAR + p];   // 有符号 x 无符号 -> 零扩展成 16 位再乘
                }
            }
            ap_int<32> t;
            if (NN_SH1 > 0)
                t = (acc + (1 << (NN_SH1 - 1))) >> NN_SH1;   // 算术右移 = 除以 2^SH1
            else
                t = acc;
            ap_int<32> v = t + B1q[h];
            if (v < 0)          v = 0;
            if (v > NN_HQMAX)   v = NN_HQMAX;
            hq[h] = (ap_int<16>)v;
        }

        // ---------------- 3) 第二层：10 个输出（10x32 MAC 全并行） ----------------
        for (int o = 0; o < NN_OUT; o++) {
#pragma HLS PIPELINE II=1
            ap_int<32> acc = 0;
            for (int h = 0; h < NN_H; h++) {
#pragma HLS UNROLL
                acc += (ap_int<16>)W2q[o][h] * hq[h];
            }
            ap_int<32> t;
            if (NN_SH2 > 0)
                t = (acc + (1 << (NN_SH2 - 1))) >> NN_SH2;
            else
                t = acc;
            acc2[o] = t + B2q[o];
        }

        // ---------------- 4) argmax ----------------
        ap_int<32> best = acc2[0];
        ap_int<4>  best_idx = 0;
        for (int o = 1; o < NN_OUT; o++) {
#pragma HLS UNROLL
            if (acc2[o] > best) {
                best = acc2[o];
                best_idx = (ap_int<4>)o;
            }
        }

        ap_int<32> word = (ap_int<32>)best_idx | (best << 4);
        dst.write((ap_uint<32>)word);

        // NSAMP 是编译期常量。上板用 -DNSAMP=0，条件恒假被折叠，等效死循环；
        // csim/cosim 用非 0 值，循环可正常结束（协同仿真必须能结束）。
        done_cnt++;
        if ((NSAMP != 0) && (done_cnt >= NSAMP)) break;
    }
}
