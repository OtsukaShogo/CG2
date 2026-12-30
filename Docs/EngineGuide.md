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
- ゲームの座標は、ウィンドウの大きさによらず **1280 x 720**（`WinApp::kClientWidth / kClientHeight`）です。ウィンドウを大きくしても、16:9 を保って拡大して表示されます。座標は同じまま、描く解像度は表示する大きさに合わせるので、最大化・全画面（F11）でもぼやけません（エディタのビューポートも、表示している大きさで描きます）。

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
    const wchar_t* GetWindowTitle() const override { return L"タイトルバーの文字"; }
    void OnInitialize() override;
};

// Application/Game.cpp
void Game::OnInitialize() {
    Engine::SceneManager* sceneMgr = GetSceneManager();
    sceneMgr->Register<TitleScene>(SceneNames::kTitle);   // シーンを名前で登録する
    sceneMgr->Register<StageScene>(SceneNames::kStage);

    // エディタで置ける型（4 章）
    RegisterPlaceable<EnemySpawn>("EnemySpawn", "敵の出る位置");

    sceneMgr->ChangeScene(SceneNames::kTitle);             // 最初のシーン
}
```

- `main.cpp` では、`Game` を作って `Run()` を呼ぶだけです。ログ・クラッシュダンプ・リソースのリークの確認は、`Framework` が用意します。
- ゲームが ImGui のウィンドウを作るときは、`OnInitialize` で `GetEditor()->AddRightPanelWindow("ウィンドウの名前")` と登録すると、エディタの最初の配置で右下に並びます。
- **依存の向き**: `Application` から `Engine` は使えますが、`Engine` から `Application` のファイルやゲーム固有の名前は使いません。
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

- エンジンの機能は `GetFramework()` から取ります（`GetAssetFactory()`, `GetModelManager()`, `GetSoundLoader()`, `GetAudio()`, `GetInput()`, `GetCameraManager()`, `GetParticleManager()`, `GetDebugDraw()` など）。
- シーンを変えるときは `ChangeScene("名前")` です。切り替えは次のフレームの最初に行われます。
- BGM は、新しいシーンの `Initialize` で同じ曲を `PlayBgm` すれば途切れずに続き、`PlayBgm` を呼ばなければ止まります（`GameAudio` / `SoundPlayer`）。
- コードのシーンの名前は `Application/Scenes/SceneNames.h` に定数でまとめ、登録と切り替えの両方で使います（`ChangeScene(SceneNames::kTitle)`）。登録していない名前を指定すると、ログに出ます（Debug では止まります）。
- 1 フレームの時間は `GetFramework()->GetDeltaTime()` です。

### よく使うもの
```cpp
AssetFactory* assets = GetFramework()->GetAssetFactory();
TextureHandle tex = assets->LoadTexture("Resource/uvChecker.png");
auto sprite = assets->CreateSprite(tex);                                  // 2D
auto model = GetFramework()->GetModelManager()->LoadModel("Resource/Model/axis.obj");
auto object = assets->CreateObject3d(model);                              // 3D
Sound se = GetFramework()->GetSoundLoader()->Load("Resource/fanfare.wav");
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
- 骨のあるモデルは、読み込んだときの姿勢（VRoid なら T ポーズ）で描きます。表情（モーフ）は下の「表情」、揺れもの（SpringBone）は下の「揺れもの」を参照。
- glTF に入っているアニメーションは、`Model::GetAnimations()` / `FindAnimation("Walk")` で取り出せます。`Object3d::GetAnimator()->Play(clip)` で再生し、毎フレーム `UpdateAnimation(deltaTime)` を呼びます（骨のないモデルでは `GetAnimator()` が nullptr）。置いたモデルは、詳細パネルの「Animation」「Play Animation」「Loop」「Animation Speed」「Show Bones」で操作できます。
- 骨のあるモデルは、GPU で頂点を骨に合わせて動かします（`SkinnedObject3d.VS.hlsl`。1つのスキンに骨は 256 本まで。超える部分は、読み込んだときの姿勢のまま）。「Show Bones」で、骨を Blender と同じ八面体（根元から骨の長さの 1 割のところがいちばん太い。根元と先に小さな球）で表示します。「Bones In Front」をオンにすると、体に隠れずに手前に表示します（「Show Bones」「Show Colliders」は、一時停止・停止中に切り替えても、すぐに出ます）。
- **別のファイルのアニメーション（.vrma）**: `Resource/Animation/` に置き、置いたモデルの詳細パネルの「Animation File」へドラッグします（一覧からも選べます）。VRM のモデルなら、人型の骨の名前で対応させ、骨の向きの違いと、腰の高さの違いを直して当てます（リターゲット）。VRM 1.0 も 0.x も使えます。表情・視線の動きは、まだ使いません。
- **VRM でないアニメーション（.glb / .gltf）**: `Resource/Animation/` の中に置いた .glb / .gltf は、アニメーションとして扱います（コンテンツブラウザで「ANIM」）。Unreal のマネキン・Mixamo の骨の名前なら、人型の骨として VRM のモデルに当てます。`Resource/Animation/Quaternius/UAL1_Standard.glb`（Quaternius の Universal Animation Library。CC0）に、Idle_Loop・Walk_Loop・Jog_Fwd_Loop・Sprint_Loop・Jump など 43 個が入っています（その場で動く版。`_RM` の付いた版は、体が前に進む（ルートモーション））。
- コードでは `auto set = GetModelManager()->LoadAnimationSet("Resource/Animation/Walk.vrma");` → `object->GetAnimator()->Play(object->GetModel()->GetClipsFor(*set)[0]);` です。
- **ループのつなぎ目**: 最後と最初の姿勢が違うアニメーション（VRMA のサンプルなど、ループ用に作られていないもの）をループすると、最後の姿勢から最初の姿勢へ 0.3 秒かけて混ぜます（体が一瞬で飛んで、揺れものが大きく揺れるのを防ぐ）。最初と最後が同じアニメーションは混ぜません。置いたモデルの「Loop Blend」（0 で混ぜない）か、`animator->SetLoopBlendTime(秒)` で変えられます。
- **なめらかな切り替え**: `animator->CrossFade(clip, 0.3f)` で、今の姿勢から 0.3 秒かけて次のアニメーションへ混ぜていきます（`Play` はすぐに切り替え）。
- **決まった時間のイベント**: `animator->SetEvents({ { 0.5f, "Hit" } })`（Play / CrossFade のあとに）→ その時間を通り過ぎた Update のあと、`animator->GetFiredEvents()` に名前が入ります（ループ・逆再生でも、通り過ぎたものは 1 回ずつ）。

