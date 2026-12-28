# 局部骨骼受击

在角色的驱动动画蓝图里，将局部空间姿势通过 `Wc Bone Hit Reaction` 接到 `Output Pose`。只在驱动骨架上接一次。使用 Leader Pose 或运行时重定向的显示模型会跟随驱动姿势。节点的 `Alpha` 默认为 1，调至 0 可以和原受击动画做对照。

## 调整反应

`CBP_SandboxCharacterPlayer` 和 `CBP_MonsterBase` 的 `BoneHitReactionComponent.Config` 共用 `/Game/Data/AnimationData/DA_BoneHitReaction`。修改这份数据资产会同时影响玩家和怪物。要单独调试一方，复制数据资产，再把副本指定给对应角色组件的 `Config`。清空 `Config` 会回退到 C++ 中的 UEFN Mannequin 默认配置。

| 参数 | 用途 |
| --- | --- |
| Impact Scales | 按轻、中、重调整峰值角度，设为 0 可关闭对应等级的局部反应 |
| Hit Bones | 从碰撞骨骼沿父链查找最近匹配的部位。同一骨骼有多个匹配时使用第一项 |
| Links | 每根骨骼的局部旋转权重和响应延迟。父骨骼也会带动子骨骼 |
| Peak Angle | 部位基础峰值角度，单位为度 |
| Recovery Time | 每根骨骼从响应开始到回弹结束的秒数 |
| Max Bone Angle | 同一骨骼多个旋转叠加后的角度上限 |

例如，默认中击命中头部时，头和上颈立即响应，下颈晚 8 毫秒，胸椎晚 16 毫秒。实际可见时刻取决于动画采样帧率。反应使用世界游戏时间，跟随全局时缓和暂停，不随角色自己的 CustomTimeDilation 减速。角色调用 `ResetReactions` 可以清除所有未结束的冲量。

## 事件和线程

1. `OnHitReaction` 在命中通过判定、伤害结算前触发。完全吸收伤害的命中也会触发。没有命中骨骼或未匹配配置时跳过局部反应。
2. `UWcBoneHitReactionComponent` 管理事件订阅、配置和清理。收到本地受击事件后，直接调用计算器添加冲量。
3. `FWcBoneHitReactionCaculate` 优先使用扫掠方向，静止重叠时依次回退到攻击者指向目标的方向和反向命中法线。它结合接触点计算旋转，按每根骨骼独立的延迟采样阻尼回弹。
4. `FAnimNode_WcBoneHitReaction` 在游戏线程 PreUpdate 拷贝旋转快照，动画求值时只使用姿势和快照。节点只改变局部旋转，保留位移和缩放。

排查时先在 ImGui 命中记录中查看命中骨骼，再检查该骨骼或其父级是否映射到配置部位。自动化测试名为 `GameAnimationSample.Animation.BoneHitReaction`。
