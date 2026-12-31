#!/usr/bin/env python3
"""
Build Wren x FM-1's install page into one file.

    python3 -I page/build.py [--firmware PATH] [--built-from COMMIT] [--out DIR | --site DIR] [--test-fixture]

  page/generate.html  ->  build/page/Wren × FM-1.html   the steps and the installer, with page/site.css and page/skin.css

The source keeps Frank x FM-1's file names, since this page began as that one (settled 2026-11-22).

THE SITE BUILD, --site DIR, writes wren-fm1.html for samplefound.com instead, into DIR, the site's apps/
folder. It differs in three ways only: the fonts are the site's own ../assets/fonts/ files, since its
Content-Security-Policy (font-src 'self') refuses data: fonts, the links to the site are relative, and its
head has the tags every page on the site has, for a search result and a shared link.

THE PAGE CARRIES THE FIRMWARE, which only the Windows laptop builds: PATH is the page its
`build.bat --package` writes, FM1-Official-Open-Source.html, by default firmware/FM1-Official-Open-Source.html
(gitignored). page/firmware.py reads and checks it, and the page embeds the package, its GPL source link and
its license notices. Without a firmware that passes, nothing is built, any old copy of the page in DIR is
removed, and the exit status is 1.

A FIRMWARE BUILT FROM OTHER SOURCE IS REFUSED, AND NOTHING IS WRITTEN. The page describes the firmware
from app/ as it is here (its release), so app/ must be exactly the commit the firmware's source link names
(page/firmware.py stale()). When it isn't, build.py says how to get a firmware that matches: push this
commit, run build.bat --package on the laptop with FM1_SOURCE_URL naming it, and copy the page into
firmware/. A release's link names the public repo's tag, which doesn't exist when the laptop builds, so
--built-from names the commit it built. --test-fixture skips that check for page/test's fixtures, whose source link names no commit,
and refuses to write into build/page.

The source's markers are filled: M-VAVE's three workbench scripts from sdk/ (WebUpdate.js, Samples.js,
I18n.js), the page's own script (page/generate.js) and styles, the fonts in page/fonts/ and the pictures in
page/img/ as base64 (tools/screens/run.sh's color-neon, and the Play step's screens in play/, drawn by
tools/screens/play.sh), a build stamp,
and the firmware's release, which the page names the firmware by: RENDER_RELEASE from app/screen.c
(digits and dots) and then RENDER_BETA (a beta's capitals and digits, empty for a release), as in 1.0B1.
Without either, nothing is written.

M-VAVE'S SCRIPTS GO IN UNCHANGED, AND THAT IS CHECKED, NOT ASSUMED. Each must match the SHA-256 that
sdk/manifest.json pins for it, the same pin sdk/Build.ps1 holds the firmware build to, or nothing is
written. The page's transfers to the FM-1 run on exactly the code M-VAVE's own workbench runs.

The stamp names the commit, and says when page/ has changes that aren't committed, so the footer of a
page on any machine says which build it is.

Standard-library python3 only.
"""
import base64
import datetime
import hashlib
import json
import os
import re
import subprocess
import sys

PAGE = os.path.dirname(os.path.realpath(__file__))
ROOT = os.path.dirname(PAGE)
OUT_DIR = os.path.join(ROOT, "build", "page")
SOURCE = "page/generate.html"
NAME = "Wren × FM-1"
OUT_NAME = NAME + ".html"
SITE_NAME = "wren-fm1.html"
HOME, SITE_HOME = 'href="https://samplefound.com/', 'href="../'      # home, and Wren's page there twice
# What a browser tab and a search result show on the site. The double-click page keeps the name alone.
TITLE = "Wren × FM-1: chord generator firmware"
# What a search result and a shared link say on the site: the page's description, and its picture there with the picture's words.
ABOUT = "Play chords on a synth or a computer from an M-VAVE FM-1. Install Wren over USB from Chrome, then learn every move."
SHARE = ("wren", "Wren, chord generator: finds a voice for every chord.")
# What the source must hold exactly, its script included: includes, styles, fonts, pictures, stamps and releases.
MARKERS = (4, 2, 5, 1, 1, 2)
PINNED = ("sdk/WebUpdate.js", "sdk/Samples.js", "sdk/I18n.js")
OURS = ("page/generate.js",)
STYLES = ("page/site.css", "page/skin.css")
FIRMWARE_DEFAULT = os.path.join(ROOT, "firmware", "FM1-Official-Open-Source.html")
sys.path.insert(0, PAGE)
import firmware  # noqa: E402  (page/firmware.py)


def die(msg):
    sys.stderr.write("build.py: %s\nNothing was written.\n" % msg)
    sys.exit(1)