#### 表情（モーフ）
VRM の表情（VRM 1.0 の `expressions`・VRM 0.x の `blendShapeMaster`）を読みます。名前は VRM 1.0 の名前にそろえます（0.x の joy → happy、sorrow → sad、fun → relaxed、a/i/u/e/o → aa/ih/ou/ee/oh）。
- 置いたモデルは、詳細パネル「表情」の「Face happy」などで、強さ（0〜1）を決めます（シーンに保存）。「Auto Blink」で、2〜6 秒ごとにまばたきします。モデルにない表情は出ません。
- コードでは `object->SetExpression("happy", 1.0f)`・`GetExpression`・`ResetExpressions()`。置いた物は `PlacedModel::SetExpression`（毎フレーム、詳細パネルの値で上書きするため、こちらを使う）。
- VRM の「まばたき・口の形を止める」設定（overrideBlink / overrideMouth が block）のある表情（VRoid の happy など）を強くすると、その分まばたき・口の形は弱まります。isBinary の表情は 0.5 以上で 1、未満で 0 です。
- 表情を使っている部分だけ、毎フレーム CPU で頂点を作り直して描きます（表情がすべて 0 なら、いつもの描き方）。
- アニメーションの決まった時間に表情を変えるときは、下の「表情のタイムライン」。

#### 表情のタイムライン（アニメーションの決まった時間に、表情を変える）
Blender のタイムラインのように、アニメーションの時間と表情の強さ（キー）を並べて、「0.5 秒で笑う・1.2 秒でまばたき」のように表情を変えます。
- **保存先は、モデルのファイルごと**: モデルの隣の `<モデル名>.face.json`（`Resource/Model/Sora.vrm` なら `Resource/Model/Sora.face.json`）。その中に、アニメーションごと（`ファイル#アニメーションの名前`）の表情が入っています。
  - 同じモデルを 2 つ置いたときは、どちらも同じ表情になります。違うモデルなら、同じアニメーションでも別の表情にできます。
  - キーを 1 つも付けていないと、ファイルは作りません（すべて消して保存すると、ファイルも消えます）。
