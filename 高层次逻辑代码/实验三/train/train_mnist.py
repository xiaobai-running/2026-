#!/usr/bin/env python
# -*- coding: utf-8 -*-
"""
实验三 训练脚本：MNIST 手写数字识别（784-32-10 MLP），纯 numpy 实现。

流程
----
1. 下载/读取 MNIST（data/*.gz）
2. 浮点训练：784 -> 32(ReLU) -> 10，Adam + 交叉熵，输入按 x/256 归一化
   （注意：用 /256 而不是 /255，因为硬件里 x 就是 8 bit 整数，
     除以 256 等价于右移 8 位，定点与浮点看到的输入完全一致）
3. 定点量化：权重量化为 int8，尺度取 2 的幂（保证重量化只需移位，不用乘法）
        W1q = round(W1 * 2^p)      p = floor(log2(127/max|W1|))
        h_q = max(0, (acc1 + 2^(s1-1)) >> s1) + b1q ,  b1q = round(b1 * 2^6)
        其中 s1 = p + 8 - 6 （累加器是 2^p * 256 倍，激活取 2^6 倍）
        y_q = ((acc2 + 2^(s2-1)) >> s2) + b2q ,        b2q = round(b2 * 2^6)
4. 用 numpy 精确模拟定点整数运算（含移位/饱和），给出定点 vs 浮点精度对比
5. 导出：weights.h（HLS 用）、x_test.bin / y_test.bin（HLS TB 用）、
        mnist_fixed.h（上位机/参考模型用）、train_report.md

用法：  python train_mnist.py [--epochs 8]
"""
import gzip
import json
import os
import struct
import sys
import time

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
LAB3 = os.path.dirname(HERE)
DATA = os.path.join(LAB3, 'data')

H = 32          # 隐层神经元数
QH = 6          # 隐层激活定点小数位（h_q = h * 2^6）
HQMAX = 4095    # 隐层激活饱和上限（防止 int16/累加溢出，实测远达不到）

# ----------------------------------------------------------------------
# 1. 数据
# ----------------------------------------------------------------------
def load_idx(name):
    path = os.path.join(DATA, name)
    with gzip.open(path, 'rb') as f:
        magic, n = struct.unpack('>II', f.read(8))
        if 'images' in name:
            rows, cols = struct.unpack('>II', f.read(8))
            buf = f.read()
            x = np.frombuffer(buf, dtype=np.uint8).reshape(n, rows * cols)
            return x
        else:
            buf = f.read()
            return np.frombuffer(buf, dtype=np.uint8)


def load_mnist():
    xtr = load_idx('train-images-idx3-ubyte.gz')
    ytr = load_idx('train-labels-idx1-ubyte.gz')
    xte = load_idx('t10k-images-idx3-ubyte.gz')
    yte = load_idx('t10k-labels-idx1-ubyte.gz')
    return xtr, ytr, xte, yte


