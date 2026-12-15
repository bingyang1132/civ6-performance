"""Minimal stand-in for Civ6 Seed Scout's env.py: hks.py only asks it for the game folder.
The folder comes from the environment variable CIV6_GAME_DIR (run_harness.py --game sets it)."""
import os

BIN_DIRS = [r"Base\Binaries\Win64Steam", r"Base\Binaries\Win64EOS"]


class EnvError(RuntimeError):
    pass


class _Env:
    def get(self, field):
        return os.environ.get("CIV6_GAME_DIR") if field == "game_dir" else None

    def require(self, field):
        v = self.get(field)
        if not v or not os.path.isdir(v):
            raise EnvError("%s not set: pass --game <Civilization VI install folder> or set CIV6_GAME_DIR" % field)
        return v

    def bin_dir(self):
        g = self.require("game_dir")
        for b in BIN_DIRS:
            if os.path.isfile(os.path.join(g, b, "HavokScript_FinalRelease.dll")):
                return os.path.join(g, b)
        raise EnvError("HavokScript_FinalRelease.dll not found under %s\\Base\\Binaries" % g)

    def hid_maps_dir(self):
        return None


def current():
    return _Env()
