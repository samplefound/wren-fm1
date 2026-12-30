#!/usr/bin/env python3
"""
page/build.py refuses a firmware it can't vouch for, and says what's wrong.

    python3 -I page/test/package.py FIXTURE

FIXTURE is the folder page/test/fixture.py wrote. Each page in FIXTURE/bad/ (cases.json says what its
refusal must name), and a path with no file at all, must stop the build: exit status 1, the reason on
stderr, and no Wren × FM-1.html left behind (an old one is planted first, and must go). Then the good
fixture must build. Everything is built into a folder under FIXTURE, never into build/page/, so no page
carrying test firmware is left where a real one belongs. Prints one summary; exits 1 on any problem.

A firmware that passes every check but was built from other source than app/ here is refused too, and
then nothing at all is written (page/firmware.py stale()):

  fixture     the good fixture names a commit this repo doesn't have; without --test-fixture it's refused
  stale       the good fixture's source link pointed at this repo's first commit, whose app/ differs:
              refused, naming the rebuild (build.bat --package, FM1_SOURCE_URL naming this commit,
              firmware/)
  same        pointed at HEAD: it builds with no flag, when app/ has no uncommitted change (else skipped)
  tag         the link names a release tag, which this repo doesn't have: refused without --built-from, and
              with one whose app/ differs or that isn't a commit
  tag same    and it builds with --built-from HEAD, when app/ has no uncommitted change (else skipped)
  site        --site writes wren-fm1.html with the site's fonts and link home and no data: font, and
              refuses a folder whose ../assets/fonts/ lacks one
  build/page  --test-fixture refuses to write where the real pages go

And the release the page names the firmware by, RENDER_RELEASE then RENDER_BETA from app/screen.c, read
from a copy of the tree under FIXTURE whose app/screen.c is changed, so app/ itself is never touched:

  as is       the page names this tree's release and beta (1.0 while RENDER_BETA is empty)
  a release   RENDER_BETA empty: the page names the release alone
  refused     RENDER_RELEASE missing, RENDER_RELEASE with a letter in it, RENDER_BETA missing: nothing written
"""
import json
import os
import re
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.realpath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
BUILD = os.path.join(os.path.dirname(HERE), "build.py")
NAME = "Wren × FM-1"
PAGE = NAME + ".html"


def build(firmware, out, *flags, script=BUILD, where="--out"):
    r = subprocess.run([sys.executable, "-I", script, *flags, "--firmware", firmware, where, out], capture_output=True, text=True)
    return r.returncode, r.stdout + r.stderr


def git(*args):
    return subprocess.run(["git", "-C", ROOT] + list(args), capture_output=True, text=True, check=True).stdout.strip()


def pointed(fixture, good, url, commit, name):
    """The good fixture page with its source link (the About link and the notices both) naming commit."""
    text = open(good, encoding="utf-8").read()
    other = url.rsplit("/", 1)[0] + "/" + commit + ".zip"
    path = os.path.join(fixture, "pointed", name + ".html")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8") as fh:
        fh.write(text.replace(url, other))
    return path, other


def written(out):
    return sorted(os.listdir(out)) if os.path.isdir(out) else []


def release_in(page):
    """The release the built page names: the Firmware line's, and the Install picture's sheet."""
    text = open(page, encoding="utf-8").read()
    line = re.search(r'<span id="fwRelease">([^<]*)</span>', text)
    sheet = re.search(r'<text x="7" y="77">Wren</text><text x="7" y="88">([^<]*)</text>', text)
    return (line.group(1) if line else None, sheet.group(1) if sheet else None)


def tree(fixture, name, screen):
    """A copy of what build.py reads (app/, sdk/ and page/), with app/screen.c given as screen."""
    dest = os.path.join(fixture, "tree-" + name)
    shutil.rmtree(dest, ignore_errors=True)
    for part in ("app", "sdk", "page"):
        shutil.copytree(os.path.join(ROOT, part), os.path.join(dest, part), ignore=shutil.ignore_patterns("test", "__pycache__"))
    with open(os.path.join(dest, "app", "screen.c"), "w", encoding="utf-8") as fh:
        fh.write(screen)
    return os.path.join(dest, "page", "build.py")


