"""Stage declared codec workspace members for conformance tests."""
import json
import shutil
import subprocess


def config(compiler, manifest, root):
    # hirsel config takes manifest paths relative to its working directory.
    projection = json.loads(subprocess.check_output(
        [compiler, "config", "export", manifest.name, "--json"], cwd=manifest.parent))["result"]
    if projection["version"] != 1 or projection["root"] != root:
        raise ValueError(f"{manifest}: expected version 1 {root}")
    return projection["value"]


def option(field):
    return field["fields"][0] if field["case"] == "Some" else None


def stage(compiler, vectors, work):
    codec = vectors.parent
    programs = codec.parent
    workspace = programs / "hirsel.hdata"
    members = config(compiler, workspace, "pkg_v1.Workspace")["members"]
    for member in members:
        source = programs / member
        manifest = config(compiler, source / "hirsel.hdata", "pkg_v1.Package")
        target = work / member
        target.mkdir(parents=True, exist_ok=True)
        files = {"hirsel.hdata", *dict(manifest["sources"])}
        if tests := option(manifest["tests"]):
            files.update(dict(tests["sources"]))
        for _, foreign in option(manifest["foreign"]) or []:
            fields = foreign["fields"]
            if foreign["case"] == "Native":
                files.update(archive["file"] for archive in fields["archives"])
            else:
                files.add(fields["file"])
        for filename in sorted(files):
            destination = target / filename
            destination.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(source / filename, destination)

    shutil.copyfile(workspace, work / "hirsel.hdata")
    fixtures = work / "fixtures"
    fixtures.mkdir(exist_ok=True)
    target = work / codec.name
    for source in vectors.glob("*.hirsel"):
        shutil.copyfile(source, target / source.name)
    composed = subprocess.check_output([
        compiler, "config", "vector-package", "hirsel.hdata", vectors.relative_to(codec) / "test.hdata", fixtures.resolve()
    ], cwd=codec)
    (target / "hirsel.hdata").write_bytes(composed)
    return fixtures
