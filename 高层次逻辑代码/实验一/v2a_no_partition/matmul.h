// =====================================================================
// matmul.h -- 公共定义：矩阵规模与数据类型（v2a_no_partition）
// =====================================================================
#ifndef MATMUL_H
#define MATMUL_H

#include <ap_int.h>

#define N 32

typedef int data_t;
typedef int  acc_t;

void matmul_top(data_t A[N][N], data_t B[N][N], data_t C[N][N]);

#endif // MATMUL_H
