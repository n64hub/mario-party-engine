"""Fails when a function a patch replaces is also hooked in the game's N64Recomp configuration.

A game's us.toml puts code into the game's own functions with [[patches.hook]], and its patches/ (and this engine's)
replace whole functions with RECOMP_PATCH. A hook is compiled into the recompiled original, so once a patch replaces
that function the hook is never reached, silently: nothing in the build says so. Mario Party 3 v0.2.43 shipped that way,
a patch over DataRead dropping the Character Models hook at its start, and the party setup on the Star Lift crashed
with the option at High Detail. Such a hook goes into the patch itself, or the patch's change into a hook.

    python -I lib/mario-party-engine/tools/check_patch_hooks.py [<game checkout>]

It reads the game's us.toml (every *.toml at its root with a [patches] table), the game's patches/*.c and this
engine's patches/*.c, the engine's names resolved by the game's patches/*.h #defines (engine_names.h), and exits 1
naming each function both hooked and replaced. Mario Party 1's and 2's CI run it in their build job, after the
submodules.

From N64Recomp-browser v0.295.0 the build catches it too: N64Recomp's game run and patches' run each define
recomp_hooked_function_replaced_by_a_patch_<name>, so such a function is a duplicate symbol and the link fails. That
link needs the game's recompiled code, so the ROM, and CI never links. From v0.296.0 the patches' run, which CI builds
(PatchesLib), fails on it by itself, naming the function, as each game's patches.toml names us.toml in hook_configs.
Mario Party 3's pin is past it, and its CI runs this no more. Mario Party 1 and 2 run it until their N64Recomp-browser
pin reaches v0.296.0, so that a pull request fails, not the next build from the ROM after it has merged; then their
step goes, and this with it.
"""
import re
import sys
import tomllib
from pathlib import Path

ENGINE = Path(__file__).resolve().parents[1]
PATCH = re.compile(r"\bRECOMP_PATCH\b[^;{()]*?\b([A-Za-z_]\w*)\s*\(", re.S)
DEFINE = re.compile(r"^\s*#\s*define\s+([A-Za-z_]\w*)\s+([A-Za-z_]\w*)\s*$", re.M)
COMMENT = re.compile(r"//[^\n]*|/\*.*?\*/", re.S)


def hooked(game: Path) -> dict[str, list[str]]:
    out: dict[str, list[str]] = {}
    for toml in sorted(game.glob("*.toml")):
        with toml.open("rb") as f:
            config = tomllib.load(f)
        for hook in config.get("patches", {}).get("hook", []):
            at = hook.get("before_vram")
            out.setdefault(hook["func"], []).append(f"{toml.name} (hook {'at its start' if at is None else f'before 0x{at:08X}'})")
    return out


def replaced(game: Path) -> dict[str, list[str]]:
    names: dict[str, str] = {}
    for header in sorted((game / "patches").glob("*.h")):
        names.update(DEFINE.findall(COMMENT.sub("", header.read_text(encoding="utf-8"))))
    out: dict[str, list[str]] = {}
    sources = sorted((game / "patches").glob("*.c")) + sorted((ENGINE / "patches").glob("*.c"))
    for source in sources:
        text = COMMENT.sub("", source.read_text(encoding="utf-8"))
        for name in PATCH.findall(text):
            name = names.get(name, name)
            where = source.relative_to(game) if source.is_relative_to(game) else Path("mario-party-engine", source.relative_to(ENGINE))
            out.setdefault(name, []).append(where.as_posix())
    return out


def main() -> int:
    game = Path(sys.argv[1] if len(sys.argv) > 1 else ".").resolve()
    hooks = hooked(game)
    patches = replaced(game)
    clashes = sorted(set(hooks) & set(patches))
    for name in clashes:
        print(f"{name}: replaced by {', '.join(patches[name])} and hooked in {', '.join(hooks[name])}: "
              "the hook is never reached; put it in the patch, or the patch's change in a hook", file=sys.stderr)
    if not clashes:
        print(f"check_patch_hooks: {len(patches)} patched functions, {len(hooks)} hooked ones, none both")
    return 1 if clashes else 0


if __name__ == "__main__":
    sys.exit(main())
