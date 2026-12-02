#!/usr/bin/env python3

# Copyright (c) 2026 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
#
# SPDX-License-Identifier: GPL-2.0-only

"""Pre-release checks: is the repository ready to be tagged as a release?

The release being prepared is the version of doc/source/conf.py; the previous one is the
latest release tag reachable from the revision checked. The checks skim the release files
and the changes and commit messages since the previous release:

- the version of the documentation and of the tutorial;
- the row of the release in the compatibility table of README.md;
- the section of the release in RELEASE_NOTES.md, with its date and a new DOI;
- the section of the release in CHANGES.md;
- the classes, attributes and trace sources added since the previous release, which
  CHANGES.md or RELEASE_NOTES.md must mention, and the issues fixed by the commits, which
  RELEASE_NOTES.md must mention;
- the documentation (doc/source) of the classes added, and FEATURES.md when the release
  has new features.

What cannot be checked from the repository (the web page) is listed as a reminder.
The exit code is 1 if a check fails.

The script also writes two drafts of the announcement of the release, made from its
section of RELEASE_NOTES.md: linkedin-post.md and release-email.md. They are a starting
point to edit by hand: the start of each new feature, the number of bugs fixed,
the compatible ns-3 version, the DOI and the links.

Stdlib only; needs git.
"""

import argparse
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPOSITORY = os.path.abspath(os.path.join(HERE, "..", ".."))
VERSION_FILES = ("doc/source/conf.py", "tutorial/source/conf.py")
# Directories whose additions are the public API of the module
API_DIRECTORIES = ("model", "helper", "utils")
REPOSITORY_URL = "https://gitlab.com/cttc-lena/nr"
DOCUMENTATION_URL = "https://cttc-lena.gitlab.io/nr/html/"
# Number of features named in each draft; the others are counted
LINKEDIN_FEATURES = 4
EMAIL_FEATURES = 8
# Longest text of a feature in a draft, in characters
HEADLINE_CHARS = 120
REMINDERS = (
    "Web page: publish the blog post of the release, and update the roadmap and the front page.",
)


def git(*args):
    """Run a git command in the repository; returns its output, or None if it fails."""
    result = subprocess.run(
        ("git", "-C", REPOSITORY) + args, capture_output=True, text=True, check=False
    )
    return result.stdout if result.returncode == 0 else None


def read(revision, path):
    """Contents of a file at a revision, or an empty string if it is not there."""
    return git("show", f"{revision}:{path}") or ""


def section(text, heading_regex, next_heading_regex):
    """Text from the first line matching heading_regex to the next heading, or None."""
    match = re.search(heading_regex, text, re.MULTILINE)
    if not match:
        return None
    rest = text[match.end() :]
    end = re.search(next_heading_regex, rest, re.MULTILINE)
    return rest[: end.start()] if end else rest


def conf_version(text):
    """The (version, release) pair of a Sphinx conf.py."""
    found = dict(re.findall(r'^(version|release) = "([^"]*)"', text, re.MULTILINE))
    return found.get("version"), found.get("release")


def added_api(previous, revision):
    """Names of the classes, attributes and trace sources added since the previous release."""
    diff = git("diff", "--unified=0", previous, revision, "--", *API_DIRECTORIES) or ""
    names = {"class": set(), "attribute": set(), "trace source": set()}
    removed = set()
    path = ""
    for line in diff.splitlines():
        if line.startswith("+++ "):
            path = line[6:]
            continue
        sign, text = line[:1], line[1:]
        if sign not in "+-" or line.startswith("---"):
            continue
        found = []
        if path.endswith(".h"):
            found += [
                ("class", name)
                for name in re.findall(r"^class (?:NR_EXPORT )?(\w+)\s*(?::|$)", text.strip())
            ]
        found += [("attribute", name) for name in re.findall(r'\.AddAttribute\(\s*"(\w+)"', text)]
        found += [
            ("trace source", name) for name in re.findall(r'\.AddTraceSource\(\s*"(\w+)"', text)
        ]
        for kind, name in found:
            if sign == "+":
                names[kind].add(name)
            else:
                removed.add((kind, name))
    # A name both removed and added was moved or reformatted, not added
    return {
        kind: sorted(n for n in found if (kind, n) not in removed) for kind, found in names.items()
    }


def fixed_issues(previous, revision):
    """Numbers of the issues the commits since the previous release say they fix."""
    subjects = git("log", "--format=%s", f"{previous}..{revision}") or ""
    return sorted(set(re.findall(r"\(fixes #(\d+)\)", subjects)), key=int)


