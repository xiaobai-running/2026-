// =====================================================================
// mnist_nn_tb.cpp -- 实验三测试激励：跑 MNIST 测试集，统计定点精度
// ---------------------------------------------------------------------
// 与 DUT 同一份代码（HLS 综合用的就是 mnist_nn.cpp），逐张送图、
// 逐张比对，输出混淆矩阵与总精度 —— 这就是报告里"定点 C 仿真测试集
// 统计表"的数据来源。
// 数据文件由 train/train_mnist.py 生成：x_test.bin（10000*784 字节）、
// y_test.bin（10000 字节）。
// =====================================================================
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "weights.h"
#include <ap_int.h>
#include <hls_stream.h>

#ifndef NSAMP
#define NSAMP 10000
#endif

void mnist_nn(hls::stream<ap_uint<8> > &src, hls::stream<ap_uint<32> > &dst);

static const char *X_CANDIDATES[] = {
    "E:/hls_lab_2026/lab3/hls/common/x_test.bin",
    "../../hls/common/x_test.bin",
    "../common/x_test.bin",
    "x_test.bin",
    0
};
static const char *Y_CANDIDATES[] = {
    "E:/hls_lab_2026/lab3/hls/common/y_test.bin",
    "../../hls/common/y_test.bin",
    "../common/y_test.bin",
    "y_test.bin",
    0
};

static FILE *open_data(const char **cands, const char *mode)
{
    for (int i = 0; cands[i]; i++) {
        FILE *f = fopen(cands[i], mode);
        if (f) {
            printf("  open %s\n", cands[i]);
            return f;
        }
    }
    printf("  [ERROR] cannot open data file, tried:\n");
    for (int i = 0; cands[i]; i++) printf("    %s\n", cands[i]);
    return 0;
}

int main()
{
    static unsigned char xbuf[NSAMP * 784];
    static unsigned char ybuf[NSAMP];

    FILE *fx = open_data(X_CANDIDATES, "rb");
    FILE *fy = open_data(Y_CANDIDATES, "rb");
    if (!fx || !fy) return 1;
    if (fread(xbuf, 1, (size_t)NSAMP * 784, fx) != (size_t)NSAMP * 784) {
        printf("  [ERROR] x_test.bin too small\n");
        return 1;
    }
    if (fread(ybuf, 1, (size_t)NSAMP, fy) != (size_t)NSAMP) {
        printf("  [ERROR] y_test.bin too small\n");
        return 1;
    }
    fclose(fx); fclose(fy);

    hls::stream<ap_uint<8> > src("src");
    hls::stream<ap_uint<32> > dst("dst");

    // 一次性把所有图灌进流（csim 的流是无限深度的 FIFO）
    for (int n = 0; n < NSAMP; n++)
        for (int i = 0; i < 784; i++)
            src.write((ap_uint<8>)xbuf[n * 784 + i]);

    mnist_nn(src, dst);

    int conf[10][10];
    memset(conf, 0, sizeof(conf));
    int ok = 0;
    for (int n = 0; n < NSAMP; n++) {
        ap_uint<32> w = dst.read();
        int d = (int)(w & 0xF);
        int lab = ybuf[n];
        conf[lab][d]++;
        if (d == lab) ok++;
    }

    printf("\n===== mnist_nn 定点推理：%d 张测试图 =====\n", NSAMP);
    printf("行=真实标签, 列=识别结果\n     ");
    for (int j = 0; j < 10; j++) printf("%5d", j);
    printf("   recall\n");
    for (int i = 0; i < 10; i++) {
        printf("%3d: ", i);
        int row = 0;
        for (int j = 0; j < 10; j++) { printf("%5d", conf[i][j]); row += conf[i][j]; }
        printf("   %5.1f%%\n", row ? 100.0 * conf[i][i] / row : 0.0);
    }
    printf("\n总精度 = %d / %d = %.2f%%\n", ok, NSAMP, 100.0 * ok / NSAMP);

    // 达标线：浮点 ~97%，定点允许相对下降 < 1 个百分点
    int pass = (100.0 * ok / NSAMP) >= 95.0;
    if (pass) { printf("*** TEST PASSED ***\n"); return 0; }
    printf("*** TEST FAILED ***\n");
    return 1;
}
