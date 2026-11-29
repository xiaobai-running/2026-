// =====================================================================
// matmul.cpp -- v3_n8_full : 资源墙：N=8 全展开 + 最外层 I 流水
// ---------------------------------------------------------------------
// 第 3 步：N 改为 8，J/K 完全展开，PIPELINE 加到最外层 I。
// 一次外积全部并行 -> 延迟只剩十几拍，代价是 DSP 192 个（8*8*3），
// 占满 xc7a100t 的 240 个 DSP 的 80%。外推 N=32 需 3072 个 DSP，
// 远超器件 -> 必须分块（tiling），这是"速度的上限由资源决定"的直接证据。

// =====================================================================
#include "matmul.h"


void matmul_top(data_t A[N][N], data_t B[N][N], data_t C[N][N])
{
#pragma HLS ARRAY_PARTITION variable=A dim=2 complete
#pragma HLS ARRAY_PARTITION variable=B dim=1 complete
#pragma HLS ARRAY_PARTITION variable=C dim=2 complete

    I: for (int i = 0; i < N; i++) {
#pragma HLS PIPELINE II=1
        J: for (int j = 0; j < N; j++) {
#pragma HLS UNROLL
            acc_t sum = 0;
            K: for (int k = 0; k < N; k++) {
#pragma HLS UNROLL
                sum += (acc_t)A[i][k] * (acc_t)B[k][j];
            }
            C[i][j] = (data_t)sum;
        }
    }
}