def entries(text):
    """The entries ('- ...') of a section, each on one line and without markup."""
    found = []
    for line in text.splitlines():
        if line.startswith("- "):
            found.append(line[2:].strip())
        elif line.startswith("  ") and found:
            found[-1] += " " + line.strip()
    return [re.sub(r"\s+", " ", entry.replace("``", "")) for entry in found]


def headline(entry):
    """The first sentence of an entry, cut to the length of a line of a list."""
    match = re.search(r"\.(?=\s+[A-Z])", entry)
    text = entry[: match.start()] if match else entry.rstrip(".")
    text = re.sub(r"^(Added|Add) ", "", text)
    if len(text) > HEADLINE_CHARS:
        text = text[:HEADLINE_CHARS].rsplit(" ", 1)[0] + "..."
    return text[:1].upper() + text[1:]


def write_drafts(release, directory):
    """Write the drafts of the announcement of the release; returns their paths."""
    version, features, bugs = release["version"], release["features"], release["bugs"]
    notes_url = f"{REPOSITORY_URL}/-/blob/v{version}/RELEASE_NOTES.md"
    compatible = release["ns3"] or "the ns-3 version of README.md"

    def highlights(limit):
        lines = [f"- {headline(entry)}" for entry in features[:limit]]
        if len(features) > limit:
            lines.append(f"- and {len(features) - limit} more")
        return lines

    fixed = f"{len(bugs)} bug fix{'es' if len(bugs) != 1 else ''}" if bugs else ""

    post = [
        f"5G-LENA NR-v{version} is out: a new release of the open-source 5G NR module of ns-3.",
        "",
    ]
    if features:
        post += ["What is new:"] + highlights(LINKEDIN_FEATURES) + [""]
    if fixed:
        post += [f"Plus {fixed}.", ""]
    post += [
        f"It works with {compatible}.",
        f"Release notes: {notes_url}",
        f"Code: {REPOSITORY_URL}",
        "",
        "#5G #NR #ns3 #5GLENA #opensource #simulation",
    ]

    email = [f"Subject: 5G-LENA NR-v{version} released", "", "Dear 5G-LENA users,", ""]
    email += [f"We have released NR-v{version}, compatible with {compatible}.", ""]
    if features:
        email += ["New in this release:"] + highlights(EMAIL_FEATURES) + [""]
    if fixed:
        email += [f"It also brings {fixed}.", ""]
    email += [
        f"The release notes have the details: {notes_url}",
        f"Code that uses an earlier release may need changes: see {REPOSITORY_URL}/-/blob/v{version}/CHANGES.md",
        f"Documentation: {DOCUMENTATION_URL}",
    ]
    if release["doi"]:
        email += [f"To cite this version: https://doi.org/{release['doi']}"]
    email += ["", "Best regards,", "The 5G-LENA team"]

    paths = []
    for name, lines in (("linkedin-post.md", post), ("release-email.md", email)):
        path = os.path.join(directory, name)
        with open(path, "w", encoding="utf-8") as file:
            file.write("\n".join(lines) + "\n")
        paths.append(path)
    return paths


