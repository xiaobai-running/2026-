// =====================================================================
// matmul.cpp -- v5_fixed16 : 位宽优化：ap_int<16> 乘 + ap_int<48> 累加
// ---------------------------------------------------------------------
// 第 5 步：结构完全同 v2，只改两行 typedef。
// 18x18 定点乘法 = 1 个 DSP48E1（int32 x int32 要拆成 3 个），
// 于是 DSP 从 96 降到 32；累加最大值 32*32767*32768 < 2^35，48 位安全。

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