- **開き方**: 置いたモデルの詳細パネル「表情」の「表情のタイムライン（アニメーションごと）」／「アニメーションの切り替え」ウィンドウの、状態の「速さ」の横（値で混ぜる状態は、アニメーションごと）の「表情」ボタン／メニューの「表示 → 表情のタイムライン」。
- **ウィンドウの上から**:
  - モデルの名前・「確かめるもの」（今のシーンに置いた、そのモデルのうち、どれで確かめるか）・「保存」（Ctrl+S でも）・「リセット」（最後に保存した状態に戻す）・「ほかのモデルからコピー」。保存していないと「(未保存)」と出ます。
  - アニメーション: ファイル（コンテンツブラウザからドラッグ・空ならモデルに入っているもの）と名前を選びます。「表情を付けたもの」から、キーのあるアニメーションへすぐ移れます。
  - ▶ / ■（再生・止める）・今の時間 / 長さ・「ループ」。
  - タイムライン: 行が表情、横が時間です。目盛りや行の何もないところを、クリック・ドラッグで時間（赤い線）を動かします。
  - 行は、使う表情だけです。左上の「+ 表情を足す」で、モデルにある表情から選んで足します（キーのない行は、保存しません。アニメーションを開き直したときは、キーのある表情だけ並びます）。行の「x」で、その表情のキーをすべて消します（Ctrl+Z で戻せる）。
  - このウィンドウを開いている間（たたんでいないとき）は、確かめるモデルが、ずっとその時間の姿勢と表情になります（一時停止・停止中も。ゲームの動きは止まる）。閉じると、元の動きに戻ります（一時停止・停止中は、再生を始めたとき）。
- **キーの操作**:

| 操作 | 内容 |
|---|---|
| 行の左の「+」 | 今の時間に、キーを足す（強さは、その時間の今の強さ。キーがなければ 1） |
| 行の中でダブルクリック | その時間に、キーを足す |
| 目盛り・行の何もないところをクリック・ドラッグ | 時間（赤い線）を動かす |
| キーをドラッグ | 時間を動かす（0.01 秒ずつ） |
| キーをクリック | 選ぶ（下に「時間」「強さ」「つなぎ方」「消す」が出る） |
| キーを右クリック | つなぎ方を変える・消す |
| Delete | 選んでいるキーを消す |
| Ctrl+Z / Ctrl+Y | このウィンドウを選んでいる間は、このウィンドウの変更を戻す・やり直す |

- **つなぎ方**（そのキーから、次のキーまで）: なめらか（初期値。ゆっくり始まり、ゆっくり止まる）・まっすぐ（一定の速さで変わる）・段（次のキーまで、そのままの強さ。パッと切り替わる）。線の形で、タイムラインに出ます。
- 最初のキーより前は最初のキーの強さ、最後のキーより後は最後のキーの強さのままです（ループしても、最初のキーの前は最初のキーの強さ。つなげたいときは、0 秒と最後の時間に、同じ強さのキーを置く）。
- **再生中の当て方**:
  - キーのある表情だけ、タイムラインの強さにします（詳細パネルの「Face happy」などより、タイムラインが勝つ）。キーのない表情は、詳細パネルの値のままです。
  - アニメーションの切り替え（コントローラーの `fade`・`CrossFade`）の途中は、前のアニメーションの表情から、次のアニメーションの表情へ、姿勢と同じ割合で混ぜます（片方にしかキーのない表情は、もう片方を詳細パネルの値として混ぜる）。
  - 値で混ぜる状態（歩く・走るの混ぜ合わせ）では、いちばん強く混ざっているアニメーションの表情を使います（時間は、進み具合に合わせる）。
  - **自動のまばたきとの関係**: タイムラインに `blink`・`blinkLeft`・`blinkRight` のキーがあるアニメーションの間は、「Auto Blink」のまばたきを止めます（タイムラインのまばたきと重ならないように）。ほかの表情だけなら、自動のまばたきもそのまま続きます。happy など、まばたきを止める設定（overrideBlink）のある表情を強くしたときに、まばたきが弱まるのは、いつもと同じです。
  - 編集した値は、保存する前から、置いたモデルに出ます。外のエディタで `.face.json` を書き換えたときも、読み直します。
- **ほかのモデルからコピー**: `Resource/` の中の、ほかのモデルの `.face.json` を選び、「今のアニメーションだけ写す」（今選んでいるアニメーションの表情を、写す元のもので置き換える）か「すべて写す」（写す元にあるアニメーションを、すべて置き換える。写す元にないアニメーションは、そのまま）を押します。保存するまで、ファイルには書きません。写す元のモデルにない表情の名前は、写しても使われません（VRM の表情の名前は、VRoid のモデルどうしならそろっています）。
- **モデルと一緒に動かす**: コンテンツブラウザでモデルの名前を変える・別のフォルダへ動かすと、`.face.json`（と `.spring.json`）も一緒に名前を変えて動かします（下の「コンテンツブラウザ」）。
- **ファイルの形**（手で書いてもよい）:

