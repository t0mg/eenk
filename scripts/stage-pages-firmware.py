#!/usr/bin/env python3
"""
scripts/stage-pages-firmware.py

Stages recent GitHub Release firmware binaries and versioned manifests into
docs/dist/firmware/<tag>/ for CORS-free GitHub Pages serving, and writes a
discovery index at docs/dist/firmware/index.json.

Also preserves top-level docs/dist/manifest.json + docs/dist/firmware/*.bin
pointing to the latest stable release for backwards compatibility with older
clients.

Zero external dependencies (Python 3 stdlib only).
"""

import argparse
import concurrent.futures
import copy
import json
import os
import shutil
import sys
import urllib.error
import urllib.parse
import urllib.request
from datetime import datetime, timezone


def github_headers(accept: str = "application/vnd.github+json") -> dict:
    headers = {
        "User-Agent": "eenk-pages-stager",
        "Accept": accept,
    }
    token = os.environ.get("GITHUB_TOKEN", "").strip()
    if token:
        headers["Authorization"] = f"Bearer {token}"
    return headers


def fetch_json(url: str) -> object:
    req = urllib.request.Request(url, headers=github_headers())
    with urllib.request.urlopen(req, timeout=30) as resp:
        return json.loads(resp.read().decode("utf-8"))


def download_file(url: str, dest: str) -> None:
    os.makedirs(os.path.dirname(dest), exist_ok=True)
    req = urllib.request.Request(url, headers=github_headers("application/octet-stream"))
    with urllib.request.urlopen(req, timeout=120) as resp, open(dest, "wb") as out:
        shutil.copyfileobj(resp, out)


def referenced_binary_names(manifest: dict) -> list[str]:
    names: list[str] = []
    seen: set[str] = set()
    for target in (manifest.get("targets") or {}).values():
        if not isinstance(target, dict):
            continue
        for mode in target.values():
            if not isinstance(mode, dict):
                continue
            for b in mode.get("binaries") or []:
                url = b.get("url") or ""
                name = os.path.basename(urllib.parse.urlparse(url).path)
                if name and name not in seen:
                    seen.add(name)
                    names.append(name)
    return names


def rewrite_manifest_urls(manifest: dict, base_url: str, tag: str | None) -> dict:
    out = copy.deepcopy(manifest)
    if tag:
        out["release"] = tag
    prefix = base_url.rstrip("/")
    if tag:
        prefix = f"{prefix}/{urllib.parse.quote(tag, safe='')}"
    for target in (out.get("targets") or {}).values():
        if not isinstance(target, dict):
            continue
        for mode in target.values():
            if not isinstance(mode, dict):
                continue
            for b in mode.get("binaries") or []:
                url = b.get("url") or ""
                name = os.path.basename(urllib.parse.urlparse(url).path)
                if name:
                    b["url"] = f"{prefix}/{name}"
    return out


def find_file_recursive(root_dir: str, filename: str) -> str | None:
    for root, _, files in os.walk(root_dir):
        if filename in files:
            return os.path.join(root, filename)
    return None


def stage_local_release(
    tag: str,
    prerelease: bool,
    artifacts_dir: str,
    manifest_path: str,
    firmware_dir: str,
    base_url: str,
) -> dict:
    with open(manifest_path, "r", encoding="utf-8") as f:
        manifest = json.load(f)

    rel_dir = os.path.join(firmware_dir, tag)
    os.makedirs(rel_dir, exist_ok=True)

    needed = referenced_binary_names(manifest)
    if not needed:
        raise RuntimeError(f"Manifest for {tag} lists no firmware binaries")

    for name in needed:
        src = find_file_recursive(artifacts_dir, name)
        if not src:
            raise FileNotFoundError(f"Local artifact {name} not found under {artifacts_dir}")
        shutil.copy2(src, os.path.join(rel_dir, name))

    rewritten = rewrite_manifest_urls(manifest, base_url, tag)
    with open(os.path.join(rel_dir, "manifest.json"), "w", encoding="utf-8") as f:
        json.dump(rewritten, f, indent=2)
        f.write("\n")

    print(f"  ✓ Staged local release {tag} ({len(needed)} binaries)")
    return {
        "tag_name": tag,
        "prerelease": prerelease,
        "published_at": datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
        "manifest": f"firmware/{tag}/manifest.json",
    }


def stage_remote_release(rel: dict, firmware_dir: str, base_url: str) -> dict | None:
    tag = rel.get("tag_name") or ""
    assets = {a["name"]: a["browser_download_url"] for a in (rel.get("assets") or [])}
    manifest_url = assets.get("manifest.json")
    if not tag or not manifest_url:
        return None

    rel_dir = os.path.join(firmware_dir, tag)
    os.makedirs(rel_dir, exist_ok=True)

    try:
        manifest_tmp = os.path.join(rel_dir, "manifest.raw.json")
        download_file(manifest_url, manifest_tmp)
        with open(manifest_tmp, "r", encoding="utf-8") as f:
            manifest = json.load(f)
        os.remove(manifest_tmp)

        needed = referenced_binary_names(manifest)
        if not needed:
            return None
        missing = [n for n in needed if n not in assets]
        if missing:
            print(f"  ⚠ Skipping {tag}: missing release assets {missing}", file=sys.stderr)
            shutil.rmtree(rel_dir, ignore_errors=True)
            return None

        for name in needed:
            download_file(assets[name], os.path.join(rel_dir, name))

        rewritten = rewrite_manifest_urls(manifest, base_url, tag)
        with open(os.path.join(rel_dir, "manifest.json"), "w", encoding="utf-8") as f:
            json.dump(rewritten, f, indent=2)
            f.write("\n")

        print(f"  ✓ Staged {tag} ({len(needed)} binaries)")
        return {
            "tag_name": tag,
            "prerelease": bool(rel.get("prerelease")),
            "published_at": rel.get("published_at") or rel.get("created_at") or "",
            "manifest": f"firmware/{tag}/manifest.json",
        }
    except Exception as exc:
        print(f"  ⚠ Failed to stage {tag}: {exc}", file=sys.stderr)
        shutil.rmtree(rel_dir, ignore_errors=True)
        return None


