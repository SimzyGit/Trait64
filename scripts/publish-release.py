#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Publish a complete, verified release without intermediate Actions artifacts."""
import argparse
import base64
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import urllib.parse
import tempfile
import time

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "packaging"))
from blocks import blocks as block_list  # noqa: E402

VERSION = re.compile(r"(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)(-(beta|rc|dev)\.(0|[1-9][0-9]*))?")
DEVELOPMENT_TAG = re.compile(r"v(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)-dev\.(0|[1-9][0-9]*)")
KEEP_DEVELOPMENT_RELEASES = 5
BLOCKS = re.compile(r"\.(AppImage|zip|dmg)\.blocks$")
SIGNATURE_LINE = re.compile(r"<!-- trait64-signature \S+ \S+ -->\n?")
SIGNATURE_SOURCE = Path(__file__).resolve().parents[1] / "libs/updates/signature.cpp"


def signed_message(tag, name, digest):
    """What Trait64 verifies before offering an update (libs/updates/signature.cpp)."""
    return f"Trait64 update\n{tag}\n{name}\n{digest.lower()}\n".encode()


class Signer:
    """Ed25519 signatures of the release packages, with the key kept in a GitHub secret.

    The key is checked against the public key built into Trait64: a wrong secret fails the
    publication instead of shipping releases that no installed copy would accept."""
    def __init__(self, pem, expected_public_key=None):
        if "PRIVATE KEY" not in pem:
            raise ValueError("TRAIT64_SIGNING_KEY is not a PEM private key")
        self.directory = tempfile.TemporaryDirectory()
        self.key = Path(self.directory.name) / "key.pem"
        self.key.touch(mode=0o600)
        self.key.write_text(pem.strip() + "\n", encoding="ascii")
        public = subprocess.run(["openssl", "pkey", "-in", str(self.key), "-pubout", "-outform", "DER"],
                                check=True, capture_output=True).stdout[-32:].hex()
        if expected_public_key is None:
            expected_public_key = re.search(r'fromHex\("([0-9a-f]{64})"\)',
                                            SIGNATURE_SOURCE.read_text(encoding="utf-8")).group(1)
        if public != expected_public_key:
            raise ValueError("TRAIT64_SIGNING_KEY does not match the public key built into Trait64")

    def __call__(self, tag, name, digest):
        # OpenSSL 3.0 wants the whole message in a file for Ed25519 (-rawin).
        message = Path(self.directory.name) / "message"
        message.write_bytes(signed_message(tag, name, digest))
        signature = subprocess.run(["openssl", "pkeyutl", "-sign", "-inkey", str(self.key), "-rawin",
                                    "-in", str(message)], check=True, capture_output=True).stdout
        if len(signature) != 64:
            raise ValueError("Unexpected Ed25519 signature size")
        return base64.b64encode(signature).decode()

    def close(self):
        self.directory.cleanup()


def signature_lines(signer, tag, manifest):
    return "".join(f"<!-- trait64-signature {name} {signer(tag, name, info['digest'][7:])} -->\n"
                   for name, info in manifest.items() if name != "SHA256SUMS" and not BLOCKS.search(name))


def file_info(path):
    if path.is_symlink() or not path.is_file() or not 0 < path.stat().st_size < 2**31:
        raise ValueError(f"Invalid package: {path.name}")
    with path.open("rb") as source:
        digest = hashlib.file_digest(source, "sha256").hexdigest()
    return {"size": path.stat().st_size, "digest": "sha256:" + digest}