def site_head(html):
    """The tags every page on the site has after its title, which a page opened from disk has no use for."""
    title = re.findall(r"<title>([^<]+)</title>\n", html)
    if len(title) != 1 or "canonical" in html:
        die("%s has %d titles, or a canonical link already." % (SOURCE, len(title)))
    url = "https://samplefound.com/"
    at = url + "apps/" + SITE_NAME[:-len(".html")]
    og = [("type", "website"), ("site_name", "Sample Found"), ("title", TITLE), ("description", ABOUT), ("url", at),
          ("image", url + "assets/share/%s.png" % SHARE[0]), ("image:type", "image/png"), ("image:width", "1200"), ("image:height", "630"), ("image:alt", SHARE[1])]
    tags = ['<meta name="description" content="%s">' % ABOUT, '<link rel="canonical" href="%s">' % at]
    tags += ['<meta property="og:%s" content="%s">' % t for t in og]
    tags += ['<meta name="twitter:card" content="summary_large_image">', '<link rel="icon" href="../favicon.ico" sizes="16x16 32x32 48x48">',
             '<link rel="apple-touch-icon" href="../assets/marks/sample-found/sf-icon-180.png">']
    return html.replace("<title>%s</title>\n" % title[0], "<title>%s</title>\n" % TITLE + "\n".join(tags) + "\n", 1)


def read(rel):
    with open(os.path.join(ROOT, rel), "rb") as fh:
        return fh.read()


def rebuild(why, fw):
    """A firmware that app/ here doesn't match: what's wrong, and how to get one that does."""
    def git(*args):
        try:
            return subprocess.run(["git", "-C", ROOT] + list(args), capture_output=True, text=True).stdout.strip()
        except OSError:
            return ""
    head, dirty = git("rev-parse", "HEAD"), git("status", "--porcelain", "--untracked-files=all", "--", "app")
    pinned = re.search(r"/archive/[0-9a-f]{7,40}\.zip$", fw["source"])
    tagged = "/archive/refs/tags/" in fw["source"]
    commit = "<that commit's full hash>" if dirty or not head else head
    url = re.sub(r"[0-9a-f]{7,40}\.zip$", lambda m: commit + ".zip", fw["source"]) if pinned else fw["source"] if tagged else "the https:// address of that commit's source archive"
    step = "commit app/'s changes and push that commit" if dirty else "push this commit (%s)" % (head[:7] or "HEAD")
    return ("%s. The page describes the firmware from app/ as it is here, so it would describe firmware other than the one "
            "%s installs. Rebuild the firmware from this source: %s, pull it on the Windows laptop, run "
            "build.bat --package there with FM1_SOURCE_URL set to %s, and copy its build\\official-web\\FM1-Official-Open-Source.html "
            "into this repo as firmware/FM1-Official-Open-Source.html. Then build again%s." %
            (why, NAME, step, url, " with --built-from " + commit if tagged else ""))


def firmware_release():
    """The release the page names the firmware by: RENDER_RELEASE in app/screen.c, digits and dots, then
    RENDER_BETA, a beta's capitals and digits or empty for a release, as the FEEL screen's last line shows
    them after its R. app/ is held to the firmware's own source (stale()), so this is the release of the
    firmware the page carries."""
    screen = read("app/screen.c").decode("utf-8")
    release = re.search(r'(?m)^#define RENDER_RELEASE "([0-9]+(?:\.[0-9]+)*)"$', screen)
    if not release:
        die("app/screen.c defines no RENDER_RELEASE of digits and dots, which the page names the firmware by.")
    beta = re.search(r'(?m)^#define RENDER_BETA "((?:[A-Z][A-Z0-9]*)?)"$', screen)
    if not beta:
        die("app/screen.c defines no RENDER_BETA (a beta's capitals and digits, or empty for a release), "
            "which the page names the firmware by after RENDER_RELEASE.")
    return release.group(1) + beta.group(1)


def color_sets():
    """The screen's color sets, app/palettes.h, as the Install step's picker draws them: a list of CSS
    colors a set, in the firmware's own order, since the page sends a set's place in it."""
    text = read("app/palettes.h").decode("utf-8")
    sets = re.findall(r"\{((?:0x[0-9a-f]{4}(?:, )?)+)\},\s*/\* ([A-Z]+) \*/", text)
    many = re.search(r"PALETTES = (\d+)", text)
    if not sets or not many or len(sets) != int(many.group(1)):
        die("app/palettes.h doesn't read as the color sets tools/genfont/palettes.py writes.")

    def css(v):
        v = int(v, 16)
        r, g, b = v >> 11, v >> 5 & 63, v & 31
        return "#%02x%02x%02x" % (r << 3 | r >> 2, g << 2 | g >> 4, b << 3 | b >> 2)
    return json.dumps([[name.capitalize()] + [css(v) for v in row.split(", ")] for row, name in sets], separators=(",", ":"))


