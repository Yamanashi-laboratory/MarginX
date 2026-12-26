# MarginX 設計書

状態: 実装済み（2026-12-27）。文中の「現行」「旧版」は、書き直す前の実装を指す。

## 1. 方針

1つの実行ファイルのまま、内部を「ポート&アダプタ構成のモジュラーモノリス」に分ける。

守ること:

1. 計算できなかったときは、数値ではなくエラーを返す。
2. ユーザーの回路は、変更対象の値以外を1文字も変えない。
3. 同じ入力、設定、シードなら同じ結果を返す。
4. 計算の中核は、シミュレータなしでテストできる。

対象外: Web/GUI、分散実行、Windowsネイティブ対応（WSLは対象）、新しい最適化手法。

## 2. 構成

```text
include/marginx/ と src/ を次の単位に分ける

cli/       引数、対話メニュー、画面表示、終了コード
app/       ユースケース: check / margin / optimize
core/      circuit, judgement, margin, optimize(CMM, CGM), score
adapters/  josim, jsim, netlist の読み書き, 判定ファイル, 設定, レポート
support/   プロセス起動, 一時フォルダ, ワーカー
```

依存の向き:

- `cli → app → core`
- `adapters → core`（`core` のインターフェースを実装する）
- `app`、`adapters` → `support`
- 具体的なアダプタを選んで組み立てるのは `main` だけ
- `core` は `iostream`、`filesystem`、POSIX のヘッダーを使わない

CMake では層ごとにライブラリを分け、実行ファイル `MarginX` と `marginx_tests` から使う。`core` が `adapters` にリンクしないので、依存の逆流に気付きやすい。

## 3. 主要な型

### 回路

```cpp
struct TextSpan { std::size_t line, offset, length; };

struct Element {
    std::string name;
    ElementKind kind;              // 数値IDは廃止
    double nominal;                // ファイルに書かれた単位での値
    std::string unit;              // "pH", "uA", "megohm" など。表記を保持
    std::vector<TextSpan> value_at; // 値が書かれた位置。PWL では同じ振幅が複数回現れる
    bool fixed = false;            // *FIX
    int sync_group = 0;            // *SYN
    std::optional<double> min, max; // 素子と同じ単位
    std::optional<Shunt> shunt;    // *Bc= または *SHUNT=
};

struct Circuit {
    std::vector<std::string> lines; // 元のファイルそのまま
    std::vector<Element> elements;
};
using Values = std::vector<double>; // elements と同じ順序
```

出力時は `value_at` の範囲だけを新しい値に置き換える。電源波形、コメント、桁数が保たれ、3つある `make_cir*` は1つの `render(circuit, values)` になる。値は小数3桁に丸めない。

対象にできる電圧・電流源は、DC か、0以外の値が1種類だけの PWL に限る。それ以外は入力エラーにする。

### シミュレータ

```cpp
struct SimulationFailure { FailureKind kind; std::string detail; };
// NotFound / Exited / TimedOut / BadOutput
using SimulationResult = std::variant<Waveforms, SimulationFailure>;

class Simulator {
public:
    virtual ~Simulator() = default;
    // 複数スレッドから同時に呼べること
    virtual SimulationResult run(const Circuit&, const Values&) const = 0;
};
```

| 実装 | 役割 |
|---|---|
| `JosimSimulator` | カンマ区切り、ヘッダーありの出力を読む |
| `JsimSimulator` | `.print` の名前変換と、空白区切り、ヘッダーなしの出力を担当 |
| `FakeSimulator` | テスト用。決めた範囲だけ「動作OK」を返す |

シェルは使わず、引数配列でプロセスを起動する。実行ごとに専用の一時フォルダを作り、その中だけを削除する。タイムアウトを設ける。

### 判定

```cpp
using Verdict = std::variant<Pass, Violation>; // Violation は素子と時間帯を持つ
Verdict judge(const Waveforms&, const JudgementSpec&);
```

「動作NG」は正常な計算結果、「実行失敗」はエラーとして区別する。判定規則は現行と同じで、時間帯の最初の値から見て、しきい値を反対側へ越えればOKとする。

