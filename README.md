# EIDOLON // SEVER — Custom DirectX 12 Game Framework

**C++20 / DirectX 12** でゼロから構築した、3D ハイスピードアクションゲーム開発向けの自作ゲームエンジン＆フレームワーク、およびその上で動作するアクションゲーム **『EIDOLON // SEVER』** のプロジェクトリポジトリです。

描画・アニメーション・AI・ナビゲーション・サウンド・データ駆動基盤から、ゲーム実行中にシームレスに呼び出せる **統合インゲームエディタ** までを一貫して設計・実装しています。

---

## 目次

1. [このフレームワークについて（設計思想と特徴）](#このフレームワークについて設計思想と特徴)
2. [アーキテクチャ構成](#アーキテクチャ構成)
3. [主要エンジン機能](#主要エンジン機能)
4. [統合エディタ（Integrated Editor）](#統合エディタintegrated-editor)
5. [ゲーム概要：EIDOLON // SEVER](#ゲーム概要eidolon--sever)
6. [ゲームの操作方法（全操作一覧）](#ゲームの操作方法全操作一覧)
7. [エディタ・デバッグ操作一覧](#エディタデバッグ操作一覧)
8. [ビルド・実行方法](#ビルド実行方法)
9. [使用ライブラリ・技術スタック](#使用ライブラリ技術スタック)

---

## このフレームワークについて（設計思想と特徴）

### 1. 明確な 4 層レイヤー構造
基盤（`System`）・汎用エンジン機能（`Engine`）・開発ツール（`Editor`）・ゲーム固有ロジック（`Application`）を明確に分離しています。`Shipping` ビルド時にはプリプロセッサ（`WITH_EDITOR` / `ENABLE_PROFILER`）によってエディタやプロファイラを完全に除外し、クリーンな配布用バイナリを生成できます。

### 2. 「触りながら作れる」データ駆動 & ホットリロード
キャラクター性能、武器パラメータ、コンボルート、攻撃判定・VFX・SE のフレームタイムライン、AI の StateTree、ステージ構成、カメラや戦闘バランスに至るまで JSON で外部化しています。実行中に **`F8`** キーひとつ（またはファイル更新検知）で設定・マスターデータ・VFX を即座にホットリロードでき、再ビルドなしで手触りを追い込めます。

### 3. アクションゲーム特化の表現力と手触り
PBR + シャドウマップ + HDR ポストプロセスを土台に、残像（Ghost Trail）、空間斬撃（Spatial Rift）、武器軌跡（Weapon Trail）、電撃アーク（Arc Bolt）、ナノスーツ発光シェル（Aura Shell）、六角バリア（Hex Barrier）など **16 種類以上の専用カスタムレンダーパス** をパイプラインに組み込んでいます。さらに、入力バッファ・ヒットストップ・スローモーション・動的 FOV・カメラロールキックを組み合わせた戦闘演出基盤を備えています。

### 4. ゲームと地続きの統合エディタ
`Debug` / `Release` ビルドでは、プレイ中いつでも **`Tab`** キーでゲーム画面の上に統合エディタを展開し、ヒットボックスの可視化、1フレーム送り（`F6`）、フリーカメラ離脱（`F7`）、タイムラインや VFX のリアルタイム編集を行えます。

---

## アーキテクチャ構成

```text
Project/
├── Assets/
│   ├── Art/        # キャラクター・武器・環境・UI・VFX アセット (glTF 等)
│   ├── Audio/      # BGM / SE
│   ├── Data/       # ステージ・キャラクター・AI(StateTree)・タイムライン・各種 JSON 設定
│   ├── Shaders/    # HLSL シェーダー (Surface / PostProcess / VFX / UI / System)
│   └── VFX/        # マルチレイヤーパーティクル定義 JSON
├── Src/
│   ├── System/     # 最下層基盤 (Core / Platform / RHI / Serialization)
│   ├── Engine/     # エンジン機能 (Rendering / Animation / AI / Physics / Audio / Scene / Data / UI)
│   ├── Editor/     # ImGui Docking 統合エディタ & 12 種の専用パネル
│   └── Application/# 『EIDOLON // SEVER』ゲーム本体 (Player / Enemy / Combat / Stage / HUD)
├── ThirdParty/     # 外部ライブラリ
└── UserData/       # ユーザー設定・キーコンフィグ・セーブデータ・ログ・クラッシュダンプ
```

---

## 主要エンジン機能

### System 層（低レベル基盤・RHI）
- **DirectX 12 RHI**：`GraphicsDevice` / `DescriptorHeap` / `GpuBuffer` / `TextureLoader` / DXC による `ShaderCompiler`、D3D12MemoryAllocator による GPU メモリ管理
- **マルチスレッド基盤**：優先度付き `JobSystem` による並列アニメーション評価およびアセットの非同期並列プリロード（`MeshPreloader`）
- **プラットフォーム & 入力**：Win32 Raw Input 対応 `InputDevice`（カーソルロック / クリップ管理、アクションバインド抽象化、Per-Monitor DPI V2 対応）
- **診断・安定性**：`Profiler`（スコープ計測）、`Logger`、`CrashHandler`（ミニダンプ自動出力）

### Engine 層（レンダリング・AI・アニメーション・サウンド）
- **レンダリングパイプライン（`RenderPipeline`）**
  - スキニング対応 3D 描画、フラスタムカリング、動的トランジェントポイントライト（攻撃ヒットや爆発時に周囲の床・壁を瞬間照射）
  - **2048×2048 シャドウマップ**、アウトライン描画、プロシージャルスカイドーム
  - **HDR ポストプロセス（`PostProcessPipeline`）**：`R16G16B16A16_FLOAT` HDR バッファ、ハーフ解像度ガウシアンブルーム、ACES トーンマッピング、FXAA、選択的彩度制御、色収差、ビネット、ラジアルスピードブラー
  - **専用 VFX / 演出レンダーパス**：`ParticlePass` / `TrailPass` / `GhostTrailPass` / `ArcBoltPass` / `SpatialRiftPass` / `AuraShellPass` / `GroundFissurePass` / `HexBarrierPass` / `HoloRingPass` / `ParticleFormationPass` / `VoxelVortexPass` / `SkyDomePass` / `OutlinePass` / `TitleCorePass` / `ResultOverlayPass` / `DebugPass`
- **アニメーション & アクション基盤**
  - glTF からのスケルトン・アニメーション読込、クロスフェード補間、ボーンアタッチ（武器追従）
  - フレーム単位で **攻撃判定（HitBox）・武器軌跡・VFX・SE・キャンセル窓・踏み込み移動** を制御する `AnimationNotifySystem` とタイムライン定義
- **AI & ナビゲーション**
  - データ駆動型 **StateTree**（`StateTreeAsset` / `Runner` / `Conditions` / `Tasks`）による敵の思考制御
  - **Recast & Detour** 統合による非同期 NavMesh ベイク、`.navmesh` キャッシュ保存・読込、経路探索とデバッグ可視化
- **物理・コリジョン & カメラ**
  - 地面高さサンプリング・スナップ、移動衝突解決、OBB/カプセルによる戦闘ヒット判定、壁めり込みを防ぐスプリングアームカメラ衝突回避
- **オーディオ（XAudio2）**
  - 3D 立体音響、空間環境リバーブ（廃墟都市 / アストラル空間の自動切替）、ポーズ・ULT・スローモーション連動の BGM ダッキング＆スロー音響制御

---

## 統合エディタ（Integrated Editor）

`Debug` / `Release` ビルドで利用できる Dear ImGui（Docking 対応）＋ ImGuizmo ベースの統合開発環境です。作業目的に応じた **4 つのワークスペース** と **12 種類のパネル** を備えています。

### 4 つのワークスペースプリセット
1. **ステージ制作（Level Design）**：シーン配置・ギズモ編集・NavMesh ベイク
2. **アクション・戦闘（Action Studio）**：キャラクター・武器・コンボ・攻撃フレーム調整
3. **実験室（Test Lab）**：訓練用デコイや単体エネミー隔離テストによる挙動検証
4. **VFX・見た目（VFX Lab）**：パーティクルやエフェクトのリアルタイムプレビュー・調整

### 搭載パネル一覧
- **Hierarchy / Inspector**：エンティティ階層管理と各種コンポーネント編集
- **Asset Browser**：プロジェクト内アセットの参照
- **Action Studio / Action Timeline**：攻撃判定・キャンセル窓・VFX/SE 通知のタイムライン編集
- **StateTree Editor**：敵 AI の StateTree 構造の確認・編集
- **VFX Editor**：マルチレイヤーパーティクルの編集・タイムスケール検証
- **Navigation Panel**：Recast NavMesh のベイク・保存・デバッグ描画切替
- **Test Lab Panel**：単体エネミー検証、無敵（God Mode）、タイムスケール、ヒットボックス可視化
- **Player Controls Panel**：キーバインド・カメラ感度の編集＆保存
- **Profiler / Data Diagnostics**：フレーム計測と JSON データ整合性チェック

---

## ゲーム概要：EIDOLON // SEVER

フレームワーク上で動作する、ハイスピード 3D スタイリッシュアクションゲームです。

### 搭載ステージ / モード
- **Tutorial — Combat Protocol**：全 7 ステップの戦闘プロトコルを通して基本動作・回避・カウンター・構え切替などを習得する訓練ステージ
- **Stage 1 — Ruined City**：3 つの封鎖エリアを突破するメインステージ（ミュータント群 `Cat` → 重装甲 `Crab` → 双子ボス `AlphaCat & OmegaCat`）
- **EX Stage — Abyss Core**：クリア後に解放される高難度ボス戦。浮遊する巨大フォーメーションボス **`AstralTitan`** の武装を破壊し、シールドを割って墜落したコアへ大ダメージを叩き込む特殊バトル

### 戦闘システムの特徴
- **2 つの武器スタイル（構え）と切替斬り**
  - **重撃の構え（HEAVY）**：高威力・広リーチ・体幹（Poise）削り強化・被ダメージ -15%
  - **連撃の構え（SPEED）**：高速連撃・ULT ゲージ回収効率大幅アップ・被ダメージ +35%（ハイリスク・ハイリターン）
  - 攻撃のキャンセルタイミング中に構えを切り替えると、残像を伴う **SWITCH SLASH（切替斬り）** へ派生します。
- **ジャスト回避 & フラッシュカウンター**
  - 敵の攻撃直前に回避を合わせると **JUST DODGE!** が発動（一時スローモーション、無敵付与、HP 微回復、回避チャージ +1、ULT ゲージ大幅増加）。
  - 直後の猶予時間内に攻撃を入力すると、敵へ瞬時に間合いを詰めて高火力斬撃を放つ **FLASH COUNTER!** が発動します。
- **スタイルランク & バトルスコア評価**
  - コンボ継続でスタイルランク（`D` → `C` → `B` → `A` → `S`）が上昇。`A`（18 Hits+）・`S`（30 Hits+）到達時は攻撃力・ULT 回収率・斬撃エフェクトが強化されます。
  - ステージクリア時にはクリアタイム・被弾数・ジャスト回避・体幹破壊・カウンター・最大コンボから総合ランク（`S` / `A` / `B` / `C`）を判定し、自己ベストを記録します。

---

## ゲームの操作方法（全操作一覧）

> 操作は **キーボード＆マウス** に対応しています。ポーズメニューまたは設定画面（`Assets/Data/Config/player_controls.json`）から主要キーのカスタマイズ、カメラ感度・X/Y 軸反転・自動ロックオン切替の設定が可能です。

### 基本移動・カメラ操作
| 操作 | デフォルト入力 | 説明 |
| :--- | :--- | :--- |
| **移動** | `W` `A` `S` `D` | カメラの向きを基準に 360° 移動 |
| **視点操作** | `マウス移動` | プレイ中はカーソルロックによる自由視点回転（※カーソル未ロック時は `右ドラッグ` で回転） |
| **カメラズーム** | `マウスホイール` | カメラ距離の調整（ロックオン非使用時） |
| **スプリント** | `左 Shift`（長押し） | 高速ダッシュ移動（回避後に移動入力を続けても移行） |
| **ジャンプ** | `Space` | ジャンプ（攻撃後のキャンセルジャンプ可） |
| **一時カーソル解放** | `Alt`（長押し） | 押している間だけ OS カーソルロックを解除 |

### 戦闘アクション
| 操作 | デフォルト入力 | 説明 |
| :--- | :--- | :--- |
| **通常攻撃 / 4段コンボ** | `左クリック (LMB)` / `J` | 連続入力で最大 4 段コンボ（入力バッファ対応） |
| **回避 / ステップ** | `左 Shift` / `C` / `右クリック (RMB)` | 無敵時間付き高速回避（最大 2 チャージ・自動回復）。空中では **エアダッシュ**、ロックオン中の後方入力で **バックステップ** に変化（※未ロック＆非ロックオン時は右クリック短押しタップで発動） |
| **ダッシュ攻撃** | 回避直後に `左クリック` / `J` | 踏み込みながら素早く斬り込む **DASH SLASH** |
| **落下攻撃** | ジャンプ中に `左クリック` / `J` | 急降下して着地時に広範囲衝撃波を放つ **PLUNGE SLASH**（クールダウンあり） |
| **ジャスト回避** | 敵攻撃の直前に回避入力 | **JUST DODGE!** 発動（スローモーション・HP 微回復・ULT 大幅増加・回避チャージ回復） |
| **フラッシュカウンター** | ジャスト回避直後に `左クリック` / `J` | 敵へ高速ワープして放つ無敵付き高火力反撃 **FLASH COUNTER!** |
| **構え切替：重撃** | `1` | **重撃の構え（HEAVY）** へ切替（高威力・体幹削り↑・被ダメ -15%） |
| **構え切替：連撃** | `2` | **連撃の構え（SPEED）** へ切替（高速連撃・ULT 回収↑・被ダメ +35%） |
| **切替斬り** | 攻撃キャンセル窓中に `1` or `2` | 構えを切り替えながら派生する特殊追撃 **SWITCH SLASH!** |
| **アルティメット** | `R` | ULT ゲージ 100% 時に発動（無敵突進連撃＋フィニッシュ雷撃） |
| **ロックオン ON / OFF** | `中クリック (MMB)` / `F` / `Q` | 敵をロックオン（カメラ追従＆ターゲットリング表示） |
| **ターゲット切替** | ロックオン中に `マウスホイール` / `Z` / `X` | ロックオン対象を別の敵へ切り替え |
| **イントロ演出スキップ** | 移動 / `Space` / `Shift` / `Q` / `左クリック` | 開始時の立ち上がりイントロ演出をスキップ |

### メニュー・画面遷移
| 画面 | 操作 | 説明 |
| :--- | :--- | :--- |
| **タイトル画面** | `Enter` / `Space` | ゲーム開始 |
| **タイトル画面** | `X` | EX ステージ開始（※EX ステージ解放時のみ） |
| **プレイ中** | `Esc` | ポーズメニューの開閉（設定画面表示中は設定を保存して閉じる） |
| **リザルト画面** | `R` | バトルをリトライ |
| **リザルト画面** | `T` | タイトル画面へ戻る |

---

## エディタ・デバッグ操作一覧

> 以下のショートカットは `Debug` / `Release` ビルド（`WITH_EDITOR=1`）で利用できます。

| キー | 機能 |
| :--- | :--- |
| `Tab` | ゲーム画面 ⇔ 統合エディタオーバーレイのシームレス切替 |
| `Esc` | 開いているインゲームエディタオーバーレイを閉じる |
| `F8` | 全 JSON 設定・マスターデータ・VFX のホットリロード |
| `F5` | PIE（Play In Editor）シミュレーションの一時停止 / 再開 |
| `F6` | シミュレーションを 1 フレームだけ進める（フレームステップ） |
| `F7` | Eject フリーカメラ ON / OFF（プレイ中の自由視点デバッグ） |
| `F1` ～ `F4` | ステージ内の各エリアへワープ |
| `Ctrl + S` / `Ctrl + O` | シーン（および NavMesh）の保存 / 再読み込み（エディタモード時） |
| `1` / `2` / `3` | ImGuizmo モード切替（移動 / 回転 / 拡大縮小 ※エディタ操作時） |
| `右ドラッグ` + `WASD` + `E / Q` | エディタ / Eject フリーカメラの視点回転・水平移動・上下移動（`Shift` で加速、`ホイール` で速度調整） |

---

## ビルド・実行方法

### 動作環境
- **OS**：Windows 10 / 11 (64-bit)
- **GPU**：DirectX 12 対応 GPU
- **開発環境**：Visual Studio（C++20 対応、x64 プラットフォーム、NuGet パッケージ復元有効）

### ビルド構成（`Framework.sln`）
| 構成 | エディタ (`WITH_EDITOR`) | プロファイラ | D3D12 デバッグレイヤー | 用途 |
| :--- | :---: | :---: | :---: | :--- |
| `Debug \| x64` | ON | ON | ON | 機能開発・デバッグ検証 |
| `Release \| x64` | ON | ON | OFF | 高速動作でのレベル制作・調整・テスト |
| `Shipping \| x64` | OFF | OFF | OFF | 最終配布・プレイ専用ビルド |

1. `Framework.sln` を Visual Studio で開きます。
2. NuGet パッケージ（`DirectXTex` / `Microsoft.XAudio2.Redist`）を復元します。
3. プラットフォームを `x64`、任意の構成を選択してビルドし、`Game.exe` を実行します。

### コマンドラインオプション
- `--editor`：統合エディタモードで直接起動
- `--smoke-test`：通常起動後 30 フレームで自動終了するスモークテスト
- `--editor-smoke-test`：エディタモードで 30 フレームのスモークテスト
- `--ex-smoke-test`：EX ステージ直行で 60 フレームのスモークテスト

---

## 使用ライブラリ・技術スタック

- **言語 / API**：C++20 / DirectX 12 / HLSL (DXC) / Win32 API
- **GPU メモリ管理**：[D3D12MemoryAllocator](https://github.com/GPUOpen-LibrariesAndSDKs/D3D12MemoryAllocator), DirectX 12 Agility / `d3dx12`
- **3D アセット / テクスチャ**：[cgltf](https://github.com/jkuhlmann/cgltf), [DirectXTex](https://github.com/microsoft/DirectXTex)
- **ナビゲーション AI**：[Recast & Detour (RecastNavigation)](https://github.com/recastnavigation/recastnavigation)
- **オーディオ**：Microsoft XAudio2 (`Microsoft.XAudio2.Redist`)
- **UI / エディタ**：[Dear ImGui (Docking)](https://github.com/ocornut/imgui), [ImGuizmo](https://github.com/CedricGuillemet/ImGuizmo)
- **シリアライズ**：[RapidJSON](https://github.com/Tencent/rapidjson)