def stamp():
    day = datetime.date.today().isoformat()
    try:
        head = subprocess.run(["git", "-C", ROOT, "rev-parse", "--short", "HEAD"], capture_output=True, text=True, check=True).stdout.strip()
        changed = subprocess.run(["git", "-C", ROOT, "status", "--porcelain", "--", "page"], capture_output=True, text=True, check=True).stdout.strip()
    except (OSError, subprocess.CalledProcessError):
        return day
    return "%s from %s%s" % (day, head, " with uncommitted changes" if changed else "")


def with_firmware(html, fw):
    """The firmware markers: the package for its script, and the source link in the install step."""
    import html as markup
    html, a = re.subn(r"/\*@firmware\*/", lambda m: firmware.script(fw), html)
    html, b = re.subn(r"/\*@source\*/", lambda m: markup.escape(fw["source"], quote=True), html)
    html, c = re.subn(r"/\*@palettes\*/", lambda m: color_sets(), html)
    if c != 1:
        die("%s has %d color set markers; the build expects 1." % (SOURCE, c))
    if a != 1 or b < 1:
        die("%s has %d firmware and %d source markers; the build expects 1 and at least 1." % (SOURCE, a, b))
    return html


def licenses(html, fw):
    """The footer ends with the firmware package's GPL source link and its notices (LICENSE.md and
    THIRD_PARTY.md)."""
    import html as markup
    url = markup.escape(fw["source"], quote=True)
    block = ('<p>Source code (GPL-3.0): <a href="%s" target="_blank" rel="noopener noreferrer"><code>%s</code></a></p>\n'
             '    <details><summary>Licenses and notices</summary><pre>%s</pre></details>'
             % (url, url, markup.escape(fw["notices"]).replace("/*@", "/*&#64;")))
    html, n = re.subn(r"/\*@licenses\*/", lambda m: block, html)
    if n != 1:
        die("%s has %d licenses markers; the build expects 1." % (SOURCE, n))
    return html


