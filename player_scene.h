#pragma once
// player_scene.h — 玩家场景（关卡）切换组件
// 坐标系：X 右 / Y 下，单位像素（与 move.h 一致）。
// 独立文件：仅依赖 C++ 标准库，不 include move.h / camera.h；
// 类型放在 ps 命名空间，与其他组件的 Vec2/AABB 互不冲突。
//
// 设计（类 Godot 场景系统）：每个关卡是一个「玩家场景」（SceneDef），
// SceneSwitcher 负责切换、钩子与死亡重生。切换完成后由宿主把新场景的
// spawn 与参数覆盖注入自己的角色组件（如 MoveComponent）与相机。
//
// 最小用法：
//   ps::SceneSwitcher scenes;
//   scenes.addScene({ "level_1", "平原", ps::Vec2{50, 50}, {}, nullptr, nullptr });
//   if (scenes.switchScene("level_1").ok)
//       applyScene(scenes.current());   // 宿主：重置角色位置 / 应用参数覆盖

#include <cassert>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace ps {

// 二维坐标（X 右 / Y 下，像素）
struct Vec2 {
    float x = 0.0f;
    float y = 0.0f;

    constexpr Vec2() = default;
    constexpr Vec2(float x, float y) : x(x), y(y) {}
};

// 场景级参数覆盖：未设置（nullopt）的字段不覆盖宿主默认值。
// 由宿主逐字段应用，例如：
//   if (ov.gravity) mv.params.gravity = *ov.gravity;
struct ParamOverrides {
    std::optional<float> gravity;       // 重力加速度
    std::optional<float> maxFallSpeed;  // 终端下落速度
    std::optional<float> walkAccel;     // 地面水平加速度
    std::optional<float> airAccel;     // 空中水平加速度
    std::optional<float> maxWalkSpeed;  // 最大水平速度
    std::optional<float> jumpSpeed;     // 起跳初速度
    std::optional<int>   maxJumps;      // 最大跳数
};

// 玩家场景定义：一个关卡 / 场景
struct SceneDef {
    std::string id = "";                        // 唯一标识，如 "level_1"
    std::string name = "untitled";              // 显示名
    Vec2 spawn = Vec2{0, 0};                    // 玩家出生点
    ParamOverrides overrides;                   // 本场景参数覆盖
    std::function<void()> onEnter = nullptr;    // 进入钩子：建关卡、设相机边界等
    std::function<void()> onExit = nullptr;     // 离开钩子：存档进度等
};

// 切换结果
struct SwitchResult {
    bool ok = false;
    int  index = -1;
    const char* reason = "";  // "" / "no_scenes" / "unknown_scene"
};

// 玩家场景切换器
class SceneSwitcher {
public:
    // 注册场景（可多次；重复 id 保留先注册者）
    void addScene(SceneDef def) {
        for (const auto& s : scenes_)
            if (s.id == def.id) return;
        scenes_.push_back(std::move(def));
    }

    int sceneCount() const { return static_cast<int>(scenes_.size()); }
    const SceneDef& sceneAt(int i) const { assert(i >= 0 && i < sceneCount()); return scenes_[i]; }

    // 切换到指定场景：先触发当前场景 onExit（若已启动），再进入目标 onEnter。
    // 首次调用（尚无当前场景）视为「开局」，不触发任何 onExit；
    // 传入当前场景 id 为空操作（两个钩子都不触发）。
    // 成功后宿主应取 current() 的 spawn / overrides 注入角色与相机。
    SwitchResult switchScene(const std::string& id) {
        if (scenes_.empty()) return {false, -1, "no_scenes"};
        int idx = -1;
        for (int i = 0; i < sceneCount(); i++)
            if (scenes_[i].id == id) { idx = i; break; }
        if (idx < 0) return {false, -1, "unknown_scene"};
        if (idx == current_) return {true, idx, ""};  // 当前场景短路

        if (current_ >= 0 && scenes_[current_].onExit)
            scenes_[current_].onExit();
        current_ = idx;
        if (scenes_[current_].onEnter)
            scenes_[current_].onEnter();
        return {true, idx, ""};
    }

    bool hasCurrent() const { return current_ >= 0; }
    int  currentIndex() const { return current_; }

    // 当前场景；调用前确保 hasCurrent()
    const SceneDef& current() const {
        assert(current_ >= 0 && current_ < sceneCount());
        return scenes_[current_];
    }

    // 玩家重生：宿主在角色死亡时调用（死亡计数 +1），
    // 随后取 spawnPoint() 重置自己的角色位置与状态。
    void respawn() { deaths_++; }
    int  deaths() const { return deaths_; }

    // 当前场景出生点；宿主需手动转换为自己的坐标类型
    Vec2 spawnPoint() const {
        return hasCurrent() ? scenes_[current_].spawn : Vec2{};
    }

private:
    std::vector<SceneDef> scenes_;
    int current_ = -1;  // -1 表示尚未开局
    int deaths_  = 0;   // 累计死亡数（跨场景不重置）
};

} // namespace ps
