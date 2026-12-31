# Relay · GuanDan AI

[中文](README.md) · **English**

Relay is an AI that plays GuanDan, a Chinese card game for two teams of two. It can be your partner or your opponent. [Play a deal with it in your browser](https://non2003.alwaysdata.net/guandan/), on a phone or a computer. To play with friends, [open a room](https://non2003.alwaysdata.net/guandan/?multiplayer) and send them the link. AI players take any empty seats. The site is in Chinese.

![The table: your hand sorted by rank, a straight from Eight to Queen selected, and buttons for passing, hints and playing](docs/table.jpg)

In GuanDan you win together with your partner. Every time you hold the lead you decide whether to keep going or hand it over while your partner can still use it. That is where the name comes from.

## At the table

- Play one deal with an AI partner, or a full match from Two through Ace
- Play with two to four friends, or join a public table. If someone drops out, AI plays for them until they are back
- In solo practice, see which move Relay suggests and what it thinks the others are holding
- Go back over a finished deal, compare your moves with Relay's, and replay it a different way
- Full rules, including wild cards, straight flushes, tribute and return, and clearing Ace

## Results against other GuanDan AIs

Relay played 600 matches against five public GuanDan AIs and won 411. Its policy network has 158,574 parameters. The three opponents it beat are 15 to 25 times that size.

| Opponent | Policy parameters | Matches Relay won | Win rate (95% interval) | Relay's net levels per deal |
| --- | ---: | ---: | ---: | ---: |
| [DanZero V1T](https://github.com/dashidhy/DanLM) | 2.6 million | 115 of 120 | 95.8% (91.7–99.2) | +1.25 |
| [DanKS-Train 0.1.1](https://github.com/Lloomverse/DanKS-Train) | 2.3 million | 108 of 120 | 90.0% (85.0–95.0) | +0.95 |
| [DanLM V1](https://github.com/dashidhy/DanLM) | 4.0 million | 98 of 120 | 81.7% (75.8–87.5) | +0.76 |
| [Borel Theorem](https://github.com/XiyaoWang0519/Borel) | 75.4 million | 45 of 120 | 37.5% (29.2–45.8) | −0.20 |
| [guandan-rl 1.16.2](https://github.com/wlx7/guandan-rl) | 5.6 million | 45 of 120 | 37.5% (29.2–46.7) | −0.24 |

Each opponent played 120 full matches from Two through Ace. Every set of deals was played twice, with the teams swapping seats. Relay had 1.5 seconds of processor time per move. The other AIs ran with their authors' published weights and default settings. The matches were played on December 30, 2026.

## Run it on your computer

Install Node.js (22 or later is recommended), then clone this repository or [download the ZIP](https://github.com/112003non/non-guandan/releases/latest/download/guandan-ai-relay.zip) and run:

```sh
cd guandan-ai
node test.cjs
node example.cjs
```

The example plays the first four turns of a deal. To call Relay from your own program, see the [API guide](guandan-ai/README.md).

## How Relay chooses a move

On its turn, Relay sees its own cards and everything that has been played. From the tribute, the number of cards each player has left, and every play and pass so far, it works out what the other three might be holding.

It then draws 192 possible deals, plays each candidate move forward in the same deals for up to 16 turns, and estimates where its team would finish. It picks the move with the best result. Replies along the way are drawn by probability, so unusual ones come up too. At level Ace it takes a second look.

The C++ source is in [`src`](src). Each file starts with a short note, and `node src/build.cjs` compiles it with [Zig 0.14.1](https://ziglang.org/download/).

## Feedback

Found a problem or have an idea? Use the feedback button at the bottom right of the table, or [open an issue](https://github.com/112003non/non-guandan/issues).

## License

[CC BY-NC 4.0](LICENSE). You are welcome to use, change and share Relay for noncommercial purposes with credit. Data sources and third-party licenses are in [NOTICES.md](NOTICES.md).
