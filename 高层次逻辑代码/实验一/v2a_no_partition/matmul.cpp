// =====================================================================
// matmul.cpp -- v2a_no_partition : 失败对照：J 流水 + K 展开，但不做数组划分
// ---------------------------------------------------------------------
// 第 2 步（上半）：把 PIPELINE 上移到 J 循环、K 循环 UNROLL，
// 但故意不加 ARRAY_PARTITION —— 用于亲眼观察"存储端口冲突"：
// 一拍内要读 A[i][0..31] 与 B[0..31][j]，而 A/B 各自只有一个 BRAM 读口。

// =====================================================================
#include "matmul.h"


void matmul_top(data_t A[N][N], data_t B[N][N], data_t C[N][N])
{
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
