# Relay 源码

这里是 Relay 出牌用的全部 C++ 源码，编译后就是 [`guandan-ai`](../guandan-ai) 里的引擎。每个文件开头有一句英文说明。

## 一次出牌的过程

1. [`engine.cpp`](engine.cpp) 从 JavaScript 收到局面，[`request.hpp`](request.hpp) 检查输入，并按公开记录重放到当前这一手。
2. [`relay.cpp`](relay.cpp) 调用 [`player.hpp`](player.hpp) 里的 `RelayPlayer`。
3. [`hand_reading.hpp`](hand_reading.hpp) 推测三家的暗牌，抽出 192 种可能的牌局。`player.hpp` 再看每家之前的出牌和过牌，给更说得通的牌局更高的权重。
4. [`lookahead.hpp`](lookahead.hpp) 在这些牌局上比较各种出法，每种往下模拟最多 16 手，由 [`neural.hpp`](neural.hpp) 里的打分网络估计结果。
5. [`cooperation.hpp`](cooperation.hpp) 检查搭档配合。打 A 时，`player.hpp` 会再比较一次。

## 文件

| 内容 | 文件 |
| --- | --- |
| 规则、牌型、发牌 | `game` |
| 输入输出、读取参数 | `engine` `request` `weights` `input` `relay` |
| 出牌网络和打分网络 | `neural` `neural_impl` `network_player` `move_features` |
| 推测暗牌 | `hand_reading` `opponents` `belief` `reading` `style` |
| 模拟和比较出法 | `player` `lookahead` `cooperation` |
| 搭档配合、接牌、送牌 | `partnership` `partner_plan` `team` `team_agent` `reading_advice` `reader` |
| 拆牌、回手、炸弹时机 | `routes` `tactics` `basics` `estimate` `habits` `ranking` `reply` |
| 打 A、拦截、争牌权 | `ace` `escort` `intercept` `tempo` `sweep` |
| 残局精确计算 | `duel` `escort_solver` |

模型参数在 [`guandan.bin.gz`](../guandan-ai/guandan.bin.gz) 里，程序按名字读取。

## 编译

需要 Node.js 和 [Zig 0.14.1](https://ziglang.org/download/)。在本文件夹运行：

```sh
node build.cjs
```

脚本会编译引擎，再和现有的参数一起写回 `guandan-ai/guandan.bin.gz`。源码没有改动时，编译结果和包里的引擎逐字节相同。Zig 不在 `PATH` 里时，把它的路径写在后面：`node build.cjs /path/to/zig`。