def package_manifest(directory, version):
    if not VERSION.fullmatch(version):
        raise ValueError("Invalid release version")
    names = {f"trait64_{version}_debian12_amd64.deb", f"trait64_{version}_debian13_amd64.deb",
             f"Trait64-{version}-linux-x86_64.AppImage", "Trait64-runtime-sources.tar",
             f"Trait64-{version}-windows-x86_64.zip", f"Trait64-{version}-macos-arm64.dmg",
             f"Trait64-{version}-android-arm64.apk"}
    # Machines moins courantes : leur absence ne retient pas une version.
    extra = {f"trait64_{version}_debian12_arm64.deb", f"trait64_{version}_debian13_arm64.deb",
             f"Trait64-{version}-linux-aarch64.AppImage", f"Trait64-{version}-macos-x86_64.dmg",
             f"Trait64-{version}-windows-arm64.zip"}
    actual = {p.name for p in directory.iterdir() if not BLOCKS.search(p.name)} - {"SHA256SUMS"}
    names |= actual & extra
    if actual != names:
        raise ValueError(f"Incomplete package set: missing={names - actual}, unexpected={actual - names}")
    manifest = {name: file_info(directory / name) for name in sorted(names)}
    checksums = directory / "SHA256SUMS"
    if checksums.is_symlink():
        raise ValueError("SHA256SUMS must not be a symbolic link")
    checksums.write_text("".join(info["digest"][7:] + "  " + name + "\n"
                                 for name, info in manifest.items()), encoding="utf-8")
    manifest[checksums.name] = file_info(checksums)
    # Les blocs de chaque paquet : la mise à jour suivante ne télécharge que ce qui change.
    for name in sorted(names):
        if BLOCKS.search(name + ".blocks"):
            listing = directory / (name + ".blocks")
            listing.unlink(missing_ok=True)
            listing.write_bytes(block_list(directory / name))
            manifest[listing.name] = file_info(listing)
    return manifest


def draft_tag_matches(release, tag):
    # GitHub montre un brouillon sous un nom « untagged-… », même quand son étiquette
    # existe : il se reconnaît alors à son commit et à sa marque, vérifiés à côté.
    name = release.get("tag_name") or ""
    return name == tag or (release.get("draft") and name.startswith("untagged-"))


def validate_draft(release, tag, commit, marker):
    if release is None:
        raise ValueError("The expected draft is not visible in the GitHub response")
    if (not release.get("draft") or not draft_tag_matches(release, tag)
            or release.get("target_commitish") != commit or marker not in (release.get("body") or "")):
        raise ValueError("Refusing to modify a published release or an unrelated draft")


def prune_development_releases(api, keep, protected):
    """Drop superseded development builds, whose packages dominate the storage used."""
    builds = []
    for release in api.api("releases?per_page=100", pages=True):
        match = DEVELOPMENT_TAG.fullmatch(release["tag_name"])
        # Only the development channel is disposable, and a draft may still belong to a
        # run in flight: a stable release, a draft or a tag read otherwise is left alone.
        if match and release["prerelease"] and not release["draft"]:
            builds.append((tuple(int(number) for number in match.groups()), release["id"]))
    # The listing order follows neither the version nor the date, so sort on the numbers.
    removed = [i for _, i in sorted(builds, reverse=True)[keep:] if i != protected]
    for release_id in removed:
        api.delete_release(release_id)
    return removed


def verify_assets(assets, manifest):
    if len(assets) != len(manifest) or {a["name"] for a in assets} != set(manifest):
        raise ValueError("Remote asset set does not match the tested packages")
    for asset in assets:
        expected = manifest[asset["name"]]
        if (asset.get("state") != "uploaded" or asset.get("size") != expected["size"]
                or asset.get("digest") != expected["digest"]):
            raise ValueError(f"Remote checksum or size mismatch: {asset['name']}")


def release_notes(text, version):
    """The section of this version only. Every release used to carry the whole history: the
    list Trait64 downloads to look for updates grew towards the size it refuses to read."""
    section = re.search(rf"^## {re.escape(version)}\b.*?(?=^## |\Z)", text, re.M | re.S)
    return section.group(0).strip() if section else text.split("\n## ", 1)[0].strip()