現行どおり `.print` と判定ファイルは順番で対応させる。ただし、数が合わなければエラー、名前が合わなければ警告にする。

### マージンと最適化

```cpp
struct Bound  { double value, percent; bool reached_search_limit; };
struct Margin { Bound lower, upper; };

using Operates = std::function<bool(const Values&)>;
Margin find_margin(const Circuit&, ElementId, MarginMethod, bool sync, const Operates&);

struct Sample { Values values; bool passed; };
Values draw_sample(const Circuit&, double sigma, uint64_t seed, uint32_t iteration, uint32_t index);
Values cgm_update(const Circuit&, const std::vector<Sample>&, double failure_weight);
```

- 探索の前に元の回路を1回判定し、NGなら探索せずに終わる。
- 探索上限（±100%）まで動いた場合は、その旨を結果に残す。
- `sync` は引数にして、`calc_margin_syn` の複製をなくす。
- CGMの更新式は、サンプルを受け取って新しい値を返すだけの関数にする。

## 4. 並列処理

`fork` と共有メモリの代わりに、CPU数を上限とするワーカースレッドで `Simulator::run` を呼ぶ（`--jobs` で変更可）。

- 各タスクは自分の結果欄だけに書き、集計は全タスクの終了後に1スレッドで行う。
- 実行失敗が1件でもあれば残りを中止し、最初のエラーを返す。
- 乱数は `(seed, 反復番号, サンプル番号)` から作る。スレッドの実行順に左右されない。
- 使ったシードは必ず結果に記録する。

## 5. CLI と設定

```text
MarginX check    ex02
MarginX margin   ex02 [--method bisect|step] [--sync]
MarginX optimize ex02 --method cmm|cgm [--score critical=1,bias=2]
共通: --simulator josim|jsim  --judge FILE  --output NAME
      --jobs N  --seed N  --timeout SEC  --details  --figure
```

- サブコマンドがなければ、従来の対話メニューを出す（番号をパイプで渡してもよい）。既存の `-d -f -o -j` も残す。
- 設定の優先順位: 引数 > 環境変数（`MARGINX_JOSIM` など） > 設定ファイル（`~/.config/marginx/config`） > 既定値。
- `-s` はヘッダーではなく設定ファイルを書き換える。再ビルドは不要になる。
- 結果は標準出力、進捗とエラーは標準エラーに出す。

| 終了コード | 意味 |
|---|---|
| 0 | 完了 |
| 1 | 元の回路が判定NG |
| 2 | 引数の誤り |
| 3 | 回路・判定・設定ファイルの誤り |
| 4 | シミュレータの実行失敗 |
| 130 | Ctrl-C による中断 |

## 6. 現行からの対応

| 現行 | 移行先 |
|---|---|
| `read_file/*` | `adapters/netlist`、`adapters/judgement_file` |
| `convert_jsim`、`judgement/read*Data` | `adapters/josim`、`adapters/jsim` |
| `judgement/judge_operation*` | `core/judgement` |
| `make_circuitfile/*` | `adapters/netlist` の `render` |
| `calc_margin*`、`synchro` | `core/margin` |
| `optimize_CGM*`、`rand_*`、`critical_*`、`score/*` | `core/optimize`、`core/score` |
| `output/*`、`display/*`、`menu/*`、`setup/*` | `cli`、`adapters/report`、`adapters/config` |
| `misc/delete` | 廃止（一時フォルダの自動削除） |
| `search/*`、`opt_ele`、`rand_global`、`setup_python_path`、`Margin_low_jsim_seq` | どこからも使われていなかったため削除 |

逐次版CGM（メニュー7）は `--jobs 1` に統合する。停止条件と、歩留まり60ちょうどの扱いは、旧版の並列版（メニュー6）に揃えた。

メニュー4は「binary search with synchro」と表示されるが、実装は桁ごとの刻み探索である。新しいCLIでは `--method step --sync` に当たる。

## 7. 計算結果が変わる決定

3点とも提案どおりに決まり、実装した。

### D1. シャント抵抗

`*Bc=` や `*SHUNT=` があると、現行は判定だけの場合でも抵抗値を計算し直す。付属の `test_JTL.cir` では次のように変わる。

