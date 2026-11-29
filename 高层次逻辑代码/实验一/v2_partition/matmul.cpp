// =====================================================================
// matmul.cpp -- v2_partition : 组合拳：J 流水 + K 展开 + 数组完全划分
// ---------------------------------------------------------------------
// 第 2 步（下半）：在 v2a 基础上补两行 ARRAY_PARTITION，
// A 按 dim=2 完全划分（每行 32 个字各自独立 -> 一拍读一整行），
// B 按 dim=1 完全划分（每列 32 个字各自独立 -> 一拍读一整列）。
// 存储端口瓶颈消除后 II 才能到 1。

// =====================================================================
#include "matmul.h"


void matmul_top(data_t A[N][N], data_t B[N][N], data_t C[N][N])
{
#pragma HLS ARRAY_PARTITION variable=A dim=2 complete
#pragma HLS ARRAY_PARTITION variable=B dim=1 complete

    I: for (int i = 0; i < N; i++) {
        J: for (int j = 0; j < N; j++) {
#pragma HLS PIPELINE II=1
            acc_t sum = 0;
            K: for (int k = 0; k < N; k++) {
#pragma HLS UNROLL
                sum += (acc_t)A[i][k] * (acc_t)B[k][j];
            }
            C[i][j] = (data_t)sum;
        }
    }
}
