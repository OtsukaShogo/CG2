# CG2 エンジンの使い方

新しいゲームを作るときに見返すための、エンジンとエディタの使い方のまとめです。
コードの細かい説明は、各ヘッダーのコメントにあります（ここでは、何をどこに書けばよいかをまとめます）。

---

## 1. 全体の作り

| 場所 | 中身 |
|---|---|
| `Project/Source/Engine/` | エンジン（どのゲームでも使うもの）。描画・音・入力・シーン・エディタ |
| `Project/Source/Application/` | ゲーム（`Game` クラスと、ゲームのシーン） |
| `Project/Resource/` | 素材（画像・モデル・音・シェーダー）と、エディタで保存したデータ（`Resource/Data/`） |
| `Project/Tests/` | 単体テスト（`CG2.Tests`。GitHub の UnitTest で動く） |
| `imgui/` | ImGui と ImGuizmo |

- `Framework`（`Engine/Core/Framework.h`）が、エンジンのすべての機能を持ちます。ゲームは `Framework` を継承した `Game` を作ります。
- ゲームの画面は、**シーン**（`Engine/Scene/Scene.h` を継承したクラス）の単位で作ります。
- ゲームの座標は、ウィンドウの大きさによらず **1280 x 720**（`WinApp::kClientWidth / kClientHeight`）です。ウィンドウを大きくしても、16:9 を保って拡大して表示されます。

### ビルドの種類
| 構成 | エディタ（ImGui） | 用途 |
|---|---|---|
| Debug | あり | 開発 |
| Development | あり | 速く動かしながら開発 |
| Release | なし | 提出・配布。エディタで保存した上書き・配置は、読み込まれる |

---

## 2. 新しいゲームの始め方

```cpp
// Application/Game.h
class Game : public Engine::Framework {
protected:
    void OnInitialize() override;
};

// Application/Game.cpp
void Game::OnInitialize() {
    Engine::SceneManager* sceneMgr = GetSceneManager();
    sceneMgr->Register<TitleScene>("Title");   // シーンを名前で登録する
    sceneMgr->Register<StageScene>("Stage");

    // エディタで置ける型（4 章）
    RegisterPlaceable<EnemySpawn>("EnemySpawn", "敵の出る位置");

    sceneMgr->ChangeScene("Title");             // 最初のシーン
}
```

- `main.cpp` では、`Game` を作って `Run()` を呼びます。
- エディタありのビルドでは、「前に開いていたシーン」から始まることがあります（エディタのメニュー「エディタ」→「起動したときに、前のシーンを開く」で切り替え）。

---

## 3. シーンの書き方

```cpp
class StageScene : public Engine::Scene {
public:
    void Initialize() override;   // 始まるとき（読み込み・作る）
    void Update() override;       // 毎フレーム（ゲームを進める）
    void DrawImGui() override;    // 毎フレーム（調整用のウィンドウ。一時停止中も呼ばれる）
    void Draw(ID3D12GraphicsCommandList* commandList) override; // 毎フレーム（描く）
    void Finalize() override;     // 終わるとき
};
```

- エンジンの機能は `GetFramework()` から取ります（`GetAssetFactory()`, `GetModelManager()`, `GetAudio()`, `GetInput()`, `GetCameraManager()`, `GetParticleManager()`, `GetDebugDraw()` など）。
- シーンを変えるときは `ChangeScene("名前")` です。切り替えは次のフレームの最初に行われます。
- 1 フレームの時間は `GetFramework()->GetDeltaTime()` です。

### よく使うもの
```cpp
AssetFactory* assets = GetFramework()->GetAssetFactory();
TextureHandle tex = assets->LoadTexture("Resource/uvChecker.png");
auto sprite = assets->CreateSprite(tex);                                  // 2D
auto model = GetFramework()->GetModelManager()->LoadModel("Resource/Model/axis.obj");
auto object = assets->CreateObject3d(model);                              // 3D
Sound se = GetFramework()->GetAudio()->Load("Resource/fanfare.wav");
GetFramework()->GetAudio()->Play(se);
```

### モデルのファイル（OBJ・glTF・VRM）
モデルのファイルは `Resource/Model/` にまとめます（Blender の .blend・.obj・.mtl・モデル専用のテクスチャ・.vrm など）。`LoadModel` は、拡張子で読み方を選びます。

