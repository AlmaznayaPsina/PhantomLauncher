# Modified by Phantom Launcher on 2026-12-13.
"""Capture live Modrinth candidates and file metadata for the Discover quality test."""

import concurrent.futures
import json
import pathlib
import sys
import time
import urllib.error
import urllib.parse
import urllib.request

BASE = "https://api.modrinth.com/v2"
SCENARIOS = {
    "story-rpg": (
        ["rpg", "story", "quests", "bosses"],
        [("rpg story", [], False), ("rpg bosses", ["quests"], False), ("rpg quests", [], False), ("rpg", [], True)],
    ),
    "character-rpg": (
        ["rpg", "character-progression", "open-world"],
        [("rpg progression", [], False), ("rpg open world", [], False), ("rpg skill", [], False), ("rpg", [], True)],
    ),
    "medieval-rpg": (
        ["rpg", "character-progression", "medieval", "bosses", "medium", "low-grind", "mods-300", "ru-quests"],
        [("рпг квесты", [], False), ("rpg progression", [], False), ("medieval rpg", [], False), ("rpg bosses", [], False),
         ("rpg skill", [], False), ("rpg", [], True)],
    ),
    "technology": (["technology"], [("automation", ["technology"], False), ("tech", ["technology"], False), ("", ["technology"], True)]),
    "magic": (["magic"], [("magic", ["magic"], False), ("spellcasting", [], False), ("", ["magic"], True)]),
    "hardcore": (
        ["hardcore", "survival"],
        [("hardcore survival", [], False), ("permadeath", [], False), ("hardcore", ["challenging"], True)],
    ),
    "vanilla-plus": (["vanilla-plus"], [("vanilla plus", [], False), ("vanilla+", [], True)]),
}


def fetch(path, **params):
    url = f"{BASE}/{path}?{urllib.parse.urlencode(params)}"
    request = urllib.request.Request(url, headers={"User-Agent": "AlmaznayaPsina/PhantomLauncher Discover relevance audit"})
    for attempt in range(3):
        try:
            with urllib.request.urlopen(request, timeout=15) as response:
                return json.load(response)
        except urllib.error.HTTPError as error:
            if attempt == 2 or (error.code != 429 and error.code < 500):
                raise
        except (urllib.error.URLError, TimeoutError):
            if attempt == 2:
                raise
        time.sleep(2 ** attempt)


def batches(ids, size=75):
    ids = sorted(set(ids))
    for start in range(0, len(ids), size):
        yield ids[start:start + size]


def main():
    scenarios = {}
    projects = set()
    version_ids = set()
    with concurrent.futures.ThreadPoolExecutor(max_workers=4) as executor:
        for name, (preferences, routes) in SCENARIOS.items():
            limit = min(25, 150 // len(routes))

            def search(request):
                offset, route = request
                query, categories, updated = route
                facets = [["project_type:modpack"]]
                if categories:
                    facets.append([f"categories:{category}" for category in categories])
                return fetch("search", offset=offset, query=query, facets=json.dumps(facets), limit=limit,
                             index="updated" if updated else "relevance")

            pages = list(executor.map(search, [(offset, route) for offset in (0, limit) for route in routes]))
            scenarios[name] = dict(preferences=preferences, routes=routes, pages=pages, limit=limit)
            for page in pages:
                for hit in page["hits"]:
                    projects.add(hit["project_id"])
                    if hit.get("latest_version"):
                        version_ids.add(hit["latest_version"])
        bodies = {
            project["id"]: project.get("body", "")[:48 * 1024]
            for batch in batches(projects)
            for project in fetch("projects", ids=json.dumps(batch))
        }
        versions = {
            version["id"]: version
            for batch in batches(version_ids, 30)
            for version in fetch("versions", ids=json.dumps(batch))
        }
    output = pathlib.Path(sys.argv[1])
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(json.dumps(dict(scenarios=scenarios, bodies=bodies, versions=versions), ensure_ascii=False), encoding="utf-8")
    print(f"Captured {len(scenarios)} scenarios, {len(projects)} distinct projects, {len(versions)} real version records")


if __name__ == "__main__":
    main()
