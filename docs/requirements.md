# Requirements & Traceability (`nanai-qtgaka`)

| Req ID | 要件 | 実装モジュール | 検証テスト |
| :--- | :--- | :--- | :--- |
| `REQ-NQG-001` | コアは実行中に動的メモリ確保を行わず、呼び出し側提供の固定バッファのみで初期化・動作すること | `src/core/core.c` | `tests/test_wcet_budget.c` |
| `REQ-NQG-002` | 引数不正・メモリ不足時に未定義動作を起こさず `NQG_ERR_*` を返し安全状態を保つこと | `src/core/core.c` | `tests/test_fsm.c` |
| `REQ-NQG-003` | 状態遷移は `UNINIT -> IDLE -> RUNNING <-> DEGRADED_SAFE -> SHUTDOWN` の明示的 FSM に従うこと | `src/core/core.c` | `tests/test_fsm.c` |
| `REQ-NQG-004` | 1 ティック内の入力消化・トークン評価は `NQG_MAX_EVENTS_PER_TICK` / `NQG_MAX_TOKENS_PER_TICK` で厳格に有界であること | `src/core/core.c`, `src/core/sakurascript.c` | `tests/test_wcet_budget.c` |
| `REQ-NQG-005` | さくらスクリプト解析は長さ付きスライスで境界検証し、破損・途中切れ入力でもクラッシュせず安全処理すること | `src/core/sakurascript.c` | `tests/test_sakurascript.c` |
| `REQ-NQG-006` | テレメトリ入力は読取専用スナップショットとし、連続異常値でもレートリミットにより SHIORI 発火を抑制すること | `src/core/core.c` | `tests/test_wcet_budget.c` |
| `REQ-NQG-007` | SHIORI 連続エラーまたは予算超過時は `NQG_STATE_DEGRADED_SAFE` へ遷移し、`NQG_DRAW_CLEAR_SAFE` を出力すること | `src/core/core.c` | `tests/test_fsm.c` |
| `REQ-NQG-008` | C コアは Qt へ一切依存せず、純 C11（`-Werror -Wpedantic -Wconversion`）で単体ビルド・検証できること | `CMakeLists.txt`, `include/nanai_qtgaka/core.h` | CMake + CTest + `clang-tidy` |
