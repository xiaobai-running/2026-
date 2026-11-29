// =====================================================================
// matmul.cpp -- v4_dataflow : 任务级流水：load / compute / store 的 DATAFLOW
// ---------------------------------------------------------------------
// 第 4 步：把"搬运"与"计算"拆成独立进程，用 DATAFLOW 让它们流水重叠。
// 进程间用 ping-pong（PIPO）缓存：HLS 把 DATAFLOW 区域内的数组自动实现
// 成双缓冲 BRAM，生产者写 A 片、消费者读 B 片，两队并行。
// 单块调用时重叠有限（串行和 1+1+1 只压缩到 3 段），价值在连续多对矩阵
// 相乘：Interval 决定了吞吐，搬运时间被完全隐藏。

// =====================================================================
#include "matmul.h"


// ---- 进程 1：把 A、B 从外部存储搬进片内缓存 ----
static void load_ab(data_t A[N][N], data_t B[N][N],
                    data_t Abuf[N][N], data_t Bbuf[N][N])
{
#pragma HLS INLINE off
    LA: for (int i = 0; i < N; i++) {
        LB: for (int k = 0; k < N; k++) {
#pragma HLS PIPELINE II=1
            Abuf[i][k] = A[i][k];
            Bbuf[i][k] = B[i][k];
        }
    }
}

// ---- 进程 2：计算核（结构同 v2）----
static void matmul_core(data_t Abuf[N][N], data_t Bbuf[N][N], data_t Cbuf[N][N])
{
#pragma HLS INLINE off
#pragma HLS ARRAY_PARTITION variable=Abuf dim=2 complete
#pragma HLS ARRAY_PARTITION variable=Bbuf dim=1 complete

    I: for (int i = 0; i < N; i++) {
        J: for (int j = 0; j < N; j++) {
#pragma HLS PIPELINE II=1
            acc_t sum = 0;
            K: for (int k = 0; k < N; k++) {
#pragma HLS UNROLL
                sum += (acc_t)Abuf[i][k] * (acc_t)Bbuf[k][j];
            }
            Cbuf[i][j] = (data_t)sum;
        }
    }
}

// ---- 进程 3：结果搬出 ----
static void store_c(data_t Cbuf[N][N], data_t C[N][N])
{
#pragma HLS INLINE off
    SA: for (int i = 0; i < N; i++) {
        SB: for (int j = 0; j < N; j++) {
#pragma HLS PIPELINE II=1
            C[i][j] = Cbuf[i][j];
        }
    }
}

void matmul_top(data_t A[N][N], data_t B[N][N], data_t C[N][N])
{
#pragma HLS DATAFLOW
    data_t Abuf[N][N];
    data_t Bbuf[N][N];
    data_t Cbuf[N][N];

    load_ab(A, B, Abuf, Bbuf);
    matmul_core(Abuf, Bbuf, Cbuf);
    store_c(Cbuf, C);
}