```json
{
  "animations": {
    "Resource/Animation/Quaternius/UAL1_Standard.glb#Idle_Loop": {
      "keys": [
        { "time": 0, "expression": "happy", "weight": 0 },
        { "time": 0.5, "expression": "happy", "weight": 1 },
        { "time": 1.2, "expression": "blink", "weight": 0, "interp": "step" },
        { "time": 1.3, "expression": "blink", "weight": 1 },
        { "time": 1.45, "expression": "blink", "weight": 0 }
      ]
    },
    "Resource/Animation/VRMA_02.vrma": {
      "keys": [ { "time": 0.8, "expression": "surprised", "weight": 1, "interp": "linear" } ]
    }
  }
}
```

- アニメーションの名前（`#` の後ろ）は、ファイルに 1 つしかアニメーションがないもの（.vrma）では書きません。モデルに入っているアニメーションは、モデルのファイル（`Resource/Model/Sora.vrm#Wave`）で書きます。
- `interp` は `smooth`（書かなければこれ）・`linear`・`step`。キーは時間の順に並べなくても読めます（保存するときは、時間の順に並べる）。
- コードでは `GetExpressionTimeline("Resource/Model/Sora.vrm")` で読み、`timeline.Find(ExpressionAnimationKey(file, clip))` → `track.Evaluate(time)` で強さを求めます（置いたモデルは、自動で当てる）。

#### 揺れもの（髪・スカート・胸など）
VRM に入っている揺れの設定（スプリングボーン。VRM 1.0 の `VRMC_springBone`・VRM 0.x の `secondaryAnimation`）を読み、アニメーションの後に骨を揺らします。VRoid Studio で書き出したモデルなら、何もしなくても揺れます。
- 計算: 骨の先を、慣性・硬さ（元の向きに戻る力）・重力で動かし、骨の長さを保ち、当たり判定（頭・体・腕などの球・カプセル）の外に押し出してから、骨を回します。1/60 秒の決まった刻みで計算するので、フレームの時間がばらついても揺れ方は変わりません。一時停止中は止まります。
- VRoid のモデルは、揺れを「Root（モデルの根元）」から見て計算する設定（center）になっているので、モデル全体を動かしただけでは揺れず、体の動き（アニメーション）で揺れます。
- **髪・胸・服ごとの設定（モデルのファイルごと）**: 置いたモデルの詳細パネル「揺れもの」の「髪・胸・服ごとの設定（モデルごと）」で、「揺れものの設定」ウィンドウを開きます。分類（髪・胸・服）ごとに、揺らす・硬さ・重力・空気抵抗・当たり判定の大きさ（VRM の値に掛ける倍率）を決めます。「細かく（VRM の名前ごと）」で、Hood・Sleeve などの名前ごとに、分類を選び直したり、さらに倍率を掛けたりできます。
  - 分類は名前から自動で決めます（"Hair" を含めば髪、"Bust" を含めば胸、ほかは服）。
  - 保存先は、モデルの隣の `<モデル名>.spring.json`（`Sora.vrm` なら `Sora.spring.json`）。そのモデルを置いたもの・ゲームのコードで出したもの、すべてに効きます。編集した値は、保存する前から揺れ方に出ます。「保存」（Ctrl+S でも）・「リセット」（最後に保存した状態に戻す）。
  - コードでは `object->GetSpringBones()->SetProfile(GetSpringBoneProfile("Resource/Model/Sora.vrm"))`（置いたモデルは、自動で使う）。
- 置いた物ごとの倍率（詳細パネル「揺れもの」）: 「Spring Bones」（揺らすか）、「Spring Stiffness / Gravity / Drag」（モデルの設定に、さらに掛ける倍率）、「Show Colliders」（当たり判定を水色で表示。「Bones In Front」で手前に出す）、「揺れを戻す」。
- コードでは `object->GetSpringBones()`（揺れもののないモデルでは nullptr）→ `GetSettings()` で倍率を変え、`Reset()` で揺れを最初からにします。`object->UpdateAnimation(dt)` の中で揺れも進みます。Animator を直接進めたとき（AnimationController など）は、その後に `object->UpdateSpringBones(dt)` を呼びます。

