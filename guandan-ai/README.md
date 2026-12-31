# GuanDan AI by non

**Relay** · [Project](https://github.com/112003non/non-guandan) · [Play on nonPlay](https://non2003.alwaysdata.net/guandan/) · [Credits and terms](NOTICES.md)

Ask Relay for a move using the current player's hand and the public action history. The package runs locally and includes the WebAssembly engine and its model weights.

## Quick start

Install Node.js (22 or later is recommended) and run these commands in the `guandan-ai` folder.

```sh
node test.cjs
node example.cjs
```

The example starts a fixed deal with South on lead and prints the first four turns. After each turn it adds the move to the public history. Relay thinks against a clock, so its moves can differ from one computer to another.

## Use the JavaScript API

```js
const {createPlayer} = require("./index.cjs");

async function main() {
  const player = await createPlayer();
  const move = player.choose({
    level: 2, first: 0, history: [],
    hand: [0,1,2,2,4,6,8,10,11,15,16,18,22,23,27,30,32,33,37,39,42,43,44,45,45,46,49]
  });
  console.log(move);
}
main().catch(console.error);
```

The expected opening move is `[6,12,0,32,33,37,39,42,43]`, three consecutive pairs from Tens through Queens. Reuse the player across turns. `choose()` is synchronous, so run it in a worker if the caller needs to stay responsive. If the engine reports an invalid position or an internal error, correct the input and create a fresh player.

### Position

| Field | Meaning |
| --- | --- |
| `level` | Current level rank from 2 to 14. Jack, Queen, King and Ace are 11 through 14. |
| `first` | Opening seat for this deal. South, East, North and West are 0 through 3. |
| `hand` | Remaining cards of the player whose turn it is, after any tribute exchanges. Supply only this player's cards. |
| `seed` | Reproduce an engine-generated deal by its numeric seed. Supply exactly one of `hand` and `seed`. |
| `history` | All public actions since the opening lead, including passes, in order. Use `[]` at the start of the deal. |
| `ace_owner` | Optional attacking partnership at Ace. Use 0 for South–North or 1 for East–West. |
| `exchanges` | Optional list of `[giver, receiver, tributeCard, returnCard]` entries. |
| `anti` | Seats excused from giving tribute. Use this only when no exchanges were made. |
| `people` | Optional human seat bitmask. Bit `n` represents seat `n`. The default of 1 marks South as the only human. |
| `past` | Optional table history from previous deals, four rows of 12 nonnegative counters. Omit this field when starting a new match or when the counters are unavailable. |

Encode a standard card as `4 * (rank - 2) + suit`. Spades, hearts, clubs and diamonds are 0 through 3. The low and high jokers are 52 and 53. Both decks use the same identifiers. A wild card keeps its physical card identifier even when it stands for another rank.

### Actions

`choose()` returns `[type, mainRank, auxiliary, ...cardIds]`. Append the entire array to `history` when the move is played. A pass is `[0,0,0]`. For runs, the main rank is the highest rank, with 5 used for A–2–3–4–5. The auxiliary field carries the pair rank in a full house and the suit in a straight flush.

| Type | Combination | Type | Combination |
| ---: | --- | ---: | --- |
| 0 | Pass | 6 | Three consecutive pairs |
| 1 | Single | 7 | Two consecutive triples |
| 2 | Pair | 8 | Bomb |
| 3 | Triple | 9 | Straight flush |
| 4 | Full house | 10 | Four jokers |
| 5 | Straight | | |

Your game manages turns, validates moves, scores deals and advances levels. Stop requesting actions once the deal is over. `SHA256SUMS` lists the file checksums.

The [project page](https://github.com/112003non/non-guandan) covers how Relay chooses a move and its results against other GuanDan AIs. The C++ source is in [`src`](https://github.com/112003non/non-guandan/tree/main/src).