def publish(api, directory, version, commit, notes, signer=None):
    manifest = package_manifest(directory, version)
    if not re.fullmatch(r"[0-9a-f]{40}", commit):
        raise ValueError("An exact tested commit SHA is required")
    tag, prerelease = "v" + version, "-" in version
    marker = f"<!-- Trait64 tested commit: {commit} -->"
    api.validate_tag(tag, commit)
    # Sans étiquette, GitHub rend le brouillon sous un nom « untagged-… » : on la pose d'abord.
    api.ensure_tag(tag, commit)
    release = api.find_release(tag, commit)
    if release is None:
        release = api.create(tag, commit, prerelease, notes + "\n\n" + marker)
    validate_draft(release, tag, commit, marker)
    if any(a["name"] not in manifest for a in api.assets(release["id"])):
        raise ValueError("Refusing to replace a draft containing unrelated assets")
    api.upload(release, [directory / name for name in manifest])
    validate_draft(api.get_release(release["id"]), tag, commit, marker)
    verify_assets(api.assets(release["id"]), manifest)
    if signer is not None:
        # Signed after upload, from the digests GitHub now serves: a draft rebuilt by a
        # later run gets the signatures of its own packages, the old ones dropped.
        body = SIGNATURE_LINE.sub("", api.get_release(release["id"]).get("body") or "").rstrip()
        api.set_body(release["id"], body + "\n\n" + signature_lines(signer, tag, manifest))
        validate_draft(api.get_release(release["id"]), tag, commit, marker)
    # Check the tag again immediately before exposing the release to updaters.
    api.validate_tag(tag, commit)
    published = api.publish(release["id"], prerelease, tag)
    if (not published or published["id"] != release["id"] or published["tag_name"] != tag
            or published["draft"] or published["target_commitish"] != commit
            or published["prerelease"] != prerelease):
        raise ValueError("Published release metadata does not match the tested commit")
    verify_assets(api.assets(published["id"]), manifest)
    return published