#### アニメーションの切り替え（`*.controller.json`）
状態（どのアニメーションか）と、切り替えの条件を、エディタの「アニメーションの切り替え」ウィンドウで作り、置いたモデルの詳細パネルの「Animation Controller」へドラッグします（`Resource/Animation/Sora.controller.json` が例。数字キー 1〜7 で VRMA_01〜07 を再生し、終わったら VRMA_01 に戻る）。設定すると、「Animation File」「Animation」「Loop」「Animation Speed」の代わりに、今の状態・トリガーのボタン・値・キーの割り当てが出ます。

**編集のウィンドウ**
- 開く: コンテンツブラウザで `.controller.json` をダブルクリック／置いたモデルの詳細パネルの「切り替えを編集」／メニューの「表示 → アニメーションの切り替え」。
- 新しく作る: コンテンツブラウザの、何もないところを右クリック →「新しいアニメーションの切り替え」（今のフォルダに `NewController.controller.json` ができる）。
- タブ: **状態**（名前・ファイル（コンテンツブラウザからドラッグ）・アニメーションの名前・ループ・速さ・イベント）、**値**（名前・種類・最初の値）、**切り替え**（元 → 先・切り替えにかける時間・「今のアニメーションが進んでから」・条件）、**キー**（ボタンを押してから割り当てたいキーを押す。一覧からも選べる）。
- 状態や値の名前を変えると、それを使っている切り替え・キーの名前も変わります。状態を消すと、その状態への・からの切り替えも消えます。
- **姿勢を確かめる**: 状態の「姿勢を確かめる」をオンにして時間を動かすと、「確かめるモデル」がその時間の姿勢になります（「この時間にイベント」で、その時間にイベントを足せる）。イベントの時間をドラッグしている間も、その姿勢になります。
- 「保存」（または Ctrl+S）で、ファイルに書きます。保存すると、そのファイルを使っているモデルがすぐに読み直します（最初の状態から始め直す）。外のエディタで書き換えたときも、読み直します。
- 「リセット」で、保存していない変更を捨てて、最後に保存した状態に戻します（確かめてから戻す。Ctrl+Z で、リセットの前に戻せる）。
- このウィンドウを選んでいる間の Ctrl+Z / Ctrl+Y は、このウィンドウの変更を戻す・やり直します。
- まちがい（ない状態への切り替え・同じ名前・条件も exitTime もない切り替え など）は、ウィンドウの上に赤字で出ます。まちがいがあっても保存できますが、直すまでモデルでは使われません（詳細パネルにも理由が出ます）。

**ファイルの形**（手で書いてもよい）

```json
{
  "states": [
    { "name": "Idle", "file": "Resource/Animation/Idle.vrma" },
    { "name": "Wave", "file": "Resource/Animation/Wave.vrma", "loop": false, "speed": 1.0,
      "events": [ { "time": 0.5, "name": "Hit" } ] }
  ],
  "start": "Idle",
  "parameters": [
    { "name": "Wave", "type": "trigger" },
    { "name": "Speed", "type": "float", "value": 0 },
    { "name": "Guard", "type": "bool", "value": false }
  ],
  "transitions": [
    { "from": "Idle", "to": "Wave", "fade": 0.2, "conditions": [ { "param": "Wave" } ] },
    { "from": "Wave", "to": "Idle", "fade": 0.3, "exitTime": 1.0 },
    { "from": "Any", "to": "Idle", "conditions": [ { "param": "Speed", "op": "<", "value": 0.1 }, { "param": "Guard", "value": false } ] }
  ],
  "keys": [ { "key": "Space", "trigger": "Wave" } ]
}
```

