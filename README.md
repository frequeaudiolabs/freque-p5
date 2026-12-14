# Prophet-5 mini（VST3 / AU プラグイン）

Prophet-5 Rev4 のエンジン（Melodee）を、fm1-dock と同じ C言語のコードのまま DAW用プラグインにしたものです。
HTML版（prophet-5-mini.html）と同じ音・同じsyxが使えます。

## できること
- シンセ音源（MIDIを受けて鳴る）。5声（本物）／8声（切替）、ユニゾン、ベンド、モジュレーション、サスティン、アフタータッチ
- つまみ57個がぜんぶDAWのオートメーションに出る（Prophet-5の音色の項目そのもの）
- Prophet-5 Rev4 の .syx を読み込み（Load .syx）、一覧から選ぶ。いまの音を .syx で保存（Save .syx）
- 音色はDAWのプロジェクトに保存される（開き直しても同じ音）

## Macで使う手順（Xcode不要。GitHubが作ってくれます）
1. このフォルダを、自分のGitHubに新しいリポジトリとして上げる（`JUCE` フォルダは上げなくてOK。`.gitignore` 済み）
2. リポジトリの「Actions」→「build」→「Run workflow」。10〜20分で終わります
3. 終わったら「Artifacts」から `Prophet-5-mini-mac` をダウンロードして展開
4. `Prophet-5 mini.vst3` を `~/Library/Audio/Plug-Ins/VST3/`、`Prophet-5 mini.component` を `~/Library/Audio/Plug-Ins/Components/` に入れる
5. ターミナルで1回だけ（ダウンロードした印を外す）:
   `xattr -cr "~/Library/Audio/Plug-Ins/VST3/Prophet-5 mini.vst3" "~/Library/Audio/Plug-Ins/Components/Prophet-5 mini.component"`
6. DAWで「プラグインを再スキャン」。macOS 10.13 以上、Apple Silicon / Intel 両対応です

自分でビルドするなら: `cmake -S . -B build -G Xcode -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"` のあと `cmake --build build --config Release --target Prophet5Mini_VST3 Prophet5Mini_AU`

## 作りの要点
- `third_party/` … fm1-dock（modules/prophet）の Cコード。**数字は一切変えていません**。マイコン用の置き場指定（`.ram_text`）を外し、乱数のたねを関数の外に出しただけ
- `Source/P5Core.c` … Cエンジンの入口。Cの中が「static変数だらけで1個しか動かせない」ので、同じコードを **16回別々にコンパイル**して、プラグイン1つにつき1つの「枠」を渡します（同時に16個まで。使い始めるとき枠の状態を全部ゼロに戻します）
- `Source/PluginProcessor.*` … MIDI→エンジン、つまみ→エンジン、44.1kHz→DAWの周波数への変換（エンジンは44.1kHz固定。同じ周波数のときは変換なし）
- `Source/PluginEditor.*` … 画面
- `tests/ProcTest.cpp` … 画面なしの試験（下）

## 試験の結果（Linux）
- 44.1kHzで、本物のC版の整数出力と **1サンプルも違わず一致**
- プラグインを複数立ち上げても音が混ざらない／保存→復元で同じ音／48k・96kHzで動く
- ファクトリー200音を読んで、すべて鳴る（音割れなし）

## ライセンス
GPL-3.0（Melodee・fm1-dock・JUCE と同じ）。Sequential社のファクトリー音色は入っていません。
