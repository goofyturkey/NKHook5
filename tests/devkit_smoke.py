"""Run the portable CLI against synthetic assets, without a game install."""
import io
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import zipfile

binary = Path(sys.argv[1]).resolve()

with tempfile.TemporaryDirectory(prefix="nkh-devkit-") as directory:
    cwd = Path(directory)

    def run(*args):
        result = subprocess.run(
            [str(binary), *args], cwd=cwd, input="", text=True,
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=60,
        )
        if result.returncode:
            raise AssertionError(result.stdout)
        return result.stdout

    assert "--create-mod" in run("--help")
    assert "--run-mod" not in run("--help")

    assets = cwd / "game" / "Assets" / "JSON"
    assets.mkdir(parents=True)
    original = {"value": 1, "unchanged": "keep"}
    (assets / "test.json").write_text(json.dumps(original))
    (cwd / "mdkconf.json").write_text(json.dumps({"gameDir": str(cwd / "game")}))

    run("--create-mod", "Example")
    vanilla = cwd / "Example" / "Vanilla" / "JSON" / "test.json"
    assert json.loads(vanilla.read_text()) == original
    mod_json = cwd / "Example" / "Mod" / "JSON"
    mod_json.mkdir(parents=True)
    modified = {"value": 2, "unchanged": "keep"}
    (mod_json / "test.json").write_text(json.dumps(modified))
    assert "FINAL MERGE" in run("--runmerge", "Example", "JSON/test.json")

    # Python independently reads the produced ZIP and traditional PKZIP-encrypted
    # .jet, checking interoperability rather than just self-consistent output.
    run("--package", "Example", "nkh")
    with zipfile.ZipFile(cwd / "Example.nkh") as archive:
        assert json.loads(archive.read("Assets/JSON/test.json")) == {"value": 2}
        assert json.loads(archive.read("modinfo.json"))["name"] == "Example"

    run("--package", "Example", "jet")
    with zipfile.ZipFile(cwd / "Example.jet") as archive:
        assert json.loads(archive.read("Assets/JSON/test.json", pwd=b"Q%_{6#Px]]")) == modified

    run("--package", "Example", "assetbundles")
    with zipfile.ZipFile(cwd / "Example.zip") as bundle:
        assert json.loads(bundle.read("AssetBundles/packages.json")) == ["Example.jet"]
        with zipfile.ZipFile(io.BytesIO(bundle.read("AssetBundles/Example.jet"))) as archive:
            assert json.loads(archive.read("Assets/JSON/test.json", pwd=b"Q%_{6#Px]]")) == modified

    # An encrypted .jet produced by the packager must also be usable as the
    # vanilla data source on case-sensitive filesystems.
    run("--package", "Example", "jet")
    (cwd / "game" / "Assets" / "BTD5.jet").write_bytes((cwd / "Example.jet").read_bytes())
    run("--update-mod", "Example")
    assert json.loads(vanilla.read_text()) == modified

    run("--package", "Example", "unpacked")
    with zipfile.ZipFile(cwd / "Example_sources.zip") as archive:
        assert "Example/Mod/JSON/test.json" in archive.namelist()

print("DevKit CLI smoke tests passed")