| 拡張子 | 読めるもの |
|---|---|
| `.obj` | 形と、mtl の 1 枚のテクスチャ |
| `.gltf` / `.glb` | 形・マテリアル（基本の色・テクスチャ・透明の扱い・裏面を描くか）・ノードの親子・骨（スキン） |
| `.vrm`（VRoid Studio などで書き出したもの） | `.glb` と同じ。VRM 0.x も 1.0 も、初期のカメラの方（-Z）を向くように直す |

- .mtl のテクスチャは、.mtl のフォルダから探します（ほかでも使う画像は `Resource/` に置き、`map_Kd ../uvChecker.png` のように書く）。
- 中に入っている画像（GLB・VRM）は、そのままテクスチャになります。別ファイルの画像・`.bin` は、glTF ファイルと同じフォルダから探します。
- 骨のあるモデルは、読み込んだときの姿勢（VRoid なら T ポーズ）で描きます。アニメーション・表情（モーフ）・揺れもの（SpringBone）は、まだ使いません。
- VRM の MToon のマテリアルは、トゥーンの陰影で描きます（光の当たり方で、明るい色と、VRM に書かれた影の色を切り替える。境目の位置・なめらかさも VRM の値）。影のテクスチャ（shadeMultiplyTexture）は、基本の色のテクスチャで代わりにします（VRoid では同じもの）。輪郭線（アウトライン）・リムライト・MatCap は、まだ描きません。
- 置いたモデルは、詳細パネルの「Toon Shade Shift」（大きいほど明るい側が広い）と「Toon Shade Color」（影の色に掛ける色）で、影の出方を変えられます。コードでは `Object3d::SetToonShade(shift, color)` です。
- トゥーンは、光の向きで見た目が大きく変わります。光が真上からだと、人の形の正面は影の色になります。データだけのシーンは、初期の光を「カメラの側の、右上から」にしていて、エディタの「Light」で変えられます（Ctrl+S でシーンごとに保存）。
- 半透明（BLEND）の部分は、同じモデルの不透明な部分のあとに描きます。
- Draco・meshopt で圧縮したファイルは読めません（圧縮なしで書き出す）。テクスチャは PNG・JPEG にする（KTX2・WebP は読めない）。
- 読めなかったときは、球で代わりにして、ログに理由を出します。読めたときも、部分・三角形・骨の数をログに出します。
- VRoid Studio のモデルは、1.6m なら 1.6 の高さ（このエンジンの 1 = 1m として）で、足元が原点です。

### 描く順番（Draw の中）
```cpp
void StageScene::Draw(ID3D12GraphicsCommandList*) {
    Framework* fw = GetFramework();
    fw->GetObject3dCommon()->PreDraw(BlendMode::kNone); // 3D の準備
    object_->Draw();
    DrawPlacedObjects();                                // エディタで置いた物（4 章）
    fw->GetParticleManager()->Draw();                   // パーティクル（不透明な物の後）
    fw->GetSpriteCommon()->PreDraw(BlendMode::kNormal); // 2D の準備
    sprite_->Draw();
}
```
デバッグ線（`GetDebugDraw()->Line(...)` など）は、Update の中で出せば、最後にまとめて描かれます。

---

## 4. エディタで扱う

### 4-1. コードで作ったものを、エディタで編集する（上書き）
`Inspectable` を継承し、`OnInspect` に項目を並べます。並べた項目が、詳細パネルに出て、保存もされます。

```cpp
class Player : public Engine::Inspectable {
protected:
    void OnInspect(Engine::InspectorFields& fields) override {
        fields.Transform("Transform", transform_); // ギズモでも動かせる
        fields.Float("Speed", speed_, 0.01f, 0.0f, 20.0f);
        fields.Color("Color", color_);
        fields.Model("Model", modelPath_);         // コンテンツブラウザからドラッグできる
    }
    void OnInspectorChanged() override { /* 値が変わったとき（モデルを読み直すなど） */ }
};

// シーンの Initialize の最後（値をコードで決め終えた後）で、1 行で登録する
AddToEditor("Player", &player_);
```

