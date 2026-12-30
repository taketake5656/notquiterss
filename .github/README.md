# NotQuiteRSS 日本語版フォーク

[![Windows](https://github.com/taketake5656/notquiterss/actions/workflows/windows.yml/badge.svg?branch=jp)](https://github.com/taketake5656/notquiterss/actions/workflows/windows.yml?query=branch%3Ajp)

Windows 11向けの、日本語で使えるRSS／Atomリーダです。
[NotQuiteRSS](https://github.com/birdie-github/notquiterss)を日本語化し、見た目と操作感を元の[QuiteRSS](https://github.com/QuiteRSS/quiterss)に近づけ、独自の機能を加えています。

個人が自分用に作っている**非公式のフォーク**です。本家とは別に開発しているので、このフォークの不具合を本家に報告しないでください。

**[入手方法](#入手方法) · [使い始める](#使い始める) · [変更履歴](../docs/ja/CHANGELOG.md) · [不具合の報告](https://github.com/taketake5656/notquiterss/issues) · [本家のREADME（英語）](../README.md)**

## 本家との違い

### 日本語と見た目

- メニュー、設定、エラー文などを日本語で表示します。
- メニューバーとメインツールバーを最初から表示し、アイコンの既定を「クラシック」にしています。
- 日時の既定の表記は `2026/12/30 23:59` の形式です。
- 画面全体のフォントを、設定の「外観」で変えられます。

### QuiteRSSからの移行

- フィード、ニュース、既読、ラベル、フィルタ、設定をまとめて移行できます。
- 元のQuiteRSSのデータは読み取るだけで、書き換えません。

### 確認画面のあるフィード

- Cloudflareなどの確認画面で止められるフィードを、認証用ブラウザ（WebView2）で取得できます。
- 認証は利用者が自分で行います。**認証を自動で突破する機能はありません。**
- もう一度認証が必要になったら知らせます。

### 記事の全文取得

- 抜粋だけを配信するフィードでも、記事ページから本文を取得して表示できます。
- フィードごとに設定でき、記事ごとに抜粋と全文を切り替えられます。
- サイトの作りによっては、本文を正しく取り出せないことや、余分な部分が残ることがあります。

### 重複したニュースのまとめ

- 同じURLのニュースを、一覧で1行にまとめます。ニュースは削除しません。
- 既読と削除は、まとめたニュースに連動します。

### 記事の表示

- 記事が指定した文字色、背景色、枠、中央揃えなどを表示します。
- 遅延読み込みの画像も表示します。
- 指定したドメインの画像を読み込まないようにできます。広告の配信に使われるドメインを、いくつか初めから登録しています。

細かな変更は[変更履歴](../docs/ja/CHANGELOG.md)を見てください。

## 動作環境

- Windows 11（64ビット）
- x86-64-v2に対応したCPU
- WebView2ランタイム（認証用ブラウザを使う場合。Windows 11には通常、最初から入っています）

LinuxとmacOS、ほかのWindowsでは動作を確認していません。これらの環境では[本家の配布版](https://github.com/birdie-github/notquiterss/releases)を使ってください。

## 入手方法

[Releases](https://github.com/taketake5656/notquiterss/releases)での配布は、まだ行っていません。今は次のどちらかで入手します。

### 自動ビルドを使う

GitHubへのログインが必要です。保存期間は14日です。

1. [`jp` ブランチのビルド一覧](https://github.com/taketake5656/notquiterss/actions/workflows/windows.yml?query=branch%3Ajp)で、成功した最新のビルドを開きます。
2. 「Artifacts」から `NotQuiteRSS-Windows-…` をダウンロードします。
3. 書き込みできるフォルダに展開します。
4. `notquiterss.exe` と同じフォルダに、`portable.dat` という名前の空のファイルを作ります。
5. `notquiterss.exe` を起動します。

`portable.dat` があると、フィードと設定が同じフォルダに保存されます（ポータブル構成）。ない場合は、本家の通常版と同じ場所を使います。本家も使っている場合は、データが混ざらないように、必ずポータブル構成にしてください。

### 自分でビルドする

[INSTALL.md](../INSTALL.md)（英語）の「Windows x64 (Qt 6, MinGW)」の手順に従い、`jp` ブランチをビルドします。

## 使い始める

| したいこと | 操作 |
|---|---|
| QuiteRSSから移行する | 「ファイル」→「QuiteRSSから移行...」 |
| 確認画面のあるフィードを取得する | フィードを右クリック →「ブラウザで認証...」 |
| フィードを全文で表示する | フィードのプロパティの「表示」で「全文」を選ぶ |
| 複数のフィードをまとめて設定する | 「ツール」→「フィードの一括設定...」 |
| この記事だけ全文と抜粋を切り替える | ニュースのツールバーの「全文表示」 |
| 重複のまとめをやめる | 「表示」→「重複したニュースをまとめる」をオフにする |

QuiteRSSから移行すると、今のNotQuiteRSSのデータは置き換わります。**先にバックアップを作ってください。** 保存済みのパスワード、Cookie、フォント、色、日時の表記は移行しません。

## プライバシー

- テレメトリ、利用状況の収集、アプリ自体の広告はありません。
- フィード、ニュース、設定は、お使いのPCの中に保存します。
- フィード、画像、記事ページは、配信元のサイトから直接取得します。そのため、配信元には接続の記録が残ります。
- 全文を取得するフィードでは、記事ページにも接続します。初めはすべてのフィードでオフです。
- 認証用ブラウザのCookieなどのデータは、設定の「ネットワーク」から消去できます。
- 更新の確認では、このフォークのReleasesに接続します。設定で止められます。

## ブランチ

| ブランチ | 内容 |
|---|---|
| `jp` | 日本語版の開発の本線 |
| `master` | 本家と同じ内容。独自の変更は入れない |

独自の処理は主に `src/jp/` にあり、既存のファイルに足した箇所には `// JP:` を付けています。

## 不具合の報告

このフォークの不具合は、[Issues](https://github.com/taketake5656/notquiterss/issues)に報告してください。使っているビルド、再現の手順、期待した動作を書いてもらえると助かります。フィードのURLにパスワードやトークンが含まれる場合は、消してから貼ってください。

## 詳しい説明（本家の文書、英語）

- [バックアップと復元](../docs/BACKUPS.md)
- [フィードの設定](../docs/FEED_SETTINGS.md)と[フィードのエラー](../docs/FEED_ERRORS.md)
- [記事の表示](../docs/ARTICLE_VIEW.md)と[テーマ](../resources/external/themes/README.md)
- [Cookie](../docs/COOKIES.md)と[ネットワークの方針](../docs/NETWORK_POLICY.md)
- [グローバルショートカット](../docs/GLOBAL_SHORTCUTS.md)と[ログ、問題の調べ方](../docs/LOGGING.md)

## 謝辞とライセンス

このフォークは、[QuiteRSS](https://github.com/QuiteRSS/quiterss)と[NotQuiteRSS](https://github.com/birdie-github/notquiterss)の成果の上に成り立っています。日本語訳の一部は、QuiteRSSの日本語訳を基にしています。[作者](../AUTHORS)と[支援者](../SUPPORTERS)の一覧も見てください。

© 2011–2020 QuiteRSS Project<br>
© 2026 Artem S. Tashkinov and LLMs

[GNU General Public License](../COPYING)で配布しています。