# ----------------------------------------------------------------------
# 2. 浮点训练
# ----------------------------------------------------------------------
def train(x, y, epochs=8, lr=2e-3, bs=128, seed=1):
    rng = np.random.RandomState(seed)
    n = x.shape[0]
    # He 初始化
    W1 = rng.randn(H, 784) * np.sqrt(2.0 / 784)
    b1 = np.zeros(H)
    W2 = rng.randn(10, H) * np.sqrt(2.0 / H)
    b2 = np.zeros(10)
    params = [W1, b1, W2, b2]
    m = [np.zeros_like(p) for p in params]
    v = [np.zeros_like(p) for p in params]
    b1a, b2a, eps = 0.9, 0.999, 1e-8
    step = 0
    for ep in range(epochs):
        idx = rng.permutation(n)
        tot = 0.0
        for i in range(0, n, bs):
            bi = idx[i:i + bs]
            xb = x[bi].astype(np.float32) / 256.0        # 与硬件一致：x/256
            yb = y[bi]
            z1 = xb @ W1.T + b1
            a1 = np.maximum(z1, 0)
            z2 = a1 @ W2.T + b2
            z2 -= z2.max(axis=1, keepdims=True)
            e = np.exp(z2)
            pr = e / e.sum(axis=1, keepdims=True)
            tot += -np.log(pr[np.arange(len(bi)), yb] + 1e-12).mean()
            g = pr.copy()
            g[np.arange(len(bi)), yb] -= 1.0
            g /= len(bi)
            gW2 = g.T @ a1
            gb2 = g.sum(axis=0)
            ga1 = g @ W2
            ga1[z1 <= 0] = 0
            gW1 = ga1.T @ xb
            gb1 = ga1.sum(axis=0)
            grads = [gW1, gb1, gW2, gb2]
            step += 1
            for k in range(4):
                m[k] = b1a * m[k] + (1 - b1a) * grads[k]
                v[k] = b2a * v[k] + (1 - b2a) * (grads[k] ** 2)
                mh = m[k] / (1 - b1a ** step)
                vh = v[k] / (1 - b2a ** step)
                params[k] -= lr * mh / (np.sqrt(vh) + eps)
        lr *= 0.93                                   # 逐轮衰减，后期收敛更稳
        print('  epoch %d  loss=%.4f  lr=%.2e' % (ep + 1, tot / (n // bs), lr))
    return params


def float_eval(params, x, y):
    W1, b1, W2, b2 = params
    xb = x.astype(np.float32) / 256.0
    a1 = np.maximum(xb @ W1.T + b1, 0)
    z2 = a1 @ W2.T + b2
    return (z2.argmax(axis=1) == y).mean()


# ----------------------------------------------------------------------
# 3. 量化
# ----------------------------------------------------------------------
def pow2_scale(wmax, limit=127):
    """返回 p，使 2^p * wmax 落在 [limit/2, limit] 内（尽量用满 int8 动态范围）"""
    if wmax <= 0:
        return 0
    p = int(np.floor(np.log2(limit / wmax)))
    return max(0, min(p, 20))


def quantize(params):
    W1, b1, W2, b2 = params
    p1 = pow2_scale(np.abs(W1).max())
    p2 = pow2_scale(np.abs(W2).max())
    W1q = np.clip(np.round(W1 * (1 << p1)), -127, 127).astype(np.int32)
    W2q = np.clip(np.round(W2 * (1 << p2)), -127, 127).astype(np.int32)
    b1q = np.round(b1 * (1 << QH)).astype(np.int32)
    b2q = np.round(b2 * (1 << QH)).astype(np.int32)
    # 移位量：acc1 的权重尺度是 2^(p1+8)，激活取 2^QH
    s1 = p1 + 8 - QH
    s2 = p2                      # acc2 的尺度是 2^(p2+QH)，输出取 2^QH
    return dict(W1q=W1q, b1q=b1q, W2q=W2q, b2q=b2q, p1=p1, p2=p2,
                s1=max(0, s1), s2=max(0, s2))


def fixed_eval(q, x, y):
    """逐位精确模拟 HLS 里的整数运算"""
    W1q, b1q, W2q, b2q, s1, s2 = q['W1q'], q['b1q'], q['W2q'], q['b2q'], q['s1'], q['s2']
    n = x.shape[0]
    correct = 0
    hmax = 0
    for i in range(n):
        xi = x[i].astype(np.int64)
        acc1 = W1q.astype(np.int64) @ xi                       # int32 范围内
        h = (acc1 + (1 << (s1 - 1) if s1 > 0 else 0)) >> s1 if s1 > 0 else acc1
        # 注意运算顺序必须和 mnist_nn.cpp 一致：先加偏置，再 ReLU，再饱和。
        # 最初这里写成了 relu(t) + b1q（先 ReLU 后加偏置），与硬件不符，
        # 由 train/check_fixed.py 交叉验证时发现并修正。
        h = np.maximum(h + b1q, 0)
        h = np.clip(h, 0, HQMAX)
        hmax = max(hmax, int(h.max()))
        acc2 = W2q.astype(np.int64) @ h
        yq = ((acc2 + (1 << (s2 - 1) if s2 > 0 else 0)) >> s2 if s2 > 0 else acc2) + b2q
        if int(np.argmax(yq)) == int(y[i]):
            correct += 1
    return correct / n, hmax


# ----------------------------------------------------------------------
# 4. 导出
# ----------------------------------------------------------------------
def write_weights_h(q, path):
    W1q, W2q, b1q, b2q = q['W1q'], q['W2q'], q['b1q'], q['b2q']
    L = []
    L.append('// =====================================================================')
    L.append('// weights.h -- 自动生成，请勿手改（由 train/train_mnist.py 导出）')
    L.append('// 网络：784 -> %d(ReLU) -> 10，权重 int8，激活 int16，累加 int32' % H)
    L.append('// 尺度：W1 = W1q / 2^%d, W2 = W2q / 2^%d, 隐层激活 = h_q / 2^%d'
             % (q['p1'], q['p2'], QH))
    L.append('// 重量化：h_q = ((acc1 + rnd) >> %d) + b1q,  y_q = ((acc2 + rnd) >> %d) + b2q'
             % (q['s1'], q['s2']))
    L.append('// =====================================================================')
    L.append('#ifndef MNIST_WEIGHTS_H')
    L.append('#define MNIST_WEIGHTS_H')
    L.append('')
    L.append('#define NN_IN   784')
    L.append('#define NN_H    %d' % H)
    L.append('#define NN_OUT  10')
    L.append('#define NN_SH1  %d' % q['s1'])
    L.append('#define NN_SH2  %d' % q['s2'])
    L.append('#define NN_QH   %d' % QH)
    L.append('#define NN_HQMAX %d' % HQMAX)
    L.append('')
    L.append('// W1[h][i] : %d x 784，int8' % H)
    L.append('static const signed char W1q[%d][784] = {' % H)
    for h in range(H):
        line = ','.join('%4d' % v for v in W1q[h])
        L.append('  {' + line + '}' + (',' if h < H - 1 else ''))
    L.append('};')
    L.append('')
    L.append('static const int B1q[%d] = {%s};' % (H, ','.join('%d' % v for v in b1q)))
    L.append('')
    L.append('// W2[o][h] : 10 x %d，int8' % H)
    L.append('static const signed char W2q[10][%d] = {' % H)
    for o in range(10):
        L.append('  {' + ','.join('%4d' % v for v in W2q[o]) + '}' + (',' if o < 9 else ''))
    L.append('};')
    L.append('')
    L.append('static const int B2q[10] = {%s};' % ','.join('%d' % v for v in b2q))
    L.append('')
    L.append('#endif // MNIST_WEIGHTS_H')
    open(path, 'w', encoding='utf-8', newline='\n').write('\n'.join(L) + '\n')


def write_bin(x, y, path_x, path_y, n):
    x[:n].astype(np.uint8).tofile(path_x)
    y[:n].astype(np.uint8).tofile(path_y)


def main():
    t0 = time.time()
    xtr, ytr, xte, yte = load_mnist()
    print('MNIST: train %s, test %s' % (xtr.shape, xte.shape))

    cache = os.path.join(HERE, 'params.npz')
    if '--retrain' not in sys.argv and os.path.exists(cache):
        z = np.load(cache)
        params = [z['W1'], z['b1'], z['W2'], z['b2']]
        print('加载已训练参数 %s（要重训请加 --retrain）' % cache)
    else:
        print('开始训练（784-32-10, Adam, 8 epoch）...')
        params = train(xtr, ytr, epochs=8)
        np.savez(cache, W1=params[0], b1=params[1], W2=params[2], b2=params[3])

    acc_f = float_eval(params, xte, yte)
    print('浮点测试集精度: %.4f%%' % (acc_f * 100))

    q = quantize(params)
    acc_q, hmax = fixed_eval(q, xte, yte)
    print('定点测试集精度: %.4f%%  (损失 %.4f%%)  隐层激活最大 h_q=%d'
          % (acc_q * 100, (acc_f - acc_q) * 100, hmax))

    out = os.path.join(LAB3, 'hls', 'common')
    os.makedirs(out, exist_ok=True)
    write_weights_h(q, os.path.join(out, 'weights.h'))
    write_bin(xte, yte, os.path.join(out, 'x_test.bin'), os.path.join(out, 'y_test.bin'), 10000)
    # 上位机参考模型也放一份
    os.makedirs(os.path.join(LAB3, 'host'), exist_ok=True)
    write_bin(xte, yte, os.path.join(LAB3, 'host', 'x_test.bin'),
              os.path.join(LAB3, 'host', 'y_test.bin'), 10000)

    rep = dict(float_acc=float(acc_f), fixed_acc=float(acc_q),
               p1=q['p1'], p2=q['p2'], s1=q['s1'], s2=q['s2'], qh=QH,
               hmax=hmax, hidden=H,
               w1_range=[int(q['W1q'].min()), int(q['W1q'].max())],
               w2_range=[int(q['W2q'].min()), int(q['W2q'].max())])
    open(os.path.join(HERE, 'train_report.json'), 'w', encoding='utf-8').write(
        json.dumps(rep, indent=2, ensure_ascii=False))
    print(json.dumps(rep, indent=2, ensure_ascii=False))
    print('耗时 %.1f s' % (time.time() - t0))


if __name__ == '__main__':
    main()
