# Cheats: research notes (2026-12-04)

How the cheats in the F1 menu's Cheats tab were found, what was verified, and leads for more. Addresses are GFTE01
(USA). The gameplay module (C/L/V) is loaded at 0x80400000 in a match; its .bss addresses below are only valid
while `widescreen::inMatch()` (the front-end module uses the same range outside a match).

## Tools (trainer-style search)

- `MGTT_MEMDUMP=first-last/step`: MEM1 snapshots (24 MB each, memdump_<frame>.bin in the run dir) at game
  frames (same clock as MGTT_SHOT and MGTT_INPUT_CLOCK=reads). Diff snapshots across a swing; delete them after.
- `MGTT_WATCH=addr,...`: log words when they change (per retrace). `MGTT_WATCHW=addr,...`: same with the guest
  call stack and recent functions (finds the code that writes a value; slow).
- `MGTT_POKE=addr=value[/8|/16],...`: constant writes (test a cheat before coding it).
- Disassembly of overlay code: copy a snapshot to build/mem_trap.bin, then `python -I build/ovl_re/d.py ram ADDR N`.
- Scripted swing on hole 1 (Lakitu Cup, stroke play, warm cache build/runs/pw2): MGTT_INPUT
  `900:START,1000:START,1100:A,1180:A,1450:A,1650:A,1800:A,2000:A,2200:A,2400:A` then `2440:A` starts the swing
  and `2480:A` sets the power (Auto hits at once). `2440:B` first switches to a power shot.

## Shot meter (gameplay .bss 0x80523CA4)

| Offset | Meaning (observed) |
|---|---|
| +0x00 | after the power press: frames until the cursor is back at the start (negative, counts up to 0) |
| +0x08 | impact offset. Manual: follows the cursor; Auto: random about -2..2 each frame (0x8046E4FC) |
| +0x14 | frames since the swing started (power phase) |
| +0x18 | the 100% power mark (60 on hole 1, driver) |
| +0x1C / +0x20 | 90 when the power / impact was exact (timers counted down by 3) |
| +0x34 | current golfer's struct (0x804ECB84 for player 1 on hole 1) |

Golfer struct: +0x184 computer-player flag (presses generated from +0x1AC..), +0x1C4 swing state (0..13,
jump table in 0x80412F6C), +0x234 Auto (A at the power press), +0x250 meter half length, +0x25C player record
(0x804ECE70 + n*0x5204). Player record +0x5200: power shots left (6 per round).

## Round info (player record +8 = 0x806CB340 + n * 0x1C8)

+0xE2 lie (halfword), +0xE8 the ball (+0x4C state 1 rest, 2 flight, 3 rolling, 4 in the cup), +0x1BC strokes on
the hole, +0x1BD putts. 0x8026BB60 = the game's copy of pad 1 buttons (A 0x100, Z 0x10).

## Debug switches (0x80018B78)

`0x80018B78(id)` returns bit (id & 15) of halfword (id >> 4) of the table at 0x8023F9F8 (all zero in a normal
game). Switch 41 zeroes the Auto impact offset (the perfect impact cheat sets bit 9 of 0x8023F9FC). Other ids
called with a constant (call sites from a match snapshot; untested): 1, 15-25, 35, 37-40, 42, 46-49, 51, 53, 54,
57-60, 62, 63, 65-67, 74, 78, 79, 105-110, 112-114, 129, 130, 161, 162, 164-166, 168, 169, 172, 173, 254, 255.
Some are read in the swing code (50 and 106 set the meter speed value at golfer +0x23C, 51 in 0x80424608). Each is
a lead for another cheat: set it with MGTT_POKE (halfword 0x8023F9F8 + (id >> 4) * 2, bit id & 15) and watch.

## Dolphin GFTE01.ini codes, checked here

| Code | Address | Result |
|---|---|---|
| Unlock all tours / players | 0x8022A3CE / 0x8022A3CC | used by unlock_all (verified earlier) |
| Infinite power shots | 0x804F2070 (+0x5204 per player) | verified: a power shot took it 6 -> 5; the cheat puts it back |
| Always 1st stroke | 0x806CB4FC (+0x1C8 per player), top byte = strokes | added (one_stroke): count kept at 1 over 3 holes; the 12-stroke give-up then never triggers |
| Ball terrain always fairway | 0x806CB422 | added (fairway_lie) for the lies seen: 3, 4, 0x0A -> 1 (0 tee, 1 fairway, 2 green, 0x0B fringe left alone; water/OB codes unknown) |
| No wind | 0x804E6854 (float m/s; 0x804E6850 direction) | added (no_wind): 30.0 poked showed 67 mph and moved the drive ~80 units; with no_wind the drive landed bit-exactly where the calm run did |
| Infinite mulligans | 0x804F2071 (record +0x5201; +0x5202 = used) | added (infinite_mulligans, held at 99): the game then offers Continue / Mulligans after each shot; taking one went 99 -> 98, replayed the stroke, back to 99 |
| 999 coins P1 | 0x806CB342 (round info +0x02) | added (max_coins): Coin Attack HUD counter showed 999 (collected coins counted 1 -> 4 without the cheat). Route: Play Mode carousel, 7 x RIGHT from Star Tournament |
| Press Z before landing to go in hole | code patch at 0x80418834 | added without a code patch (z_to_hole): Z held while the ball state is 2/3 puts the ball (0x806CB428: +0x4C state, +0x50 velocity, +0x9C position) on the cup 0x804E6864 at rest; the game holed it (state 4) and finished the hole at 1 stroke |