- `file` が空なら、モデルのファイルに入っているアニメーション。`clip` で名前を選べます（空なら最初のもの）。
- 値の種類: `trigger`（1 回だけ。切り替えに使われると戻る）・`bool`・`float`。条件の `op` は `>` `<` `>=` `<=` `==` `!=`（書かなければ「トリガーが引かれている／bool がオン」、`"value": false` で「bool がオフ」）。条件は全部そろったときに切り替わります。
- `exitTime` は、今のアニメーションがその割合（1.0 で最後）まで進んでから切り替える指定です。条件も `exitTime` もない切り替えは、まちがいとして読みません。
- `from` が `"Any"`（または書かない）なら、どの状態からでも。`"Any"` を先に調べます。今の状態への `"Any"` は切り替えずに、トリガーだけ使います。
- **値で混ぜる（歩く・走るの混ぜ合わせ）**: 状態に `"blend": { "parameter": "Speed", "clips": [ { "file": ..., "clip": "Walk_Loop", "threshold": 1.5 }, ... ] }` を書くと、数の値（Speed）で、いくつかのアニメーションを混ぜます。値が threshold のとき、そのアニメーションだけになり、間は近い 2 つを、値の近さで混ぜます（threshold の外は、端のもの）。編集のウィンドウでは、状態の「値で混ぜる（ブレンド）」をオンにします。
  - 長さの違うアニメーションも、進み具合（0〜1）をそろえて進めるので、足の動きがずれません（どれも同じ足から始まるアニメーションにする。Quaternius のものは、そろっています）。1 周の長さも、混ぜる割合で変わります。
  - 値で混ぜる状態では、イベント・ループのつなぎ目を混ぜる処理・「姿勢を確かめる」は使えません。
  - 例: `Resource/Animation/Locomotion.controller.json`（Quaternius の Idle_Loop・Walk_Loop・Jog_Fwd_Loop・Sprint_Loop を、Speed 0・1.5・3.5・6 で混ぜる。キー 1 で歩く・2 で軽く走る・3 で全力で走る（押している間）、Space で前転）。置いた VRM のモデルの「Animation Controller」へドラッグして試せます。
  - コードでは `controller->SetFloat("Speed", speed)`（Animator を直接使うときは `animator->PlayBlend({ { idle, 0.0f }, { walk, 1.5f }, { run, 4.0f } }, speed)` → 毎フレーム `SetBlendParameter(speed)`）。
- `keys` は、トリガーのほかに、オン・オフ（押している間オン）と数（押している間 `"value"` の値に、なめらかに近づく。離すと最初の値に戻る。2 つ以上押していれば大きいほう）にも割り当てられます。
- `keys` のキーの名前: `A`〜`Z`・`0`〜`9`・`F1`〜`F12`・`Space`・`Enter`・`Escape`・`Tab`・`Backspace`・`Up` `Down` `Left` `Right`・`LeftShift` などの名前（大文字小文字は区別しない）。
- まちがいがあると、ログに理由が出ます（見つからないアニメーションも）。イベントは、関数を設定していなければ、ログに「[Animation] 名前: イベント "Hit"」と出ます。
- ゲームのコードからは:

```cpp
PlacedModel* sora = FindPlacedObject<PlacedModel>("Sora"); // シーンの中で（名前はエディタで付けたもの）
if (AnimationController* controller = sora->GetAnimationController()) {
    controller->SetTrigger("Wave");     // ボタンが押されたら
    controller->SetFloat("Speed", 2.0f);
    controller->GetStateName();          // 今の状態
}
sora->SetAnimationEventHandler([](const std::string& name) {
    if (name == "Hit") { /* 音を鳴らす・当たり判定を出す など */ }
});
```
- 置いた物を使わないときは、`LoadAnimationController(path, definition, error)` で読み、`AnimationController::Setup(definition, object->GetAnimator(), resolver)` → 毎フレーム `Update(deltaTime)`（`object->UpdateAnimation` の代わり）です。
- VRM の MToon のマテリアルは、トゥーンの陰影で描きます（光の当たり方で、明るい色と、VRM に書かれた影の色を切り替える。境目の位置・なめらかさも VRM の値）。影のテクスチャ（shadeMultiplyTexture）は、基本の色のテクスチャで代わりにします（VRoid では同じもの）。リムライト・MatCap は、まだ描きません。輪郭線は下の「輪郭線と足元の影」。
- 置いたモデルは、詳細パネルの「Toon Shade Shift」（大きいほど明るい側が広い）と「Toon Shade Color」（影の色に掛ける色）で、影の出方を変えられます。コードでは `Object3d::SetToonShade(shift, color)` です。
- トゥーンは、光の向きで見た目が大きく変わります。光が真上からだと、人の形の正面は影の色になります。データだけのシーンは、初期の光を「カメラの側の、右上から」にしていて、エディタの「Light」で変えられます（Ctrl+S でシーンごとに保存）。
- **輪郭線**: モデルを法線の向きに少しふくらませ、裏面だけを輪郭線の色で描きます（背面法）。置いたモデルの詳細パネル「輪郭線と影」の「Outline」で選びます。
  - 自動（初期値）: VRM に輪郭線の設定があればそのまま、なければ（VRoid Studio のモデルは、輪郭線なしで書き出されることが多い）トゥーンのモデルだけ「すべてに付ける」。
  - ファイルの設定: VRM の MToon の太さ・色（outlineWidthMode が worldCoordinates ならメートル、screenCoordinates なら画面の高さの割合）。「Outline Width Scale」で太さを何倍にもできます。
  - すべてに付ける: 半透明の部分・目・顔のパーツ（名前に eye を含むもの、VRoid の「〜_FACE」）以外に、「Outline Width」（メートル。初期値 0.002）で付けます。
  - 画面で 1.5 ピクセルより細くなる線は、1.5 ピクセルの太さで、そのぶん薄く描きます（遠くの線が途切れ途切れにならないように）。
  - 「Outline Color」は、モデルの輪郭線の色に掛ける色です。VRM の太さのテクスチャ（場所ごとの太さ）は、まだ使いません。
  - コードでは `object->SetOutline(Object3d::OutlineMode::kAll, 0.002f)` です（Object3d の初期値は、ファイルの設定）。
