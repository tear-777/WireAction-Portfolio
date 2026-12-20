# WIRE ACTION

**街の中を飛んでいるだけで楽しい。**

高層ビルから飛び降り、一本の長いスイングで橋の下を抜ける。路地に入ったら、左右の壁にワイヤーを短い間隔で掛け替えて曲がる。街の形に合わせて飛び方を選べる、個人制作の3Dワイヤーアクションです。

Windows PC向けに C++20、Direct3D 11、HLSL で開発しています。自由に街を巡るフリーランと、通過タイムを競うタイムアタックがあります。

## 最初に見てほしい実装

### 1. ワイヤーが張った瞬間の手応え

左右の壁までの距離に差があると、近い壁の方へ引かれやすくなります。そこで通常飛行では、左右のワイヤーが実際に刺さる位置と、移動を制御する仮想の支点を分けました。ワイヤーがたるんでいる間は長さによる補正を休ませ、張ったところから軌道を曲げます。

- [接続先の選択](WireAction/Game/Player/DualWireActionController.cpp#L538) ・ [仮想ワイヤーの長さと速度の補正](WireAction/Game/Player/DualWireActionController.cpp#L1872)
- [左右のワイヤーの表示](WireAction/Game/Player/TraversalWireVisuals.cpp) ・ [腰が先に引かれる姿勢](WireAction/Game/Player/PlayerAnimationController.cpp#L166)

### 2. 落下の勢いで橋の下から飛び出す

橋の手前の縁にワイヤーが刺さると、支点を通り過ぎた時点で上昇に転じ、橋桁にぶつかりやすくなります。そこで橋の入口から出口までの距離を使い、橋の中央付近に弧の底が来るようにしました。速度の大きさを保ちながら上下の角度を変え、左右の操作も残しています。

- [橋の下で下降を上昇へ変える処理](WireAction/Game/Player/DualWireActionController.cpp#L2815-L2861)
- [スイング中の速度を支点方向と接線方向に分ける処理](WireAction/Game/Player/DualWireActionController.cpp#L2968-L3000)

### 3. 高速で飛んでも次の進路が見えるカメラ

急降下ではキャラクターに近づいて落下先を見せ、ワイヤーが張って体が引かれるときに画角を広げます。路地では壁に遮られやすいため、向かい合う壁の間と建物の角で、それぞれ視界を確保できるカメラ位置を探します。

- [移動状態をカメラへ渡す処理](WireAction/Game/Scenes/WirePlaygroundScene.Camera.cpp#L15) ・ [降下中の構図](WireAction/Engine/Graphics/ThirdPersonCameraController.cpp#L1195)
- [狭い通路でのカメラ](WireAction/Engine/Graphics/ThirdPersonCameraController.cpp#L3042) ・ [建物の角でのカメラ](WireAction/Engine/Graphics/ThirdPersonCameraController.cpp#L3194)

## 街を描く仕組み

高所と路地では、画面に入る建物の数も、近くで見える外壁の細かさも変わります。描画の際は距離とカメラの視野で対象を絞り、距離に合うモデルを選んで、同じ形の建物をまとめて描画しています。

| 見どころ | 実装 |
| --- | --- |
| 建物の描画負荷を抑える | [視錐台カリングとLODの選択](WireAction/Game/Stage/PortCityRenderer.cpp#L520) ・ [インスタンシング](WireAction/Game/Stage/PortCityRenderer.cpp#L597) |
| 朝から夜への変化 | [時刻と光の制御](WireAction/Game/Stage/PortDayCycle.cpp) ・ [街のシェーダー](WireAction/Shaders/Harbor) |
| 動く船の上で飛び上がる | [船の航路](WireAction/Game/Stage/PortTraffic.cpp#L160) ・ [甲板の上昇気流](WireAction/Game/Stage/PortTraffic.cpp#L215) |

## ソースコード一覧

[ゲーム本体](WireAction/Game)　／　[描画・物理・入力](WireAction/Engine)　／　[シェーダー](WireAction/Shaders)　／　[エントリーポイント](WireAction/main.cpp)

このリポジトリは就職作品のコード閲覧用です。モデル、音源、外部ライブラリ、ビルド設定は含めていないため、単体でのビルドや実行はできません。
