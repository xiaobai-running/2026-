// =====================================================================
// matmul.h -- 公共定义：矩阵规模与数据类型（v5_fixed16）
// =====================================================================
#ifndef MATMUL_H
#define MATMUL_H

#include <ap_int.h>

#define N 32

typedef ap_int<16> data_t;
typedef ap_int<48>  acc_t;

void matmul_top(data_t A[N][N], data_t B[N][N], data_t C[N][N]);

#endif // MATMUL_H