def copy_legacy_top_level(entry: dict, output_dir: str, firmware_dir: str, base_url: str) -> None:
    tag = entry["tag_name"]
    rel_dir = os.path.join(firmware_dir, tag)
    manifest_path = os.path.join(rel_dir, "manifest.json")
    if not os.path.exists(manifest_path):
        return
    with open(manifest_path, "r", encoding="utf-8") as f:
        manifest = json.load(f)

    for name in referenced_binary_names(manifest):
        src = os.path.join(rel_dir, name)
        if os.path.exists(src):
            shutil.copy2(src, os.path.join(firmware_dir, name))

    legacy_manifest = rewrite_manifest_urls(manifest, base_url, tag=None)
    legacy_manifest["release"] = tag
    with open(os.path.join(output_dir, "manifest.json"), "w", encoding="utf-8") as f:
        json.dump(legacy_manifest, f, indent=2)
        f.write("\n")
    print(f"  ✓ Wrote legacy top-level manifest.json + binaries from {tag}")


def main() -> int:
    parser = argparse.ArgumentParser(description="Stage versioned firmware releases for GitHub Pages")
    parser.add_argument("--repo", default="t0mg/eenk")
    parser.add_argument("--base-url", default="https://t0mg.github.io/eenk/firmware")
    parser.add_argument("--output-dir", default="docs/dist")
    parser.add_argument("--max-stable", type=int, default=5)
    parser.add_argument("--max-prereleases", type=int, default=5)
    parser.add_argument("--current-release", default="")
    parser.add_argument("--current-prerelease", default="false")
    parser.add_argument("--current-artifacts", default="")
    parser.add_argument("--current-manifest", default="")
    args = parser.parse_args()

    output_dir = args.output_dir
    firmware_dir = os.path.join(output_dir, "firmware")
    os.makedirs(firmware_dir, exist_ok=True)

    staged: list[dict] = []
    staged_tags: set[str] = set()
    stable_count = 0
    pre_count = 0

    if args.current_release and args.current_artifacts and args.current_manifest:
        is_pre = args.current_prerelease.strip().lower() == "true"
        entry = stage_local_release(
            tag=args.current_release.strip(),
            prerelease=is_pre,
            artifacts_dir=args.current_artifacts,
            manifest_path=args.current_manifest,
            firmware_dir=firmware_dir,
            base_url=args.base_url,
        )
        staged.append(entry)
        staged_tags.add(entry["tag_name"])
        if is_pre:
            pre_count += 1
        else:
            stable_count += 1

    print(f"Fetching releases list for {args.repo}…")
    try:
        releases = fetch_json(f"https://api.github.com/repos/{args.repo}/releases?per_page=30")
    except Exception as exc:
        print(f"  ⚠ Could not fetch GitHub Releases API: {exc}", file=sys.stderr)
        releases = []

    to_fetch: list[dict] = []
    for rel in releases:
        if not isinstance(rel, dict) or rel.get("draft"):
            continue
        tag = rel.get("tag_name") or ""
        if not tag or tag in staged_tags:
            continue
        assets = {a["name"] for a in (rel.get("assets") or [])}
        if "manifest.json" not in assets or not any(n.endswith(".bin") for n in assets):
            continue
        is_pre = bool(rel.get("prerelease"))
        if is_pre:
            if pre_count >= args.max_prereleases:
                continue
            pre_count += 1
        else:
            if stable_count >= args.max_stable:
                continue
            stable_count += 1
        to_fetch.append(rel)
        staged_tags.add(tag)

    if to_fetch:
        print(f"Staging {len(to_fetch)} remote release(s)…")
        with concurrent.futures.ThreadPoolExecutor(max_workers=6) as pool:
            results = list(pool.map(lambda r: stage_remote_release(r, firmware_dir, args.base_url), to_fetch))
        for res in results:
            if res:
                staged.append(res)

    if not staged:
        print("ERROR: No firmware releases were staged.", file=sys.stderr)
        return 1

    # Order newest-first by published_at (ISO-8601 UTC strings sort chronologically)
    staged.sort(key=lambda r: r.get("published_at") or "", reverse=True)

    latest_stable = next((r for r in staged if not r["prerelease"]), None)
    latest_any = staged[0]

    index = {
        "schema_version": 1,
        "generated": datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
        "latestStable": latest_stable["tag_name"] if latest_stable else latest_any["tag_name"],
        "latest": latest_any["tag_name"],
        "releases": staged,
    }
    index_path = os.path.join(firmware_dir, "index.json")
    with open(index_path, "w", encoding="utf-8") as f:
        json.dump(index, f, indent=2)
        f.write("\n")
    print(f"  ✓ Wrote {index_path} ({len(staged)} release(s))")

    # Maintain backwards-compatible top-level manifest.json + firmware/*.bin
    copy_legacy_top_level(latest_stable or latest_any, output_dir, firmware_dir, args.base_url)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