- **足元の影**: 光の向きに、モデルを床の高さへ押しつぶした形を、半透明の黒で描きます（ステンシルで、重なったところも同じ濃さ）。床の高さは、モデルのいちばん下（読み込んだときの姿勢）+「Shadow Height」。「Shadow」「Shadow Opacity」で切り替え・濃さを変えます（置いたモデルは、初期値でオン）。
  - 平らな床の上にだけ落ちる、簡単な影です（階段・坂・ほかの物の上には、正しく落ちない。モデル自身にも落ちない）。床などを描き終えた後に、まとめて描きます（スプライトを描き始める前と、シーンを描き終えたとき）。
  - コードでは `object->SetShadow(true, 0.4f)` です。
- 半透明（BLEND）の部分は、同じモデルの不透明な部分のあとに描きます。
- **MSAA（ふちのギザギザを減らす）**: シーン（3D・スプライト・パーティクル・デバッグ線）は 4x MSAA で描きます（GPU が対応していなければ、下げるか使わない。起動時のログに「MSAA: 4x」）。数を変えるときは `DirectXCommon::kDesiredSampleCount`。自分でパイプラインを作るときは、`PipelineStateManager::CreateGraphicsPipeline` を使えば、MSAA の数が合います。デバッグ線（選択の箱・骨・当たり判定・グリッドなど）も、ふちをなめらかにして描きます（MSAA なしのときも、線のふちを半透明にしてなめらかにする）。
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
    void DrawDebug() override { /* デバッグの線（GetContext().framework->GetDebugDraw()）。一時停止・停止中も毎フレーム呼ばれる */ }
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
| Ctrl+S | 保存（上書き・置いた物・アニメーションの切り替え・揺れものの設定・表情のタイムライン）。保存していない変更があると、メニューバーの右に「(未保存の変更があります)」と出る（カーソルを乗せると、何が未保存か） |
| Ctrl+Z / Ctrl+Y | 元に戻す / やり直す |
| メニュー「エディタ → 保存した状態に戻す」 | 保存していない、詳細パネルの上書きと置いた物の変更を捨てて、保存したファイルから読み直す（今のシーンを作り直し、停止中から始める。捨てる変更があるときは、確かめてから） |
| F5 / Shift+F5 / F6 | 一時停止・再開 / 停止（シーンを最初から） / 1 コマ送り。エディタを起動したとき・メニュー「シーン」で切り替えたときは、停止中（F5 で再生）から始まる。止めている間は、ゲームの音も止まる |
| F1 | ゲームカメラ / エディタカメラ |
| ビューポートの「リセット」 | エディタカメラを初めの位置と向きに戻す（メニュー「表示」にもある） |

### ビューポート（エディタカメラのとき）
| 操作 | 内容 |
|---|---|
| 右ドラッグ（+ WASD） | 回転（+ 移動） |
| ホイール / 中ボタンでドラッグ | 前後に移動 / 平行移動 |
| 左クリック / Ctrl+クリック | 選ぶ / 選んでいるものに足す・外す |
| 左ドラッグ（ギズモ以外のところから） | 四角の範囲で選ぶ（枠の中心が四角に入っているもの。Ctrl を押しながらで、今の選択に足す） |
| Ctrl+A / Esc | 選べるものをすべて選ぶ / 選択を外す（アウトライナでも Ctrl+A ですべて選ぶ） |
| W / E / R | ギズモ: 移動 / 回転 / 拡大 |
| F | 選んだものにカメラを寄せる |
| Ctrl を押しながらドラッグ | スナップの切り替え |
| 「中心: まとめて / それぞれ」 | 複数を選んでいるときのギズモ。まとめて（初期値）: 選んだものの真ん中にギズモを出し、全体を 1 つの物のように回す・広げる（並びごと動く）。それぞれ: 最後に選んだものにギズモを出し、それぞれの場所で回す・大きくする（移動はどちらも同じ） |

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
| 右クリック | パスをコピー・エクスプローラーで表示・名前を変える |
| ファイルを、フォルダ（左の一覧・右のフォルダの絵）へドラッグ | そのフォルダへ動かす |

