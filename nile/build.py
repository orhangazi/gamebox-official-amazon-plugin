"""Build GameBOX's resumable Nile from the CMake-verified upstream archive."""
from pathlib import Path
import subprocess
import sys
import zipfile

base = Path(__file__).resolve().parent
with zipfile.ZipFile("source.zip") as archive:
    archive.extractall("src")
root = Path("src/nile-1.2.0")
dl = root / "nile/downloading"
worker = dl / "worker.py"
source = worker.read_text(encoding="utf8").split("    def execute(self):")[0]
worker.write_text(source + (base / "resume.py.in").read_text(encoding="utf8"), encoding="utf8")
manager = dl / "manager.py"
source = manager.read_text(encoding="utf8")
source = source.replace("if not dl_utils.check_available_space(total_size, game_location):", """
        missing = total_size
        for f in comparison.new:
            path = os.path.join(game_location, f.path.replace(chr(92), "/"))
            if os.path.commonpath([os.path.abspath(game_location), os.path.abspath(path)]) != os.path.abspath(game_location):
                raise ValueError("Invalid game file path")
            for candidate in (path, path + ".patch"):
                if os.path.isfile(candidate):
                    missing -= min(os.path.getsize(candidate), f.size)
                    break
        if not dl_utils.check_available_space(missing, game_location):""")
source = source.replace("        for f in comparison.removed:", """        self.progress_bar.completed = True
        for thread in self.threads:
            thread.result()
        for f in comparison.removed:""")
manager.write_text(source, encoding="utf8")
with zipfile.ZipFile("gamebox-source.zip","w",zipfile.ZIP_DEFLATED) as archive:
    for path in root.rglob("*"):
        if path.is_file() and "__pycache__" not in path.parts:
            archive.write(path, path.relative_to(root))
    for path in base.iterdir():
        if path.is_file():
            archive.write(path, "gamebox/" + path.name)
subprocess.run([sys.executable,"-m","PyInstaller","--onefile","--noconfirm","--name","nile",
                "--distpath","dist","--paths",str(root),str(root/"nile/cli.py")],check=True)
subprocess.run(["dist/nile.exe","--version"],check=True)