def main():
    import argparse
    ap = argparse.ArgumentParser(description="Build Wren x FM-1's install page into build/page/.")
    ap.add_argument("--firmware", default=FIRMWARE_DEFAULT, help="the laptop's FM1-Official-Open-Source.html (default: %(default)s)")
    ap.add_argument("--built-from", metavar="COMMIT", help="the commit the laptop built, when the firmware's source link names a release tag")
    where = ap.add_mutually_exclusive_group()
    where.add_argument("--site", metavar="DIR", help="build the samplefound.com page, wren-fm1.html, into DIR, the site's apps/ folder")
    where.add_argument("--out", default=OUT_DIR, help="where the page goes (default: %(default)s); page/test builds its fixture pages elsewhere")
    ap.add_argument("--test-fixture", action="store_true",
                    help="page/test only: build from a test fixture, whose source link names no commit here, without holding app/ to it")
    args = ap.parse_args()
    site = os.path.abspath(args.site) if args.site else None
    out_dir, out_name = site or os.path.abspath(args.out), SITE_NAME if site else OUT_NAME
    if args.test_fixture and out_dir == OUT_DIR:
        die("--test-fixture builds test pages, and build/page is where the real ones go; page/test builds elsewhere.")
    release = firmware_release()
    try:
        fw = firmware.read(os.path.abspath(args.firmware), ROOT)
    except firmware.Refused as e:
        # An old page would carry an older or unchecked firmware, so it goes, as M-VAVE's own build clears
        # its page before a check can stop it (tools/Build-Web.ps1).
        old = os.path.join(out_dir, out_name)
        gone = os.path.exists(old)
        if gone:
            os.remove(old)
        sys.stderr.write("build.py: %s was not built: %s\n%s\n" % (NAME, e, "The old copy in %s was removed." % out_dir if gone else "Nothing was written."))
        sys.exit(1)
    # The page describes the firmware from app/ as it is here, so app/ must be what it was built from.
    if not args.test_fixture:
        why = firmware.stale(fw, ROOT, args.built_from)
        if why:
            die(rebuild(why, fw))
    manifest = json.loads(read("sdk/manifest.json"))["files"]
    scripts = {}
    for rel in PINNED:
        data = read(rel)
        got, want = hashlib.sha256(data).hexdigest(), manifest.get(rel)
        if got != want:
            die("%s is not the file sdk/manifest.json pins (sha256 %s, pinned %s)." % (rel, got[:16], (want or "none")[:16]))
        scripts[rel] = data.decode("utf-8")
    for rel in OURS:
        scripts[rel] = read(rel).decode("utf-8")
    for rel, text in scripts.items():
        # Inside <script>, either of these would end the script or change how the HTML parser reads it.
        if re.search(r"</script|<!--", text, re.I):
            die("%s contains </script or <!--, which can't sit inside a <script> element." % rel)
    own = read(SOURCE).decode("utf-8") + "".join(scripts[rel] for rel in OURS) + "".join(read(rel).decode("utf-8") for rel in STYLES)
    for bad, name in ((chr(0x2014), "an em dash"), (chr(0x2013), "an en dash"), (chr(0x2018), "a curly quote"), (chr(0x2019), "a curly quote"),
                      (chr(0x201C), "a curly quote"), (chr(0x201D), "a curly quote")):
        if bad in own:
            die("the page's own text has %s; the house writing rules forbid it." % name)
    # A person is named on the page only as Worn PK. The notices are left alone: third parties'
    # copyright lines name their own people.
    if re.search(r"\bPatr[i]ck\b", own):
        die("the page's own text names a private name; the page names Worn PK, or no one.")

    def include(m):
        rel = m.group(1)
        if rel not in scripts:
            die("the page includes %s, which is not one of the files this build carries." % rel)
        return scripts[rel]

    def font(m):
        path = os.path.join(PAGE, "fonts", m.group(1))
        if not os.path.isfile(path):
            die("no font at %s" % path)
        if site:
            if not os.path.isfile(os.path.join(site, "..", "assets", "fonts", m.group(1))):
                die("the site build loads ../assets/fonts/%s, and the site doesn't have it: --site takes the site's apps/ folder." % m.group(1))
            return "../assets/fonts/" + m.group(1)
        with open(path, "rb") as fh:
            return "data:font/woff2;base64," + base64.b64encode(fh.read()).decode("ascii")

    def style(m):
        if m.group(1) not in STYLES:
            die("the page includes %s, which is not one of the styles this build carries." % m.group(1))
        text = read(m.group(1)).decode("utf-8")
        if re.search(r"</style|<!--", text, re.I):
            die("%s contains </style or <!--, which can't sit inside a <style> element." % m.group(1))
        return text.rstrip()

    def picture(m):
        path = os.path.join(PAGE, "img", m.group(1))
        if not os.path.isfile(path):
            die("no picture at %s" % path)
        with open(path, "rb") as fh:
            return base64.b64encode(fh.read()).decode("ascii")

    def pictures(m):
        """A JS object of every PNG in page/img/DIR, by name: the Play step's screens."""
        folder = os.path.join(PAGE, "img", m.group(1))
        names = sorted(n for n in os.listdir(folder) if n.endswith(".png")) if os.path.isdir(folder) else []
        if not names:
            die("no pictures in %s" % folder)
        shots = {}
        for n in names:
            with open(os.path.join(folder, n), "rb") as fh:
                shots[n[:-4]] = "data:image/png;base64," + base64.b64encode(fh.read()).decode("ascii")
        return json.dumps(shots, separators=(",", ":"))

    when = stamp()
    html = read(SOURCE).decode("utf-8")
    html, i = re.subn(r"/\*@include ([\w./-]+)\*/", include, html)
    html, c = re.subn(r"/\*@style ([\w./-]+)\*/", style, html)
    html, p = re.subn(r"/\*@img ([\w.-]+)\*/", picture, html)
    html, a = re.subn(r"/\*@images ([\w-]+)\*/", pictures, html)
    if a != 1:
        die("%s has %d sets of pictures; the build expects 1." % (SOURCE, a))
    html, f = re.subn(r"/\*@font ([\w.-]+)\*/", font, html)
    html, t = re.subn(r"/\*@stamp\*/", when, html)
    html, v = re.subn(r"/\*@release\*/", release, html)
    if (i, c, f, p, t, v) != MARKERS:
        die("%s has %d includes, %d styles, %d fonts, %d pictures, %d stamps and %d releases; the build expects %d, %d, %d, %d, %d and %d."
            % ((SOURCE, i, c, f, p, t, v) + MARKERS))
    html = licenses(with_firmware(html, fw), fw)
    if "/*@" in html:
        die("%s leaves a marker unfilled: %s" % (SOURCE, html[html.index("/*@"):html.index("/*@") + 40]))
    if site:
        if html.count(HOME) != 3:
            die("%s has %d links to the site; the site build expects 3." % (SOURCE, html.count(HOME)))
        html = site_head(html.replace(HOME, SITE_HOME))
    os.makedirs(out_dir, exist_ok=True)
    out = os.path.join(out_dir, out_name)
    with open(out + ".partial", "w", encoding="utf-8") as fh:
        fh.write(html)
    os.replace(out + ".partial", out)
    print("%s  %d bytes" % (out, len(html.encode("utf-8"))))
    print(when)
    facts = fw["facts"]
    print("firmware %s %s, build %s, package %s (%d bytes), source %s; the page names it %s %s"
          % (facts["product"], facts["release"], facts["build"][:16], facts["sha256"][:16], facts["bytes"], facts["source"], NAME, release))
    if args.test_fixture:
        print("test fixture: app/ wasn't held to the firmware's source commit.")


if __name__ == "__main__":
    main()
