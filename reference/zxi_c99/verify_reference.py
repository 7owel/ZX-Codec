# SPDX-License-Identifier: Apache-2.0
"""Verify the frozen corpus against a built C99 test executable (Python 3.8+)."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parent / "vectors"


def check(condition, message):
    if not condition:
        raise ValueError(message)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def verify(driver, item, zstd):
    path = item["path"]
    data = (ROOT / path).read_bytes()
    check(item["spec"] and len(data) == item["bytes"] and sha(data) == item["sha256"],
          "input length, digest or specification")
    meta = []
    if item["probe"] == "OK":
        meta = [str(item[k]) for k in ("width", "height", "depth", "channels", "alpha", "icc_bytes")]
        icc = subprocess.run([driver, "icc"], input=data, stdout=subprocess.PIPE,
                             check=True, timeout=10).stdout
        check(len(icc) == item["icc_bytes"] and sha(icc) == item["icc_sha256"], "ICC")
    modes = ["status", "with_zstd"] if zstd else ["status"]
    decoded = 0
    for mode in modes:
        full = None
        for case in (item, item["roi"]):
            if case is None:
                continue
            args = [driver, mode]
            if case is not item:
                args.extend(str(case[k]) for k in ("x", "y", "width", "height"))
            run = subprocess.run(args, input=data, capture_output=True, timeout=10)
            expected = [item["probe"], case[mode]] + meta
            actual = run.stderr.decode("ascii", errors="replace").split()
            check(run.returncode == 0 and actual == expected,
                  f"{args[1:]} expected {expected}, got {actual}")
            pixels = run.stdout
            if case[mode] != "OK":
                check(not pixels, "unexpected output on failure")
                continue
            step = item["channels"] * (1 if item["depth"] == 8 else 2)
            check(len(pixels) == case["width"] * case["height"] * step, "pixel count")
            check(sha(pixels) == case["pixels_sha256"], f"{args[1:]} pixel digest")
            if case is item:
                full = pixels
                decoded += 1
                if "pixels_hex" in item:
                    check(pixels == bytes.fromhex(item["pixels_hex"]), "sample bytes")
                if path == "valid/straight-icc.zxi":
                    check(item["alpha"] == 2 and pixels[:4] == bytes([21, 81, 99, 0]),
                          "straight alpha hidden RGB")
            elif full is not None:
                row = case["width"] * step
                start = (case["y"] * item["width"] + case["x"]) * step
                pitch = item["width"] * step
                crop = b"".join(full[start+i*pitch:start+i*pitch+row] for i in range(case["height"]))
                check(crop == pixels, "ROI differs from full image")
    return decoded > 0


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("driver", type=Path, help="path to zxi_ref_c99_test")
    driver = parser.parse_args().driver.resolve(strict=True)
    features = subprocess.check_output([driver, "features"], timeout=10).strip()
    check(features in (b"plain", b"zstd"), "unexpected driver")
    manifest = json.loads((ROOT / "manifest.json").read_text(encoding="utf-8"))
    check(manifest["schema"] == 1 and manifest["decoder"] == "zx_zxi_ref", "manifest schema")
    cases = manifest["vectors"]
    paths = {p.relative_to(ROOT).as_posix() for p in ROOT.rglob("*")
             if p.suffix.lower() in (".zxi", ".zxil", ".zxv1")}
    check(paths and len(cases) == len(paths) and {c["path"] for c in cases} == paths,
          "missing, extra or duplicate fixture")
    check({p.split("/")[0] for p in paths} ==
          {"valid", "invalid", "unsupported", "legacy", "v2.0.0_frozen"}, "missing tier")
    decoded = 0
    for case in cases:
        try:
            decoded += verify(driver, case, features == b"zstd")
        except (ValueError, KeyError, subprocess.SubprocessError) as exc:
            raise SystemExit(f"{case['path']}: {exc}") from exc
    print(f"{len(cases)} fixtures verified, {decoded} full pixel digests checked "
          f"({features.decode()})")


if __name__ == "__main__":
    main()
