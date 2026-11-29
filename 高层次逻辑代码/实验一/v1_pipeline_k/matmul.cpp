// =====================================================================
// matmul.cpp -- v1_pipeline_k : 内层 K 循环流水（II=1）
// ---------------------------------------------------------------------
// 第 1 步：只给最内层 K 循环加 PIPELINE II=1。
// 消除的是"循环控制开销 + 乘加串行"：K 的 32 次乘加变成每秒一拍地流过去。

// =====================================================================
#include "matmul.h"


void matmul_top(data_t A[N][N], data_t B[N][N], data_t C[N][N])
{
    I: for (int i = 0; i < N; i++) {
        J: for (int j = 0; j < N; j++) {
            acc_t sum = 0;
            K: for (int k = 0; k < N; k++) {
#pragma HLS PIPELINE II=1
                sum += (acc_t)A[i][k] * (acc_t)B[k][j];
            }
            C[i][j] = (data_t)sum;
        }
    }
}
