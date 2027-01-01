"""Compare the Linux game's fighter colors and battle state with and without local designs."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import json
from pathlib import Path
import tempfile

from linux_color_matrix import DOUBLE, ROWS, purchased
from linux_colors_match import PICKS, VERSUS, bitmap, changed_pixels, snapshot
from linux_media import new_card, play, prepare
from linux_selection import game_symbols

# Palette order in sel_color_get: LP, LK, HP, HK, Assist 1, Assist 2.
ACTIONS = ("b1", "b4", "b2", "b5", "b3", "b6")
SILVER = (8, 47)
SHINE = (9, 50)
VICTORY = (54, 0)
PAIRS = ((0, 52), (7, 57), (58, 16), (34, 1), (18, 55), (20, 45), (11, 17), SHINE, VICTORY, SILVER)
BASE = 2500
PINK, CYAN = 0xFF00CC, 0x00EEFF
MOTIONS = {
    # Ryu's Team Hyper Combo, the flash and the damage to Sentinel.
    (0, 52): ("2510:b3,2510:b6", (2530, 2650, 2780)),
    # Tron lands Beacon Bomb on a jumping Servbot of the same logical color.
    (58, 16): ("2560:p2down,2563:p2left,2566:p2b1,2577:up", (2615, 2780)),
    # Dark Sakura and Mecha Zangief select their own in-game effect palettes.
    (34, 1): ("2510:left,2516:down,2519:left,2520:b4,2750:p2right,2756:p2down,2759:p2right,2760:p2b4",
              (2720, 2950)),
}


def controls(pair, actions):
    keys = []
    for side, fighter in enumerate(pair):
        y, x = next((i, row.index(fighter) + (8 - len(row)) // 2)
                    for i, row in enumerate(ROWS) if fighter in row)
        # Both cursors begin on row 3. Move horizontally first to avoid the empty corners.
        dx, dy = x - 3 - side, y - 3
        path = ["right" if dx > 0 else "left"] * abs(dx) + ["down" if dy > 0 else "up"] * abs(dy)
        prefix = "p2" if side else ""
        keys.extend(f"{1070 + n * 13}:{prefix}{key}" for n, key in enumerate(path))
        keys.append(f"{1180 + side * 7}:{prefix}{actions[side]}")
    return VERSUS + ",".join(keys) + "," + PICKS


def battle(folder, install, seed, disc, symbols, pair, actions, colors, unlock, custom):
    prepare(install, folder, seed)
    design = folder / "umvc2_colors.json"
    if custom:
        changes = [["A1", fighter, color, bank, entry, (0xF0C, 0x0EF)[i]]
                   for i, (fighter, color) in enumerate(zip(pair, colors))
                   for bank in range(1 + (fighter in DOUBLE)) for entry in range(1, 16)]
        design.write_text(json.dumps({"version": 1, "changes": changes}), encoding="ascii")
        before = design.read_bytes()

    keys = controls(pair, actions)
    moves, extra = MOTIONS.get(pair, ("", ()))
    options = {}
    if moves:
        keys += "," + moves
        # Give both players five bars. All moves use the ordinary input path.
        options["MVC2_POKE"] = f"{symbols['vs_sys_work'][0] + 0x5a:x}:2:1285@2420"
    work, size = symbols["pl_work"]
    if pair == SHINE:
        # Start both native idle cycles together. Ice-Man's timer and step,
        # then Colossus's glow step, frame counter and idle state in tlocal.
        options["MVC2_POKE"] = f"{work + 0x2a8:x}:2:1@2504,{work + size//6 + 0x2a4:x}:4:65536@2504"
        extra = (2506, 2508, 2526)
    elif pair == VICTORY:
        # Lower P2's life and run out the clock to reach Thanos's normal win pose.
        changes = [f"{work + size//6 * slot + off:x}:2:8@2502"
                   for slot in (1, 3, 5) for off in (0x420, 0x424)]
        changes.append(f"{symbols['vs_sys_work'][0] + 0x40:x}:2:257@2502")
        options["MVC2_POKE"] = ",".join(changes)
        extra = (2802,)
    marks = (BASE,) + extra
    shots = (*marks, BASE + 1, BASE + 2, BASE + 3) if pair == SILVER else (*marks, BASE + 1)
    play(folder, disc, keys, max(marks) + 12, shots, MVC2_TEST_PADS="2", MVC2_UNLOCK=str(unlock),
         MVC2_STATE_MIN="all", MVC2_STATE_DUMP=",".join(map(str, marks)), **options)
    states = {frame: snapshot(folder, frame, symbols) for frame in marks}
    if pair != VICTORY:
        assert (folder / "savegame.bin").read_bytes() == seed.read_bytes(), pair
    if custom:
        assert design.read_bytes() == before
    else:
        assert not design.exists()
    return states


def compare(root, install, disc, symbols, seed, pair, actions=("b1", "b1"), colors=(0, 0), unlock=1):
    with tempfile.TemporaryDirectory(dir=root) as temp:
        stock, edit = (Path(temp) / name for name in ("stock", "edit"))
        states, edited = (battle(folder, install, seed, disc, symbols, pair, actions, colors, unlock,
                                 folder == edit) for folder in (stock, edit))
        assert states == edited, (pair, "native state or palette changed")
        # Finishing a match records the result. Custom colors must produce
        # the same VMU as the stock fight, including this normal autosave.
        assert (stock / "savegame.bin").read_bytes() == (edit / "savegame.bin").read_bytes(), pair
        state = states[BASE]
        assert state.fight == 4 and state.players == 3, (pair, state.scene)
        point = state.fighters[:2]
        assert tuple(f.id for f in point) == pair, (pair, point)
        assert tuple(f.selected_color for f in point) == tuple(f.fight_color for f in point) == colors, point
        samples = []
        for frame in (BASE, BASE + 1):
            diff = list(changed_pixels(bitmap(stock, frame), bitmap(edit, frame)))
            counts = tuple(sum(rgb == expected for _, _, rgb in diff) for expected in (PINK, CYAN))
            assert min(counts) > 300, (pair, colors, frame, counts)
            assert all(y > 80 for x, y, rgb in diff), (pair, "HUD changed")
            samples.append(len(diff))
        if pair == SILVER:
            # The armor cycles even when idle. Its highlights must still
            # animate. Each step lasts two frames, so sample a full cycle.
            assert any(rgb != CYAN for frame in range(BASE, BASE + 4)
                       for x, _, rgb in changed_pixels(bitmap(stock, frame), bitmap(edit, frame)) if x > 427)

        if pair == SHINE:
            for frame, right, color in ((2506, False, PINK), (2508, True, CYAN)):
                diff = [rgb for x, _, rgb in changed_pixels(bitmap(stock, frame), bitmap(edit, frame))
                        if (x > 427) == right]
                assert diff.count(color) > 300 and len(diff) - diff.count(color) > 1000, (pair, frame)
        elif pair == VICTORY:
            # The companion extends above the standing fighter.
            diff = list(changed_pixels(bitmap(stock, 2802), bitmap(edit, 2802)))
            assert sum(rgb == PINK and y < 175 for _, y, rgb in diff) > 4000
        elif pair == (58, 16):
            assert states[2615].fighters[0].health < point[0].health
            assert 0 < states[2780].fighters[0].tackle_frames <= 120, "Servbot lost the same-color interaction"
        elif pair == (34, 1):
            assert states[2720].fighters[0].obj_flag and states[2950].fighters[1].armor
            assert bitmap(stock, 2950) == bitmap(edit, 2950), "A transformed palette changed"
        elif pair == (0, 52):
            ryu = states[2530].fighters[0]
            assert ryu.team_move == 4 and ryu.hyper_stop and states[2780].fighters[1].health < point[1].health
        print(f"{pair} colors {colors} pass, changed pixels {samples}", flush=True)


def run(install, disc, root, all_fighters, jobs):
    symbols = game_symbols(install / "umvc2", "stage_no", "vs_sys_work")
    seed = new_card(install, disc, root)
    owned = purchased(seed, root / "extra.bin")
    pairs = list(PAIRS)
    if all_fighters:
        rest = [f for row in ROWS for f in row if not any(f in pair for pair in pairs)]
        if len(rest) % 2:  # Ryu also plays the opponent in the victory scenario.
            rest.append(VICTORY[1])
        pairs.extend(zip(rest[::2], rest[1::2]))
        assert len({f for pair in pairs for f in pair}) == 56
    with ThreadPoolExecutor(max_workers=jobs) as pool:
        tests = [pool.submit(compare, root, install, disc, symbols, seed, pair) for pair in pairs]
        for color in range(1, 6):
            tests.append(pool.submit(compare, root, install, disc, symbols, owned, SILVER,
                                     ("b1", ACTIONS[color]), (0, color)))
        for profile, unlock, colors in ((seed, 0, (2, 3)), (seed, 1, (4, 5)), (owned, 0, (4, 5))):
            tests.append(pool.submit(compare, root, install, disc, symbols, profile, (19, 23),
                                     ("b3", "b6"), colors, unlock))
        for test in tests:
            test.result()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("install", type=Path)
    parser.add_argument("disc", type=Path)
    parser.add_argument("--all", action="store_true", help="Compare all 56 fighters at the start of a fight")
    parser.add_argument("--jobs", type=int, choices=range(1, 9), default=1)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="mvc2-fighters-") as directory:
        run(args.install.resolve(), args.disc.resolve(), Path(directory), args.all, args.jobs)
