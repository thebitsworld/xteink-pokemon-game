# Project board

One page over this project's work, for the owner: what waits for a merge, for a test on a real reader or for a decision, the unmerged
branches, the firmware images and the releases.

```sh
node scripts/dev/board/server.mjs     # http://127.0.0.1:8790
```

- Needs Node and git only. It reads and never writes: PLAN.md stays the one list. The page reads again every 30 seconds.
- An item's state comes from PLAN.md and from commits that name it (`PLAN 249`) on branches not in main; a subject starting with
  `WIP` marks it unfinished. The page can show PLAN.md of a branch that changes it.
- Only this computer can open it. `BOARD_PORT` and `BOARD_FIRMWARE` (default `~/firmware-builds`) change the defaults.
- The owner follows the work on the phone on another page: see "The owner's progress page" in CLAUDE.md.
- The owner's Agent Hub (another repo) is the board over all projects; this one needs neither it nor an account.
