#!/bin/sh
set -u

if [ $# -ne 3 ]; then
	echo "usage: manifest.sh <version> <installer> <folder>" >&2
	exit 2
fi
v=$1
exe=$2
id=TundraOS.Tessel
repo=https://github.com/CarlosDZ/tessel
dir=$3/manifests/t/TundraOS/Tessel/$v
sha=$(sha256sum "$exe" | cut -d' ' -f1 | tr a-f A-F)
if [ -z "$sha" ] || ! mkdir -p "$dir"; then
	echo "manifest.sh: cannot read $exe or write $dir" >&2
	exit 1
fi

cat >"$dir/$id.yaml" <<END
PackageIdentifier: $id
PackageVersion: $v
DefaultLocale: en-US
ManifestType: version
ManifestVersion: 1.6.0
END

cat >"$dir/$id.installer.yaml" <<END
PackageIdentifier: $id
PackageVersion: $v
InstallerType: nullsoft
Scope: user
InstallModes:
- interactive
- silent
UpgradeBehavior: install
FileExtensions:
- toap
- toa
Installers:
- Architecture: x64
  InstallerUrl: $repo/releases/download/v$v/$(basename "$exe")
  InstallerSha256: $sha
  AppsAndFeaturesEntries:
  - DisplayName: Tessel
    Publisher: Tundra OS
    DisplayVersion: $v
    ProductCode: Tessel
ManifestType: installer
ManifestVersion: 1.6.0
END

cat >"$dir/$id.locale.en-US.yaml" <<END
PackageIdentifier: $id
PackageVersion: $v
PackageLocale: en-US
Publisher: Tundra OS
PackageName: Tessel
PackageUrl: $repo
License: GPL-3.0-or-later
LicenseUrl: $repo/blob/main/LICENSE
ShortDescription: Pixel art and animation editor for toa drawings
Moniker: tessel
Tags:
- pixel-art
- sprite
- animation
ReleaseNotesUrl: $repo/releases/tag/v$v
ManifestType: defaultLocale
ManifestVersion: 1.6.0
END
echo "$dir"
