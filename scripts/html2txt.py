import sys
import re
from html.parser import HTMLParser


class P(HTMLParser):
    def __init__(self):
        super().__init__(convert_charrefs=True)
        self.depth = 0
        self.out = []
        self.skip = 0
        self.pre = 0

    def handle_starttag(self, tag, attrs):
        a = dict(attrs)
        if tag in ("script", "style", "noscript"):
            self.skip += 1
            return
        if self.skip:
            return
        if tag == "div" and a.get("id") == "content":
            self.depth += 1
        if self.depth:
            if tag in ("p", "div", "br", "tr", "li", "h1", "h2", "h3", "h4", "pre", "table"):
                self.out.append("\n")
            if tag in ("td", "th"):
                self.out.append(" | ")
            if tag == "pre":
                self.pre += 1
                self.out.append("\n```\n")
            if tag == "code" and not self.pre:
                self.out.append("`")
            if tag in ("h1", "h2", "h3", "h4"):
                self.out.append("\n## ")
            if tag == "img":
                alt = a.get("alt") or a.get("src") or ""
                self.out.append(f"[IMG {alt.split('/')[-1]}]")

    def handle_endtag(self, tag):
        if tag in ("script", "style", "noscript"):
            self.skip = max(0, self.skip - 1)
            return
        if self.skip:
            return
        if tag == "pre":
            self.pre = max(0, self.pre - 1)
            self.out.append("\n```\n")
        if tag == "code" and not self.pre:
            self.out.append("`")
        if tag == "div" and self.depth:
            self.depth -= 1
        if self.depth and tag in ("p", "div", "tr", "li", "h1", "h2", "h3", "h4"):
            self.out.append("\n")

    def handle_data(self, d):
        if self.skip or not self.depth:
            return
        if self.pre:
            self.out.append(d)
        else:
            d = re.sub(r"\s+", " ", d)
            self.out.append(d)


for f in sys.argv[1:]:
    p = P()
    p.feed(open(f, encoding="utf-8", errors="replace").read())
    t = "".join(p.out)
    t = re.sub(r"\n{3,}", "\n\n", t)
    t = re.sub(r"[ \t]+\n", "\n", t)
    out = f.rsplit("/", 1)[-1].replace(".html", ".txt")
    open(".cache/learnopengl/" + out, "w").write(t)
    print(out, len(t.split()))