def run_checks(revision, previous):
    """Returns the list of (passed, description, detail) of every check, and the release."""
    results = []

    def check(passed, description, detail=""):
        results.append((bool(passed), description, detail))

    # Versions of the documentation and of the tutorial
    versions = {path: conf_version(read(revision, path)) for path in VERSION_FILES}
    version = versions[VERSION_FILES[0]][0] or ""
    previous_version = conf_version(read(previous, VERSION_FILES[0]))[0]
    for path, (file_version, file_release) in versions.items():
        check(
            file_version and file_version == file_release == version,
            f"{path}: version and release are {version or 'set'}",
            f"version {file_version!r}, release {file_release!r}",
        )
    check(
        version and version != previous_version,
        f"{VERSION_FILES[0]}: version updated since {previous}",
        f"still {version!r}",
    )
    short = ".".join(version.split(".")[:2])  # 5.4.0 -> 5.4
    previous_short = ".".join((previous_version or "").split(".")[:2])

    # README.md: compatible versions of nr and ns-3
    readme = read(revision, "README.md")
    row = re.search(
        rf"^\|\s*5g-lena-v{re.escape(short)}\.y\s*\|\s*(ns-3\.[\w.]+)\s*\|", readme, re.M
    )
    check(
        row,
        f"README.md: row of 5g-lena-v{short}.y, with its ns-3 version, in the compatibility table",
        "no such row",
    )

    # RELEASE_NOTES.md: section of the release, date and DOI
    notes = read(revision, "RELEASE_NOTES.md")
    release_heading = r"^Release NR-v[\d.]+.*\n-+\n"
    notes_section = section(notes, rf"^Release NR-v{re.escape(short)}[ \t]*\n-+\n", release_heading)
    check(
        notes_section is not None,
        f"RELEASE_NOTES.md: section 'Release NR-v{short}' (not 'under development')",
        "no such section",
    )
    notes_section = notes_section or ""
    availability = section(notes_section, r"^Availability\n-+\n", r"^\S.*\n-+\n") or ""
    check(
        re.search(r"\b(19|20)\d\d\b", availability),
        "RELEASE_NOTES.md: date of the release under 'Availability'",
        "no date",
    )
    doi = re.search(r"DOI:\s*(10\.\d+/\S+)", notes_section)
    previous_dois = re.findall(r"DOI:\s*(10\.\d+/\S+)", read(previous, "RELEASE_NOTES.md"))
    check(
        doi and doi.group(1) not in previous_dois,
        "RELEASE_NOTES.md: DOI of the release under 'Cite this version'",
        f"DOI {doi.group(1)} is the one of an earlier release" if doi else "no DOI",
    )
    listed = re.search(r"^- ", notes_section, re.M)
    check(listed, "RELEASE_NOTES.md: the section of the release lists changes", "no entry")

    # CHANGES.md: section of the release
    changes = read(revision, "CHANGES.md")
    changes_section = section(
        changes, rf"^## Changes from NR-v[\d.]+ to v{re.escape(short)}[ \t]*$", r"^## "
    )
    check(
        changes_section is not None,
        f"CHANGES.md: section 'Changes from NR-v{previous_short} to v{short}'",
        "no such section",
    )
    changes_section = changes_section or ""

    # What was added since the previous release is in the notes
    release_text = notes_section + changes_section
    api = added_api(previous, revision)
    for kind, names in api.items():
        missing = [name for name in names if not re.search(rf"\b{re.escape(name)}\b", release_text)]
        check(
            not missing,
            f"CHANGES.md or RELEASE_NOTES.md: every {kind} added since {previous} "
            f"({len(names)}) is mentioned",
            "missing: " + ", ".join(missing),
        )
    issues = fixed_issues(previous, revision)
    missing = [issue for issue in issues if not re.search(rf"#{issue}\b", notes_section)]
    check(
        not missing,
        f"RELEASE_NOTES.md: every issue fixed since {previous} ({len(issues)}) is mentioned",
        "missing: " + ", ".join("#" + issue for issue in missing),
    )

    # Documentation of the new features
    documentation = ""
    for path in (git("ls-tree", "-r", "--name-only", revision, "doc/source") or "").splitlines():
        if path.endswith(".rst"):
            documentation += read(revision, path)
    missing = [
        name for name in api["class"] if not re.search(rf"\b{re.escape(name)}\b", documentation)
    ]
    check(
        not missing,
        f"doc/source (nr-module.rst and the files it includes): every class added since "
        f"{previous} is documented",
        "missing: " + ", ".join(missing),
    )
    features = section(notes_section, r"^New user-visible features\n-+\n", r"^\S.*\n-+\n") or ""
    has_features = re.search(r"^- ", features, re.M)
    features_changed = read(revision, "FEATURES.md") != read(previous, "FEATURES.md")
    check(
        not has_features or features_changed,
        f"FEATURES.md: updated since {previous}, as the release has new user-visible features",
        "not changed",
    )
    bugs = section(notes_section, r"^Bugs fixed\n-+\n", r"^\S.*\n-+\n") or ""
    release = {
        "version": short,
        "ns3": row.group(1) if row else "",
        "doi": doi.group(1) if doi else "",
        "features": entries(features),
        "bugs": entries(bugs),
    }
    return results, release


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--revision", default="HEAD", help="revision to check (default: HEAD)")
    parser.add_argument(
        "--previous",
        help="tag of the previous release (default: the latest v* tag reachable from the revision)",
    )
    parser.add_argument(
        "--output-dir", default=".", help="directory of the drafts of the announcement"
    )
    args = parser.parse_args()

    previous = (
        args.previous
        or (git("describe", "--tags", "--abbrev=0", "--match", "v*", args.revision) or "").strip()
    )
    if not previous:
        sys.exit("no tag of a previous release found: fetch the tags or pass --previous")

    results, release = run_checks(args.revision, previous)
    print(f"Pre-release checks of {args.revision}, previous release {previous}\n")
    for passed, description, detail in results:
        print(f"[{'PASS' if passed else 'FAIL'}] {description}")
        if not passed and detail:
            print(f"       {detail}")
    print("\nNot checked here, to do by hand:")
    for reminder in REMINDERS:
        print(f"  - {reminder}")
    print("\nDrafts of the announcement, to edit by hand:")
    for path in write_drafts(release, args.output_dir):
        print(f"  - {path}")
    failed = sum(not passed for passed, _, _ in results)
    print(f"\n{len(results) - failed} checks passed, {failed} failed")
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