| | ファイルの記述 | 実際に計算される回路 |
|---|---|---|
| RS1、RS2の値 | 5.23Ω | 3.435Ω |
| RS2の接続先 | 3 – 7 | 6 – 8（直前のJJに合わせる） |

計算には固定値（容量0.064、R0=100）を使い、このファイルの `.model`（cap=0.07pF、r0=160）は見ていない。

**提案:** 元の回路の計算ではファイルの値を使い、最適化でJJの面積を変えたときだけ計算し直す。定数は `.model` から読む。ファイルの値と計算値が食い違えば警告する。マージン測定中はシャント抵抗を固定する（旧版は同期ありの測定だけ計算し直していた）。

`.model` の `r0` は単位面積あたりの値なので、接合抵抗は `r0 / 面積` とする。

### D2. 電流・電圧の既定範囲

現行は単位を無視した ±10 なので、280uA が 10uA 以下に制限される。

**提案:** 既定では制限なしとし、`*IMIN` などが書かれた場合だけ、素子と同じ単位で制限する。

他の素子の既定範囲は残す。ただし元の値が範囲の外にある素子には適用せず、警告する。

### D3. CGM の `lambda`

現行は整数除算のため、成功が1回以上あれば必ず 0 になり、失敗サンプルの項が効かない。

**提案:** 初期値は現行と同じ 0 とし、`--cgm-failure-weight` で本来の式も選べるようにする。複数の回路で比べてから既定値を決める。

## 8. テスト

| 種類 | 内容 | JoSIM |
|---|---|---|
| 単体 | 判定、単位、探索、CGM更新、スコア | 不要 |
| 往復 | 回路を読んでそのまま書くと、元と完全に一致する | 不要 |
| 契約 | 各 `Simulator` が、コマンドなし・異常終了・空出力を正しい失敗として返す | 偽コマンド |
| 回帰 | `test_JTL` のマージンが基準値の許容範囲に入る | 必要 |
| 再現性 | 同じシードで `--jobs 1` と `--jobs 8` の結果が一致する | 不要 |

## 9. 旧版との違い

D1〜D3のほかに、次の点が変わった。

| 項目 | 旧版 | 新版 |
|---|---|---|
| 最適化の結果 | 元の回路より悪くなっても出力する | 元の回路も候補に入れ、最も評価の高いものを出力する |
| CMMで動作しなくなった場合 | そのまま続ける | 1つ前の回路で止める |
| CMMの最初のマージン測定 | 刻み探索 | 二分探索 |
| `*FIX` と `*SYN` の両方がある素子 | 最適化のサンプルでは値が動く | 動かさない |
| `*VMIN` などと `*IMIN` など | 電圧と電流が逆に適用される | 正しく適用する |
| コンデンサ | 抵抗として扱う | コンデンサとして扱う |
| `*calc` | 正しく動作しない | シャント抵抗を対象に加える |
| 判定だけの実行 | `_out.cir` を書く | 書かない |
| 出力回路の `.FILE` | `CIRCUIT<番号>.CSV` に変わる | 元の名前のまま |
| `yield.csv`、`param.csv` | 書く | 書かない（歩留まりは進捗に表示） |
| `result.csv` | `-f` のとき削除する | 残す |

同期グループのサンプルは、旧版と同じく、グループの素子数だけ乱数を掛け合わせる。素子数が多いほど、ばらつきが大きくなる。

## 10. 旧版との比較

`tests/data/jtl_legacy.cir`（旧版が `test_JTL` の代わりに計算していた回路）で比べた。JoSIM 2.6.9、WSL。

| 条件 | 結果 |
|---|---|
| JoSIM、二分探索 | 一致 |
| JoSIM、刻み探索 | 一致 |
| JoSIM、刻み探索、同期あり | B01、B02が最大0.2ポイント違う。`*Bc=` を外すと一致（D1） |
| JSIM、二分探索 | B02の上限が94.24%から94.53%に変わる。限界付近でOKとNGが細かく入れ替わるため、値の丸め方の違いで境界が動く |

上限または下限まで動作する素子は、旧版が ±99.90〜99.96%、新版が +100% / -99.90% と表示する。