def main(argv):
    if len(argv) != 2:
        sys.exit(__doc__)
    fixture = os.path.abspath(argv[1])
    out = os.path.join(fixture, "refused")
    cases = json.load(open(os.path.join(fixture, "bad", "cases.json")))
    cases["missing"] = "build.bat --package"
    problems, refused = [], 0
    for name, expect in sorted(cases.items()):
        path = os.path.join(fixture, "bad", name + ".html")
        os.makedirs(out, exist_ok=True)
        stale = os.path.join(out, PAGE)
        with open(stale, "w") as fh:
            fh.write("an old page")
        code, text = build(path, out)
        why = text.split("was not built: ", 1)[-1].strip()
        if code != 1:
            problems.append("%s: build.py exited %d, not 1" % (name, code))
        elif NAME + " was not built" not in text or expect.lower() not in why.lower():
            problems.append("%s: the refusal doesn't name %r: %s" % (name, expect, why[:200]))
        elif os.path.exists(stale):
            problems.append("%s: an old page was left in place" % name)
        elif written(out):
            problems.append("%s: build.py left %s" % (name, written(out)))
        else:
            refused += 1
    good = os.path.join(fixture, "firmware", "FM1-Official-Open-Source.html")
    facts = json.load(open(os.path.join(fixture, "facts.json")))
    code, text = build(good, out, "--test-fixture")
    page = os.path.join(out, PAGE)
    if code != 0 or not os.path.isfile(page) or facts["build_id"] not in open(page, encoding="utf-8").read():
        problems.append("the good fixture didn't build with --test-fixture: " + text.strip()[-300:])

    # A firmware built from other source: refused, and nothing written.
    checks = 0

    def refuses(label, path, want, flags=(), script=BUILD):
        nonlocal checks
        dest = os.path.join(fixture, "stale-" + label)
        code, text = build(path, dest, *flags, script=script)
        missing = [w for w in want if w not in text]
        if code != 1 or missing or written(dest):
            problems.append("%s: build.py exited %d, wrote %s, and its refusal lacks %s: %s" % (label, code, written(dest) or "nothing", missing, text.strip()[-400:]))
        else:
            checks += 1
    refuses("fixture", good, ["which this repo doesn't have", "Nothing was written."])
    head, first = git("rev-parse", "HEAD"), git("rev-list", "--max-parents=0", "HEAD").split()[-1]
    old, old_url = pointed(fixture, good, facts["source_url"], first, "first")
    rebuild = ["app/ here differs from it", "build.bat --package", "FM1_SOURCE_URL", "firmware/FM1-Official-Open-Source.html", "Nothing was written."]
    clean = not git("status", "--porcelain", "--untracked-files=all", "--", "app")
    if clean:
        rebuild.append(old_url.rsplit("/", 1)[0] + "/" + head + ".zip")
    # The public repo starts at the release, so its first commit can hold the same app/ as HEAD, and nothing is stale.
    differs = subprocess.run(["git", "-C", ROOT, "diff", "--quiet", first, "--", "app"]).returncode != 0
    if differs:
        refuses("stale", old, rebuild)
    code, text = build(old, os.path.join(fixture, "stale-flag"), "--test-fixture")
    if code != 0:
        problems.append("--test-fixture didn't build the stale fixture: " + text.strip()[-300:])
    else:
        checks += 1
    code = subprocess.run([sys.executable, "-I", BUILD, "--test-fixture", "--firmware", good], capture_output=True, text=True).returncode
    if code != 1:
        problems.append("--test-fixture wrote into build/page")
    else:
        checks += 1
    bare, apps = os.path.join(fixture, "site-bare", "apps"), os.path.join(fixture, "site", "apps")
    os.makedirs(bare, exist_ok=True)
    os.makedirs(apps, exist_ok=True)
    code, text = build(good, bare, "--test-fixture", where="--site")
    if code != 1 or "the site doesn't have it" not in text or written(bare):
        problems.append("--site without the site's fonts: build.py exited %d: %s" % (code, text.strip()[-300:]))
    else:
        checks += 1
    shutil.copytree(os.path.join(ROOT, "page", "fonts"), os.path.join(fixture, "site", "assets", "fonts"), dirs_exist_ok=True)
    code, text = build(good, apps, "--test-fixture", where="--site")
    html = open(os.path.join(apps, "wren-fm1.html"), encoding="utf-8").read() if written(apps) == ["wren-fm1.html"] else ""
    if code != 0 or html.count("url(../assets/fonts/") != 5 or "data:font" in html or 'href="../"' not in html:
        problems.append("--site didn't build the site's page: " + text.strip()[-300:])
    else:
        checks += 1
    note = "" if differs else "; the two older-source cases skipped, since app/ hasn't changed since the first commit"
    release, _ = pointed(fixture, good, facts["source_url"], "refs/tags/v0.0", "tag")
    refuses("tag", release, ["names the tag v0.0", "--built-from", "Nothing was written."])
    if differs:
        refuses("tag-first", release, ["app/ here differs from it", "refs/tags/v0.0.zip", "Then build again with --built-from"], ("--built-from", first))
    refuses("tag-word", release, ["takes the commit the laptop built"], ("--built-from", "main"))
    refuses("both", old, ["names its own commit"], ("--built-from", head))
    if clean:
        dest = os.path.join(fixture, "tag-same")
        code, text = build(release, dest, "--built-from", head)
        if code != 0 or PAGE not in written(dest):
            problems.append("a firmware naming a release tag, built from HEAD, with app/ clean, didn't build: " + text.strip()[-300:])
        else:
            checks += 1
        same, _ = pointed(fixture, good, facts["source_url"], head, "head")
        dest = os.path.join(fixture, "same")
        code, text = build(same, dest)
        if code != 0 or PAGE not in written(dest):
            problems.append("a firmware naming HEAD, with app/ clean, didn't build: " + text.strip()[-300:])
        else:
            checks += 1
    else:
        note += "; the two HEAD cases skipped, since app/ has uncommitted changes"

    # The release, from a copy of the tree with app/screen.c changed.
    screen = open(os.path.join(ROOT, "app", "screen.c"), encoding="utf-8").read()
    rel = re.search(r'(?m)^#define RENDER_RELEASE "([^"]*)"$', screen)
    beta = re.search(r'(?m)^#define RENDER_BETA "([^"]*)"$', screen)
    releases = 0
    if not rel or not beta:
        problems.append("app/screen.c here defines no RENDER_RELEASE or RENDER_BETA, so the release checks can't run")
    else:
        want = rel.group(1) + beta.group(1)
        got = release_in(page) if os.path.isfile(page) else (None, None)
        if got != (want, want):
            problems.append("the page names the firmware %s on its Firmware line and %s on the Install picture, not %s" % (got[0], got[1], want))
        else:
            releases += 1
        bare = screen.replace(beta.group(0), '#define RENDER_BETA ""')
        dest = os.path.join(fixture, "release-bare")
        code, text = build(good, dest, "--test-fixture", script=tree(fixture, "bare", bare))
        got = release_in(os.path.join(dest, PAGE)) if code == 0 else (None, None)
        if got != (rel.group(1), rel.group(1)):
            problems.append("with RENDER_BETA empty, the page names %s, not %s alone: %s" % (got, rel.group(1), text.strip()[-300:]))
        else:
            releases += 1
        for label, changed, words in (
                ("no RENDER_RELEASE", screen.replace(rel.group(0), "/* no release */"), "defines no RENDER_RELEASE"),
                ("a letter in RENDER_RELEASE", screen.replace(rel.group(0), '#define RENDER_RELEASE "1.0b"'), "defines no RENDER_RELEASE"),
                ("no RENDER_BETA", screen.replace(beta.group(0), "/* no beta */"), "defines no RENDER_BETA")):
            dest = os.path.join(fixture, "release-" + label.replace(" ", "-"))
            code, text = build(good, dest, "--test-fixture", script=tree(fixture, label.replace(" ", "-"), changed))
            if code != 1 or words not in text or "Nothing was written." not in text or written(dest):
                problems.append("%s: build.py exited %d, wrote %s: %s" % (label, code, written(dest) or "nothing", text.strip()[-300:]))
            else:
                releases += 1
    print("build.py: %d of %d bad firmware pages refused with their reason, the good one built; %d of %d source checks hold%s; "
          "%d of 5 release checks hold" % (refused, len(cases), checks, 10 + 2 * clean, note, releases))
    if problems:
        print("\n%d PROBLEM%s:" % (len(problems), "" if len(problems) == 1 else "S"))
        for p in problems:
            print("  " + p)
        sys.exit(1)
    print("PASS: build.py refuses a missing, malformed, mismatched or stale firmware or a missing release, and builds a sound one.")


if __name__ == "__main__":
    main(sys.argv)
