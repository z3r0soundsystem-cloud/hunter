"""
Rewrite the asset table in CREDITS.md from Downloads/polyhaven/credits.json
(written by download_polyhaven.py). Rows for other sources stay as they are.

Usage:  python Tools/assets/update_credits.py
"""
import json
import os

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
CREDITS_MD = os.path.join(ROOT, "CREDITS.md")
CREDITS_JSON = os.path.join(ROOT, "Downloads", "polyhaven", "credits.json")
HEADER = "| Asset | Author | Source | License | Used in |\n|---|---|---|---|---|\n"


def main():
    credits = json.load(open(CREDITS_JSON))
    text = open(CREDITS_MD).read()
    head, _, rest = text.partition(HEADER)
    old_rows = [r for r in rest.splitlines() if r.startswith("|") and "polyhaven.com" not in r and "_none yet" not in r]
    rows = []
    for asset_id, c in sorted(credits.items(), key=lambda kv: (kv[1]["folder"], kv[0])):
        used = f"Content/Forest/{c['folder']}/{asset_id}"
        rows.append(f"| {c['name']} | {', '.join(c['authors'])} | [Poly Haven]({c['url']}) | {c['license']} | `{used}` |")
    open(CREDITS_MD, "w").write(head + HEADER + "\n".join(old_rows + rows) + "\n")
    print(f"{len(rows)} Poly Haven rows written")


if __name__ == "__main__":
    main()