class GitHub:
    def __init__(self, repository):
        if not re.fullmatch(r"[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+", repository):
            raise ValueError("Invalid repository")
        self.repository = repository

    def api(self, path, pages=False, *, method="GET", payload=None):
        command = ["gh", "api", f"repos/{self.repository}/{path}"]
        if method != "GET":
            command += ["--method", method]
        if payload is not None:
            command += ["--input", "-"]
        if pages:
            command += ["--paginate", "--slurp"]
        value = json.loads(subprocess.check_output(command, text=True,
                           input=json.dumps(payload) if payload is not None else None))
        return [item for page in value for item in page] if pages else value

    def release_command(self, *args):
        subprocess.run(["gh", "release", *args, "--repo", self.repository], check=True)

    def validate_tag(self, tag, commit):
        refs = self.api("git/matching-refs/tags/" + tag)
        if any(r["ref"] == "refs/tags/" + tag for r in refs):
            if self.api("commits/" + tag)["sha"] != commit:
                raise ValueError("Existing tag points to another commit")

    def ensure_tag(self, tag, commit):
        # Au mieux : le jeton du workflow n'a pas toujours le droit de créer une étiquette
        # (403). La publication du brouillon la crée alors elle-même, sur target_commitish.
        if not any(r["ref"] == "refs/tags/" + tag for r in self.api("git/matching-refs/tags/" + tag)):
            try:
                self.api("git/refs", method="POST", payload={"ref": "refs/tags/" + tag, "sha": commit})
            except subprocess.CalledProcessError:
                print(f"Tag {tag} will be created when the release is published", file=sys.stderr)
                return
        self.validate_tag(tag, commit)

    def find_release(self, tag, commit):
        releases = self.api("releases?per_page=100", pages=True)
        matches = [r for r in releases if r["tag_name"] == tag]
        if len(matches) > 1:
            raise ValueError("Ambiguous release tag")
        if matches:
            return matches[0]
        # Un brouillon « untagged-… » de ce même commit : le plus récent, s'il y en a plusieurs.
        marker = f"<!-- Trait64 tested commit: {commit} -->"
        drafts = [r for r in releases if r.get("draft") and draft_tag_matches(r, tag)
                  and r.get("target_commitish") == commit and marker in (r.get("body") or "")]
        return max(drafts, key=lambda r: r["id"]) if drafts else None

    def create(self, tag, commit, prerelease, notes):
        # Use the creation response, not the release listing: the latter may
        # briefly omit a draft that GitHub has already created successfully.
        return self.api("releases", method="POST", payload={
            "tag_name": tag, "target_commitish": commit, "draft": True,
            "name": "Trait64 " + tag[1:], "prerelease": prerelease, "body": notes})

    def get_release(self, release_id):
        return self.api(f"releases/{release_id}")

    def set_body(self, release_id, body):
        return self.api(f"releases/{release_id}", method="PATCH", payload={"body": body})

    def assets(self, release_id):
        return self.api(f"releases/{release_id}/assets?per_page=100", pages=True)

    def upload(self, release, paths):
        # Only an owned, unpublished draft can reach this operation.
        # The draft must be visible in the listing, under the same ID, before
        # anything is sent; files then go to that ID, never to a tag name.
        tag = release["tag_name"]
        marker = f"<!-- Trait64 tested commit: {release['target_commitish']} -->"
        for delay in (0, 1, 2, 4, 8):
            if delay:
                time.sleep(delay)
            visible = self.find_release(tag, release["target_commitish"])
            if visible is None:
                continue
            validate_draft(visible, tag, release["target_commitish"], marker)
            if visible["id"] != release["id"]:
                raise ValueError("Release ID changed before uploading")
            break
        else:
            raise ValueError("Draft is not indexed yet; retry this tested version later")
        self.upload_assets(release["id"], paths)

    def upload_assets(self, release_id, paths):
        # Par l'identifiant du brouillon : « gh release upload » cherche une étiquette, et un
        # brouillon dont l'étiquette n'existe pas encore lui reste introuvable.
        existing = {a["name"]: a["id"] for a in self.assets(release_id)}
        for path in paths:
            if path.name in existing:
                subprocess.run(["gh", "api", "--method", "DELETE", "--silent",
                                f"repos/{self.repository}/releases/assets/{existing[path.name]}"], check=True)
            url = (f"https://uploads.github.com/repos/{self.repository}/releases/{release_id}"
                   f"/assets?name={urllib.parse.quote(path.name)}")
            subprocess.run(["gh", "api", "--method", "POST", "--silent", url,
                            "-H", "Content-Type: application/octet-stream", "--input", str(path)], check=True)

    def delete_release(self, release_id):
        # A deletion answers 204 with an empty body, which the JSON helper cannot read.
        # The git tag survives: it costs nothing and records what was once built.
        subprocess.run(["gh", "api", "--method", "DELETE", "--silent",
                        f"repos/{self.repository}/releases/{release_id}"], check=True)

    def publish(self, release_id, prerelease, tag):
        # The PATCH response describes this precise release even while the
        # listing still shows its earlier draft state.
        return self.api(f"releases/{release_id}", method="PATCH", payload={
            "tag_name": tag, "draft": False, "prerelease": prerelease,
            "make_latest": str(not prerelease).lower()})


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    parser.add_argument("version")
    parser.add_argument("--check-only", action="store_true")
    args = parser.parse_args()
    if args.check_only:
        print(json.dumps(package_manifest(args.directory, args.version), indent=2))
        return
    event, ref = os.environ.get("GITHUB_EVENT_NAME"), os.environ.get("GITHUB_REF")
    if event not in {"push", "workflow_dispatch"} or ref not in {"refs/heads/main", "refs/tags/v" + args.version}:
        raise ValueError("Publication requires main or the matching release tag")
    if event == "push" and ref == "refs/heads/main" and "-dev." not in args.version:
        raise ValueError("An ordinary main commit may only publish a development version")
    # Unsigned releases are never offered by Trait64: publishing one would be pointless.
    if not os.environ.get("TRAIT64_SIGNING_KEY"):
        raise ValueError("The TRAIT64_SIGNING_KEY secret is missing: Trait64 only installs signed updates")
    signer = Signer(os.environ["TRAIT64_SIGNING_KEY"])
    api = GitHub(os.environ["GITHUB_REPOSITORY"])
    try:
        release = publish(api, args.directory, args.version, os.environ["GITHUB_SHA"],
                          "Trait64 " + args.version + "\n\n" +
                          release_notes(Path("docs/RELEASE-NOTES.md").read_text(encoding="utf-8"), args.version),
                          signer)
    finally:
        signer.close()
    print("Published verified release:", release["html_url"])
    # The release is out and verified; failing to tidy up behind it must not fail the run.
    try:
        removed = prune_development_releases(api, KEEP_DEVELOPMENT_RELEASES, release["id"])
        print(f"Pruned {len(removed)} superseded development release(s)")
    except (OSError, ValueError, KeyError, subprocess.CalledProcessError) as error:
        print("Could not prune superseded releases:", error)


if __name__ == "__main__":
    main()
