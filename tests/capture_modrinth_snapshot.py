"""Save public Modrinth data for screenshots of the production Discover widgets."""

import concurrent.futures
import json
import pathlib
import sys
import urllib.parse
import urllib.request

BASE = "https://api.modrinth.com/v2"
VERSION = "1.20.1"
LOADER = "forge"
PREFERENCES = ["quests", "magic"]
HEADERS = {"User-Agent": "AlmaznayaPsina/PhantomLauncher (Windows visual checks)"}


def read(url, limit):
    request = urllib.request.Request(url, headers=HEADERS)
    with urllib.request.urlopen(request, timeout=12) as response:
        payload = response.read(limit + 1)
    if len(payload) > limit:
        raise ValueError(f"Response exceeds {limit} bytes")
    return payload


def get(path, **parameters):
    query = urllib.parse.urlencode(parameters)
    return json.loads(read(f"{BASE}{path}?{query}", 4 * 1024 * 1024))


def main():
    directory = pathlib.Path(sys.argv[1])
    directory.mkdir(parents=True, exist_ok=True)
    facets = [
        ["project_type:modpack"],
        [f"versions:{VERSION}"],
        [f"categories:{LOADER}"],
        [f"categories:{tag}" for tag in PREFERENCES],
    ]
    page = get("/search", limit=8, facets=json.dumps(facets))
    ids = [project["project_id"] for project in page["hits"]]
    descriptions = {
        project["id"]: project.get("body", "")[:48 * 1024]
        for project in get("/projects", ids=json.dumps(ids))
    }

    def load_project(project):
        project_id = project["project_id"]
        files = get(
            f"/project/{urllib.parse.quote(project_id, safe='')}/version",
            game_versions=json.dumps([VERSION]),
            loaders=json.dumps([LOADER]),
            include_changelog="false",
        )
        icon_url = urllib.parse.urlsplit(project.get("icon_url") or "")
        if icon_url.scheme == "https" and icon_url.netloc == "cdn.modrinth.com" and project_id.isalnum():
            try:
                cover = read(icon_url.geturl(), 2 * 1024 * 1024)
                (directory / f"{project_id}.cover").write_bytes(cover)
            except (OSError, ValueError):
                pass
        return project_id, files

    with concurrent.futures.ThreadPoolExecutor(max_workers=4) as executor:
        versions = dict(executor.map(load_project, page["hits"]))
    if not any(versions.values()):
        raise RuntimeError("Modrinth returned no version details for the visual check")
    snapshot = {
        "search": page,
        "versions": versions,
        "descriptions": descriptions,
        "minecraft": VERSION,
        "loader": LOADER,
        "preferences": PREFERENCES,
    }
    (directory / "modrinth.json").write_text(json.dumps(snapshot, ensure_ascii=False), encoding="utf-8")
    print(f"Captured {len(versions)} projects from Modrinth for Discover visual checks")


if __name__ == "__main__":
    main()
