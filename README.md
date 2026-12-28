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

### 依存ライセンス検出・検証

```powershell
node .\scripts\generate-licenses.mjs --strict
```

`CMakeLists.txt` の外部パッケージ宣言・全 C/C++ ソースの `#include <...>`（コアの純 C11 依存ゼロ・`<stdlib.h>` 非使用確認）・`third_party/` の有無を自動監査し、[THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md) および [docs/third-party-licenses.json](docs/third-party-licenses.json) を生成します。

## ライセンス・帰属

- **本リポジトリ独自の C11 コア・テスト・Qt アダプタコード**: [MIT License](LICENSE-MIT) または [Apache License, Version 2.0](LICENSE-APACHE) のデュアルライセンス。
- **Qt 6 ライブラリ境界**: オープンソース版 Qt 6（LGPLv3）を使用する場合、極薄アダプタ（`src/qt_adapter/`）は動的リンク前提とし、LGPLv3 ライセンス表記と relink 可能性を維持します（詳細は [docs/safety-and-coding.md](docs/safety-and-coding.md)）。
- **参照仕様書（UKADOC）**: さくらスクリプト・SHIORI 等の伺か仕様参照元は **UKADOC project**（[UKADOC Spec](https://ukatech.shillest.net/ukadoc-spec/) / [SSP ヘルプ (`ukadoc-ssp`)](https://ukatech.shillest.net/ukadoc-ssp/)、[CC BY 4.0](https://creativecommons.org/licenses/by/4.0/deed.ja)）です。SSP 本体は C.Ponapalt / DOIchan! 著作のフリーウェア（[SSP の基本情報](https://github.com/ukatech/ukadoc-ssp/blob/main/about/ssp.md)）。
