"""Save public Modrinth data for screenshots of the production Discover widgets."""

import concurrent.futures
import hashlib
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
    details = {
        project["id"]: {"body": project.get("body", ""), "gallery": project.get("gallery", [])}
        for project in get("/projects", ids=json.dumps(ids))
    }

    def save_image(url, name):
        parsed = urllib.parse.urlsplit(url)
        if parsed.scheme != "https" or parsed.netloc != "cdn.modrinth.com":
            return
        try:
            (directory / name).write_bytes(read(url, 4 * 1024 * 1024))
        except (OSError, ValueError):
            pass

    def load_project(project):
        project_id = project["project_id"]
        files = get(
            f"/project/{urllib.parse.quote(project_id, safe='')}/version",
            game_versions=json.dumps([VERSION]),
            loaders=json.dumps([LOADER]),
            include_changelog="false",
        )
        if project_id.isalnum():
            save_image(project.get("icon_url") or "", f"{project_id}.cover")
            for image in details.get(project_id, {}).get("gallery", [])[:6]:
                url = image.get("url") or image.get("raw_url") or ""
                key = hashlib.sha256(url.encode()).hexdigest()
                save_image(url, f"{key}.gallery")
        return project_id, files

    with concurrent.futures.ThreadPoolExecutor(max_workers=4) as executor:
        versions = dict(executor.map(load_project, page["hits"]))
    if not any(versions.values()):
        raise RuntimeError("Modrinth returned no version details for the visual check")
    snapshot = {
        "search": page,
        "versions": versions,
        "details": details,
        "minecraft": VERSION,
        "loader": LOADER,
        "preferences": PREFERENCES,
    }
    (directory / "modrinth.json").write_text(json.dumps(snapshot, ensure_ascii=False), encoding="utf-8")
    print(f"Captured {len(versions)} projects from Modrinth for Discover visual checks")


if __name__ == "__main__":
    main()
