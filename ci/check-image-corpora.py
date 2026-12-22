"""Compare the image corpora embedded in image_core's laws with their pinned upstreams.

Every upstream file is either a row the laws run, with upstream's own bytes, or an
exclusion listed here with its reason.
"""

from concurrent.futures import ThreadPoolExecutor
import hashlib
import io
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import zipfile

LAWS = Path(__file__).resolve().parents[1] / "image_core"
TOO_LARGE = "too large to embed in the package"
IMAGE_GIF_EXCLUDED = {f"samples/{name}.gif": TOO_LARGE for name in ("gifplayer-muybridge", "moon_impact", "sample_big")}
AVIF_EXCLUDED = {
    "Apple/": "CC BY-SA 4.0",
    "Link-U/": "CC BY-SA 4.0",
    "Netflix/": "CC BY-NC-ND 4.0",
    "Microsoft/": "Chimera is CC BY-NC-ND 4.0 and the rest carry no licence grant",
    "Xiph/": "CC BY-SA 3.0",
}

ROW = re.compile(
    r'(?:^ *// (?P<comment>\S+\.(?:png|gif))(?P<note>:.*)?\n)?^ *(?P<index>\d+) =>\s*'
    r'(?:\w+\(\s*name: "(?P<name>[^"]+)",(?:(?!data:)[^\n]*\n)*? *data: )?b"(?P<data>(?:\\x[0-9a-f]{2})+)"',
    re.MULTILINE)


def rows(source, function, count):
    """The rows of one table as {name: (bytes, note)}, numbered from zero without a gap."""
    text = (LAWS / source).read_text()
    size = int(re.search(rf"^const {count}: u64 = (\d+)$", text, re.MULTILINE)[1])
    tables = re.findall(rf"^fn {function}\(i: u64\).*?^}}$", text, re.MULTILINE | re.DOTALL)
    found = {}
    for table in tables:
        matches = list(ROW.finditer(table))
        if [int(match["index"]) for match in matches] != list(range(len(matches))):
            raise SystemExit(f"{source}: {function} rows are not numbered in order")
        for match in matches:
            name = match["name"] or match["comment"]
            if not name or name in found:
                raise SystemExit(f"{source}: {function} row {match['index']} has no name of its own")
            found[name] = bytes.fromhex(match["data"].replace("\\x", "")), match["note"] or ""
    if len(found) != size:
        raise SystemExit(f"{source}: the law runs {size} {function} rows of {len(found)}")
    return found


def zipped(url, digest):
    data = subprocess.check_output(["curl", "-fsSL", "--retry", "3", "--max-time", "600", url])
    if hashlib.sha256(data).hexdigest() != digest:
        raise SystemExit(f"{url}: unexpected SHA-256")
    with zipfile.ZipFile(io.BytesIO(data)) as archive:
        return {Path(name).name: archive.read(name) for name in archive.namelist() if not name.endswith("/")}


def tree(url, revision, folder, scratch):
    """Every file under folder at revision, as Git blob IDs, and a reader for one of them."""
    checkout = Path(scratch) / Path(url).name
    git = ["git", "-c", "gc.auto=0", "-C", checkout]
    subprocess.run(["git", "init", "-q", checkout], check=True)
    subprocess.run([*git, "remote", "add", "origin", url], check=True)
    subprocess.run([*git, "fetch", "-q", "--depth=1", "--filter=blob:none", "origin", revision], check=True)
    listing = subprocess.check_output([*git, "ls-tree", "-r", revision, f"{folder}/"], text=True)
    blobs = {}
    for line in listing.splitlines():
        entry, path = line.split("\t")
        blobs[path.removeprefix(f"{folder}/")] = entry.split()[2]
    return blobs, lambda name: subprocess.check_output([*git, "cat-file", "blob", blobs[name]])


def blob(data):
    return hashlib.sha1(b"blob %d\0" % len(data) + data).hexdigest()


