# HUB Game Engine

简单的 2D 游戏引擎（C++），提供平台跳跃游戏的移动与相机组件。
仅依赖 C++17 标准库（`<cmath>` / `<algorithm>`），无第三方依赖。

## 文件结构

| 文件 | 说明 |
| --- | --- |
| `move.h` | 平台跳跃移动组件（全局命名空间） |
| `camera.h` | 平滑跟随相机（`cam` 命名空间） |
| `player_scene.h` | 玩家场景（关卡）切换与重生（`ps` 命名空间） |

各头文件互不引入（自包含，仅依赖标准库），可在同一工程中同时使用，基本类型用各自命名空间隔离，互不冲突。

## 约定

- 坐标系：X 向右为正，Y 向下为正，单位像素（godot 习惯）。
- 时间基准：60 FPS，`dt = 1.0f` 表示一帧；掉帧或高速时用 `dt > 1` 缩放。

## move.h — 移动组件

### 接入瓦片碰撞

实现 `TileCollider` 接口，`isSolid` 返回该瓦片是否实体：

```cpp
#include "move.h"

class MyWorld : public TileCollider {
public:
    int  tileSize() const override { return 16; }                 // 瓦片边长
    bool isSolid(int tx, int ty) const override {
        return tiles[ty * W + tx] & 1;   // 你的地图数据
    }
};
```

### 每帧驱动

```cpp
MoveComponent player;          // params / state / 调好参数
MyWorld world;
InputState input{left, right, jumpPressed, jumpHeld};

player.update(input, &world);           // 正常带碰撞
player.update(input, nullptr);         // 纯空中（不碰撞）

// 常用状态
Vec2  pos   = player.state.pos;         // 角色中心
Vec2  vel   = player.state.vel;         // 速度
int   face  = player.facingDir();       // 1 右 / -1 左
AABB  box   = player.state.hitbox(player.params);
```

### 主要参数（`player.params`）

| 参数 | 默认 | 说明 |
| --- | --- | --- |
| `gravity` | 0.45 | 重力加速度 |
| `maxFallSpeed` | 13 | 终端下落速度 |
| `walkAccel` / `airAccel` | 0.35 / 0.20 | 地面 / 空中水平加速度 |
| `maxWalkSpeed` | 4.2 | 最大水平速度 |
| `jumpSpeed` | 9.5 | 起跳初速度 |
| `jumpCutMul` | 0.4 | 松跳截断系数（跳高控制） |
| `maxJumps` | 1 | 最大跳数（2 = 二段跳） |
| `coyoteFrames` | 6 | 离台宽限帧数 |
| `jumpBufferFrames` | 8 | 提前按跳缓冲帧数 |
| `hitboxW` / `hitboxH` | 18 / 30 | 碰撞盒尺寸 |

其他工具方法：`tryJump()`（手动起跳，二段跳用）、`onLanded()` / `onAirborne()`（外部碰撞后刷新着地状态）。

## camera.h — 相机

所有类型在 `cam` 命名空间内（`cam::Camera`、`cam::CameraParams`、`cam::Vec2` …）。

### 每帧驱动

```cpp
#include "camera.h"

cam::Camera camera;
camera.params.viewportSize = {1280, 720};          // 视口尺寸
camera.setWorldBounds({0, 0}, {2000, 800});        // 地图范围，视野不出界
camera.setLerp(0.12f);                             // 跟随紧度

// 传入角色中心与速度，完成平滑跟随 + 前瞻 + 震屏衰减
// camera.h 与 move.h 相互独立：cam::Vec2 与全局 Vec2 需手动逐字段转换
camera.update({player.state.pos.x, player.state.pos.y},
              {player.state.vel.x,  player.state.vel.y});
```

### 坐标转换

```cpp
// 注意：这里的参数与返回值都是 cam::Vec2；与 move.h 混用时先逐字段转换
cam::Vec2 screen = camera.worldToScreen(worldPos);     // 世界 -> 屏幕
cam::Vec2 world  = camera.screenToWorld(mousePos);     // 屏幕 -> 世界
cam::Vec2 offset = camera.offset();                    // 渲染平移量（含震屏偏移）
cam::AABB view = camera.viewAABB();               // 当前视野的世界区域（裁剪/加载用）
```

### 震屏与瞬移

