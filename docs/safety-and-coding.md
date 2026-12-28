# Safety, Strict-C Coding Standard & Qt License Boundary

## 厳密 C11 規約（MISRA C:2012/2023 & Power of 10 志向）

- **`NQG-C01`（動的確保禁止）**: `src/core/` および `src/shiori_min/` では `<stdlib.h>` の `malloc` / `calloc` / `realloc` / `free` を一切使用しない。
- **`NQG-C02`（再帰禁止・ループ上限固定）**: すべてのループはコンパイル時定数またはバッファ容量で明示的に上限を設ける。
- **`NQG-C03`（長さ付きスライス）**: `nqg_slice_t { ptr, len }` を使用し、`strcpy` / `sprintf` / `strcat` を禁止する。
- **`NQG-C04`（厳格型・警告ゼロ）**: 固定幅整数（`uint8_t`, `uint32_t`, `int32_t` 等）を徹底し、`-Wall -Wextra -Werror -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Wstrict-prototypes -Wmissing-prototypes -Wcast-qual -Wundef -Wswitch-enum` を必須とする。
- **`NQG-C05`（可変グローバル禁止）**: 全状態は `nqg_ctx_t` に閉じ込め、複数インスタンス同時検証（SIL）を可能にする。
- **`NQG-C06`（全戻り値検査）**: `NQG_NODISCARD` により `nqg_status_t` の無視をコンパイルエラー化する。
- **`NQG-C07`（外部データ無信用）**: 外部スクリプト・資産・テレメトリ値はすべて境界検証後に取り込む。

## Qt LGPLv3 ライセンス境界

- オープンソース版 Qt 6（LGPLv3）を使用する場合、極薄アダプタ（`src/qt_adapter/`）は Qt ライブラリと **動的リンク** し、組み込みイメージ・配布物でも relink 可能性と LGPLv3 ライセンス表記を維持する。
- `libnanai_qtgaka_core` は Qt 依存を一切持たない独立 C11 ライブラリとして保守する。