- 項目の種類: `Float` `Int` `Bool` `Float2` `Float3` `Color` `Angle` `Enum` `Position` `Rotation` `Scale` `Transform` `Model` `Texture` `Sound` `Asset` `String` `Child`（入れ子） `Text` `Separator` `Button`
- エディタで変えた値は「上書き」として、`Resource/Data/Scenes/<シーン名>.json` に保存されます（Ctrl+S）。次に登録したときに、コードの値の上から戻ります。
- 「上書きを外す」で、コードの値に戻せます。
- 登録は、シーンが終わるときに自動で外れます。途中で消すものは `RemoveFromEditor(&obj)` で外します。

### 4-2. エディタで置ける型を作る（置いた物）
`PlacedObject` を継承し、`Game::OnInitialize` で 1 行登録します。

```cpp
class EnemySpawn : public Engine::PlacedObject {
public:
    int count_ = 3;
    void Update(float deltaTime) override { /* 動く物なら（UpdatePlacedObjects から呼ばれる） */ }
    void Draw() override { /* 描く物なら（DrawPlacedObjects から呼ばれる） */ }
protected:
    void OnCreated() override { /* 作られた直後（GetContext().assets で素材を読める） */ }
    void OnProperties(Engine::InspectorFields& fields) override {
        fields.Int("Count", count_, 1, 20); // Transform は最初からあるので、書かない
    }
};

RegisterPlaceable<EnemySpawn>("EnemySpawn", "敵の出る位置"); // 型の名前は保存されるので、後から変えない
```

シーンからの使い方:
```cpp
for (EnemySpawn* spawn : GetPlacedObjects<EnemySpawn>()) {   // 型が EnemySpawn のものすべて
    Spawn(spawn->GetPosition(), spawn->count_);
}
PlacedCamera* camera = FindPlacedObject<PlacedCamera>("カメラ"); // 名前と型で 1 つ探す
```

- 置いた物は、シーンごとに `Resource/Data/Placement/<シーン名>.json` に保存されます（Ctrl+S）。
- エディタで足したり消したりすると変わるので、**ポインタを持ち続けず**、使うときに取り出します。
- 動く物は、シーンの Update で `UpdatePlacedObjects()`、描く物は Draw で `DrawPlacedObjects()` を呼びます。
- 何も描かない物には、エディタのビューポートに目印の枠（上向きと前向きの線つき）が出ます。色は `GetMarkerColor()` で変えられます。
- 最初から登録してある型: `Model`（モデル。`PlacedModel`）、`Camera`（カメラ。`PlacedCamera`）
- 登録をやめた型の物は、値を消さずに持ち続けます（赤い枠で出ます。保存し直しても、値はそのまま残ります）。

### 4-3. データだけのシーン（コードを書かずに作るシーン）
エディタのメニュー「シーン」→「新しいシーン...」で、名前を入れて作ります。

- 中身は置いた物だけです（`PlacementScene`）。置いた物を更新して描き、置いたカメラ（最初の 1 つ）で写します。カメラを置いていなければ、少し上から見下ろす既定のカメラになります。
- 一覧は `Resource/Data/SceneList.json`、中身はふつうのシーンと同じ `Resource/Data/Placement/<シーン名>.json` です。
- コードから `ChangeScene("Stage1")` で切り替えられます。
- 名前を変える・消すのは、メニュー「シーン」→「データのシーンの名前を変える・消す...」です。名前を変えると、ファイル（置いた物・上書き）の名前も変わります。消すと、置いた物のファイルも消えます（元に戻せません）。今のシーンなら、名前を変えたときは作り直し、消すときはほかのシーンに切り替えてから消します。
- 遊びの処理がいるシーンは、ふつうのシーン（コード）にして、同じように置いた物を使います。コードのシーンを同じ名前で登録すると、そちらが使われます。

---

## 5. エディタの操作

### 全体
| 操作 | 内容 |
|---|---|
| F2 | エディタとゲーム画面だけを切り替える |
| F11 / Alt+Enter | 枠なしの全画面 |
| Ctrl+S | 保存（上書き・置いた物） |
| Ctrl+Z / Ctrl+Y | 元に戻す / やり直す |
| F5 / Shift+F5 / F6 | 一時停止・再開 / 停止（シーンを最初から） / 1 コマ送り |
| F1 | ゲームカメラ / エディタカメラ |
| ビューポートの「リセット」 | エディタカメラを初めの位置と向きに戻す（メニュー「表示」にもある） |

