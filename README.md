# 掼蛋 AI · Relay

**中文** · [English](README.en.md)

Relay 是一个会打掼蛋的 AI，能当你的搭档，也能当你的对手。[点这里就能和它打一局](https://non2003.alwaysdata.net/guandan/)，手机和电脑都行。想叫上朋友，就[开个房间](https://non2003.alwaysdata.net/guandan/?multiplayer)把链接发过去，缺人的位置由 AI 补上。

![牌桌：手牌按点数排好，选中了 8 到 Q 的顺子，下方是不出、提示和出牌按钮](docs/table.jpg)

掼蛋是两两搭档的游戏。拿到牌权以后，是自己接着走，还是趁搭档接得住的时候交过去，每一副都要想很多次。Relay 是“接力”的意思，名字就是这么来的。

## 牌桌上能玩什么

- 和 AI 搭档打一副，或者从 2 一路打到过 A
- 2 到 4 个朋友一起打，也可以去公开匹配。中途有人掉线，AI 先顶上，等人回来再接着打
- 单人练习时看看 AI 建议出什么，以及它觉得另外三家手里有什么牌型
- 打完复盘，逐手对照 AI 的选择，还可以换一种出法重新打
- 逢人配、同花顺、进贡、还贡、抗贡、接风和过 A 都按完整规则来

## 和其他掼蛋 AI 的成绩

Relay 和五个公开的掼蛋 AI 打了 600 场，赢了 411 场。它的出牌网络有 15.9 万个参数，赢下的三个对手都是它的 15 到 25 倍大。

| 对手 | 出牌网络参数 | Relay 赢的整场 | 胜率（95% 区间） | Relay 每副净升级 |
| --- | ---: | ---: | ---: | ---: |
| [DanZero V1T](https://github.com/dashidhy/DanLM) | 259 万 | 115 / 120 | 95.8%（91.7–99.2） | +1.25 |
| [DanKS-Train 0.1.1](https://github.com/Lloomverse/DanKS-Train) | 231 万 | 108 / 120 | 90.0%（85.0–95.0） | +0.95 |
| [DanLM V1](https://github.com/dashidhy/DanLM) | 400 万 | 98 / 120 | 81.7%（75.8–87.5） | +0.76 |
| [Borel Theorem](https://github.com/XiyaoWang0519/Borel) | 7,542 万 | 45 / 120 | 37.5%（29.2–45.8） | −0.20 |
| [guandan-rl 1.16.2](https://github.com/wlx7/guandan-rl) | 556 万 | 45 / 120 | 37.5%（29.2–46.7） | −0.24 |

每个对手打 120 场，每场从 2 打到过 A。同样的牌打两遍，两队换一次座位。Relay 每手最多用 1.5 秒处理器时间，其他 AI 用作者公开的权重和默认设置。测试日期是 2026 年 12 月 30 日。

## 在自己电脑上运行

装好 Node.js（建议 22 或更新的版本），克隆这个仓库，或者[下载压缩包](https://github.com/112003non/non-guandan/releases/latest/download/guandan-ai-relay.zip)，然后运行：

```sh
cd guandan-ai
node test.cjs
node example.cjs
```

示例会打出一副牌的前四手。想在自己的程序里调用 Relay，可以看[接口说明](guandan-ai/README.md)（英文）。

## Relay 怎么出牌

轮到 Relay 时，它看得到自己的手牌和桌上的出牌记录。它先根据进贡、各家剩几张牌，以及之前每一次出牌和过牌，猜另外三家手里可能有什么。

接着它抽出 192 种可能的牌局，把几种候选出法放进同样的牌局里，各往下打最多 16 手，再估计这一队最后能拿第几名，从中选结果最好的出法。往下打的时候，各家的应对按概率来抽，少见的应对也会碰到。轮到打 A，它还会再比较一次。

C++ 源码在 [`src`](src) 里，每个文件做什么、怎么编译，写在[源码说明](src/README.md)里。

## 反馈

发现问题或者有想法，点牌桌右下角的反馈，或者[提个 Issue](https://github.com/112003non/non-guandan/issues)。

## 许可

[CC BY-NC 4.0](LICENSE)，可以在非商业用途下使用、修改和分享，注明出处即可。数据来源和第三方许可见 [NOTICES.md](NOTICES.md)。
