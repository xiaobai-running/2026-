// =====================================================================
// matmul_tb.cpp -- 测试激励（所有版本通用，数据类型由 matmul.h 决定）
//   1. 用确定性公式生成 A、B（可复现）
//   2. 用 64 位 long long 软件计算黄金参考 C_sw
//   3. 调用 matmul_top 得 C_hw，逐元素比对
// =====================================================================
#include <cstdio>
#include "matmul.h"

static int gen_a(int i, int j) { return (i * 13 + j * 7 + 3) % 19 - 9; }
static int gen_b(int i, int j) { return (i * 11 + j * 5 + 1) % 17 - 8; }

int main()
{
    data_t A[N][N], B[N][N], C_hw[N][N];
    long long C_sw[N][N];

    for (int i = 0; i < N; i++)
        for (int j = 0; j < N; j++) {
            A[i][j] = (data_t)gen_a(i, j);
            B[i][j] = (data_t)gen_b(i, j);
        }

    // 黄金参考：64 位累加，保证参考值不溢出
    for (int i = 0; i < N; i++)
        for (int j = 0; j < N; j++) {
            long long s = 0;
            for (int k = 0; k < N; k++)
                s += (long long)gen_a(i, k) * (long long)gen_b(k, j);
            C_sw[i][j] = s;
        }

    matmul_top(A, B, C_hw);

    int errors = 0;
    long long max_diff = 0;
    for (int i = 0; i < N; i++)
        for (int j = 0; j < N; j++) {
            long long hw = (long long)C_hw[i][j];
            long long diff = hw - C_sw[i][j];
            if (diff < 0) diff = -diff;
            if (diff > max_diff) max_diff = diff;
            if (hw != C_sw[i][j]) {
                if (errors < 5)
                    printf("  [ERR] C_hw[%2d][%2d] = %lld, expect %lld\n",
                           i, j, hw, C_sw[i][j]);
                errors++;
            }
        }

    printf("N = %d, compared elements = %d\n", N, N * N);
    printf("max abs diff = %lld, error count = %d\n", max_diff, errors);
    if (errors == 0) { printf("*** TEST PASSED ***\n"); return 0; }
    printf("*** TEST FAILED ***\n");
    return 1;
}