def compare(corpus, upstream, embedded, excluded, same):
    reasons = {}
    for name in upstream:
        for pattern, reason in excluded.items():
            if name not in embedded and (name == pattern or pattern.endswith("/") and name.startswith(pattern)):
                reasons[name] = reason
    if wrong := {*upstream} ^ {*embedded, *reasons}:
        raise SystemExit(f"{corpus}: neither run nor excluded, or not upstream's: {sorted(wrong)}")
    if unused := [p for p in excluded if not any(n == p or n.startswith(p) for n in reasons)]:
        raise SystemExit(f"{corpus}: exclusions that match nothing: {unused}")
    if changed := [name for name, row in embedded.items() if not same(name, *row)]:
        raise SystemExit(f"{corpus}: bytes differ from upstream: {changed}")
    print(f"{corpus}: {len(embedded)} files run, {len(reasons)} excluded")


def pngsuite(_):
    upstream = zipped("http://www.schaik.com/pngsuite/PngSuite-2017jul19.zip",
                      "f9b919cbc2dbca6284941c50adbe23294e3d6fb1d005a06ef5686835c7d2de60")
    valid = rows("conformance_vectors.hirsel", r"pngsuite_valid_chunk_\d", "PNGSUITE_VALID_COUNT")
    corrupt = rows("conformance_vectors.hirsel", "pngsuite_corrupt", "PNGSUITE_CORRUPT_COUNT")
    if misplaced := [name for name in corrupt if not name.startswith("x")] + [n for n in valid if n.startswith("x")]:
        raise SystemExit(f"PngSuite: names its corrupt files x*, unlike {misplaced}")
    compare("PngSuite", upstream, valid | corrupt,
            {"PngSuite.README": "documentation", "PngSuite.LICENSE": "documentation"},
            lambda name, data, _: upstream[name] == data)


def qoi(_):
    upstream = zipped("https://qoiformat.org/qoi_test_images.zip", "bd557fb208222478d9eefcae59fb473d10e047fd7a8885fcff48861f86599165")
    upstream = {name: data for name, data in upstream.items() if name.endswith(".qoi")}
    compare("QOI", upstream, rows("conformance_vectors.hirsel", "qoi_official_vector", "QOI_OFFICIAL_COUNT"),
            {name: TOO_LARGE for name in ("dice.qoi", "kodim10.qoi", "kodim23.qoi", "wikipedia_008.qoi")},
            lambda name, data, _: upstream[name] == data)


def image_gif(scratch):
    upstream, read = tree("https://github.com/image-rs/image-gif", "a5f89ddc2b29424334244c97456b4a26e208aa7d",
                          "tests", scratch)
    upstream = {name: blob_id for name, blob_id in upstream.items() if name.endswith((".gif", ".png"))}
    embedded = (rows("gif_corpus_vectors.hirsel", "image_gif_checked", "IMAGE_GIF_CHECKED_COUNT")
                | rows("gif_corpus_vectors.hirsel", "image_gif_refused", "IMAGE_GIF_REFUSED_COUNT"))

    def same(name, data, note):
        if length := re.match(r": first (\d+) bytes", note):
            # truncated.rs cuts these samples and names each case for the picture it expects.
            sample = Path(name).stem.removesuffix("-truncated")
            return data == read(f"samples/{sample}.gif")[:int(length[1])]
        return blob(data) == upstream[name]

    compare("image-gif", upstream, embedded, IMAGE_GIF_EXCLUDED, same)


def av1_avif(scratch):
    upstream, _ = tree("https://github.com/AOMediaCodec/av1-avif", "bf4c18d1f3971069b75e87d6ee469790589f4f09",
                       "testFiles", scratch)
    upstream = {name: blob_id for name, blob_id in upstream.items() if name.endswith((".avif", ".avifs"))}
    compare("av1-avif", upstream, rows("avif_corpus_vectors.hirsel", "av1_avif_case", "AV1_AVIF_COUNT"),
            AVIF_EXCLUDED, lambda name, data, _: blob(data) == upstream[name])


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as scratch, ThreadPoolExecutor() as executor:
        for _ in executor.map(lambda check: check(scratch), (pngsuite, qoi, image_gif, av1_avif)):
            pass
