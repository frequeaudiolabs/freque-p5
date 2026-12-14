# Freque-p5 — 使っているもの（著作権とライセンス）

Freque-p5 は Freque Audio Labs が作った、Prophet-5 風のシンセ・プラグインです。
下のソフトウェアを含むため、**ソースコードを公開**し、GPL-3.0（`LICENSE`）と AGPL-3.0（JUCE）の条件に従って配ります。

- **Melodee** — Prophet-5 Rev4 の音のエンジン（Kerem Kilic / Ellic Studio）。GPL-3.0-only。
  `third_party/melodee/` に入っています。中身の計算は変更していません。マイコン用の置き場の指定（`section`）だけを外しています。
- **fm1-dock** — 声の割り当てと出力段（Joakim Eriksson）。GPL-3.0-only。
  `third_party/p5core_body.c` は、その `modules/prophet/prophet_module.c` から取り出したものです。
  変更点: マイコン用の部分を外し、状態を元に戻せるように乱数のたねの置き場を関数の外に出しました。
  元のリポジトリ: https://github.com/joakimeriksson/fm1-dock
- **JUCE 8** — プラグインの枠組み。AGPL-3.0 と商用ライセンスの二本立て。ここでは AGPL-3.0 で使っています。
  https://juce.com
- Sequential 社のファクトリー音色は **入っていません**。お持ちの .syx を「Load .syx」で読み込んで使います。
- 「Prophet」は Sequential 社の商標です。このプラグインは Sequential 社とは関係がありません（互換のsyx形式を読み書きするだけです）。

（法律の専門家による確認はしていません。商用で配るときは、ご自身で確認してください。）
