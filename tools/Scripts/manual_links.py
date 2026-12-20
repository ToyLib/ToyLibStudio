"""Check local Markdown destinations and GitHub-style heading fragments."""
from functools import lru_cache
from pathlib import Path
import re
from urllib.parse import unquote, urlsplit

ROOT = Path(__file__).resolve().parents[2]


def lines(page):
    fence = None
    for number, line in enumerate(page.read_text(encoding="utf8").splitlines(), 1):
        match = re.match(r"^\s*(`{3,}|~{3,})", line)
        if match:
            marker = match[1]
            if fence is None:
                fence = marker
            elif marker.startswith(fence):
                fence = None
        elif fence is None:
            yield number, line
    if fence:
        raise ValueError(f"Unclosed code block in {page}")


@lru_cache(None)
def anchors(page):
    result = set()
    for _, line in lines(page):
        result.update(re.findall(r"""<a\s+(?:name|id)=["']([^"']+)""", line))
        if not re.match(r"^#{1,6}\s", line):
            continue
        title = re.sub(r"\[([^]]+)\]\([^)]+\)", r"\1", line.lstrip("# ").strip())
        slug = re.sub(r"[^\w\- ]", "", title.lower()).replace(" ", "-")
        key = slug
        index = 0
        while key in result:
            index += 1
            key = f"{slug}-{index}"
        result.add(key)
    return result


def check(page):
    for number, line in lines(page):
        line = re.sub(r"`[^`]*`", "", line)
        targets = re.findall(r'\]\(([^\s)]*)\)|<(?:img|a)\s+(?:src|href)="([^"]+)"', line)
        for markdown, html in targets:
            url = urlsplit(markdown or html)
            if url.scheme or url.netloc:
                continue
            target = (page.parent / unquote(url.path)).resolve() if url.path else page
            if not target.exists() or (url.fragment and target.suffix == ".md" and
                                       unquote(url.fragment) not in anchors(target)):
                yield f"{page.relative_to(ROOT)}:{number} {markdown or html}"


pages = [ROOT / "README.md", ROOT / "ToyGen/README.md",
         *sorted((ROOT / "doc").rglob("*.md")),
         *sorted((ROOT / "ToyKitGear/Apps").glob("*/README.md"))]
errors = [error for page in pages for error in check(page)]
if errors:
    raise SystemExit("\n".join(errors))
print(f"Checked local links in {len(pages)} pages.")