```cpp
camera.shake(0.8f);          // 触发震屏（强度 0~1，随帧衰减）
camera.snapTo({player.state.pos.x, player.state.pos.y});  // 瞬移到角色位置（关卡通关、读档时用）
camera.reset();                     // 回到原点
```

### 主要参数（`camera.params`）

| 参数 | 默认 | 说明 |
| --- | --- | --- |
| `lerpFactor` | 0.12 | 跟随系数（越大越紧，1 = 瞬移） |
| `lookAheadSpeed` / `lookAheadMul` | 12 / 22 | 速度越快镜头前移越多 |
| `shakeMaxMag` / `shakeDecay` | 8 / 0.90 | 震屏最大振幅 / 每帧衰减 |
| `margin` | 0 | 相机可超出世界边缘的缓冲像素 |

## player_scene.h — 关卡 / 场景切换

类似 Godot 的场景系统：每个关卡是一个「玩家场景」，`ps::SceneSwitcher` 负责
切换、进入 / 离开钩子与死亡重生。本文件不引入 `move.h`，切换完成后由宿主把
新场景的出生点与参数覆盖注入角色组件与相机。

### 注册与切换

```cpp
#include "player_scene.h"

ps::SceneSwitcher scenes;

scenes.addScene({
    "level_1", "平原", ps::Vec2{50, 50},
    ps::ParamOverrides{},            // 用默认手感
    []{ /* 进入：建关卡、设相机边界 */ },
    []{ /* 离开：存档 */ }
});

ps::ParamOverrides space;            // 太空关：低重力、轻跳跃
space.gravity = 0.25f;
space.jumpSpeed = 7.0f;
scenes.addScene({"level_2", "太空", ps::Vec2{10, 10}, space, nullptr, nullptr});

if (scenes.switchScene("level_1").ok)
    applyScene(scenes.current());
```

### 应用场景到角色

`ps::Vec2` 与 `move.h` 的全局 `Vec2` 需手动转换；参数覆盖逐字段应用
（只覆盖设置的字段）：

```cpp
void applyScene(const ps::SceneDef& def) {
    player.state.pos = {def.spawn.x, def.spawn.y};
    player.state.vel = {0, 0};

    const auto& ov = def.overrides;
    if (ov.gravity)      player.params.gravity      = *ov.gravity;
    if (ov.maxFallSpeed) player.params.maxFallSpeed = *ov.maxFallSpeed;
    if (ov.jumpSpeed)    player.params.jumpSpeed    = *ov.jumpSpeed;
    if (ov.maxJumps)     player.params.maxJumps     = *ov.maxJumps;

    camera.snapTo({player.state.pos.x, player.state.pos.y});  // cam::Camera
}
```

### 死亡与重生

```cpp
if (player.state.pos.y > killY) {
    scenes.respawn();              // 死亡计数 +1
    player.state.reset();
    applyScene(scenes.current());  // 回到出生点
}
// scenes.deaths() 查询累计死亡数（跨场景不重置）
```

## 组合用法（最小示例）

```cpp
#include "move.h"
#include "camera.h"
#include "player_scene.h"

// 全局 Vec2 与 cam::Vec2 是不同类型，宿主写转换 helper
cam::Vec2 asCam(const Vec2& v) { return {v.x, v.y}; }

MyWorld    world;
MoveComponent player;
cam::Camera   camera;

player.state.pos = {50, 50};
camera.params.viewportSize = {1280, 720};
camera.setWorldBounds({0, 0}, {2000, 800});

// 开局：进入第一个玩家场景
ps::SceneSwitcher scenes;
scenes.addScene({"level_1", "平原", ps::Vec2{50, 50}, ps::ParamOverrides{}, nullptr, nullptr});
scenes.switchScene("level_1");
player.state.pos = {scenes.current().spawn.x, scenes.current().spawn.y};

while (running) {
    // 1. 输入 -> 移动
    player.update(readInput(), &world);

    // 2. 移动 -> 镜头
    camera.update(asCam(player.state.pos), asCam(player.state.vel));

    // 3. 渲染：先平移镜头，再画视野内的瓦片与角色
    renderer.translate(camera.offset());
    for (auto& tile : visibleTiles(camera.viewAABB()))
        renderer.draw(tile);
    renderer.drawSprite(player.state.pos, player.facingDir());
}
```
