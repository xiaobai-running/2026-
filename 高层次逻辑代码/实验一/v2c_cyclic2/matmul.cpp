// =====================================================================
// matmul.cpp -- v2c_cyclic2 : 探究：B 只做 cyclic factor=2 划分
// ---------------------------------------------------------------------
// 探究实验：结构同 v2，但 B 只划分成 2 块（cyclic factor=2）。
// 结论："划分了"不等于"划分够了" —— 仍需 32 个并行读口才能 II=1。

// =====================================================================
#include "matmul.h"


void matmul_top(data_t A[N][N], data_t B[N][N], data_t C[N][N])
{
#pragma HLS ARRAY_PARTITION variable=A dim=2 complete
#pragma HLS ARRAY_PARTITION variable=B dim=1 cyclic factor=2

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
