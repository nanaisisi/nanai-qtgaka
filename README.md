# nanai-qtgaka

車両・航空機（Automotive / Avionics）級の組み込み HMI 流儀を想定した、**厳密な C11 コア（`libnanai_qtgaka_core`）＋極薄 Qt 6 アダプタ**構造の伺かベースウェアです。

## 設計原則

- **QM / DAL-E 非干渉前提**: ベースウェア本体は非安全系 HMI パーティションへ配置し、制御系・計器系とは完全分離する。
- **片方向テレメトリ入力**: 車両・航空機テレメトリは読取専用スナップショット（`nqg_telemetry_snapshot_t`）のみを受け取り、制御バスへの書込み経路を持たない。
- **厳密な C11 コア（`NQG-C01`〜`NQG-C07`）**:
  - 実行中の動的メモリ確保禁止（`<stdlib.h>` 非依存、起動時固定バッファ注入）
  - 再帰禁止・全ループ上限固定（1 ティック有界ステップ実行）
  - NUL 終端依存排除（`nqg_slice_t { ptr, len }`）
  - 可変グローバル状態禁止（全状態を `nqg_ctx_t` に集約）
  - 全戻り値検査と安全縮退（`NQG_STATE_DEGRADED_SAFE`）
- **極薄 Qt 6 アダプタ**: Qt (C++) 側は `include/nanai_qtgaka/core.h` の `extern "C"` ABI のみを叩き、描画コマンド列 `nqg_draw_list_t` の出力と入力転送に専念する（Qt LGPLv3 動的リンク前提）。

詳細は [docs/requirements.md](docs/requirements.md) および [docs/safety-and-coding.md](docs/safety-and-coding.md) を参照。

## ビルド・検証（Milestone 0.1: ホスト SIL）

```powershell
cmake -S . -B build -G Ninja -DCMAKE_C_COMPILER=clang -DCMAKE_BUILD_TYPE=Debug
cmake --build build
ctest --test-dir build --output-on-failure
```

Qt 6 が導入済みの環境では `-DNANAI_QTGAKA_BUILD_QT_ADAPTER=ON` で極薄 Qt アダプタもビルドできます。