### ビューポート（エディタカメラのとき）
| 操作 | 内容 |
|---|---|
| 右ドラッグ（+ WASD） | 回転（+ 移動） |
| ホイール / 中ボタンでドラッグ | 前後に移動 / 平行移動 |
| 左クリック / Ctrl+クリック | 選ぶ / 選んでいるものに足す・外す |
| W / E / R | ギズモ: 移動 / 回転 / 拡大 |
| F | 選んだものにカメラを寄せる |
| Ctrl を押しながらドラッグ | スナップの切り替え |

### 置いた物
| 操作 | 内容 |
|---|---|
| 「＋ 置く」・メニュー「配置」 | 登録した型を、ビューポートの中央の先に置く |
| モデル（.obj / .gltf / .glb / .vrm）をビューポートへドラッグ | モデルを置く |
| Delete / Ctrl+D | 消す / 複製 |
| Ctrl+C / Ctrl+V | コピー / 貼り付け（シーンをまたいでも貼れる） |
| 詳細パネルの一番上 | 名前を変える |
| アウトライナで Shift+クリック | 範囲で選ぶ |

### コンテンツブラウザ
| 操作 | 内容 |
|---|---|
| ダブルクリック | フォルダは開く・画像は大きく表示・音は再生/停止・ほかは関連付けたアプリで開く |
| ドラッグ | 詳細パネルの素材の項目・ビューポートへ |
| Ctrl+ホイール | 絵の大きさ |
| 右クリック | パスをコピー・エクスプローラーで表示 |

---

## 6. 保存されるファイル

| ファイル | 中身 | いつ |
|---|---|---|
| `Resource/Data/Scenes/<シーン名>.json` | コードで登録したものの上書き | Ctrl+S |
| `Resource/Data/Placement/<シーン名>.json` | 置いた物 | Ctrl+S |
| `Resource/Data/SceneList.json` | データだけのシーンの一覧 | 新しいシーンを作ったとき |
| `EditorSettings.json`（作業フォルダ） | エディタの設定（シーンごとのエディタカメラの位置・グリッド・スナップ・ギズモ・コンテンツブラウザ・ウィンドウ・前のシーン） | 終了するとき |
| `imgui.ini`（作業フォルダ） | ウィンドウの配置 | ImGui が自動で |

`Resource/Data/` の中身は、ゲームのデータなので、リポジトリに入れます。`EditorSettings.json` と `imgui.ini` は、人ごとの設定です。

---

## 7. ホットリロード（エディタありのビルド）
- `Resource/Shader` の `.hlsl` を保存すると、パイプラインを作り直します（失敗したら前のまま）。
- 読み込み済みの画像を書き換えると、そのまま新しい画像になります。
- `Resource/Data/Scenes/*.json` を外で書き換えると、読み直します。
- モデル（.obj / glTF）と、配置のファイルは、ホットリロードしません（シーンに入り直すと読まれます）。

---

## 8. テスト
- `Project/Tests/` に、`TEST_CASE(名前) { CHECK(条件); }` の形で書きます（`TestFramework.h`）。
- テストで使うエンジンのファイルは、`CG2.Tests.vcxproj` に足します。
- エディタの処理（元に戻す・選ぶ・置いた物・データだけのシーンの一覧・ファイルの見張り）は `EditorTests.cpp` にあります。
- glTF の読み込み（座標の直し方・GLB・スキン・マテリアル・壊れたファイル）は `GltfTests.cpp` にあります。

---

## 9. 気をつけること
- **変数に `min` / `max` という名前を付けない**（Windows.h のマクロと重なって、コンパイルエラーになる）。使うときは `(std::min)(a, b)` と書く。
- ImGui を使うコードは `#ifdef USE_IMGUI` で囲む（Release にはない）。`Core/ImGuiManager.h` をインクルードする。
- 置いた物・エディタに登録したもののポインタは、持ち続けない（エディタで消されることがある）。
- 置ける型の名前（`RegisterPlaceable` の 1 つ目）と、項目の名前（`fields.Float("Speed", ...)` の名前）は、保存したファイルで使われるので、後から変えない（変えると、前の値が読めなくなる）。