**名前を変える・動かす**とき:
- モデルの `.face.json`（表情のタイムライン）・`.spring.json`（揺れものの設定）も、一緒に名前を変えて動かします（`Sora.vrm` → `Mio.vrm` なら `Mio.face.json`・`Mio.spring.json`）。
- `Resource/` の中の `.json`（置いた物・上書き・アニメーションの切り替え・表情のタイムラインなど）に書いてあるパスを、新しいパスに書き換えます。その後、シーンを停止中から始め直します。ログに、動かしたファイルと、書き換えたファイルの数が出ます。
- 保存していない変更があると、動かせません（先に Ctrl+S）。動かす先に同じ名前のファイルがあるとき・拡張子を変えるときも、動かせません。
- `.gltf`・`.obj` は、一緒に使うファイル（`.bin`・`.mtl`・画像）を同じフォルダから読むので、名前を変えるだけにできます（別のフォルダへは、エクスプローラーでまとめて動かす。そのときは、パスの書き換えも手で）。
- コードに書いてあるパス（`LoadModel("Resource/Model/Sora.vrm")` など）は書き換えないので、自分で直します。フォルダの名前は、ここでは変えられません。

---

## 6. 保存されるファイル

| ファイル | 中身 | いつ |
|---|---|---|
| `Resource/Data/Scenes/<シーン名>.json` | コードで登録したものの上書き | Ctrl+S |
| `Resource/Data/Placement/<シーン名>.json` | 置いた物 | Ctrl+S |
| `Resource/Data/SceneList.json` | データだけのシーンの一覧 | 新しいシーンを作ったとき |
| `Resource/Model/<モデル名>.face.json` | 表情のタイムライン（モデルごと・アニメーションごと） | 表情のタイムラインのウィンドウで保存 |
| `Resource/Model/<モデル名>.spring.json` | 揺れものの設定（モデルごと） | 揺れものの設定のウィンドウで保存 |
| `Resource/Animation/*.controller.json` | アニメーションの切り替え | 切り替えのウィンドウで保存 |
| `EditorSettings.json`（作業フォルダ） | エディタの設定（シーンごとのエディタカメラの位置・グリッド・スナップ・ギズモ・コンテンツブラウザ・ウィンドウ・前のシーン） | 終了するとき |
| `imgui.ini`（作業フォルダ） | ウィンドウの配置 | ImGui が自動で |

`Resource/Data/` の中身は、ゲームのデータなので、リポジトリに入れます。`EditorSettings.json` と `imgui.ini` は、人ごとの設定です。

---

## 7. ホットリロード（エディタありのビルド）
- `Resource/Shader` の `.hlsl` を保存すると、パイプラインを作り直します（失敗したら前のまま）。
- 読み込み済みの画像を書き換えると、そのまま新しい画像になります。
- `Resource/Data/Scenes/*.json` を外で書き換えると、読み直します。
- `*.controller.json`・`*.spring.json`・`*.face.json` を外で書き換えると、使っているモデルと、編集のウィンドウが読み直します。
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
- 数の入力欄（`DragFloat`・`SliderFloat`・`InputFloat` など）に、キーボードで打った値は、打っている間も値に入ります（`ImGuiManager::Begin` で `ImGuiItemFlags_LiveEditOnInputScalar` をオンにしている。ImGui 1.92.9 からの初期値では、Enter を押すまで入らない）。ファイルを読むときに範囲に収める値は、入力欄にも `ImGuiSliderFlags_AlwaysClamp` を付けて、打った値も同じ範囲にする（保存した値と、読み直した値がずれないように）。
- 置いた物・エディタに登録したもののポインタは、持ち続けない（エディタで消されることがある）。
- 置ける型の名前（`RegisterPlaceable` の 1 つ目）と、項目の名前（`fields.Float("Speed", ...)` の名前）は、保存したファイルで使われるので、後から変えない（変えると、前の値が読めなくなる）。
